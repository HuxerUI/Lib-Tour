#include "preview.h"

#include <app_resources.h>

#include <optional>
#include <ranges>

namespace preview {
namespace {
using namespace huxerui;
using namespace huxerui::tour;

ThemeSpec StudioTheme(bool dark) {
  auto theme = dark ? HuxerDarkThemeSpec() : HuxerLightThemeSpec();
  auto& colors = theme.colors;
  colors.primary = dark ? Color::Rgb(179, 165, 255) : Color::Rgb(95, 68, 221);
  colors.on_primary = dark ? Color::Rgb(31, 19, 85) : Color::White();
  colors.primary_container = dark ? Color::Rgb(52, 45, 83) : Color::Rgb(239, 235, 255);
  colors.on_primary_container = colors.primary;
  colors.background = dark ? Color::Rgb(19, 19, 30) : Color::Rgb(246, 247, 251);
  colors.surface = dark ? Color::Rgb(30, 30, 45) : Color::White();
  colors.surface_container_high = dark ? Color::Rgb(44, 44, 62) : Color::White();
  colors.on_surface = dark ? Color::Rgb(247, 246, 255) : Color::Rgb(29, 28, 50);
  colors.on_surface_variant = dark ? Color::Rgb(184, 182, 205) : Color::Rgb(99, 102, 128);
  colors.outline = dark ? Color::Rgb(53, 53, 73) : Color::Rgb(228, 229, 239);
  colors.scrim = Color::Rgb(12, 10, 32, dark ? 0.67F : 0.52F);
  theme.interactions.focus_ring.color = colors.primary;
  return theme;
}

const char* ResultName(TourResult result) {
  switch (result) {
  case TourResult::Completed: return "Completed";
  case TourResult::Skipped: return "Skipped";
  case TourResult::Stopped: return "Stopped";
  case TourResult::Replaced: return "Replaced";
  case TourResult::TargetUnavailable: return "Target unavailable";
  }
  return "";
}

[[huxerui::composable]]
View ScenarioPicker(State<std::size_t> selection, bool compact) {
  const auto& theme = UseTheme();
  const auto& colors = theme.colors;
  const auto& space = theme.spacing;
  const auto tour = UseTour();
  const std::size_t selected = selection;
  return Column {
    Text("SCENARIOS")
        .Style({Font::System(12).WithWeight(FontWeight::Bold), colors.on_surface_variant})
        .With(Padding(EdgeInsets::Symmetric(space.medium, space.small))),
    ForEach(std::views::iota(std::size_t{0}, demos.size()), [&](std::size_t index) {
      const auto& item = demos[index];
      const bool active = index == selected;
      const auto color = active ? colors.primary : colors.on_surface;
      return Row {
        Image(item.icon)
            .Tint(active ? color : colors.on_surface_variant)
            .With(Frame{.width = 21.0F, .height = 21.0F}),
        Column {
          Text(item.title)
              .Style({Font::System(compact ? 14 : 15).WithWeight(FontWeight::SemiBold), color})
              .LineLimit(1),
          Text(item.subtitle).Style({Font::System(12), active ? color : colors.on_surface_variant}),
        }.With(Spacing(3.0F), Grow()),
      }.With(
          Spacing(compact ? space.small : 14.0F),
          CrossAlign(CrossAxisAlignment::Center),
          Padding(EdgeInsets::Symmetric(compact ? 10.0F : space.medium, compact ? 8.0F : 12.0F)),
          Background{active ? colors.primary_container : Color::Transparent()},
          CornerRadius(theme.shapes.medium),
          Focusable{},
          PointerCursor(PointerCursorKind::Hand),
          theme.interactions.indication,
          Semantics{.role = SemanticRole::Button, .label = item.title, .selected = active}
      )
          .Key(item.title)
          .OnClick([=] {
            if (selection == index) return;
            tour.Stop();
            selection = index;
          });
    }),
    Spacer(),
    Column {
      Text("API in use", TextRole::Label).With(Foreground{colors.on_surface_variant}),
      Text(demos[selected].api)
          .Style({Font::System(13).WithWeight(FontWeight::SemiBold), colors.primary}),
    }.With(
        Padding(space.medium),
        Spacing(space.small),
        CornerRadius(theme.shapes.medium),
        Background{colors.background}
    ),
  }.With(
      Frame{.width = compact ? 216.0F : 260.0F},
      Padding(compact ? space.small : space.medium),
      Spacing(compact ? space.extra_small : space.small),
      CrossAlign(CrossAxisAlignment::Stretch),
      Background{colors.surface}
  );
}

[[huxerui::composable]]
View Studio(State<std::optional<bool>> appearance) {
  const auto& theme = UseTheme();
  const auto& colors = theme.colors;
  const auto& space = theme.spacing;
  const bool dark = theme.brightness == ThemeBrightness::Dark;
  const auto size = UseWindow().ClientSize();
  const bool narrow = UseViewportClass() == ViewportClass::Compact;
  const bool split = !narrow && size.height < 540.0F;
  const bool sidebar = UseViewportClass() == ViewportClass::Expanded && size.height >= 600.0F;
  const bool compact = !sidebar || size.width < 1000 || size.height < 720;
  const auto tour = UseTour();
  const auto selection = UseState(std::size_t{0});
  const auto running = UseState(false);
  const auto result = UseState(std::optional<TourResult>{});
  const auto& demo = demos[selection];
  const Player player{
      .track = UseState(std::size_t{0}),
      .elapsed = UseState(83),
      .playing = UseState(false),
      .favorites = UseState(std::array<bool, track_count>{false, false, true, false, true}),
      .saving = UseState(false),
      .page = UseState(std::size_t{0}),
      .library = UseScrollController(),
      .tasks = UseTaskScope(),
  };
  const char* status = running ? "Tour running" : result->has_value() ? ResultName(result->value()) : "Ready";
  const float inset = !sidebar ? space.small : compact ? space.medium : space.extra_large;
  const Color status_color = running ? colors.primary
      : !result->has_value() || result->value() == TourResult::Completed ? Color::Rgb(36, 176, 131)
      : result->value() == TourResult::TargetUnavailable ? colors.error : colors.on_surface_variant;

  View scenario;
  if (sidebar) {
    scenario = Column {
      Text(demo.title)
          .Style({Font::System(compact ? 23 : 28).WithWeight(FontWeight::Bold), colors.on_surface}),
      Text(demo.description).With(Foreground{colors.on_surface_variant}),
    }.With(Grow(), Spacing(space.extra_small));
  } else {
    scenario = Select(demos, selection, [](const Demo& item) {
      return Text(item.title).LineLimit(1);
    })
        .Label("Scenario")
        .OnChanged([tour, selection](std::size_t index) {
          if (selection == index) return;
          tour.Stop();
          selection = index;
        })
        .With(Grow());
  }

  auto start = Button(running ? "Stop tour" : "Start tour")
      .OnClick([=] {
        if (tour.IsRunning()) {
          tour.Stop();
          return;
        }
        running = true;
        tour.Start(Steps(demo.scenario, player), [running, result](TourResult reason) {
          running = false;
          result = reason;
        });
      })
      .With(Frame{.width = narrow ? 94.0F : 122.0F, .height = 44.0F});

  return Column {
    Row {
      Image(app::images::studio).With(Frame{.width = narrow ? 28.0F : 38.0F, .height = narrow ? 28.0F : 38.0F}),
      Text("Tour Studio").Style({Font::System(narrow ? 17 : 21).WithWeight(FontWeight::Bold), colors.on_surface}),
      narrow ? View{} : Divider(Axis::Vertical).With(Frame{.height = 24.0F}),
      narrow ? View{} : Text("HuxerUI / Lib-Tour").With(Foreground{colors.on_surface_variant}),
      Spacer(),
      Row {
        Stack {}.With(
            Frame{.width = 8.0F, .height = 8.0F},
            CornerRadius(theme.shapes.full),
            Background{status_color}
        ),
        Text(status, TextRole::Label)
            .LineLimit(1)
            .With(Foreground{colors.on_surface_variant}),
      }.With(Spacing(space.small), CrossAlign(CrossAxisAlignment::Center)),
      IconButton(dark ? app::images::sun : app::images::moon, "Toggle color theme")
          .OnClick([=] { appearance = !dark; })
          .With(Tooltip(dark ? "Light mode" : "Dark mode")),
    }.With(
        Padding(EdgeInsets::Symmetric(sidebar ? space.large : space.small, !sidebar ? 0 : compact ? space.small : space.medium)),
        Spacing(narrow ? space.small : space.medium),
        CrossAlign(CrossAxisAlignment::Center),
        Background{colors.surface}
    ),
    Divider(),
    Row {
      sidebar ? ScenarioPicker(selection, compact) : View{},
      sidebar ? Divider(Axis::Vertical) : View{},
      Column {
        Row {
          scenario,
          start,
        }.With(Spacing(narrow ? space.small : space.medium), CrossAlign(CrossAxisAlignment::Center)),
        split ? Row {
          NowPlaying(player, true, true).With(Grow()),
          Playlist(player),
        }.With(Grow(), Spacing(space.small), CrossAlign(CrossAxisAlignment::Stretch)) : View{},
        split ? View{} : NowPlaying(player, compact, narrow),
        split ? View{} : Playlist(player),
      }.With(
          Grow(),
          Padding(EdgeInsets::Symmetric(inset, !sidebar ? space.small : compact ? space.medium : space.large)),
          Spacing(!sidebar ? space.small : compact ? 12.0F : space.large),
          CrossAlign(CrossAxisAlignment::Stretch)
      ),
    }.With(Grow(), CrossAlign(CrossAxisAlignment::Stretch)),
  }.With(CrossAlign(CrossAxisAlignment::Stretch), Background{colors.background});
}

View App() {
  const auto appearance = UseState(std::optional<bool>{});
  const bool dark = appearance->value_or(UseSystemThemeBrightness() == ThemeBrightness::Dark);
  return HuxerTheme(StudioTheme(dark), Studio(appearance));
}

const Application application{
    App,
    {.window = {
         .title = "Tour Studio - HuxerUI Lib-Tour",
         .initial_size = {1120.0F, 790.0F},
         .minimum_size = Size{840.0F, 600.0F},
     },
     .show_debug_overlay = false,
     .window_hooks = {huxerui::tour::Install}},
};

} // namespace
} // namespace preview
