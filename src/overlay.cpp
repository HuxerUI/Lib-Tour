#include "tour_internal.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include <huxerui/animation.h>
#include <huxerui/environment.h>
#include <huxerui/layout.h>
#include <huxerui/paint.h>
#include <huxerui/task.h>
#include <huxerui/theme.h>
#include <huxerui/vector.h>

namespace huxerui::tour::detail {
namespace {

struct Placement {
  using Value = Placement;
  Rect anchor;
  AnchorPlacement preferred;
  float gap;
  float max_width;

  bool operator==(const Placement&) const = default;
};

Point CardOrigin(const Placement& placement, Rect area, Size size) {
  const auto& anchor = placement.anchor;
  const float right = area.x + area.width - size.width;
  const float bottom = area.y + area.height - size.height;
  if (anchor.IsEmpty()) return {(area.x + right) / 2, (area.y + bottom) / 2};

  const auto alignment = placement.preferred.alignment;
  const float bias = alignment == AnchorAlignment::Start ? 0.0F : alignment == AnchorAlignment::End ? 1.0F : 0.5F;
  const float x = anchor.x + (anchor.width - size.width) * bias;
  const float y = anchor.y + (anchor.height - size.height) * bias;
  const float gap = placement.gap;
  const auto preferred = placement.preferred.side;
  const auto opposite = preferred == AnchorSide::Below ? AnchorSide::Above :
                        preferred == AnchorSide::Above ? AnchorSide::Below :
                        preferred == AnchorSide::Left ? AnchorSide::Right : AnchorSide::Left;
  Point best;
  float least_shift = std::numeric_limits<float>::infinity();
  const bool prefer_vertical = preferred == AnchorSide::Below || preferred == AnchorSide::Above;
  for (const auto side : {preferred, opposite, prefer_vertical ? AnchorSide::Right : AnchorSide::Below,
                           prefer_vertical ? AnchorSide::Left : AnchorSide::Above}) {
    Point point{x, y};
    switch (side) {
    case AnchorSide::Below: point.y = anchor.y + anchor.height + gap; break;
    case AnchorSide::Above: point.y = anchor.y - gap - size.height; break;
    case AnchorSide::Right: point.x = anchor.x + anchor.width + gap; break;
    case AnchorSide::Left: point.x = anchor.x - gap - size.width; break;
    }
    const Point clamped{std::clamp(point.x, area.x, std::max(area.x, right)),
                        std::clamp(point.y, area.y, std::max(area.y, bottom))};
    const bool vertical = side == AnchorSide::Below || side == AnchorSide::Above;
    const float shift = vertical ? std::abs(point.y - clamped.y) : std::abs(point.x - clamped.x);
    if (shift < least_shift) {
      best = clamped;
      least_shift = shift;
    }
    if (shift == 0.0F) break;
  }
  return best;
}

class TourLayout final : public Layout<TourLayout> {
public:
  using Layout::Layout;

  static LayoutResult Measure(LayoutContext& context, ViewNode& node, Constraints constraints) {
    const Size size{constraints.max_width, constraints.max_height};
    LayoutResult result;
    auto& mask = node.ChildAt(0);
    context.Measure(mask, {size.width, size.width, size.height, size.height});
    result.Place(mask, {});
    if (node.ChildCount() > 1) {
      const auto& placement = *node.LayoutValue<Placement>();
      const float margin = std::min({12.0F, size.width / 8, size.height / 8});
      const Rect area{margin, margin, size.width - margin * 2, size.height - margin * 2};
      auto& card = node.ChildAt(1);
      Constraints limits{0, std::min(placement.max_width, area.width), 0, area.height};
      Size measured = context.Measure(card, limits);
      Point origin = CardOrigin(placement, area, measured);
      const auto& anchor = placement.anchor;
      if (anchor.Intersects({origin.x, origin.y, measured.width, measured.height})) {
        // Keep the target reachable when a long card needs its own scrolling viewport.
        const float available_height = std::max(anchor.y - area.y, area.y + area.height - anchor.y - anchor.height);
        const float available_width = std::max(anchor.x - area.x, area.x + area.width - anchor.x - anchor.width);
        if (available_height >= placement.gap + 64.0F) {
          limits.max_height = available_height - placement.gap;
        } else if (available_width >= placement.gap + 96.0F) {
          limits.max_width = std::min(limits.max_width, available_width - placement.gap);
        }
        measured = context.Measure(card, limits);
        origin = CardOrigin(placement, area, measured);
      }
      result.Place(card, origin);
    }
    return result.SetSize(size);
  }
};

struct Spotlight {
  class Extension;
  std::shared_ptr<Visit> visit;
  std::weak_ptr<TourService> service;
  TaskScope tasks;
  Color scrim;
  Border border;
  double duration;
  bool visible;

  bool operator==(const Spotlight& other) const {
    // A keyed visit belongs to one service and one mounted task scope.
    return visit == other.visit && visible == other.visible && scrim == other.scrim &&
           border == other.border && duration == other.duration;
  }
};

class Spotlight::Extension final : public NodeExtension {
public:
  Extension(ViewNode&, const Spotlight& spec) : spec_(spec) {}

  void Update(ViewNode&, const Spotlight& spec) {
    spec_ = spec;
    InvalidatePaint(PaintInvalidation::Content);
  }

  FrameResult OnFrame(ViewNode&, const FrameInfo& frame) override {
    auto& visit = *spec_.visit;
    visit.matches = 0;
    now_ = frame.timestamp;
    if (!spec_.visible) {
      if (!deadline_) deadline_ = now_ + visit.step.timeout.count();
      return {.wake_after = std::max(0.0, *deadline_ - now_)};
    }
    deadline_.reset();
    if (!appeared_) {
      appeared_ = true;
      progress_.AnimateTo(1.0F, TweenSpec{spec_.duration, Easing::EaseOut});
    }
    const auto motion = progress_.Advance(frame);
    if (motion.changed) InvalidatePaint(PaintInvalidation::Content);
    return {motion.needs_frame, motion.wake_after};
  }

  PaintInvalidation PrepareGeometry(ViewNode& node, TextMeasurer&) override {
    auto& visit = *spec_.visit;
    if (visit.step.target.empty()) return PaintInvalidation::None;

    // Consume only this geometry pass. A cached page may stay mounted while skipping layout.
    Rect anchor;
    if (std::exchange(visit.matches, 0U) == 1) {
      const auto origin = node.WindowToLocal({visit.sample.x, visit.sample.y});
      if (origin) {
        anchor = Rect{origin->x, origin->y, visit.sample.width, visit.sample.height}.Intersection(node.Bounds());
      }
    }
    visit.expired = anchor.IsEmpty() && deadline_ && now_ >= *deadline_;
    if (visit.anchor == anchor && !visit.expired) return PaintInvalidation::None;
    visit.anchor = anchor;
    // Defer layer changes until geometry traversal finishes. The visit can end before delivery.
    if (!visit.pending) {
      visit.pending = true;
      spec_.tasks.Post([service = spec_.service, expected = spec_.visit] {
        if (const auto owner = service.lock(); owner && owner->current == expected) owner->Sync();
      });
    }
    return PaintInvalidation::Content;
  }

  bool HitTest(ViewNode&, Point point) const override {
    const auto& visit = *spec_.visit;
    return spec_.visible && visit.step.mode == TourMode::Interactive && !visit.anchor.IsEmpty() &&
           !visit.anchor.Contains(point);
  }

  PointerResult OnPointer(ViewNode&, const PointerEvent&) override {
    return PointerResult::Handled;
  }

  void PaintBehindContent(const ViewNode& node, PaintContext& paint) const override {
    const auto& visit = *spec_.visit;
    if (!spec_.visible || (!visit.step.target.empty() && visit.anchor.IsEmpty())) return;
    const auto& style = visit.step.style;
    const Rect bounds = node.Bounds();
    const float padding = style.padding;
    const auto& target = visit.anchor;
    const Rect hole = target.IsEmpty() ? Rect{} :
        Rect{target.x - padding, target.y - padding, target.width + 2 * padding, target.height + 2 * padding}
            .Intersection(bounds);
    const CornerRadii corners{style.corner_radius};
    if (visit.step.mode != TourMode::NonModal) {
      Color scrim = spec_.scrim;
      scrim.alpha *= progress_.Value();
      if (hole.IsEmpty()) {
        paint.DrawRect(bounds, scrim);
      } else {
        Path mask = Path::RoundedRect(hole, corners);
        mask.MoveTo({0, 0}).LineTo({bounds.width, 0}).LineTo({bounds.width, bounds.height})
            .LineTo({0, bounds.height}).Close();
        paint.FillPath(std::move(mask), scrim, PathFillRule::EvenOdd);
      }
    }
    if (!hole.IsEmpty() && spec_.border.MaxWidth() > 0.0F) {
      auto color = spec_.border.color;
      color.alpha *= progress_.Value();
      paint.DrawBorder(hole, color, StrokeStyle{.width = spec_.border.MaxWidth()}, corners);
    }
  }

private:
  Spotlight spec_;
  MotionController progress_{0.0F};
  std::optional<double> deadline_;
  double now_ = 0.0;
  bool appeared_ = false;
};

[[huxerui::composable]]
View StandardCard(const std::shared_ptr<Visit>& visit) {
  const auto context = visit->context;
  const auto& step = visit->step;
  const auto& theme = UseTheme();
  const auto& colors = theme.colors;
  const auto& spacing = theme.spacing;
  const bool interactive = step.mode == TourMode::Interactive;
  const bool last = context.Index() + 1 == context.Count();

  auto secondary = UseEnvironment<ButtonStyle>();
  secondary.normal.background = Color::Transparent();
  secondary.normal.shadow.reset();
  if (secondary.indication && secondary.indication->hover) {
    secondary.indication->hover->shadow.reset();
  }
  secondary.label_style.foreground = colors.primary;
  secondary.padding = EdgeInsets::Symmetric(spacing.small, spacing.small);

  return ScrollView(
      Column {
        context.Count() > 1
            ? Text::Format(TextRole::Label, "{} / {}", context.Index() + 1, context.Count())
                  .With(Foreground{colors.primary})
            : View{},
        step.title != StringVariant{} ? Text(step.title, TextRole::Title) : View{},
        step.description != StringVariant{}
            ? Text(step.description).With(Foreground{colors.on_surface_variant})
            : View{},
        Flow {
          context.Index() > 0 ? ProvideEnvironment(
              secondary,
              Button("Previous")
                  .Key("previous")
                  .OnClick([context] { context.Previous(); })
          ) : View{},
          interactive || !last ? ProvideEnvironment(
              secondary,
              Button("Skip")
                  .Key("skip")
                  .OnClick([context] { context.Skip(); })
          ) : View{},
          interactive ? View{} : Button(last ? "Done" : "Next")
              .Key("next")
              .OnClick([context] { context.Next(); }),
        }.With(Spacing(spacing.extra_small), MainAlign(MainAxisAlignment::End)),
      }.With(
          Spacing(spacing.small),
          Padding(spacing.medium),
          CrossAlign(CrossAxisAlignment::Stretch)
      )
  ).With(
      Background{colors.surface_container_high},
      CornerRadius(theme.shapes.large),
      Shadow{.color = colors.scrim, .blur_radius = theme.elevation.high},
      ClipChildren{}
  );
}

} // namespace

[[huxerui::composable]]
View Overlay(const std::shared_ptr<Visit>& visit, const std::weak_ptr<TourService>& service) {
  visit->position = UseState(visit->anchor);
  const auto& theme = UseTheme();
  const auto& step = visit->step;
  const auto& style = step.style;
  auto mask = Stack {}.With(Spotlight{
      visit, service, UseTaskScope(), style.scrim.value_or(theme.colors.scrim),
      style.border.value_or(Border{theme.colors.primary, 2.0F}), theme.motion.normal, visit->visible,
  });
  View card;
  if (visit->visible) {
    View content = step.content ? step.content(visit->context) : StandardCard(visit);
    card = Stack {content}.On<ViewEvents::Pointer>([](const PointerEvent&) {});
  }

  // Follow moving targets without re-running the application's card factory.
  return Scope([visit, mask, card] {
    const auto& step = visit->step;
    return TourLayout {mask, card}.LayoutValue<Placement>({
        visit->position, step.placement, step.style.gap + step.style.padding, step.style.max_width,
    });
  });
}

} // namespace huxerui::tour::detail
