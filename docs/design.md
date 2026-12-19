# Tour design

This proposal targets the public HuxerUI 0.8.0 API. The examples illustrate the intended interface before implementation.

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

`void Start(std::vector<TourStep> steps, std::function<void(TourResult)> on_end = {}) const` takes ownership of a nonempty sequence. A single `NonModal` step serves as a feature hint. A new start replaces the active tour in the same window.

## Steps and targets

| `TourStep` field | Type | Meaning |
| --- | --- | --- |
| `target` | `std::string` | Required window-local ID |
| `title`, `description` | `StringVariant` | Literal or localized text for the standard card |
| `placement` | `AnchorPlacement` | Preferred side and alignment, defaulting to below and centered |
| `mode` | `TourMode` | Defaults to `Modal` |
| `prepare` | `std::function<void(TourContext)>` | Optional application work on each entry, including a return via Previous |
| `content` | `std::function<View(TourContext)>` | Optional replacement for the entire card, including its controls |

`TourTarget{"chart.peak", Rect{32, 8, 24, 24}}` marks a local region in DIPs. Omitting the rectangle selects the full view. The modifier owns the region so the component can update it as its layout changes.

A retained `NodeExtension` registers each mount with a distinct token. `PrepareGeometry` records window coordinates using `PresentationBounds()` or `LocalToWindowBounds()`. Removing an old mount cannot erase a replacement. Keep geometry values only. A `ViewNode&` is borrowed for the callback.

On entry, run `prepare` once, then wait for fresh geometry from one matching target with nonzero opacity and a nonempty intersection with the tour viewport. For interactive steps the target must also be enabled. Missing, ambiguous or lost targets suspend the card and release input blocking. Resume when the target resolves without repeating preparation. After five seconds of continuous waiting, end with `TargetUnavailable`.

The application owns navigation and scroll controllers. For a virtualized row, `prepare` can call `ScrollController::ScrollToItem` to cause the row to mount. The SDK exposes transformed bounds without ancestor clipping or occlusion data. The application must reveal targets inside clipped containers.

## Presentation and input

Use one `LayerController` entry for the card and spotlight. Measure the card, flip the preferred side when needed and keep it inside the available safe area. Draw the mask with a two-contour `Path` and `PathFillRule::EvenOdd` through `PaintContext`. Track geometry directly and animate the highlight with reduced-motion support. Decorative padding and animation never enlarge the interactive opening.

| Mode | Pointer behavior | Focus and progression |
| --- | --- | --- |
| `Modal` | `Barrier` blocks the background, including the opening. | `trap_focus` confines focus to the card. The SDK restores a still-eligible previous focus owner when the trap ends. |
| `Interactive` | `Content` plus a mask extension whose `HitTest` accepts points outside the target region. | Leave focus free. The standard card offers Previous and Skip. The application calls `Next()` on business success. |
| `NonModal` | `Content` handles the card alone. The highlight leaves the background available. | Keep normal focus traversal. The card can advance or dismiss the hint. |

The interactive opening allows normal hit testing at those coordinates. An overlapping view can receive the event. Keyboard navigation and accessibility actions remain available outside the opening. For the standard interactive card, use `prepare` to pass the current context to the application. For example, advance when an export succeeds, never on the initial button press.

## Lifetime and results

`TourContext` is a copyable weak reference to a single visit. Its `Next()`, `Previous()` and `Skip()` methods return whether the action was accepted on the UI thread. Previous at the first step returns false. Next at the last step completes the tour.

Invalidate the visit before invoking the next callback. Every entry gets a new identity, even when revisiting the same index. Capture the supplied context when starting asynchronous work and return to the UI thread before calling it. Duplicate completions, stale visits and retired windows return false.

Report one result per ended run while the window is live. The outcomes are `Completed`, `Skipped`, `Replaced` and `TargetUnavailable`. Escape or Back requests Skip for Modal and Interactive. NonModal leaves cancellation to the application. Window teardown releases the tour without calling application code. The application decides when to start a tour and which outcomes to persist.
