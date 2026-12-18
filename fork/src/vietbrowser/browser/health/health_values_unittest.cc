// Tests of the Health Center's values (add-health-center, tasks 2.1, 2.2, 3.1
// and 4.1, design D3, D5, D7, D12): each process is counted once, each value
// goes to its own field, a value the platform cannot give is absent, never
// 0, a viewer sees titles of its own profile's tabs and extensions only,
// "Sleep inactive tabs" counts only the viewer's tabs that can sleep, and the
// page receives each tab's window and the browser's other parts.

#include "vietbrowser/browser/health/health_values.h"

#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/json/json_writer.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/values.h"
#include "components/sessions/core/session_id.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser::health {
namespace {

constexpr uint64_t kMiB = 1024 * 1024;

TaskValues Task(TaskKind kind,
                base::ProcessId process_id,
                std::optional<double> cpu_of_core,
                std::optional<uint64_t> memory,
                std::optional<uint64_t> gpu_memory,
                uint64_t network,
                SessionID tab_id = SessionID::InvalidValue()) {
  TaskValues task;
  task.kind = kind;
  task.process_id = process_id;
  task.tab_id = tab_id;
  task.process_cpu_percent_of_core = cpu_of_core;
  task.process_memory_bytes = memory;
  task.process_gpu_memory_bytes = gpu_memory;
  task.network_bytes_per_second = network;
  return task;
}

// Two tabs in one renderer: the Task Manager gives each of them the
// renderer's CPU, memory and graphics memory.
std::vector<TaskValues> SharedRendererTasks() {
  const SessionID tab_a = SessionID::FromSerializedValue(11);
  const SessionID tab_b = SessionID::FromSerializedValue(12);
  return {
      Task(TaskKind::kBrowser, 1, 40, 100 * kMiB, std::nullopt, 10),
      Task(TaskKind::kTab, 2, 80, 300 * kMiB, 50 * kMiB, 1000, tab_a),
      Task(TaskKind::kTab, 2, 80, 300 * kMiB, 50 * kMiB, 500, tab_b),
      Task(TaskKind::kGpu, 3, 20, 200 * kMiB, 400 * kMiB, 0),
  };
}

TEST(HealthValuesTest, EachProcessIsCountedOnce) {
  const std::vector<ProcessValues> processes =
      ProcessesFromTasks(SharedRendererTasks(), /*cpu_count=*/4);

  ASSERT_EQ(processes.size(), 3u);
  const ProcessValues& renderer = processes[1];
  EXPECT_EQ(renderer.process_id, base::ProcessId{2});
  EXPECT_EQ(renderer.kind, TaskKind::kTab);
  EXPECT_EQ(renderer.tab_ids,
            (std::vector<SessionID>{SessionID::FromSerializedValue(11),
                                    SessionID::FromSerializedValue(12)}));
  // The renderer's own values once, not once per tab.
  EXPECT_EQ(renderer.memory_bytes, 300 * kMiB);
  EXPECT_EQ(renderer.gpu_memory_bytes, 50 * kMiB);
  EXPECT_DOUBLE_EQ(*renderer.cpu_percent, 80.0 / 4);
  // Each tab's own network use, summed.
  EXPECT_EQ(renderer.network_bytes_per_second, 1500u);

  const BrowserValues browser = BrowserFromProcesses(processes);
  EXPECT_DOUBLE_EQ(*browser.cpu_percent, (40.0 + 80.0 + 20.0) / 4);
  EXPECT_EQ(browser.memory_bytes, (100 + 300 + 200) * kMiB);
  EXPECT_EQ(browser.gpu_memory_bytes, (50 + 400) * kMiB);
}

TEST(HealthValuesTest, AProcessTakesTheKindListedFirst) {
  // A service worker listed before the tab it serves, in the same renderer.
  const SessionID tab = SessionID::FromSerializedValue(7);
  const std::vector<ProcessValues> processes = ProcessesFromTasks(
      {Task(TaskKind::kOther, 5, 1, kMiB, std::nullopt, 0),
       Task(TaskKind::kTab, 5, 1, kMiB, std::nullopt, 0, tab)},
      /*cpu_count=*/1);
  ASSERT_EQ(processes.size(), 1u);
  EXPECT_EQ(processes[0].kind, TaskKind::kTab);
}

TEST(HealthValuesTest, AValueNoProcessReportsIsAbsent) {
  // The Task Manager has CPU only from its second sample of a process.
  const std::vector<ProcessValues> processes = ProcessesFromTasks(
      {Task(TaskKind::kBrowser, 1, std::nullopt, 100, std::nullopt, 0),
       Task(TaskKind::kGpu, 2, std::nullopt, 200, std::nullopt, 0)},
      /*cpu_count=*/8);
  const BrowserValues browser = BrowserFromProcesses(processes);
  EXPECT_FALSE(browser.cpu_percent);
  EXPECT_FALSE(browser.gpu_memory_bytes);
  EXPECT_EQ(browser.memory_bytes, 300u);
}

TEST(HealthValuesTest, NoCoreCountCountsAsOne) {
  const std::vector<ProcessValues> processes = ProcessesFromTasks(
      {Task(TaskKind::kBrowser, 1, 30, std::nullopt, std::nullopt, 0)},
      /*cpu_count=*/0);
  EXPECT_DOUBLE_EQ(*processes[0].cpu_percent, 30);
}

TEST(HealthValuesTest, NetworkSpeedIsTheDifferenceOverTheTime) {
  const base::TimeTicks start = base::TimeTicks() + base::Seconds(100);
  const NetworkCounters before{
      .bytes_received = 5'000, .bytes_sent = 700, .time = start};
  const NetworkCounters after{.bytes_received = 5'000 + 1'280'000,
                              .bytes_sent = 700 + 24'000,
                              .time = start + base::Seconds(2)};
  const std::optional<NetworkValues> speed = NetworkSpeed(before, after);
  ASSERT_TRUE(speed);
  EXPECT_EQ(speed->download_bytes_per_second, 640'000u);
  EXPECT_EQ(speed->upload_bytes_per_second, 12'000u);

  // Idle: a speed of 0, which is a value.
  EXPECT_EQ(NetworkSpeed(after, NetworkCounters{.bytes_received =
                                                    after.bytes_received,
                                                .bytes_sent = after.bytes_sent,
                                                .time = after.time +
                                                        base::Seconds(2)})
                ->download_bytes_per_second,
            0u);
}

TEST(HealthValuesTest, NoNetworkSpeedAcrossARestartOrWithoutTime) {
  const base::TimeTicks start = base::TimeTicks() + base::Seconds(100);
  const NetworkCounters before{
      .bytes_received = 5'000, .bytes_sent = 700, .time = start};
  // The network service restarted and counts from 0 again.
  EXPECT_FALSE(NetworkSpeed(
      before, NetworkCounters{.bytes_received = 10,
                              .bytes_sent = 800,
                              .time = start + base::Seconds(2)}));
  EXPECT_FALSE(NetworkSpeed(before, before));
}

base::BatteryLevelProvider::BatteryState OneBattery(uint64_t current,
                                                    uint64_t full,
                                                    bool plugged_in) {
  base::BatteryLevelProvider::BatteryState state;
  state.battery_count = 1;
  state.is_external_power_connected = plugged_in;
  state.current_capacity = current;
  state.full_charged_capacity = full;
  return state;
}

// covers: resource-monitoring/platform-support#a-value-the-platform-cannot-provide
TEST(HealthValuesTest, NoBatteryInformationIsAbsent) {
  EXPECT_FALSE(BatteryFromState(std::nullopt));

  base::BatteryLevelProvider::BatteryState no_battery;
  no_battery.battery_count = 0;
  no_battery.is_external_power_connected = true;
  EXPECT_FALSE(BatteryFromState(no_battery));
}

TEST(HealthValuesTest, ABatteryLevelIsItsShareOfAFullCharge) {
  const std::optional<BatteryValues> battery =
      BatteryFromState(OneBattery(32'000, 50'000, /*plugged_in=*/false));
  ASSERT_TRUE(battery);
  EXPECT_EQ(battery->percent, 64);
  EXPECT_FALSE(battery->on_external_power);
  EXPECT_FALSE(battery->time_left);

  EXPECT_TRUE(
      BatteryFromState(OneBattery(50'000, 50'000, /*plugged_in=*/true))
          ->on_external_power);
}

TEST(HealthValuesTest, ALevelTheSystemDoesNotGiveIsAbsentNotZero) {
  // Two batteries: the sampler gives no capacities.
  base::BatteryLevelProvider::BatteryState two_batteries;
  two_batteries.battery_count = 2;
  const std::optional<BatteryValues> battery = BatteryFromState(two_batteries);
  ASSERT_TRUE(battery);
  EXPECT_FALSE(battery->percent);

  // A full charge of 0 cannot give a share.
  EXPECT_FALSE(BatteryFromState(OneBattery(0, 0, false))->percent);
}

TEST(HealthValuesTest, TimeLeftOnlyOnBatteryAndWhenEstimated) {
  EXPECT_EQ(TimeLeftFromStatus(/*charging=*/false, 5400), base::Minutes(90));
  EXPECT_FALSE(TimeLeftFromStatus(/*charging=*/true, 5400));
  EXPECT_FALSE(TimeLeftFromStatus(
      /*charging=*/false, std::numeric_limits<double>::infinity()));
  EXPECT_FALSE(TimeLeftFromStatus(/*charging=*/false, 0));
}

HealthSnapshot FullSnapshot() {
  HealthSnapshot snapshot;
  snapshot.computer.cpu_percent = 12.5;
  snapshot.computer.memory_total_bytes = 8192 * kMiB;
  snapshot.computer.memory_available_bytes = 2048 * kMiB;
  snapshot.computer.disk_free_bytes = 49152 * kMiB;
  snapshot.battery = BatteryValues{
      .percent = 64, .on_external_power = false, .time_left = base::Hours(2)};
  snapshot.browser = BrowserValues{.cpu_percent = 4.25,
                                   .memory_bytes = 2150 * kMiB,
                                   .gpu_memory_bytes = 450 * kMiB};
  snapshot.network = NetworkValues{.download_bytes_per_second = 640'000,
                                   .upload_bytes_per_second = 12'000};
  return snapshot;
}

TEST(HealthValuesTest, EachValueGoesToItsOwnKey) {
  const base::DictValue value =
      SnapshotToValue(FullSnapshot(), "Default", Viewer::kPage);

  const base::DictValue* computer = value.FindDict("computer");
  ASSERT_TRUE(computer);
  EXPECT_EQ(computer->FindDouble("cpuPercent"), 12.5);
  EXPECT_EQ(computer->FindDouble("memoryTotal"), 8192.0 * kMiB);
  EXPECT_EQ(computer->FindDouble("memoryAvailable"), 2048.0 * kMiB);
  EXPECT_EQ(computer->FindDouble("diskFree"), 49152.0 * kMiB);

  const base::DictValue* battery = value.FindDict("battery");
  ASSERT_TRUE(battery);
  EXPECT_EQ(battery->FindInt("percent"), 64);
  EXPECT_EQ(battery->FindBool("onExternalPower"), false);
  EXPECT_EQ(battery->FindInt("minutesLeft"), 120);

  const base::DictValue* browser = value.FindDict("browser");
  ASSERT_TRUE(browser);
  EXPECT_EQ(browser->FindDouble("cpuPercent"), 4.25);
  EXPECT_EQ(browser->FindDouble("memory"), 2150.0 * kMiB);
  EXPECT_EQ(browser->FindDouble("gpuMemory"), 450.0 * kMiB);

  const base::DictValue* network = value.FindDict("network");
  ASSERT_TRUE(network);
  EXPECT_EQ(network->FindDouble("downloadPerSecond"), 640'000);
  EXPECT_EQ(network->FindDouble("uploadPerSecond"), 12'000);
}

// covers: resource-monitoring/platform-support#a-value-the-platform-cannot-provide
TEST(HealthValuesTest, AnAbsentValueHasNoKey) {
  HealthSnapshot snapshot = FullSnapshot();
  snapshot.computer.cpu_percent.reset();
  snapshot.computer.disk_free_bytes.reset();
  snapshot.battery.reset();
  snapshot.browser->gpu_memory_bytes.reset();
  base::DictValue value = SnapshotToValue(snapshot, "Default", Viewer::kPage);
  EXPECT_FALSE(value.FindDict("computer")->contains("cpuPercent"));
  EXPECT_FALSE(value.FindDict("computer")->contains("diskFree"));
  EXPECT_FALSE(value.contains("battery"));
  EXPECT_FALSE(value.FindDict("browser")->contains("gpuMemory"));

  // A battery without a level, or a time left: the keys are absent, not 0.
  snapshot.battery = BatteryValues{.on_external_power = true};
  value = SnapshotToValue(snapshot, "Default", Viewer::kPage);
  ASSERT_TRUE(value.FindDict("battery"));
  EXPECT_FALSE(value.FindDict("battery")->contains("percent"));
  EXPECT_FALSE(value.FindDict("battery")->contains("minutesLeft"));

  // Before the Task Manager's first refresh, and on the first reading of
  // the network.
  snapshot.browser.reset();
  snapshot.network.reset();
  value = SnapshotToValue(snapshot, "Default", Viewer::kPage);
  EXPECT_FALSE(value.contains("browser"));
  EXPECT_FALSE(value.contains("network"));
}

// Profiles as the adapter reports them.
ProfileRef Profile(const char* id, const char* name, bool incognito = false) {
  return ProfileRef{.id = id,
                    .name = base::UTF8ToUTF16(name),
                    .incognito = incognito};
}

PageValues Page(int tab_id,
                const ProfileRef& profile,
                const char* title,
                std::optional<double> cpu_percent,
                std::optional<uint64_t> memory) {
  PageValues page;
  page.tab_id = SessionID::FromSerializedValue(tab_id);
  page.profile = profile;
  page.title = base::UTF8ToUTF16(title);
  page.cpu_percent = cpu_percent;
  page.memory_bytes = memory;
  return page;
}

TaskValues ExtensionTask(base::ProcessId process_id,
                         const char* id,
                         const char* name,
                         const ProfileRef& profile,
                         double cpu_of_core,
                         uint64_t memory) {
  TaskValues task = Task(TaskKind::kExtension, process_id, cpu_of_core, memory,
                         std::nullopt, /*network=*/0);
  task.extension = ExtensionRef{
      .id = id, .name = base::UTF8ToUTF16(name), .profile = profile};
  return task;
}

// Two tabs, an incognito window with two tabs, and a second profile "Work",
// each profile with an extension. The Default profile's extension runs a
// service worker and an offscreen document in one process.
HealthSnapshot ProfilesSnapshot() {
  HealthSnapshot snapshot = FullSnapshot();
  const ProfileRef default_profile = Profile("Default", "Person 1");
  const ProfileRef work = Profile("Profile 1", "Work");
  const ProfileRef incognito = Profile("Default", "Person 1", true);
  snapshot.pages = {
      Page(11, default_profile, "Mail", 2.0, 300 * kMiB),
      Page(12, default_profile, "Video", 30.0, 800 * kMiB),
      // The adapter reads no title in incognito; one here shows that it
      // would not be passed on either.
      Page(21, incognito, "Secret", 1.0, 200 * kMiB),
      Page(22, incognito, "", std::nullopt, 100 * kMiB),
      Page(31, work, "Bank", 0.5, 150 * kMiB),
  };
  const std::vector<TaskValues> tasks = {
      ExtensionTask(50, "abc", "Blocker", default_profile, 4.0, 120 * kMiB),
      ExtensionTask(50, "abc", "Blocker", default_profile, 4.0, 120 * kMiB),
      ExtensionTask(60, "def", "Notes", work, 2.0, 60 * kMiB),
      Task(TaskKind::kTab, 70, 8.0, 800 * kMiB, std::nullopt, 30'000,
           SessionID::FromSerializedValue(12)),
      Task(TaskKind::kOther, 70, 8.0, 800 * kMiB, std::nullopt, 20'000,
           SessionID::FromSerializedValue(12)),
  };
  snapshot.processes = ProcessesFromTasks(tasks, /*cpu_count=*/4);
  snapshot.tab_network_bytes_per_second = TabNetworkFromTasks(tasks);
  return snapshot;
}

TEST(HealthValuesTest, ATabsNetworkIsTheSumOfItsTasks) {
  const HealthSnapshot snapshot = ProfilesSnapshot();
  EXPECT_EQ(snapshot.tab_network_bytes_per_second.at(
                SessionID::FromSerializedValue(12)),
            50'000u);
  EXPECT_FALSE(snapshot.tab_network_bytes_per_second.contains(
      SessionID::FromSerializedValue(11)));
}

TEST(HealthValuesTest, TheViewersTabsAndExtensionsAreRows) {
  const UsageLists lists = ListsForProfile(ProfilesSnapshot(), "Default");

  ASSERT_EQ(lists.tabs.size(), 2u);
  EXPECT_EQ(lists.tabs[0].title, u"Mail");
  EXPECT_EQ(lists.tabs[0].memory_bytes, 300 * kMiB);
  EXPECT_EQ(lists.tabs[0].cpu_percent, 2.0);
  EXPECT_EQ(lists.tabs[0].network_bytes_per_second, 0u);
  EXPECT_EQ(lists.tabs[1].title, u"Video");
  EXPECT_EQ(lists.tabs[1].tab_id, SessionID::FromSerializedValue(12));
  EXPECT_EQ(lists.tabs[1].network_bytes_per_second, 50'000u);

  // One row, its process counted once, its CPU a share of the 4 cores.
  ASSERT_EQ(lists.extensions.size(), 1u);
  EXPECT_EQ(lists.extensions[0].kind, UsageRow::Kind::kExtension);
  EXPECT_EQ(lists.extensions[0].extension_id, "abc");
  EXPECT_EQ(lists.extensions[0].title, u"Blocker");
  EXPECT_EQ(lists.extensions[0].memory_bytes, 120 * kMiB);
  EXPECT_EQ(lists.extensions[0].cpu_percent, 1.0);
}

// covers: health-center/incognito-and-other-profiles-stay-private#incognito-tabs-open
TEST(HealthValuesTest, IncognitoTabsAndOtherProfilesAreOneRowEach) {
  const UsageLists lists = ListsForProfile(ProfilesSnapshot(), "Default");

  ASSERT_TRUE(lists.incognito);
  EXPECT_EQ(lists.incognito->tabs, 2);
  EXPECT_EQ(lists.incognito->memory_bytes, 300 * kMiB);
  EXPECT_EQ(lists.incognito->cpu_percent, 1.0);
  EXPECT_TRUE(lists.incognito->profile_name.empty());

  ASSERT_EQ(lists.other_profiles.size(), 1u);
  const GroupRow& work = lists.other_profiles[0];
  EXPECT_EQ(work.profile_name, u"Work");
  EXPECT_EQ(work.tabs, 1);
  EXPECT_EQ(work.extensions, 1);
  EXPECT_EQ(work.memory_bytes, 210 * kMiB);
  EXPECT_EQ(work.cpu_percent, 1.0);

  // The Work profile's own viewer sees the Default profile as one row.
  const UsageLists work_lists = ListsForProfile(ProfilesSnapshot(), "Profile 1");
  ASSERT_EQ(work_lists.tabs.size(), 1u);
  EXPECT_EQ(work_lists.tabs[0].title, u"Bank");
  ASSERT_EQ(work_lists.other_profiles.size(), 1u);
  EXPECT_EQ(work_lists.other_profiles[0].profile_name, u"Person 1");
  EXPECT_EQ(work_lists.other_profiles[0].tabs, 2);
  EXPECT_EQ(work_lists.other_profiles[0].extensions, 1);
}

TEST(HealthValuesTest, NoOtherTitleReachesTheViewer) {
  for (const Viewer viewer : {Viewer::kPanel, Viewer::kPage}) {
    std::string json;
    ASSERT_TRUE(base::JSONWriter::Write(
        SnapshotToValue(ProfilesSnapshot(), "Default", viewer), &json));
    EXPECT_NE(json.find("Video"), std::string::npos);
    EXPECT_NE(json.find("Blocker"), std::string::npos);
    // Incognito, and the Work profile's tab and extension.
    EXPECT_EQ(json.find("Secret"), std::string::npos) << json;
    EXPECT_EQ(json.find("Bank"), std::string::npos) << json;
    EXPECT_EQ(json.find("Notes"), std::string::npos) << json;
    EXPECT_EQ(json.find("def"), std::string::npos) << json;
  }
}

TEST(HealthValuesTest, TheHeaviestByMemoryOrByCpu) {
  UsageLists lists = ListsForProfile(ProfilesSnapshot(), "Default");
  // Five more tabs: one busy, one without a CPU value yet.
  for (int i = 0; i < 5; ++i) {
    UsageRow& row = lists.tabs.emplace_back();
    row.tab_id = SessionID::FromSerializedValue(100 + i);
    row.title = u"Tab";
    row.memory_bytes = (10 + i) * kMiB;
    row.cpu_percent = 0.1 * i;
  }
  lists.tabs[2].cpu_percent = 90.0;  // "Tab" 100, 10 MiB: a busy loop.
  lists.tabs[3].cpu_percent.reset();

  const std::vector<UsageRow> by_memory = Heaviest(lists, UsageOrder::kMemory);
  ASSERT_EQ(by_memory.size(), kHeaviestCount);
  EXPECT_EQ(by_memory[0].title, u"Video");
  EXPECT_EQ(by_memory[1].title, u"Mail");
  EXPECT_EQ(by_memory[2].title, u"Blocker");
  EXPECT_EQ(by_memory[3].memory_bytes, 14 * kMiB);
  EXPECT_EQ(by_memory[4].memory_bytes, 13 * kMiB);

  const std::vector<UsageRow> by_cpu = Heaviest(lists, UsageOrder::kCpu);
  ASSERT_EQ(by_cpu.size(), kHeaviestCount);
  EXPECT_EQ(by_cpu[0].tab_id, SessionID::FromSerializedValue(100));
  EXPECT_EQ(by_cpu[1].title, u"Video");
  EXPECT_EQ(by_cpu[2].title, u"Mail");
  EXPECT_EQ(by_cpu[3].title, u"Blocker");

  // Rows without a CPU value come last.
  const std::vector<UsageRow> all = Heaviest(lists, UsageOrder::kCpu, 100);
  ASSERT_EQ(all.size(), 8u);
  EXPECT_EQ(all.back().tab_id, SessionID::FromSerializedValue(101));
}

TEST(HealthValuesTest, ThePanelGetsTheHeaviestAndThePageEveryRow) {
  const HealthSnapshot snapshot = ProfilesSnapshot();

  const base::DictValue panel =
      SnapshotToValue(snapshot, "Default", Viewer::kPanel);
  EXPECT_FALSE(panel.contains("tabs"));
  EXPECT_FALSE(panel.contains("extensions"));
  const base::ListValue* by_memory =
      panel.FindListByDottedPath("heaviest.memory");
  const base::ListValue* by_cpu = panel.FindListByDottedPath("heaviest.cpu");
  ASSERT_TRUE(by_memory);
  ASSERT_TRUE(by_cpu);
  ASSERT_EQ(by_memory->size(), 3u);
  const base::DictValue& first = (*by_memory)[0].GetDict();
  EXPECT_EQ(*first.FindString("kind"), "tab");
  EXPECT_EQ(first.FindInt("id"), 12);
  EXPECT_EQ(*first.FindString("title"), "Video");
  EXPECT_EQ(first.FindDouble("memory"), 800.0 * kMiB);
  EXPECT_EQ(first.FindDouble("cpuPercent"), 30.0);
  EXPECT_EQ(first.FindDouble("network"), 50'000);
  const base::DictValue& extension = (*by_memory)[2].GetDict();
  EXPECT_EQ(*extension.FindString("kind"), "extension");
  EXPECT_EQ(*extension.FindString("id"), "abc");

  const base::DictValue* incognito = panel.FindDict("incognito");
  ASSERT_TRUE(incognito);
  EXPECT_EQ(incognito->FindInt("tabs"), 2);
  EXPECT_EQ(incognito->FindDouble("memory"), 300.0 * kMiB);
  EXPECT_FALSE(incognito->contains("name"));
  const base::ListValue* others = panel.FindList("otherProfiles");
  ASSERT_TRUE(others);
  ASSERT_EQ(others->size(), 1u);
  EXPECT_EQ(*(*others)[0].GetDict().FindString("name"), "Work");

  const base::DictValue page =
      SnapshotToValue(snapshot, "Default", Viewer::kPage);
  EXPECT_FALSE(page.contains("heaviest"));
  ASSERT_TRUE(page.FindList("tabs"));
  EXPECT_EQ(page.FindList("tabs")->size(), 2u);
  ASSERT_TRUE(page.FindList("extensions"));
  EXPECT_EQ(page.FindList("extensions")->size(), 1u);
  EXPECT_TRUE(page.FindDict("incognito"));
}

TEST(HealthValuesTest, NoIncognitoRowWithoutIncognitoTabs) {
  const base::DictValue value =
      SnapshotToValue(FullSnapshot(), "Default", Viewer::kPanel);
  EXPECT_FALSE(value.contains("incognito"));
  ASSERT_TRUE(value.FindList("otherProfiles"));
  EXPECT_TRUE(value.FindList("otherProfiles")->empty());
  EXPECT_TRUE(value.FindListByDottedPath("heaviest.memory")->empty());
}

// Task 3.1, design D7: the tabs "Sleep inactive tabs" would put to sleep.
HealthSnapshot SleepSnapshot() {
  HealthSnapshot snapshot = ProfilesSnapshot();
  // Mail can sleep, Video plays audio; incognito tabs and the Work
  // profile's tab are not the viewer's, whatever their state.
  for (PageValues& page : snapshot.pages) {
    page.sleep = page.tab_id.id() == 12 ? SleepState::kPlayingAudio
                                        : SleepState::kCanSleep;
  }
  // A tab of the viewer's that can sleep and has no memory value yet.
  PageValues no_memory =
      Page(13, Profile("Default", "Person 1"), "New", std::nullopt,
           std::nullopt);
  no_memory.sleep = SleepState::kCanSleep;
  snapshot.pages.push_back(no_memory);
  return snapshot;
}

// covers: resource-optimization/sleep-inactive-tabs-with-a-preview#preview-and-result
TEST(HealthValuesTest, ThePreviewCountsOnlyTheViewersTabsThatCanSleep) {
  const HealthSnapshot snapshot = SleepSnapshot();
  const SleepPreview preview =
      SleepInactivePreview(ListsForProfile(snapshot, "Default"));
  EXPECT_EQ(preview.tabs, 2);
  EXPECT_EQ(preview.memory_bytes, 300 * kMiB);

  const SleepPreview work =
      SleepInactivePreview(ListsForProfile(snapshot, "Profile 1"));
  EXPECT_EQ(work.tabs, 1);
  EXPECT_EQ(work.memory_bytes, 150 * kMiB);

  const base::DictValue value =
      SnapshotToValue(snapshot, "Default", Viewer::kPanel);
  EXPECT_EQ(value.FindIntByDottedPath("sleepInactive.tabs"), 2);
  EXPECT_EQ(value.FindDoubleByDottedPath("sleepInactive.memory"),
            300.0 * kMiB);
}

TEST(HealthValuesTest, NoTabToSleepIsAPreviewOfNone) {
  const base::DictValue value =
      SnapshotToValue(FullSnapshot(), "Default", Viewer::kPage);
  EXPECT_EQ(value.FindIntByDottedPath("sleepInactive.tabs"), 0);
  EXPECT_FALSE(value.FindByDottedPath("sleepInactive.memory"));
}

// covers: resource-optimization/protected-tabs-are-not-put-to-sleep#tab-playing-audio
TEST(HealthValuesTest, EachTabRowCarriesItsSleepState) {
  const base::DictValue value =
      SnapshotToValue(SleepSnapshot(), "Default", Viewer::kPage);
  const base::ListValue* tabs = value.FindList("tabs");
  ASSERT_TRUE(tabs);
  ASSERT_EQ(tabs->size(), 3u);
  EXPECT_EQ(*(*tabs)[0].GetDict().FindString("sleep"), "canSleep");
  EXPECT_EQ(*(*tabs)[1].GetDict().FindString("sleep"), "playingAudio");
  EXPECT_EQ(*(*tabs)[2].GetDict().FindString("sleep"), "canSleep");
  // An extension is not a tab: it has no sleep state.
  const base::ListValue* extensions = value.FindList("extensions");
  ASSERT_TRUE(extensions);
  ASSERT_EQ(extensions->size(), 1u);
  EXPECT_FALSE((*extensions)[0].GetDict().contains("sleep"));
}

TEST(HealthValuesTest, EachSleepStateHasItsOwnName) {
  std::set<std::string_view> names;
  for (int state = 0; state <= static_cast<int>(SleepState::kMaxValue);
       ++state) {
    const std::string_view name =
        SleepStateName(static_cast<SleepState>(state));
    EXPECT_FALSE(name.empty());
    EXPECT_TRUE(names.insert(name).second) << name;
  }
  EXPECT_EQ(names.size(), 17u);
}

// Task 4.1, design D5: the page's tabs table names each tab's window.
TEST(HealthValuesTest, EachTabRowCarriesItsWindow) {
  HealthSnapshot snapshot = ProfilesSnapshot();
  for (PageValues& page : snapshot.pages) {
    page.window = page.tab_id.id() == 12 ? 2 : 1;
  }
  snapshot.pages[0].window = 0;  // Mail: its window not known.
  const base::DictValue value =
      SnapshotToValue(snapshot, "Default", Viewer::kPage);
  const base::ListValue* tabs = value.FindList("tabs");
  ASSERT_TRUE(tabs);
  ASSERT_EQ(tabs->size(), 2u);
  for (const base::Value& tab : *tabs) {
    const std::optional<int> window = tab.GetDict().FindInt("window");
    if (tab.GetDict().FindInt("id") == 12) {
      EXPECT_EQ(window, 2);
    } else {
      EXPECT_FALSE(window) << "an unknown window has no key";
    }
  }
}

// Task 4.1, design D5: "Other parts of the browser", one row per kind of
// process that is neither a tab nor an extension, on the page only.
TEST(HealthValuesTest, TheBrowsersOtherPartsByKind) {
  std::vector<TaskValues> tasks = SharedRendererTasks();
  tasks.push_back(Task(TaskKind::kUtility, 4, 8, 40 * kMiB, std::nullopt, 0));
  tasks.push_back(Task(TaskKind::kUtility, 5, 4, 20 * kMiB, std::nullopt, 0));
  tasks.push_back(Task(TaskKind::kOther, 6, 0, 30 * kMiB, std::nullopt, 0));
  HealthSnapshot snapshot = FullSnapshot();
  snapshot.processes = ProcessesFromTasks(tasks, /*cpu_count=*/4);

  const std::vector<PartValues> parts = BrowserParts(snapshot);
  ASSERT_EQ(parts.size(), 4u);
  EXPECT_EQ(parts[0].kind, TaskKind::kBrowser);
  EXPECT_EQ(parts[0].processes, 1);
  EXPECT_EQ(parts[0].cpu_percent, 10.0);
  EXPECT_EQ(parts[0].memory_bytes, 100 * kMiB);
  EXPECT_EQ(parts[1].kind, TaskKind::kGpu);
  EXPECT_EQ(parts[2].kind, TaskKind::kUtility);
  EXPECT_EQ(parts[2].processes, 2);
  EXPECT_EQ(parts[2].cpu_percent, 3.0);
  EXPECT_EQ(parts[2].memory_bytes, 60 * kMiB);
  EXPECT_EQ(parts[3].kind, TaskKind::kOther);

  const base::DictValue page =
      SnapshotToValue(snapshot, "Default", Viewer::kPage);
  const base::ListValue* listed = page.FindList("parts");
  ASSERT_TRUE(listed);
  ASSERT_EQ(listed->size(), 4u);
  EXPECT_EQ(*(*listed)[0].GetDict().FindString("kind"), "browser");
  EXPECT_EQ(*(*listed)[1].GetDict().FindString("kind"), "gpu");
  EXPECT_EQ(*(*listed)[2].GetDict().FindString("kind"), "utility");
  EXPECT_EQ((*listed)[2].GetDict().FindInt("processes"), 2);
  EXPECT_EQ((*listed)[2].GetDict().FindDouble("memory"), 60.0 * kMiB);
  EXPECT_EQ(*(*listed)[3].GetDict().FindString("kind"), "other");
  EXPECT_FALSE(SnapshotToValue(snapshot, "Default", Viewer::kPanel)
                   .contains("parts"));

  // A kind without a process has no row.
  snapshot.processes = ProcessesFromTasks(SharedRendererTasks(), 4);
  EXPECT_EQ(BrowserParts(snapshot).size(), 2u);
}

}  // namespace
}  // namespace vietbrowser::health
