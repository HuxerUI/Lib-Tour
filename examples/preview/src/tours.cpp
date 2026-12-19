#include "preview.h"

#include <app_resources.h>

#include <chrono>

namespace preview {
using namespace huxerui;
using namespace huxerui::tour;
using namespace std::chrono_literals;

const std::array<Demo, 6> demos{{
    {Scenario::Welcome, app::images::route, "Player walkthrough", "Modal",
     "Explore the player and its queue in four steps.", "Start  /  placement"},
    {Scenario::Action, app::images::pointer, "Guided actions", "Interactive",
     "Use the controls to advance, then wait for a save to finish.", "Current  /  Next"},
    {Scenario::Hint, app::images::spark, "Feature tip", "NonModal",
     "Try the player while a single tip stays on screen.", "TourMode::NonModal"},
    {Scenario::Region, app::images::focus, "Spotlight detail", "Local region",
     "Focus on one part of the cover with a custom outline.", "TourTarget  /  Rect"},
    {Scenario::Pages, app::images::pages, "Across pages", "Prepare & scroll",
     "Switch to the library and reveal a track outside the viewport.", "prepare  /  ScrollToItem"},
    {Scenario::Custom, app::images::panel, "Custom card", "View content",
     "Choose a track inside the guide and return to change your pick.", "content  /  TourContext"},
}};

namespace {

[[huxerui::composable]]
View TrackPicker(TourContext step, Player player) {
  const auto& theme = UseTheme();
  const auto& colors = theme.colors;
  const auto& space = theme.spacing;
  const auto size = UseWindow().ClientSize();
  const bool compact = size.width < 440.0F || size.height < 400.0F;
  const float edge = compact ? 64.0F : 96.0F;
  return Column {
    Row {
      Text::Format(TextRole::Label, "STEP {} OF {}", step.Index() + 1, step.Count())
          .With(Foreground{colors.primary}),
      Spacer(),
      Button("Skip").OnClick([step] { step.Skip(); }),
    }.With(CrossAlign(CrossAxisAlignment::Center)),
    Text("Pick a soundtrack", TextRole::Title),
    Text("Select a cover to load it in the player.").With(Foreground{colors.on_surface_variant}),
    Row {
      ForEach(std::array<std::size_t, 3>{1, 2, 3}, [=](std::size_t index) {
        const auto& track = tracks[index];
        return Column {
          Stack {}.With(
              Frame{.width = edge, .height = edge},
              Background{track.cover},
              CornerRadius(theme.shapes.small)
          ),
          Text(track.title, TextRole::Label).LineLimit(1),
        }.With(
            Grow(),
            CrossAlign(CrossAxisAlignment::Center),
            Spacing(space.small),
            Padding(space.extra_small),
            CornerRadius(theme.shapes.medium),
            Focusable{},
            PointerCursor(PointerCursorKind::Hand),
            theme.interactions.indication,
            Semantics{.role = SemanticRole::Button, .label = track.title}
        )
            .Key(track.title)
            .OnClick([=] {
              player.Select(index);
              step.Next();
            });
      }),
    }.With(Spacing(space.small)),
  }.With(
      Padding(compact ? space.medium : space.large),
      Spacing(compact ? space.small : space.medium),
      CrossAlign(CrossAxisAlignment::Stretch),
      Background{colors.surface_container_high},
      CornerRadius(theme.shapes.large),
      Shadow{.color = colors.scrim, .blur_radius = theme.elevation.high}
  );
}

} // namespace

std::vector<TourStep> Steps(Scenario scenario, Player player) {
  switch (scenario) {
  case Scenario::Welcome: {
    const TourStyle walkthrough{.scrim = Color::Rgb(8, 7, 24, 0.76F)};
    return {
      {.title = "Welcome to Soundwave",
       .description = "Take a quick look around this simulated music player. Choose Skip to end the tour early.",
       .style = walkthrough},
      {.target = "cover",
       .title = "Now playing",
       .description = "The artwork changes with each track. Choose a song from the queue to see its cover.",
       .placement = {AnchorSide::Right, AnchorAlignment::Center},
       .style = walkthrough},
      {.target = "controls",
       .title = "Control playback",
       .description = "Pause the timer, restart the previous track or skip to the next one.",
       .placement = {AnchorSide::Below, AnchorAlignment::Center},
       .style = walkthrough},
      {.target = "pages",
       .title = "Find your next track",
       .description = "Switch between the upcoming tracks and the full library. Try Guided actions next.",
       .placement = {AnchorSide::Above, AnchorAlignment::End},
       .style = walkthrough},
    };
  }
  case Scenario::Action:
    return {
      {.target = "next",
       .title = "Skip a track",
       .description = "Press the highlighted next button to change the song.",
       .mode = TourMode::Interactive},
      {.target = "favorite",
       .title = "Update your favorites",
       .description = "Press the heart. The tour advances when the simulated save finishes.",
       .placement = {AnchorSide::Left, AnchorAlignment::Start},
       .mode = TourMode::Interactive},
      {.target = "cover",
       .title = "Saved",
       .description = "The change is stored for this session. You can go back and try another track.",
       .placement = {AnchorSide::Right, AnchorAlignment::Center}},
    };
  case Scenario::Hint:
    return {
      {.target = "waveform",
       .title = "Follow the beat",
       .description = "Press play or change songs. The bright bars show how much of the track has played.",
       .placement = {AnchorSide::Left, AnchorAlignment::Center},
       .mode = TourMode::NonModal,
       .style = {.max_width = 288.0F}},
    };
  case Scenario::Region:
    return {
      {.target = "sun",
       .title = "Golden hour",
       .description = "Only the sun is in focus. Its bounds are a rectangle in the cover image's local coordinates.",
       .placement = {AnchorSide::Right, AnchorAlignment::Center},
       .style = {.scrim = Color::Rgb(15, 10, 39, 0.74F),
                 .padding = 5.0F,
                 .corner_radius = 80.0F,
                 .border = Border{Color::Rgb(255, 213, 133), 3.0F},
                 .gap = 20.0F},
       .prepare = [player](TourContext) {
         player.playing = false;
         player.Select(0);
       }},
    };
  case Scenario::Pages:
    return {
      {.target = "queue",
       .title = "Start in the queue",
       .description = "Next opens the full library. Previous brings you back here.",
       .prepare = [player](TourContext) { player.page = 0; }},
      {.target = "library",
       .title = "Your entire library",
       .description = "The guide waited for this page to appear. Now let's jump to track 15.",
       .prepare = [player](TourContext) { player.page = 1; }},
      {.target = "featured",
       .title = "Choose Northern Sky",
       .description = "The list scrolled to this row. Select the track to finish.",
       .placement = {AnchorSide::Above, AnchorAlignment::Center},
       .mode = TourMode::Interactive,
       .timeout = 3s,
       .prepare = [player](TourContext) {
         player.library.ScrollToItem(featured_track, ScrollAlignment::Center);
       }},
    };
  case Scenario::Custom:
    return {
      {.style = {.max_width = 420.0F},
       .content = [player](TourContext step) { return TrackPicker(step, player); }},
      {.target = "cover",
       .title = "Your pick is ready",
       .description = "Press Previous to choose again, or Done to keep this selection.",
       .placement = {AnchorSide::Right, AnchorAlignment::Center}},
    };
  }
  return {};
}

} // namespace preview
