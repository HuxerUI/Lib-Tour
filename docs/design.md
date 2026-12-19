# Tour design

Lib-Tour uses the public HuxerUI 0.8.0 API. The application owns first-run checks, navigation, business operations and persistence.

## Starting a tour

Register `huxerui::tour::Install` in `AppOptions::window_hooks`. It receives a borrowed `WindowContext&` and provides one service per window. `UseTour()` looks up that service with `UseService` and returns a copyable `TourHandle`.

```cpp
using namespace huxerui;
using namespace huxerui::tour;

[[huxerui::composable]]
View Toolbar() {
  auto tour = UseTour();
  return Row {
    Button("New").With(TourTarget{"toolbar.new"}),
    Button("Export").With(TourTarget{"toolbar.export"}),
    Button("Show me").OnClick([tour] {
      tour.Start({
        {.title = "Welcome", .description = "Explore the toolbar."},
        {.target = "toolbar.new", .title = "Start a project"},
        {.target = "toolbar.export",
         .title = "Share your work",
         .description = "Export a copy for your team.",
         .placement = {AnchorSide::Below, AnchorAlignment::Center}},
      });
    }),
  };
}
```

`Start(steps, on_end)` takes ownership of a nonempty vector of steps. The result callback is optional. A single `NonModal` step serves as a feature hint. A new valid start replaces the active tour in the same window. `IsRunning()` includes waiting time. `Stop()` ends the current run with `Stopped`. These operations and all context methods run on the UI thread.

## Steps and targets

| `TourStep` field | Type | Meaning |
| --- | --- | --- |
| `target` | `std::string` | Window-local ID. An empty ID centers the card without a hole. Interactive steps require an ID. |
| `title`, `description` | `StringVariant` | Literal or localized text for the standard card |
| `placement` | `AnchorPlacement` | Preferred side and alignment, defaulting to below and centered |
| `mode` | `TourMode` | Defaults to `Modal` |
| `timeout` | `std::chrono::duration<double>` | Maximum continuous wait for a target, five seconds by default |
| `style` | `TourStyle` | Optional appearance overrides for this step |
| `prepare` | `std::function<void(TourContext)>` | Optional application work on each entry, including a return via Previous |
| `content` | `std::function<View(TourContext)>` | Optional replacement for the entire card, including its controls |

`TourTarget{"chart.peak", Rect{32, 8, 24, 24}}` marks a local region in DIPs. Omitting the rectangle selects the full view. The modifier resolves the window service when applied. It intersects the local region with the view bounds before mapping it to the window. Rotation produces an axis-aligned bounding box.

Each retained target extension reports geometry for the active ID in `PrepareGeometry` using `PresentationBounds()` or `LocalToWindowBounds()`. Only samples from the current layout pass count. No node references or stale mount records survive a pass.

On entry, run `prepare` once, then wait for fresh geometry from one matching target with nonzero opacity and a nonempty intersection with the tour viewport. For interactive steps the target must also be enabled. Missing, ambiguous or lost targets suspend the card and release input blocking. Resume when the target resolves without repeating preparation. Each continuous wait gets its own positive, finite timeout. Expiry ends the run with `TargetUnavailable`.

The application owns navigation and scroll controllers. For a virtualized row, `prepare` can call `ScrollController::ScrollToItem` to cause the row to mount. The SDK exposes transformed bounds without ancestor clipping or occlusion data. The application must reveal targets inside clipped containers.

## Presentation and input

Use one `LayerController` entry for the card and spotlight. Measure the card, flip the preferred side when needed and keep it inside the available safe area. Draw the mask with a two-contour `Path` and `PathFillRule::EvenOdd` through `PaintContext`. Track geometry directly and animate the highlight with reduced-motion support. Decorative padding and animation never enlarge the interactive opening.

`TourStyle` controls the scrim color, highlight padding, corner radius, border, maximum card width and gap. The default card uses theme colors, typography and spacing. When space is tight, it can shrink and scroll to leave the target reachable. The built-in actions use English labels. Use `content` for localized actions or a custom surface with its own controls.

| Mode | Pointer behavior | Focus and progression |
| --- | --- | --- |
| `Modal` | `Barrier` blocks the background, including the opening. | `trap_focus` confines focus to the card. The SDK restores a still-eligible previous focus owner when the trap ends. |
| `Interactive` | `Content` plus a mask extension whose `HitTest` accepts points outside the target region. | Leave focus free. The standard card offers Previous and Skip. The application calls `Next()` on business success. |
| `NonModal` | `Content` handles the card alone. The highlight leaves the background available. | Keep normal focus traversal. The card can advance or dismiss the hint. |

The interactive opening allows normal hit testing at those coordinates. An overlapping view can receive the event. Keyboard navigation and accessibility actions remain available outside the opening. Capture `Current(id)` when starting an operation. A targeted step becomes available once the target resolves. Use `Current("")` for a centered step. A fresh lookup on completion could advance a later visit to the same target.

```cpp
Button("Export")
    .OnClick([tour, start_export] {
      auto step = tour.Current("toolbar.export");
      start_export([step](bool succeeded) {
        if (succeeded && step) step->Next();
      });
    })
    .With(TourTarget{"toolbar.export"});
```

This example assumes the completion callback runs on the UI thread. Use a suitable `TaskScope::Post` to return from worker callbacks.

## Lifetime and results

`TourContext` is a copyable weak reference to a single visit. `Index()` is zero-based, `Count()` gives the total and `IsActive()` checks the visit identity, including during preparation. Its `Next()`, `Previous()` and `Skip()` methods return whether the action was accepted. Previous at the first step returns false. Next at the last step completes the tour.

Invalidate the visit before invoking the next callback. Every entry gets a new identity, even when revisiting the same index. Capture the supplied context when starting asynchronous work and return to the UI thread before calling it. Duplicate completions, stale visits and retired windows return false.

Report one result per ended run while the window is live. The outcomes are `Completed`, `Skipped`, `Stopped`, `Replaced` and `TargetUnavailable`. Escape or Back requests Skip for Modal and Interactive. NonModal leaves cancellation to the application. Window teardown releases the tour without calling application code.
