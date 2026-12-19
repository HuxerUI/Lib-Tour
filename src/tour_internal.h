#pragma once

#include <huxerui/tour.h>

#include <huxerui/layer.h>
#include <huxerui/state.h>

namespace huxerui::tour::detail {

struct Visit {
  TourContext context;
  TourStep step;
  bool visible = false;
  bool pending = false;
  bool expired = false;
  // Targets contribute to the same geometry pass. Only a single match can become the anchor.
  Rect sample{};
  std::size_t matches = 0;
  // Paint and hit testing use the current bounds. Only card layout observes position.
  Rect anchor{};
  State<Rect> position;
};

struct TourService : std::enable_shared_from_this<TourService> {
  explicit TourService(LayerController controller);

  void Enter(std::size_t index);
  void Present();
  void Sync();
  void End(TourResult result);

  LayerController layers;
  LayerId layer = 0;
  // Revisiting the same step invalidates callbacks captured on its previous entry.
  std::uint64_t generation = 0;
  std::vector<TourStep> steps;
  std::function<void(TourResult)> on_end;
  std::shared_ptr<Visit> current;
};

View Overlay(const std::shared_ptr<Visit>& visit, const std::weak_ptr<TourService>& service);

} // namespace huxerui::tour::detail
