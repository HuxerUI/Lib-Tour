#include "preview.h"

#include <app_resources.h>

#include <chrono>
#include <cmath>
#include <string>
#include <utility>

namespace preview {
using namespace huxerui;
using namespace huxerui::tour;
using namespace std::chrono_literals;

const std::array<Track, track_count> tracks{{
    {"Horizon Lines", "Mira Vale", app::images::horizon, 224},
    {"Blue Drift", "Harbor Club", app::images::tide, 198},
    {"Orbit", "Luna Park", app::images::orbit, 252},
    {"Sun Mesa", "Theo Rivers", app::images::dune, 205},
    {"Rosewater", "Alice Bay", app::images::cloud, 186},
    {"First Light", "Still Atlas", app::images::peak, 261},
    {"Bayside", "Mira Vale", app::images::tide, 218},
    {"Afterglow", "Luna Park", app::images::horizon, 201},
    {"Low Gravity", "Paper Moon", app::images::orbit, 238},
    {"Wildflowers", "Alice Bay", app::images::cloud, 260},
    {"Golden Road", "Still Atlas", app::images::dune, 214},
    {"Icefall", "Harbor Club", app::images::peak, 189},
    {"Pacific", "Theo Rivers", app::images::tide, 210},
    {"Alpine Lake", "Still Atlas", app::images::horizon, 229},
    {"Northern Sky", "Luna Park", app::images::orbit, 264},
    {"Someday", "Alice Bay", app::images::cloud, 248},
    {"High Desert", "Mira Vale", app::images::dune, 202},
    {"Frost", "Paper Moon", app::images::peak, 233},
}};

void Player::Select(std::size_t index) const {
  track = index % tracks.size();
  elapsed = 0;
}

namespace {

std::string TwoDigits(std::size_t value) {
  return (value < 10 ? "0" : "") + std::to_string(value);
}

std::string Duration(int seconds) {
  return std::to_string(seconds / 60) + ":" + TwoDigits(seconds % 60);
}

[[huxerui::composable]]
View Timeline(Player player) {
  const auto tasks = UseTaskScope();
  const bool playing = player.playing;
  Lifecycle([=] {
    TaskHandle timer;
    if (playing) {
      timer = tasks.Launch([player]() -> Task<void> {
        while (player.playing) {
          co_await Delay(1s);
          if (!player.playing) break;
          if (++player.elapsed >= tracks[player.track].seconds) player.Select(player.track + 1);
        }
      });
    }
    return [timer] { timer.Cancel(); };
  }, playing);

  const int total = tracks[player.track].seconds;
  const int elapsed = player.elapsed;
  const float progress = static_cast<float>(elapsed) / total;
  const float seed = static_cast<float>(player.track + 1);
  return Column {
    Canvas([progress, seed](PaintContext& paint, Size size) {
      for (float x = 0; x + 3 <= size.width; x += 6) {
        const float amplitude = std::abs(std::sin(x * 0.041F + seed) * std::cos(x * 0.17F) +
                                         0.5F * std::sin(x * 1.44F + seed));
        const float height = 4 + (size.height - 4) * amplitude / 1.5F;
        const Color color = x < progress * size.width ? Color::Rgb(186, 173, 255) : Color::Rgb(119, 115, 157);
        paint.DrawRect({x, (size.height - height) / 2, 3, height}, color, CornerRadii{1.5F});
      }
    }).With(Frame{.height = 38.0F}, TourTarget{"waveform"}),
    Row {
      Text(Duration(elapsed)).Style({Font::System(12), Color::Rgb(226, 222, 255)}),
      Spacer(),
      Text(Duration(total)).Style({Font::System(12), Color::Rgb(193, 191, 217)}),
    },
  }.With(Spacing(4.0F), CrossAlign(CrossAxisAlignment::Stretch));
}

[[huxerui::composable]]
View Controls(Player player) {
  const auto tour = UseTour();
  auto icons = UseEnvironment<IconButtonStyle>();
  icons.normal.foreground = Color::White();
  icons.icon_size = 22.0F;
  auto play = icons;
  play.normal.foreground = Color::Rgb(38, 29, 80);
  play.minimum_interactive_size = 44.0F;
  return ProvideEnvironment(
      icons,
      Row {
        IconButton(app::images::previous_track, "Previous track")
            .OnClick([player] { player.Select(player.track + tracks.size() - 1); }),
        ProvideEnvironment(
            play,
            IconButton(player.playing ? app::images::pause : app::images::play, player.playing ? "Pause" : "Play")
                .OnClick([player] { player.playing = !player.playing; })
                .With(Background{Color::White()}, CornerRadius(22.0F))
        ),
        IconButton(app::images::next_track, "Next track")
            .OnClick([=] {
              const auto step = tour.Current("next");
              player.Select(player.track + 1);
              if (step) step->Next();
            })
            .With(TourTarget{"next"}),
      }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center), TourTarget{"controls"})
  );
}

[[huxerui::composable]]
View FavoriteButton(Player player) {
  const auto tour = UseTour();
  const std::size_t index = player.track;
  const bool saved = player.favorites->at(index);
  auto style = UseEnvironment<IconButtonStyle>();
  style.normal.foreground = saved ? Color::Rgb(255, 139, 168) : Color::White();
  style.icon_size = 22.0F;

  return ProvideEnvironment(
      style,
      IconButton(saved ? app::images::saved : app::images::favorite, saved ? "Remove favorite" : "Add favorite")
          .OnClick([=] {
            if (player.saving) return;
            player.saving = true;
            const auto step = tour.Current("favorite");
            // Keep the save alive when rotation replaces the button's composition scope.
            player.tasks.Launch([=]() -> Task<void> {
              co_await Delay(800ms);
              player.favorites.Update([index](auto& flags) { flags[index] = !flags[index]; });
              player.saving = false;
              // A late save cannot advance a different visit, even with the same target.
              if (step) step->Next();
            });
          })
          .With(
              Background{Color::Rgb(255, 255, 255, 0.12F)},
              CornerRadius(20.0F),
              Semantics{.busy = player.saving},
              TourTarget{"favorite"}
          )
  );
}

[[huxerui::composable]]
View TrackRow(Player player, std::size_t index, std::size_t number, bool featured) {
  const auto& theme = UseTheme();
  const auto& colors = theme.colors;
  const auto tour = UseTour();
  const auto& track = tracks[index];
  const bool selected = index == player.track;
  const bool narrow = UseViewportClass() == ViewportClass::Compact || UseWindow().ClientSize().height < 540.0F;

  View row = Row {
    Text(TwoDigits(number))
        .Style({Font::System(12), colors.on_surface_variant})
        .With(Frame{.width = 22.0F}),
    Stack {}.With(Frame{.width = 38.0F, .height = 38.0F}, Background{track.cover}, CornerRadius(7.0F)),
    Column {
      Text(track.title)
          .Style({Font::System(15).WithWeight(FontWeight::SemiBold), selected ? colors.primary : colors.on_surface})
          .LineLimit(1),
      narrow ? Text(track.artist)
          .Style({Font::System(12), colors.on_surface_variant})
          .LineLimit(1) : View{},
    }.With(Grow()),
    narrow ? View{} : Text(track.artist)
        .LineLimit(1)
        .With(Grow(), Foreground{colors.on_surface_variant}),
    Stack {
      player.favorites->at(index) ? Image(app::images::saved).Tint(colors.primary) : View{},
    }.With(Frame{.width = 16.0F, .height = 16.0F}),
    Text(Duration(track.seconds)).With(Foreground{colors.on_surface_variant}),
  }.With(
      Frame{.height = 56.0F},
      Padding(EdgeInsets::Symmetric(narrow ? theme.spacing.extra_small : theme.spacing.medium, 0)),
      Spacing(narrow ? theme.spacing.small : theme.spacing.medium),
      CrossAlign(CrossAxisAlignment::Center),
      Background{selected ? colors.primary_container : Color::Transparent()},
      CornerRadius(theme.shapes.small),
      Focusable{},
      PointerCursor(PointerCursorKind::Hand),
      theme.interactions.indication,
      Semantics{.role = SemanticRole::Button, .label = track.title, .selected = selected}
  )
      .OnClick([=] {
        const auto step = featured ? tour.Current("featured") : std::nullopt;
        player.Select(index);
        if (step) step->Next();
      });
  if (featured) return std::move(row).With(TourTarget{"featured"});
  return row;
}

} // namespace

[[huxerui::composable]]
View NowPlaying(Player player, bool compact, bool narrow) {
  const auto& theme = UseTheme();
  const auto& space = theme.spacing;
  const auto& track = tracks[player.track];
  const float edge = narrow ? 64.0F : compact ? 168.0F : 204.0F;
  // The cover uses a 300 x 300 viewBox. TourTarget takes local logical pixels.
  const float scale = edge / 300.0F;
  const Rect sun{129 * scale, 67 * scale, 96 * scale, 96 * scale};
  const auto lavender = Color::Rgb(202, 194, 255);
  const LinearGradient backdrop{
      .start = {0, 0},
      .end = {1, 1},
      .stops = {{0, Color::Rgb(81, 56, 130)}, {0.55F, Color::Rgb(44, 37, 84)}, {1, Color::Rgb(24, 24, 51)}},
  };

  auto cover = Stack {
    Stack {}.With(
        Frame{.width = edge, .height = edge},
        Background{track.cover},
        CornerRadius(theme.shapes.medium),
        TourTarget{"sun", sun}
    ),
  }.With(TourTarget{"cover"});
  auto details = Row {
    narrow ? cover : View{},
    Column {
      Row {
        Image(app::images::levels)
            .Tint(lavender)
            .With(Frame{.width = 16.0F, .height = 16.0F}),
        Text(player.saving ? "SAVING..." : "NOW PLAYING")
            .Style({Font::System(11).WithWeight(FontWeight::Bold), lavender}),
      }.With(Spacing(space.small), CrossAlign(CrossAxisAlignment::Center)),
      Text(track.title)
          .Style({Font::System(narrow ? 18 : compact ? 23 : 30).WithWeight(FontWeight::Bold), Color::White()})
          .LineLimit(1),
      Text(track.artist).Style({Font::System(narrow ? 13 : 15), Color::Rgb(216, 212, 237)}),
    }.With(Spacing(space.extra_small), Grow()),
    FavoriteButton(player),
  }.With(Spacing(space.small), CrossAlign(CrossAxisAlignment::Center));

  if (narrow) {
    return Column {
      details,
      Row {
        Controls(player),
        Spacer(),
        Text("Simulation").Style({Font::System(12), lavender}),
      }.With(CrossAlign(CrossAxisAlignment::Center)),
      Timeline(player),
    }.With(
        Spacing(space.extra_small),
        Padding(space.small),
        CrossAlign(CrossAxisAlignment::Stretch),
        Background{backdrop},
        CornerRadius(theme.shapes.large)
    );
  }
  return Row {
    cover,
    Column {
      details,
      Timeline(player),
      Row {
        Controls(player),
        Spacer(),
        Text("Simulated playback").Style({Font::System(12), lavender}),
      }.With(CrossAlign(CrossAxisAlignment::Center)),
    }.With(
        Grow(),
        Frame{.height = compact ? 196.0F : 204.0F},
        MainAlign(MainAxisAlignment::SpaceBetween),
        CrossAlign(CrossAxisAlignment::Stretch)
    ),
  }.With(
      Padding(compact ? space.medium : space.large),
      Spacing(compact ? space.medium : space.extra_large),
      CrossAlign(CrossAxisAlignment::Center),
      Background{backdrop},
      CornerRadius(theme.shapes.large)
  );
}

[[huxerui::composable]]
View Playlist(Player player) {
  const auto& theme = UseTheme();
  const auto& space = theme.spacing;
  const bool library = player.page == 1;
  const bool narrow = UseViewportClass() == ViewportClass::Compact || UseWindow().ClientSize().height < 540.0F;
  const std::size_t current = player.track;

  return Column {
    Row {
      Text(library ? "All tracks" : "Up next", narrow ? TextRole::Label : TextRole::Title)
          .With(TourTarget{library ? "library" : "queue"}),
      Spacer(),
      SegmentedButton({"Queue", "Library"}, player.page)
          .OnChanged([player](std::size_t page) { player.page = page; })
          .With(TourTarget{"pages"}),
    }.With(Padding(EdgeInsets::Symmetric(space.small, 0)), CrossAlign(CrossAxisAlignment::Center)),
    IndexedPages({
      VirtualList(tracks.size() - 1, [=](std::size_t row) {
        const auto index = (current + row + 1) % tracks.size();
        return TrackRow(player, index, row + 1, false).Key(tracks[index].title);
      })
          .ItemExtent(56.0F)
          .With(ScrollBar()),
      VirtualList(tracks.size(), [player](std::size_t index) {
        return TrackRow(player, index, index + 1, index == featured_track).Key(tracks[index].title);
      })
          .ItemExtent(56.0F)
          .Controller(player.library)
          .With(ScrollBar()),
    }, player.page).With(Grow()),
  }.With(
      Grow(),
      Padding(narrow ? space.small : space.medium),
      Spacing(space.small),
      CrossAlign(CrossAxisAlignment::Stretch),
      Background{theme.colors.surface},
      CornerRadius(theme.shapes.large),
      Border{theme.colors.outline, 1.0F}
  );
}

} // namespace preview
