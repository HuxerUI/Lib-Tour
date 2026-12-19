#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include <huxerui/huxerui.h>
#include <huxerui/tour.h>

namespace preview {

struct Track {
  const char* title;
  const char* artist;
  huxerui::ImageResource cover;
  int seconds;
};

inline constexpr std::size_t track_count = 18;
inline constexpr std::size_t featured_track = 14;
extern const std::array<Track, track_count> tracks;

struct Player {
  huxerui::State<std::size_t> track;
  huxerui::State<int> elapsed;
  huxerui::State<bool> playing;
  huxerui::State<std::array<bool, track_count>> favorites;
  huxerui::State<bool> saving;
  huxerui::State<std::size_t> page;
  huxerui::ScrollController library;
  huxerui::TaskScope tasks;

  void Select(std::size_t index) const;
};

enum class Scenario { Welcome, Action, Hint, Region, Pages, Custom };

struct Demo {
  Scenario scenario;
  huxerui::ImageResource icon;
  const char* title;
  const char* subtitle;
  const char* description;
  const char* api;
};

extern const std::array<Demo, 6> demos;

std::vector<huxerui::tour::TourStep> Steps(Scenario scenario, Player player);

huxerui::View NowPlaying(Player player, bool compact, bool narrow);

huxerui::View Playlist(Player player);

} // namespace preview
