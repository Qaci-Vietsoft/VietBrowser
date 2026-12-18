// Tests of when the Health Center measures (add-health-center, task 2.1,
// design D4), on a fake source: only while a viewer is there, a reading from
// before a stop is dropped, and nothing measured is kept.

#include "vietbrowser/browser/health/metrics_hub.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/test/task_environment.h"
#include "components/sessions/core/session_id.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "vietbrowser/browser/health/health_values.h"

namespace vietbrowser::health {
namespace {

constexpr uint64_t kMiB = 1024 * 1024;

// Records what the hub asks for; the test decides when the readings come.
class FakeSource : public MetricsHub::Source {
 public:
  void Start(TasksCallback on_tasks, BatteryCallback on_battery) override {
    ++starts;
    on_tasks_ = std::move(on_tasks);
    on_battery_ = std::move(on_battery);
  }
  void Stop() override { ++stops; }
  void ReadComputer(
      base::OnceCallback<void(ComputerValues values)> done) override {
    computer_reads.push_back(std::move(done));
  }
  void ReadPages(
      base::OnceCallback<void(std::vector<PageValues> pages)> done) override {
    page_reads.push_back(std::move(done));
  }
  void ReadNetwork(
      base::OnceCallback<void(std::optional<NetworkCounters> counters)> done)
      override {
    network_reads.push_back(std::move(done));
  }
  int CpuCount() const override { return 4; }

  // Answers every reading asked for so far.
  void Answer() {
    for (auto& done : std::exchange(computer_reads, {})) {
      std::move(done).Run(computer);
    }
    for (auto& done : std::exchange(page_reads, {})) {
      std::move(done).Run(pages);
    }
    for (auto& done : std::exchange(network_reads, {})) {
      std::move(done).Run(network);
    }
  }
  // The Task Manager's refresh, and the battery sampler's report, through
  // the callbacks of the last Start. Like the real sources, they may still
  // be called after Stop by a task already posted.
  void Refresh(std::vector<TaskValues> tasks) { on_tasks_.Run(std::move(tasks)); }
  void ReportBattery(std::optional<BatteryValues> battery) {
    on_battery_.Run(std::move(battery));
  }

  int starts = 0;
  int stops = 0;
  std::vector<base::OnceCallback<void(ComputerValues)>> computer_reads;
  std::vector<base::OnceCallback<void(std::vector<PageValues>)>> page_reads;
  std::vector<base::OnceCallback<void(std::optional<NetworkCounters>)>>
      network_reads;
  ComputerValues computer;
  std::vector<PageValues> pages;
  std::optional<NetworkCounters> network;

 private:
  TasksCallback on_tasks_;
  BatteryCallback on_battery_;
};

class MetricsHubTest : public testing::Test {
 protected:
  MetricsHubTest() {
    auto source = std::make_unique<FakeSource>();
    source_ = source.get();
    hub_ = std::make_unique<MetricsHub>(std::move(source));
    source_->computer = ComputerValues{.cpu_percent = 12.5,
                                       .memory_total_bytes = 8192 * kMiB,
                                       .memory_available_bytes = 2048 * kMiB,
                                       .disk_free_bytes = 49152 * kMiB};
    PageValues page;
    page.tab_id = SessionID::FromSerializedValue(11);
    page.cpu_percent = 3.0;
    page.memory_bytes = 410 * kMiB;
    source_->pages = {page};
  }

  // A viewer that records each snapshot it receives.
  base::CallbackListSubscription View(std::vector<HealthSnapshot>* seen) {
    return hub_->Subscribe(base::BindRepeating(
        [](std::vector<HealthSnapshot>* seen, const HealthSnapshot& snapshot) {
          seen->push_back(snapshot);
        },
        seen));
  }

  static std::vector<TaskValues> Tasks() {
    TaskValues browser;
    browser.kind = TaskKind::kBrowser;
    browser.process_id = 1;
    browser.process_cpu_percent_of_core = 20;
    browser.process_memory_bytes = 300 * kMiB;
    browser.network_bytes_per_second = 4'000;
    TaskValues gpu;
    gpu.kind = TaskKind::kGpu;
    gpu.process_id = 2;
    gpu.process_cpu_percent_of_core = 4;
    gpu.process_memory_bytes = 200 * kMiB;
    gpu.process_gpu_memory_bytes = 450 * kMiB;
    // A tab whose renderer has not been sampled yet.
    TaskValues tab;
    tab.kind = TaskKind::kTab;
    tab.process_id = 3;
    tab.tab_id = SessionID::FromSerializedValue(11);
    tab.network_bytes_per_second = 1'500;
    return {browser, gpu, tab};
  }

  base::test::SingleThreadTaskEnvironment task_environment_;
  raw_ptr<FakeSource> source_;
  std::unique_ptr<MetricsHub> hub_;
};

// covers: resource-monitoring/fresh-values-while-open-none-while-closed#panel-closed
TEST_F(MetricsHubTest, MeasuresOnlyWhileAViewerIsThere) {
  EXPECT_FALSE(hub_->IsSampling());
  std::vector<HealthSnapshot> panel_seen, page_seen;
  base::CallbackListSubscription panel = View(&panel_seen);
  EXPECT_TRUE(hub_->IsSampling());
  base::CallbackListSubscription page = View(&page_seen);
  EXPECT_EQ(source_->starts, 1);

  panel = {};
  EXPECT_TRUE(hub_->IsSampling());
  EXPECT_EQ(source_->stops, 0);
  page = {};
  EXPECT_FALSE(hub_->IsSampling());
  EXPECT_EQ(source_->stops, 1);

  // A new viewer starts it again.
  panel = View(&panel_seen);
  EXPECT_EQ(source_->starts, 2);
}

TEST_F(MetricsHubTest, ATestListenerIsNotAViewer) {
  base::CallbackListSubscription listener =
      hub_->SubscribeForTesting(base::DoNothing());
  EXPECT_FALSE(hub_->IsSampling());
  EXPECT_EQ(source_->starts, 0);
}

TEST_F(MetricsHubTest, TheFirstValuesComeAtOnce) {
  std::vector<HealthSnapshot> seen;
  base::CallbackListSubscription viewer = View(&seen);
  // Read at once, without waiting for the Task Manager.
  ASSERT_EQ(source_->computer_reads.size(), 1u);
  ASSERT_EQ(source_->page_reads.size(), 1u);
  ASSERT_EQ(source_->network_reads.size(), 1u);
  source_->network = NetworkCounters{.bytes_received = 5'000};
  source_->Answer();
  ASSERT_EQ(seen.size(), 1u);
  EXPECT_EQ(seen[0].computer.memory_total_bytes, 8192 * kMiB);
  EXPECT_FALSE(seen[0].browser);
  // A speed needs two readings.
  EXPECT_FALSE(seen[0].network);
}

TEST_F(MetricsHubTest, ANetworkServiceThatDoesNotAnswerGivesNoSpeed) {
  std::vector<HealthSnapshot> seen;
  base::CallbackListSubscription viewer = View(&seen);
  const base::TimeTicks start = base::TimeTicks() + base::Seconds(100);
  source_->network = NetworkCounters{.time = start};
  source_->Answer();
  source_->Refresh(Tasks());
  source_->network = std::nullopt;
  source_->Answer();
  source_->Refresh(Tasks());
  source_->network = NetworkCounters{.bytes_received = 9'000,
                                     .time = start + base::Seconds(4)};
  source_->Answer();
  ASSERT_EQ(seen.size(), 3u);
  EXPECT_FALSE(seen[1].network);
  // Nothing to compare the reading after it with.
  EXPECT_FALSE(seen[2].network);
}

TEST_F(MetricsHubTest, EachValueGoesToItsField) {
  std::vector<HealthSnapshot> seen;
  base::CallbackListSubscription viewer = View(&seen);
  source_->ReportBattery(BatteryValues{.percent = 64,
                                       .on_external_power = false,
                                       .time_left = base::Hours(2)});
  const base::TimeTicks start = base::TimeTicks() + base::Seconds(100);
  source_->network = NetworkCounters{
      .bytes_received = 5'000, .bytes_sent = 700, .time = start};
  source_->Answer();
  source_->Refresh(Tasks());
  source_->network = NetworkCounters{.bytes_received = 5'000 + 1'280'000,
                                     .bytes_sent = 700 + 24'000,
                                     .time = start + base::Seconds(2)};
  source_->Answer();

  ASSERT_EQ(seen.size(), 2u);
  const HealthSnapshot& snapshot = seen[1];
  EXPECT_EQ(snapshot.computer.cpu_percent, 12.5);
  EXPECT_EQ(snapshot.computer.memory_total_bytes, 8192 * kMiB);
  EXPECT_EQ(snapshot.computer.memory_available_bytes, 2048 * kMiB);
  EXPECT_EQ(snapshot.computer.disk_free_bytes, 49152 * kMiB);

  ASSERT_TRUE(snapshot.battery);
  EXPECT_EQ(snapshot.battery->percent, 64);
  EXPECT_FALSE(snapshot.battery->on_external_power);
  EXPECT_EQ(snapshot.battery->time_left, base::Hours(2));

  ASSERT_TRUE(snapshot.browser);
  // Percent of the computer's 4 cores.
  EXPECT_DOUBLE_EQ(*snapshot.browser->cpu_percent, (20.0 + 4.0) / 4);
  EXPECT_EQ(snapshot.browser->memory_bytes, 500 * kMiB);
  EXPECT_EQ(snapshot.browser->gpu_memory_bytes, 450 * kMiB);
  ASSERT_EQ(snapshot.processes.size(), 3u);
  EXPECT_EQ(snapshot.processes[0].network_bytes_per_second, 4'000u);
  EXPECT_EQ(snapshot.processes[1].kind, TaskKind::kGpu);
  EXPECT_EQ(snapshot.tab_network_bytes_per_second.at(
                SessionID::FromSerializedValue(11)),
            1'500u);

  // From the network service's counters, 2 seconds apart.
  ASSERT_TRUE(snapshot.network);
  EXPECT_EQ(snapshot.network->download_bytes_per_second, 640'000u);
  EXPECT_EQ(snapshot.network->upload_bytes_per_second, 12'000u);

  ASSERT_EQ(snapshot.pages.size(), 1u);
  EXPECT_EQ(snapshot.pages[0].tab_id, SessionID::FromSerializedValue(11));
  EXPECT_EQ(snapshot.pages[0].cpu_percent, 3.0);
  EXPECT_EQ(snapshot.pages[0].memory_bytes, 410 * kMiB);
}

TEST_F(MetricsHubTest, OneReadingAtATime) {
  std::vector<HealthSnapshot> seen;
  base::CallbackListSubscription viewer = View(&seen);
  // The Task Manager refreshes twice before the first reading is answered.
  source_->Refresh(Tasks());
  source_->Refresh(Tasks());
  EXPECT_EQ(source_->computer_reads.size(), 1u);
  source_->Answer();
  // One snapshot, with the newest refresh in it.
  ASSERT_EQ(seen.size(), 1u);
  EXPECT_TRUE(seen[0].browser);
}

// covers: resource-monitoring/fresh-values-while-open-none-while-closed#panel-closed
TEST_F(MetricsHubTest, AReadingFromBeforeTheStopIsDropped) {
  std::vector<HealthSnapshot> seen, listened;
  base::CallbackListSubscription listener = hub_->SubscribeForTesting(
      base::BindRepeating(
          [](std::vector<HealthSnapshot>* seen, const HealthSnapshot& s) {
            seen->push_back(s);
          },
          &listened));
  base::CallbackListSubscription viewer = View(&seen);
  viewer = {};
  // The reading asked for before the stop comes back, and the Task Manager
  // refresh that was already posted runs.
  source_->Answer();
  source_->Refresh(Tasks());
  EXPECT_TRUE(source_->computer_reads.empty());
  EXPECT_TRUE(seen.empty());
  EXPECT_TRUE(listened.empty());
  EXPECT_FALSE(hub_->IsSampling());
}

// covers: resource-monitoring/nothing-kept-nothing-sent
TEST_F(MetricsHubTest, NothingIsKeptBetweenViewings) {
  std::vector<HealthSnapshot> seen;
  base::CallbackListSubscription viewer = View(&seen);
  source_->ReportBattery(BatteryValues{.percent = 64});
  const base::TimeTicks start = base::TimeTicks() + base::Seconds(100);
  source_->network = NetworkCounters{.bytes_received = 100, .time = start};
  source_->Answer();
  source_->Refresh(Tasks());
  source_->network = NetworkCounters{.bytes_received = 200,
                                     .time = start + base::Seconds(2)};
  source_->Answer();
  ASSERT_EQ(seen.size(), 2u);
  ASSERT_TRUE(seen[1].network);
  viewer = {};

  // Viewed again: until the sources report, no value from before.
  seen.clear();
  source_->computer = ComputerValues();
  source_->pages.clear();
  // Had the last reading been kept, this one would give a speed.
  source_->network = NetworkCounters{.bytes_received = 10'000,
                                     .time = start + base::Seconds(10)};
  viewer = View(&seen);
  source_->Answer();
  ASSERT_EQ(seen.size(), 1u);
  EXPECT_FALSE(seen[0].battery);
  EXPECT_FALSE(seen[0].browser);
  EXPECT_TRUE(seen[0].processes.empty());
  EXPECT_TRUE(seen[0].pages.empty());
  EXPECT_FALSE(seen[0].computer.memory_total_bytes);
  EXPECT_FALSE(seen[0].network);
}

TEST_F(MetricsHubTest, AViewerMayLeaveWhileItIsNotified) {
  std::vector<HealthSnapshot> seen;
  base::CallbackListSubscription viewer;
  viewer = hub_->Subscribe(base::BindRepeating(
      [](base::CallbackListSubscription* viewer,
         std::vector<HealthSnapshot>* seen, const HealthSnapshot& snapshot) {
        seen->push_back(snapshot);
        *viewer = {};
      },
      &viewer, &seen));
  source_->Answer();
  EXPECT_EQ(seen.size(), 1u);
  EXPECT_FALSE(hub_->IsSampling());
  EXPECT_EQ(source_->stops, 1);
}

}  // namespace
}  // namespace vietbrowser::health
