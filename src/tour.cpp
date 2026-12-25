#include <huxerui/tour.h>

#include <cmath>
#include <stdexcept>
#include <utility>

#include <huxerui/app.h>

#include "tour_internal.h"

namespace huxerui::tour {
namespace {

bool Nonnegative(float value) {
  return std::isfinite(value) && value >= 0.0F;
}

bool ValidColor(Color color) {
  const auto channel = [](float value) { return value >= 0.0F && value <= 1.0F; };
  return channel(color.red) && channel(color.green) && channel(color.blue) && channel(color.alpha);
}

void Validate(const TourStep& step) {
  if (step.mode != TourMode::Modal && step.mode != TourMode::Interactive && step.mode != TourMode::NonModal) {
    throw std::invalid_argument("HuxerUI Tour: unknown step mode");
  }
  if (step.mode == TourMode::Interactive && step.target.empty()) {
    throw std::invalid_argument("HuxerUI Tour: interactive steps require a target");
  }
  if (step.placement.side < AnchorSide::Below || step.placement.side > AnchorSide::Left ||
      step.placement.alignment < AnchorAlignment::Start || step.placement.alignment > AnchorAlignment::End) {
    throw std::invalid_argument("HuxerUI Tour: invalid anchor placement");
  }
  if (!std::isfinite(step.timeout.count()) || step.timeout.count() <= 0.0) {
    throw std::invalid_argument("HuxerUI Tour: timeout must be finite and positive");
  }
  const auto& style = step.style;
  if (!Nonnegative(style.padding) || !Nonnegative(style.gap) || !Nonnegative(style.corner_radius) ||
      !Nonnegative(style.max_width) || style.max_width == 0.0F ||
      (style.scrim && !ValidColor(*style.scrim)) ||
      (style.border && (!Nonnegative(style.border->widths.top) || !Nonnegative(style.border->widths.right) ||
                        !Nonnegative(style.border->widths.bottom) || !Nonnegative(style.border->widths.left) ||
                        !ValidColor(style.border->color)))) {
    throw std::invalid_argument("HuxerUI Tour: invalid spotlight or card style");
  }
}

struct TargetProbe {
  class Extension;
  std::weak_ptr<detail::TourService> service;
  std::string id;
  std::optional<Rect> region;

  bool operator==(const TargetProbe& other) const {
    return id == other.id && region == other.region && service.lock() == other.service.lock();
  }
};

class TargetProbe::Extension final : public NodeExtension {
public:
  Extension(ViewNode&, const TargetProbe& probe) : probe_(probe) {}

  void Update(ViewNode&, const TargetProbe& probe) {
    probe_ = probe;
  }

  PaintInvalidation PrepareGeometry(ViewNode& node, TextMeasurer&) override {
    const auto service = probe_.service.lock();
    if (!service || !service->current) return PaintInvalidation::None;
    auto& visit = *service->current;
    if (visit.step.target != probe_.id || node.PresentationOpacity() <= 0.0F ||
        (visit.step.mode == TourMode::Interactive && !node.IsEnabled())) {
      return PaintInvalidation::None;
    }
    const Rect local = probe_.region ? probe_.region->Intersection(node.Bounds()) : node.Bounds();
    if (local.IsEmpty()) return PaintInvalidation::None;
    const Rect bounds = probe_.region ? node.LocalToWindowBounds(local) : node.PresentationBounds();
    if (!bounds.IsEmpty()) {
      visit.sample = bounds;
      ++visit.matches;
    }
    return PaintInvalidation::None;
  }

private:
  TargetProbe probe_;
};

} // namespace

TourTarget::TourTarget(std::string id, std::optional<Rect> region) : id_(std::move(id)), region_(region) {
  if (id_.empty()) throw std::invalid_argument("HuxerUI Tour: target ID must not be empty");
  if (region && (region->IsEmpty() || !std::isfinite(region->x) || !std::isfinite(region->y) ||
                 !std::isfinite(region->width) || !std::isfinite(region->height))) {
    throw std::invalid_argument("HuxerUI Tour: target region must be finite and nonempty");
  }
}

void TourTarget::Configure(ModifierContext& context) const {
  context.Apply(TargetProbe{UseService<detail::TourService>(), id_, region_});
}

namespace detail {

TourService::TourService(LayerController controller) : layers(std::move(controller)) {}

void TourService::Enter(std::size_t index) {
  const TourContext context(shared_from_this(), ++generation, index, steps.size());
  const auto visit = std::make_shared<Visit>(context, steps[index], steps[index].target.empty());
  current = visit;
  try {
    if (visit->step.prepare) visit->step.prepare(context);
    // Preparation may synchronously advance, stop or replace this tour.
    if (current == visit) Present();
  } catch (...) {
    if (current == visit) End(TourResult::Stopped);
    throw;
  }
}

void TourService::Present() {
  const auto& step = current->step;
  const bool modal = current->visible && step.mode == TourMode::Modal;
  const LayerOptions options{
      .pointer_policy = modal ? LayerPointerPolicy::Barrier : LayerPointerPolicy::Content,
      .trap_focus = modal,
      .cancel_policy = step.mode == TourMode::NonModal ? LayerCancelPolicy::PassThrough : LayerCancelPolicy::Dismiss,
      .on_dismiss_request = [context = current->context] { context.Skip(); },
  };
  auto content = [visit = current, service = weak_from_this(), key = generation] {
    return Overlay(visit, service).Key(key);
  };
  if (!layer || !layers.Update(layer, options, content)) {
    layer = layers.Attach(options, std::move(content));
  }
}

void TourService::Sync() {
  current->pending = false;
  if (current->expired) {
    End(TourResult::TargetUnavailable);
    return;
  }
  const bool visible = !current->anchor.IsEmpty();
  current->position = current->anchor;
  if (visible != current->visible) {
    current->visible = visible;
    Present();
  }
}

void TourService::End(TourResult result) {
  auto callback = std::exchange(on_end, {});
  current.reset();
  steps.clear();
  if (layer) layers.Dismiss(std::exchange(layer, 0));
  if (callback) callback(result);
}

} // namespace detail

TourContext::TourContext(const std::shared_ptr<detail::TourService>& service, std::uint64_t visit,
                         std::size_t index, std::size_t count)
    : service_(service), visit_(visit), index_(index), count_(count) {}

std::shared_ptr<detail::TourService> TourContext::ActiveService() const {
  auto service = service_.lock();
  if (!service || !service->current || service->generation != visit_) return {};
  return service;
}

bool TourContext::IsActive() const {
  return ActiveService() != nullptr;
}

bool TourContext::Next() const {
  const auto service = ActiveService();
  if (!service) return false;
  if (index_ + 1 == count_) {
    service->End(TourResult::Completed);
  } else {
    service->Enter(index_ + 1);
  }
  return true;
}

bool TourContext::Previous() const {
  const auto service = ActiveService();
  if (!service || index_ == 0) return false;
  service->Enter(index_ - 1);
  return true;
}

bool TourContext::Skip() const {
  const auto service = ActiveService();
  if (!service) return false;
  service->End(TourResult::Skipped);
  return true;
}

TourHandle::TourHandle(const std::shared_ptr<detail::TourService>& service) : service_(service) {}

void TourHandle::Start(std::vector<TourStep> steps, std::function<void(TourResult)> on_end) const {
  if (steps.empty()) throw std::invalid_argument("HuxerUI Tour: at least one step is required");
  for (const auto& step : steps) Validate(step);

  const auto service = service_.lock();
  if (!service) throw std::logic_error("HuxerUI Tour: the window has closed");
  if (service->current) {
    const auto generation = service->generation;
    service->End(TourResult::Replaced);
    // The completion callback may have started another tour while this request was replacing it.
    if (service->generation != generation) {
      if (on_end) on_end(TourResult::Replaced);
      return;
    }
  }
  service->steps = std::move(steps);
  service->on_end = std::move(on_end);
  service->Enter(0);
}

bool TourHandle::Stop() const {
  const auto service = service_.lock();
  if (!service || !service->current) return false;
  service->End(TourResult::Stopped);
  return true;
}

bool TourHandle::IsRunning() const {
  const auto service = service_.lock();
  return service && service->current;
}

std::optional<TourContext> TourHandle::Current(std::string_view target) const {
  const auto service = service_.lock();
  if (!service || !service->current) return std::nullopt;
  const auto& visit = *service->current;
  if (!visit.visible || visit.step.target != target || (!target.empty() && visit.anchor.IsEmpty())) return std::nullopt;
  return visit.context;
}

void Install(WindowContext& window) {
  window.Provide(std::make_shared<detail::TourService>(window.Layers()));
}

TourHandle UseTour() {
  return TourHandle(UseService<detail::TourService>());
}

} // namespace huxerui::tour
