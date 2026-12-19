#pragma once

/// @file
/// @brief Window-scoped product tours, interactive walkthroughs and feature hints for HuxerUI.
///
/// Include <huxerui/tour.h>, link HuxerUI::Tour and register huxerui::tour::Install in AppOptions::window_hooks.
/// Mark views with TourTarget and call TourHandle::Start() from an event on the owning UI thread.
/// Each window runs one tour at a time. The application owns navigation, business actions and persistence.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <huxerui/color.h>
#include <huxerui/geometry.h>
#include <huxerui/modifier.h>
#include <huxerui/presentation.h>
#include <huxerui/resource.h>
#include <huxerui/view.h>
#include <huxerui/window.h>

namespace huxerui::tour {

namespace detail {
struct TourService;
} // namespace detail

/// @brief Determines which parts of the window receive input while a step is visible.
enum class TourMode {
  /// Block background input, including the highlighted area, and confine keyboard focus to the card.
  /// HuxerUI restores the previous focus owner when the trap ends if that view is still eligible.
  Modal,
  /// Allow ordinary pointer hit testing inside the target bounds. The application advances after a successful action.
  /// Overlapping views can receive input. Keyboard focus and accessibility actions remain available outside the hole.
  Interactive,
  /// Keep the background usable and omit the scrim. A target, when present, still receives an outline.
  NonModal,
};

/// @brief Reason delivered to the completion callback of TourHandle::Start().
enum class TourResult {
  /// The last step advanced with TourContext::Next().
  Completed,
  /// TourContext::Skip() was called, including a cancel request handled by a modal or interactive step.
  Skipped,
  /// The application called TourHandle::Stop() or step preparation failed with an exception.
  Stopped,
  /// A new start request superseded this run in the same window.
  Replaced,
  /// No unique usable target appeared within TourStep::timeout.
  TargetUnavailable,
};

/// @brief Appearance and layout of a step's spotlight and card.
///
/// Distances are finite, nonnegative logical pixels. Color channels, including alpha, must be in [0, 1].
/// TourHandle::Start() validates these values before replacing the current tour.
struct TourStyle {
  /// Fill outside the opening. Defaults to the theme scrim and is ignored in TourMode::NonModal.
  std::optional<Color> scrim;
  /// Extra space around the target. This visual margin does not extend the interactive hit region.
  float padding = 5.0F;
  /// Corner radius of the opening and its outline.
  float corner_radius = 10.0F;
  /// Optional outline. Defaults to a two-pixel stroke in the theme primary color. Zero width hides the outline.
  std::optional<Border> border;
  /// Positive upper bound for the width of both standard and custom cards, subject to the available safe area.
  float max_width = 340.0F;
  /// Preferred separation between the padded target and the card.
  float gap = 12.0F;
};

/// @brief Copyable, non-owning reference to one visit to a step.
///
/// Capture the context by value before asynchronous work and invoke its actions on the owning UI thread.
/// Leaving the step invalidates every copy, even if the tour later returns to the same index or target.
/// Index() and Count() remain readable after the visit ends.
class TourContext {
public:
  /// @return Zero-based position of this visit in the original sequence.
  std::size_t Index() const noexcept { return index_; }

  /// @return Total number of steps passed to TourHandle::Start().
  std::size_t Count() const noexcept { return count_; }

  /// @return True while this visit is current, including preparation and waits for the target.
  bool IsActive() const;

  /// @brief Enters the next step or ends the last step with TourResult::Completed.
  /// @return True if accepted, false if the visit ended or its window closed.
  bool Next() const;

  /// @brief Re-enters the preceding step and runs its preparation again.
  /// @return False on the first step or when the visit is no longer active.
  bool Previous() const;

  /// @brief Ends this tour with TourResult::Skipped.
  /// @return True if accepted, false if the visit is no longer active.
  bool Skip() const;

private:
  TourContext(const std::shared_ptr<detail::TourService>& service, std::uint64_t visit,
              std::size_t index, std::size_t count);

  std::shared_ptr<detail::TourService> ActiveService() const;

  std::weak_ptr<detail::TourService> service_;
  std::uint64_t visit_;
  std::size_t index_;
  std::size_t count_;

  friend struct detail::TourService;
};

/// @brief Describes one step in an ordered tour.
///
/// A step can present a centered message or follow the geometry of a mounted TourTarget.
/// Use prepare to change application state before locating a target, and content to replace the standard card.
struct TourStep {
  /// Window-local target ID. An empty ID centers the card and is invalid for TourMode::Interactive.
  std::string target;
  /// Optional heading for the standard card. Ignored when content is set.
  StringVariant title;
  /// Optional supporting text for the standard card. Ignored when content is set.
  StringVariant description;
  /// Preferred side and alignment relative to the target. The card can change sides to fit the safe area.
  AnchorPlacement placement{AnchorSide::Below, AnchorAlignment::Center};
  /// Input policy while visible. A waiting step releases the pointer barrier and focus trap.
  TourMode mode = TourMode::Modal;
  /// Positive finite limit for each continuous wait. A target that disappears starts a fresh wait.
  /// Missing or ambiguous targets, and disabled interactive targets, can lead to TourResult::TargetUnavailable.
  std::chrono::duration<double> timeout{5.0};
  /// Spotlight and card overrides for this step only.
  TourStyle style;
  /// Called once on entry, including TourContext::Previous(), before target lookup. Navigate or scroll here.
  /// A target remount during the same visit resumes presentation without calling prepare again.
  std::function<void(TourContext)> prepare;
  /// Optional factory for the entire card, including controls. It may recompose, so keep side effects in events.
  /// Use the supplied context for navigation and provide scrolling when custom content may exceed the viewport.
  std::function<View(TourContext)> content;
};

/// @brief Marks a view or a local rectangle as a window-scoped spotlight target.
///
/// Exactly one eligible view must match the active ID. Geometry follows layout and presentation transforms.
/// Bounds are axis-aligned. Reveal clipped or virtualized items in TourStep::prepare before using them.
/// @code{.cpp}
/// Button("Export").With(TourTarget{"toolbar.export"});
/// Image(cover).With(TourTarget{"cover.detail", Rect{32, 8, 24, 24}});
/// @endcode
class TourTarget {
public:
  /// @brief Creates a declarative modifier that can be reused across compositions.
  /// @param id Nonempty identifier matched against TourStep::target in this window.
  /// @param region Optional local bounds in logical pixels, intersected with the view. Omit for the entire view.
  /// @throws std::invalid_argument If id is empty or region contains nonfinite values or has nonpositive area.
  explicit TourTarget(std::string id, std::optional<Rect> region = std::nullopt);

  /// @brief Installs the geometry observer when HuxerUI applies the modifier.
  /// @param context Modifier context supplied by the framework.
  /// @throws std::logic_error If the window has no installed tour service.
  void Configure(ModifierContext& context) const;

  bool operator==(const TourTarget&) const = default;

private:
  std::string id_;
  std::optional<Rect> region_;
};

/// @brief Copyable handle bound to the window in which UseTour() was called.
///
/// Use on the owning UI thread. Retaining a handle keeps neither the window nor its service alive.
/// @code{.cpp}
/// auto tour = UseTour();
/// return Button("Show hint").OnClick([tour] {
///   tour.Start({
///     {.target = "toolbar.export", .title = "Export a copy", .mode = TourMode::NonModal},
///   });
/// });
/// @endcode
class TourHandle {
public:
  /// @brief Validates the sequence, replaces any active tour and enters the first step synchronously.
  /// @param steps Nonempty sequence owned by this run. A single step can present a feature hint.
  /// @param on_end Optional UI-thread callback invoked once after the run ends. Window teardown omits this callback.
  /// @throws std::invalid_argument If the sequence is empty, a mode or placement is invalid, an interactive step
  /// has no target, or a timeout or style value is invalid. Validation leaves an existing tour unchanged.
  /// @throws std::logic_error If the window has closed.
  ///
  /// Replacement reports TourResult::Replaced to the previous run. If its callback starts another tour, that
  /// newer request wins. Exceptions from application callbacks propagate to the caller.
  void Start(std::vector<TourStep> steps, std::function<void(TourResult)> on_end = {}) const;

  /// @brief Ends the active run with TourResult::Stopped, including while waiting for a target.
  /// @return False if this window has no active tour or has closed.
  bool Stop() const;

  /// @return True during preparation, target waits and presentation. This query does not subscribe to changes.
  bool IsRunning() const;

  /// @brief Captures the current visit for a business action that may finish later.
  /// @param target Exact active target ID, or an empty string for a centered step.
  /// @return A context for the matching visit, or std::nullopt if inactive, mismatched or waiting for a target.
  ///
  /// Look up the visit when the action starts. Looking it up on completion can match a later visit to the same ID.
  /// The example assumes the completion runs on the UI thread. Use TaskScope::Post() for worker callbacks.
  /// @code{.cpp}
  /// auto step = tour.Current("toolbar.export");
  /// start_export([step](bool succeeded) {
  ///   if (succeeded && step) step->Next();
  /// });
  /// @endcode
  std::optional<TourContext> Current(std::string_view target) const;

private:
  explicit TourHandle(const std::shared_ptr<detail::TourService>& service);

  std::weak_ptr<detail::TourService> service_;

  friend TourHandle UseTour();
};

/// @brief Installs a tour service for one window through AppOptions::window_hooks.
/// @param window Borrowed window context supplied during window creation.
/// @throws std::logic_error If this window already provides the service.
/// @code{.cpp}
/// const Application application{App, {.window_hooks = {huxerui::tour::Install}}};
/// @endcode
void Install(WindowContext& window);

/// @brief Acquires the tour service during composition or an event in a live window.
/// @return A non-owning handle to that window's tour.
/// @throws std::logic_error If Install() was omitted or there is no live window context.
TourHandle UseTour();

} // namespace huxerui::tour
