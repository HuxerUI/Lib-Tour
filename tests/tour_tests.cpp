#include <huxerui/tour.h>

#include <huxerui/huxerui.h>
#include <huxerui/testing/ui_test.h>

#include <chrono>
#include <cmath>
#include <iostream>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <vector>

using namespace huxerui;
using namespace huxerui::tour;
using namespace std::chrono_literals;
using huxerui::testing::UiSelector;
using huxerui::testing::UiTest;

namespace {

void Check(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

struct Screen {
  TourTarget export_target{"export", Rect{20, 8, 80, 40}};
  std::optional<TourHandle> tour;
  std::optional<TourContext> operation;
  TaskScope tasks;
  State<int> targets;
  State<bool> enabled;
  State<float> offset;
  State<std::size_t> page;
  std::optional<ScrollController> scroll;
  int exports = 0;
  int other = 0;
  std::function<void()> start;
};

Screen* screen;

View App() {
  auto& model = *screen;
  model.tour = UseTour();
  model.tasks = UseTaskScope();
  model.targets = UseState(1);
  model.enabled = UseState(true);
  model.offset = UseState(0.0F);
  const int count = model.targets;
  return Column {
    Button("Start")
        .Key("start")
        .OnClick([&model] { model.start(); }),
    Button("Other")
        .Key("other")
        .OnClick([&model] { ++model.other; }),
    ForEach(std::views::iota(0, count), [&model](int index) {
      return Button("Export")
          .Key(index)
          .OnClick([&model] {
            ++model.exports;
            model.operation = model.tour->Current("export");
          })
          .With(
              Frame{.width = 140.0F, .height = 56.0F},
              Offset(Point{model.offset, 0}),
              Enabled{model.enabled},
              model.export_target
          );
    }),
  }.With(Padding(24), Spacing(12));
}

template <typename ThemeView>
void TestCardActions() {
  Screen model;
  screen = &model;
  const Application app([]() -> View { return ThemeView{App()}; },
                        {.show_debug_overlay = false, .window_hooks = {tour::Install}});
  UiTest ui(app);
  std::optional<TourResult> result;
  model.start = [&] {
    model.tour->Start({{.title = "First"}, {.title = "Second"}},
                      [&](TourResult value) { result = value; });
  };
  ui.Find(UiSelector::Key("start")).Tap();
  ui.PumpAndSettle();
  const auto skip = ui.Find(UiSelector::Key("skip"));
  const auto bounds = skip.One().bounds;
  const auto idle = ui.CaptureSnapshot();
  ui.SendPointer({.position = {bounds.x + bounds.width / 2, bounds.y + bounds.height / 2}});
  ui.PumpAndSettle();
  Check(ui.CaptureSnapshot() != idle, "Skip did not show hover feedback");

  ui.Find(UiSelector::Text("Next")).Tap();
  ui.PumpAndSettle();
  ui.Find(UiSelector::Key("previous")).Tap();
  ui.PumpAndSettle();
  Check(ui.Find(UiSelector::Text("First")).Exists(), "Previous did not restore the first card");
  skip.Tap();
  Check(result == TourResult::Skipped && !model.tour->IsRunning(), "Skip did not end the tour");
}

void TestInputAndGeometry() {
  Screen model;
  screen = &model;
  const Application app(App, {.show_debug_overlay = false, .window_hooks = {tour::Install}});
  UiTest ui(app);
  auto tour = *model.tour;
  std::vector<TourResult> results;
  auto ended = [&](TourResult result) { results.push_back(result); };
  model.start = [&] {
    tour.Start({{.target = "export", .title = "How to export"},
                {.target = "export", .title = "Try it", .mode = TourMode::Interactive},
                {.target = "export", .title = "Hint", .mode = TourMode::NonModal}}, ended);
  };
  ui.Find(UiSelector::Key("start")).Tap({.device_kind = PointerDeviceKind::Mouse});
  ui.PumpAndSettle();
  Check(ui.Find(UiSelector::Text("How to export")).Exists(), "Modal card missing");
  Check(ui.CaptureSnapshot().ToString().find("fill-path") != std::string::npos, "Spotlight path missing");
  Check(!tour.Current("other"), "Mismatched target returned a context");
  const Rect bounds = ui.Find(UiSelector::Key(0)).One().bounds;
  const Point inside{bounds.x + 50, bounds.y + 24};
  ui.TapAt(inside);
  ui.Find(UiSelector::Key("other")).Tap();
  Check(!model.exports && !model.other, "Modal failed to block the background");

  ui.Find(UiSelector::Text("Next")).Tap();
  ui.PumpAndSettle();
  Check(ui.Find(UiSelector::Text("Try it")).Exists(), "Interactive card missing");
  Check(!ui.Find(UiSelector::Text("Next")).Exists(), "Interactive step advanced without business action");
  ui.TapAt({bounds.x + 18, inside.y});
  ui.Find(UiSelector::Key("other")).Tap();
  Check(!model.exports && !model.other, "Interactive padding or background passed a click");
  ui.TapAt(inside);
  Check(model.exports == 1 && model.operation && model.operation->Index() == 1, "Target did not receive input");

  const auto before = ui.Find(UiSelector::Text("Try it")).One().bounds;
  model.offset = 340.0F;
  ui.PumpAndSettle();
  const auto after = ui.Find(UiSelector::Text("Try it")).One().bounds;
  Check(after.x > before.x + 100, "Card did not follow the target");
  ui.TapAt({inside.x + 340, inside.y});
  Check(model.exports == 2, "Interactive region did not track movement");
  Check(model.operation->Next() && !model.operation->Next(), "Double advance was accepted");
  ui.PumpAndSettle();
  ui.Find(UiSelector::Key("other")).Tap();
  Check(model.other == 1 && tour.IsRunning(), "NonModal blocked the background");
  ui.Find(UiSelector::Text("Done")).Tap();
  Check(results == std::vector{TourResult::Completed} && !tour.IsRunning(), "Unexpected completion");
}

void TestFocusAndValidation() {
  Screen model;
  screen = &model;
  const Application app(App, {.show_debug_overlay = false, .window_hooks = {tour::Install}});
  UiTest ui(app);
  const auto tour = *model.tour;
  const auto other = ui.Find(UiSelector::Key("other"));
  other.Tap({.device_kind = PointerDeviceKind::Mouse});
  Check(other.One().focused, "Initial focus missing");
  std::optional<TourResult> result;
  tour.Start({{.target = "export", .title = "Modal"}}, [&](TourResult value) { result = value; });
  ui.PumpAndSettle();
  Check(!other.One().focused && ui.Find(UiSelector::Focused(true)).Exists(), "No focus trap");
  auto current = tour.Current("export").value();
  for (auto bad : {TourStep{.mode = TourMode::Interactive}, TourStep{.timeout = 0ms},
                   TourStep{.style = {.max_width = -1.0F}}}) {
    try {
      tour.Start({bad});
      throw std::runtime_error("Bad step accepted");
    } catch (const std::invalid_argument&) {
      Check(current.IsActive() && !result, "Invalid start interrupted a valid tour");
    }
  }
  ui.PressKey(Key::Escape);
  ui.PumpAndSettle();
  Check(other.One().focused && result == TourResult::Skipped, "Escape did not restore focus");
}

View Pages() {
  auto& model = *screen;
  model.tour = UseTour();
  model.page = UseState(std::size_t{0});
  model.scroll = UseScrollController();
  return HuxerDarkTheme {
    IndexedPages({
      Button("Open").With(TourTarget{"open"}),
      VirtualList(120, [](std::size_t index) -> View {
        if (index == 90) return Button("Row 90").With(TourTarget{"row"});
        return Text::Format("Row {}", index);
      })
          .ItemExtent(48.0F)
          .CacheExtent(0.0F)
          .Controller(*model.scroll),
    }, model.page),
  };
}

void TestPagesAndScrolling() {
  Screen model;
  screen = &model;
  const Application app(Pages, {.show_debug_overlay = false, .window_hooks = {tour::Install}});
  UiTest ui(app, {.viewport = {360, 540}, .safe_area = EdgeInsets::All(12)});
  const auto tour = *model.tour;
  int builds = 0;
  tour.Start({
    {.target = "open", .title = "Intro", .prepare = [&](TourContext) { model.page = 0; }},
    {.title = "Browse", .prepare = [&](TourContext) { model.page = 1; }},
    {.target = "row", .mode = TourMode::NonModal, .style = {.max_width = 180.0F},
     .prepare = [&](TourContext) {
       Check(model.scroll->ScrollToItem(90, ScrollAlignment::Center), "Could not scroll to item");
     },
     .content = [&](TourContext step) {
       ++builds;
       return Button("Row hint")
           .OnClick([step] { step.Previous(); })
           .With(Frame{.width = 280.0F});
     }},
  });
  ui.PumpAndSettle();
  Check(tour.Current("open").value().Next(), "Could not leave first page");
  ui.PumpAndSettle();
  Check(!ui.Find(UiSelector::Text("Row 90")).Exists(), "Row was mounted before scrolling");
  Check(tour.Current("").value().Next(), "Could not start scroll step");
  ui.PumpAndSettle();
  const auto hint = ui.Find(UiSelector::Text("Row hint"));
  Check(tour.Current("row") && hint.Exists(), "Virtual item was not acquired");
  const auto before = hint.One().bounds;
  Check(before.width <= 180.0F && before.x >= 12, "Card exceeded its width or safe area");
  const int initial_builds = builds;
  Check(model.scroll->ScrollBy(48), "Scroll failed");
  ui.PumpAndSettle();
  Check(std::abs(before.y - hint.One().bounds.y - 48) < 0.1F, "Card did not track scrolling");
  Check(builds == initial_builds, "Scrolling recomposed the custom factory");
  hint.Tap();
  ui.PumpAndSettle();
  Check(tour.Current("").value().Previous(), "Previous did not re-enter the page");
  ui.PumpAndSettle();
  Check(tour.Current("open") && model.page == 0, "Original page not restored");
}

void TestWaitAndResume() {
  Screen model;
  screen = &model;
  const Application app(App, {.show_debug_overlay = false, .window_hooks = {tour::Install}});
  UiTest ui(app);
  auto tour = *model.tour;
  int prepared = 0;
  std::optional<TourResult> result;
  tour.Start({{.target = "export", .title = "Delayed", .timeout = 500ms,
               .prepare = [&](TourContext context) {
                 Check(context.IsActive(), "Visit missing during preparation");
                 ++prepared;
                 model.targets = 0;
               }}}, [&](TourResult value) { result = value; });
  ui.Pump();
  ui.Find(UiSelector::Key("other")).Tap();
  Check(model.other == 1 && tour.IsRunning() && !tour.Current("export"), "Wait blocked input or exposed a visit");
  model.targets = 2;
  ui.Pump(100ms);
  ui.Pump();
  Check(!tour.Current("export"), "Ambiguous target was accepted");
  model.targets = 1;
  ui.Pump(100ms);
  ui.Pump();
  Check(tour.Current("export").has_value(), "Late mount was ignored");
  ui.Pump(1s);
  Check(!result, "Old timeout survived a mount");
  model.targets = 0;
  ui.Pump();
  ui.Pump();
  Check(!ui.Find(UiSelector::Text("Delayed")).Exists(), "Unmount left a stale card");
  ui.Find(UiSelector::Key("other")).Tap();
  Check(model.other == 2, "Missing target left a modal barrier");
  model.targets = 1;
  ui.Pump(100ms);
  ui.Pump();
  Check(prepared == 1 && tour.Current("export"), "Remount repeated preparation or lost the visit");
  model.targets = 0;
  ui.Pump();
  ui.Pump();
  ui.Pump(501ms);
  ui.Pump();
  Check(result == TourResult::TargetUnavailable && !tour.IsRunning(), "Timeout did not end the run");
}

void TestCompactInteractive() {
  Screen model;
  screen = &model;
  const Application app(App, {.show_debug_overlay = false, .window_hooks = {tour::Install}});
  UiTest ui(app, {.viewport = {320, 400}});
  const auto tour = *model.tour;
  tour.Start({{.target = "export", .title = "Tap Export", .description = std::string(1400, 'A'),
               .mode = TourMode::Interactive}});
  ui.PumpAndSettle();
  ui.Find(UiSelector::Key(0)).Tap();
  Check(model.operation.has_value(), "Long card covered the interactive target");
  const auto old = *model.operation;
  tour.Start({{.target = "export", .mode = TourMode::Interactive}});
  ui.PumpAndSettle();
  Check(!old.Next() && !old.Skip() && tour.Current("export"), "Old completion affected a replacement");
  ui.PressKey(Key::Escape);
  Check(!tour.IsRunning(), "Escape did not cancel interactive step");
}

void TestDelayedActionAndResize() {
  Screen model;
  screen = &model;
  const Application app(App, {.show_debug_overlay = false, .window_hooks = {tour::Install}});
  UiTest ui(app);
  const auto tour = *model.tour;
  model.enabled = false;
  ui.Pump();
  tour.Start({
    {.target = "export", .title = "Save", .mode = TourMode::Interactive},
    {.title = "Confirmation"},
  });
  ui.Pump();
  ui.Pump(100ms);
  Check(tour.IsRunning() && !tour.Current("export"), "Disabled control accepted an action");
  model.enabled = true;
  ui.PumpUntil([&] { return tour.Current("export").has_value(); });
  ui.PumpAndSettle();
  ui.Find(UiSelector::Key(0)).Tap();
  const auto captured = model.operation.value();
  std::optional<bool> advanced;
  model.tasks.Launch([captured, &advanced]() -> Task<void> {
    co_await Delay(800ms);
    advanced = captured.Next();
  });
  ui.Pump();
  Check(captured.Next() && tour.Current("").value().Previous(), "Could not revisit the same target");
  ui.SetWindowMetrics({.viewport = {320, 420}, .safe_area = EdgeInsets::All(8)});
  ui.PumpUntil([&] { return advanced.has_value(); });
  ui.PumpAndSettle();
  Check(!*advanced && tour.Current("export"), "Late completion advanced a later visit");
  const auto card = ui.Find(UiSelector::Text("Save")).One().bounds;
  Check(card.x >= 8 && card.x + card.width <= 312, "Card exceeded the resized safe area");
  ui.Find(UiSelector::Key(0)).Tap();
  Check(model.exports == 2 && model.operation->IsActive(), "Resized target lost its input region");
}

void TestVisitLifetime() {
  Screen model;
  screen = &model;
  const Application app(App, {.show_debug_overlay = false, .window_hooks = {tour::Install}});
  std::optional<TourContext> retained;
  std::vector<TourResult> results;
  {
    UiTest ui(app, {.viewport = {320, 480}});
    const auto tour = *model.tour;
    auto ended = [&](TourResult result) { results.push_back(result); };
    tour.Start({{.title = "Welcome"}, {.title = "More"}}, ended);
    ui.PumpAndSettle();
    auto first = tour.Current("").value();
    Check(first.Count() == 2 && !first.Previous() && first.Next(), "First step navigation failed");
    auto second = tour.Current("").value();
    Check(second.Previous() && !first.IsActive() && !first.Next() && !second.Skip(), "Stale visit advanced");
    tour.Start({{.content = [](TourContext step) {
      return Button("Custom").OnClick([step] { step.Skip(); });
    }}}, ended);
    ui.PumpAndSettle();
    ui.Find(UiSelector::Text("Custom")).Tap();
    Check(results == std::vector{TourResult::Replaced, TourResult::Skipped}, "Replacement or custom skip failed");

    tour.Start({{.prepare = [](TourContext step) { step.Next(); }}, {.title = "Ready"}}, ended);
    ui.PumpAndSettle();
    Check(ui.Find(UiSelector::Text("Ready")).Exists(), "Reentrant preparation replaced the next step");
    Check(tour.Stop() && !tour.Stop() && results.back() == TourResult::Stopped, "Stop was not idempotent");
    tour.Start({{.title = "Retire"}}, ended);
    retained = tour.Current("");
    ui.Pump();
  }
  Check(retained && !retained->Next() && !model.tour->IsRunning() && results.size() == 3, "Visit survived teardown");
}

} // namespace

int main() {
  try {
    TestCardActions<HuxerTheme>();
    TestCardActions<HuxerDarkTheme>();
    TestCardActions<MaterialTheme>();
    TestCardActions<MaterialDarkTheme>();
    TestInputAndGeometry();
    TestFocusAndValidation();
    TestPagesAndScrolling();
    TestWaitAndResume();
    TestCompactInteractive();
    TestDelayedActionAndResize();
    TestVisitLifetime();
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
