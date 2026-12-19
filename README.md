# Lib-Tour

Interactive product tours, feature discovery, and spotlight guides for HuxerUI applications.

**Design stage.** The repository contains the library build files and an empty C++ target. The [proposed API and interaction model](docs/design.md) describe the planned behavior. No tour functionality is available yet.

## Build

The library targets the public HuxerUI 0.8.0 SDK with no other library dependencies. Both builds use the headers in `include/huxerui/` and sources in `src/`.

| Build | Consumer entry point | Language |
| --- | --- | --- |
| CMake | `HuxerUI::Tour` and `<huxerui/tour.h>` | C++20 |
| mcpp | `import huxerui.tour;` | C++23 |

With the SDK configured, build the empty library from the repository root on Windows. The second command requires mcpp.

```sh
huxerui build windows --build-system cmake
huxerui build windows --build-system mcpp
```

The mcpp build generates `modules/tour.cppm` from the public headers.

## License

[MIT](LICENSE)
