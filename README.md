# Lib-Tour

Interactive product tours, feature discovery, and spotlight guides for HuxerUI applications.

Lib-Tour uses the public HuxerUI 0.8.0 SDK and has no other library dependencies. A window owns one tour at a time. The application decides when to show it and which results to save.

## Showcase

![A four-step tour highlights the album artwork, playback controls, and queue selector in a music player](docs/showcase/player-walkthrough.webp)

Open **Player walkthrough** in [Tour Studio](examples/preview) and select **Start tour**. The welcome card opens in the center. Each subsequent step moves the spotlight to a control and positions the guide beside it.

## Integration

Use CMake 3.20 or later with `find_package(HuxerUI CONFIG REQUIRED)`. After creating your application target,
choose **one** of the following calls and replace `my_app` with your target name.

### Git commit

Pin a revision with its full 40-character SHA. This example uses the
[commit that introduced the tour API](https://github.com/HuxerUI/Lib-Tour/commit/67dab515e2e64ecf940d0ae488f27b19f0eef093).

```cmake
huxerui_use_library(my_app
    TARGET HuxerUI::Tour
    URL "https://github.com/HuxerUI/Lib-Tour.git"
    COMMIT "67dab515e2e64ecf940d0ae488f27b19f0eef093"
)
```

### Git tag

Set `LIB_TOUR_TAG` to the plain name of a [published Lib-Tour tag](https://github.com/HuxerUI/Lib-Tour/tags).

```cmake
huxerui_use_library(my_app
    TARGET HuxerUI::Tour
    URL "https://github.com/HuxerUI/Lib-Tour.git"
    TAG "${LIB_TOUR_TAG}"
)
```

## Quick start

Register the window hook, mark a control, and start a tour from an event. This example advances the interactive step when the counter changes.

```cpp
#include <huxerui/huxerui.h>
#include <huxerui/tour.h>

using namespace huxerui;
using namespace huxerui::tour;

View App() {
  auto tour = UseTour();
  auto count = UseState(0);
  return Column {
    Text(count),
    Button("Add one")
        .OnClick([tour, count] {
          auto step = tour.Current("counter.add");
          count += 1;
          if (step) step->Next();
        })
        .With(TourTarget{"counter.add"}),
    Button("Show me").OnClick([tour] {
      tour.Start({
        {.title = "Welcome", .description = "Try the counter."},
        {.target = "counter.add", .title = "Press Add one", .mode = TourMode::Interactive},
        {.title = "You added your first item"},
      });
    }),
  }.With(Padding(24.0F), Spacing(12.0F));
}

const Application application{App, {.window_hooks = {huxerui::tour::Install}}};
```

For a feature hint, pass a single step with `.mode = TourMode::NonModal`. For a multi-page tour, use `prepare` to navigate or scroll to an item. The tour waits for that target to appear. Capture `Current(id)` before starting asynchronous work and call `Next()` on the UI thread after success. An old context cannot advance a later step.

See the [public header](include/huxerui/tour.h) and [design guide](docs/design.md) for placement, custom views, focus, timeouts and input limitations.

## Preview

The [Tour Studio example](examples/preview) includes Windows, macOS, Linux, Android, iOS and Web entry points.
Run it from the library root using a platform supported by your host and SDK.

```sh
huxerui run windows -e preview
huxerui run macos -e preview
huxerui run linux -e preview
huxerui run android -e preview
huxerui run ios -e preview
huxerui run web -e preview
```

Select a scenario from the sidebar or the **Scenario** menu on smaller screens, then press **Start tour**.
Playback and saving are simulated locally.

| Scenario | What to try |
| --- | --- |
| Player walkthrough | Follow the four modal steps or press Escape to restore focus. |
| Guided actions | Skip a track, then press the heart to advance after an asynchronous save. |
| Feature tip | Play a track while the nonmodal hint stays visible. Use **Stop tour** to dismiss it from the app. |
| Spotlight detail | Inspect a circular highlight around a local rectangle on the album cover. |
| Across pages | Switch to the library and select the track revealed by scrolling. |
| Custom card | Choose a cover inside a custom view and use **Previous** to change your choice. |

See [tours.cpp](examples/preview/src/tours.cpp) for step definitions and [player.cpp](examples/preview/src/player.cpp) for target bindings and event handlers.

## Build and test

Both builds use the same public header and sources. CMake exposes `HuxerUI::Tour` with C++20. The mcpp build generates the C++23 module `huxerui.tour` from the header.

```sh
huxerui build windows --build-system cmake
huxerui build windows --build-system mcpp
```

To run the windowless tests, use a C++ development shell with `HUXERUI_HOME` set to an SDK that includes `HuxerUI::testing`.

```sh
cmake -S . -B build -DHUXERUI_TOUR_BUILD_TESTS=ON
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

## License

[MIT](LICENSE)
