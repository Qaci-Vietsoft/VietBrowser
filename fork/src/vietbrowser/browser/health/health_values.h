// The values the Health Center measures (add-health-center, design D3), as
// plain structures, and the pure functions that build them from what the
// sources report:
// - metrics_source.cc reads Chromium's sources (the one adapter);
// - metrics_hub.cc decides when to read them (design D4);
// - this file turns the readings into values, and the values into what the
//   panel and the page receive. It calls no Chromium source, so that
//   vietbrowser_unittests can test it.

#ifndef VIETBROWSER_BROWSER_HEALTH_HEALTH_VALUES_H_
#define VIETBROWSER_BROWSER_HEALTH_HEALTH_VALUES_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/power_monitor/battery_level_provider.h"
#include "base/process/process_handle.h"
#include "base/time/time.h"
#include "base/values.h"
#include "components/sessions/core/session_id.h"

namespace vietbrowser::health {

// What a Task Manager task is, as far as the Health Center needs to know.
// A process that runs several tasks takes the kind listed first here.
enum class TaskKind {
  kBrowser,    // The browser process.
  kGpu,        // The graphics process.
  kUtility,    // The network service, audio, storage and other helpers.
  kExtension,  // An extension's process.
  kTab,        // A renderer that shows a tab.
  kOther,      // Workers, spare renderers and anything else.
};

// The profile a tab or an extension belongs to (design D12).
struct ProfileRef {
  // The folder of the profile, or of the profile an incognito window comes
  // from, such as "Default".
  std::string id;
  // The profile's name, as the profile menu shows it.
  std::u16string name;
  // In an incognito window. Its tabs are counted, never named.
  bool incognito = false;
};

// An extension the user installed, and the profile it is installed in.
struct ExtensionRef {
  std::string id;
  std::u16string name;
  ProfileRef profile;
};

// One Task Manager task. CPU, memory and graphics memory are those of the
// process the task runs in, so tasks that share a process repeat them. The
// network speed is the task's own; the network service reports a request's
// bytes only when it completes, so it is not the browser's current speed
// (see NetworkValues).
struct TaskValues {
  TaskKind kind = TaskKind::kOther;
  base::ProcessId process_id = base::kNullProcessId;
  SessionID tab_id = SessionID::InvalidValue();
  // Percent of one CPU core, as the Task Manager reports it.
  std::optional<double> process_cpu_percent_of_core;
  std::optional<uint64_t> process_memory_bytes;
  std::optional<uint64_t> process_gpu_memory_bytes;
  uint64_t network_bytes_per_second = 0;
  // Set when the task's process runs an extension the user installed.
  std::optional<ExtensionRef> extension;
};

// One process of the browser, each counted once.
struct ProcessValues {
  ProcessValues();
  ProcessValues(const ProcessValues&);
  ProcessValues& operator=(const ProcessValues&);
  ~ProcessValues();

  base::ProcessId process_id = base::kNullProcessId;
  TaskKind kind = TaskKind::kOther;
  // The tabs it shows, if it is a renderer.
  std::vector<SessionID> tab_ids;
  // Percent of the whole computer, as the computer's CPU value is.
  std::optional<double> cpu_percent;
  std::optional<uint64_t> memory_bytes;
  std::optional<uint64_t> gpu_memory_bytes;
  uint64_t network_bytes_per_second = 0;
  // The extension it runs, if any.
  std::optional<ExtensionRef> extension;
};

// VietBrowser as a whole: the sum of its processes.
struct BrowserValues {
  std::optional<double> cpu_percent;
  std::optional<uint64_t> memory_bytes;
  std::optional<uint64_t> gpu_memory_bytes;
};

// The totals the network service's sockets have received and sent since it
// started (fork/patches/0041-health-center-network-activity.patch), at the
// time they were read.
struct NetworkCounters {
  uint64_t bytes_received = 0;
  uint64_t bytes_sent = 0;
  base::TimeTicks time;
};

// The browser's current network speed, all of its traffic included.
struct NetworkValues {
  uint64_t download_bytes_per_second = 0;
  uint64_t upload_bytes_per_second = 0;
};

// Whether a tab can be put to sleep, and if not, why (design D7): the first
// reason Chromium's discard rules give, in words the user recognises.
enum class SleepState {
  kCanSleep,
  kAsleep,
  kCurrentTab,
  kPlayingAudio,
  kPlayedAudioRecently,
  kUsingCameraOrMicrophone,
  kSharingScreen,
  kPictureInPicture,
  kUnsavedInput,
  kPdf,
  kConnectedToDevice,
  kPinned,
  kSendsNotifications,
  kUpdatesInBackground,
  kDeveloperTools,
  kKeptActive,
  kCannotSleep,
  kMaxValue = kCannotSleep,
};

// The name the panel and the page receive, such as "playingAudio".
std::string_view SleepStateName(SleepState state);

// One page, from resource attribution, which splits a shared renderer
// between its pages.
struct PageValues {
  PageValues();
  PageValues(const PageValues&);
  PageValues& operator=(const PageValues&);
  ~PageValues();

  SessionID tab_id = SessionID::InvalidValue();
  ProfileRef profile;
  // Empty for a tab in an incognito window: its title is never read.
  std::u16string title;
  // Percent of the whole computer; absent on the first reading.
  std::optional<double> cpu_percent;
  std::optional<uint64_t> memory_bytes;
  SleepState sleep = SleepState::kCannotSleep;
  // The tab's window, numbered among its profile's windows in the order
  // they opened, from 1; 0 when not known.
  int window = 0;
};

// One reading of the computer's CPU, memory and disk.
struct ComputerValues {
  // Percent of the whole computer; absent on the first reading.
  std::optional<double> cpu_percent;
  std::optional<uint64_t> memory_total_bytes;
  std::optional<uint64_t> memory_available_bytes;
  // The volume that holds the profiles.
  std::optional<uint64_t> disk_free_bytes;
};

// The computer's battery, when it has one.
struct BatteryValues {
  // Absent when the system does not report one level, as with two
  // batteries.
  std::optional<int> percent;
  // Plugged in: charging, or full.
  bool on_external_power = false;
  // Only on battery, and only when the operating system estimates it.
  std::optional<base::TimeDelta> time_left;
};

// Everything measured at one time.
struct HealthSnapshot {
  HealthSnapshot();
  HealthSnapshot(const HealthSnapshot&);
  HealthSnapshot& operator=(const HealthSnapshot&);
  ~HealthSnapshot();

  ComputerValues computer;
  // Absent when the computer has no battery or reports nothing about it.
  std::optional<BatteryValues> battery;
  // Absent until the Task Manager's first refresh.
  std::optional<BrowserValues> browser;
  // Absent on the first reading, which has nothing to compare with.
  std::optional<NetworkValues> network;
  std::vector<ProcessValues> processes;
  std::vector<PageValues> pages;
  // Each tab's network speed, from its Task Manager tasks.
  base::flat_map<SessionID, uint64_t> tab_network_bytes_per_second;
};

// A row of the lists: a tab or an extension of the viewer's profile.
struct UsageRow {
  UsageRow();
  UsageRow(const UsageRow&);
  UsageRow& operator=(const UsageRow&);
  ~UsageRow();

  enum class Kind { kTab, kExtension };
  Kind kind = Kind::kTab;
  // For a tab.
  SessionID tab_id = SessionID::InvalidValue();
  // For an extension.
  std::string extension_id;
  // The tab's title, or the extension's name.
  std::u16string title;
  // Percent of the whole computer.
  std::optional<double> cpu_percent;
  std::optional<uint64_t> memory_bytes;
  uint64_t network_bytes_per_second = 0;
  // For a tab.
  SleepState sleep = SleepState::kCannotSleep;
  int window = 0;
};

// The tabs of incognito windows, or the tabs and extensions of another
// profile, as one row: counts and totals, no title or address (design D12).
struct GroupRow {
  GroupRow();
  GroupRow(const GroupRow&);
  GroupRow& operator=(const GroupRow&);
  ~GroupRow();

  // The other profile's name; empty for incognito tabs.
  std::u16string profile_name;
  int tabs = 0;
  int extensions = 0;
  std::optional<double> cpu_percent;
  std::optional<uint64_t> memory_bytes;
};

// What one viewer may see of a snapshot.
struct UsageLists {
  UsageLists();
  UsageLists(const UsageLists&);
  UsageLists& operator=(const UsageLists&);
  ~UsageLists();

  // The viewer's profile's tabs and installed extensions.
  std::vector<UsageRow> tabs;
  std::vector<UsageRow> extensions;
  // Absent when no incognito tab is open.
  std::optional<GroupRow> incognito;
  // One row for each other profile with an open tab or a running
  // extension.
  std::vector<GroupRow> other_profiles;
};

// How the panel orders its heaviest rows (design D5).
enum class UsageOrder { kMemory, kCpu };

// The number of rows in the panel's heaviest list (design D5).
inline constexpr size_t kHeaviestCount = 5;

// Each tab's network speed: the sum of its tasks'.
base::flat_map<SessionID, uint64_t> TabNetworkFromTasks(
    const std::vector<TaskValues>& tasks);

// The browser's processes from the Task Manager's tasks: one entry per
// process, its CPU, memory and graphics memory taken once, its network
// speed summed over its tasks. CPU becomes a percent of the whole computer
// of `cpu_count` cores.
std::vector<ProcessValues> ProcessesFromTasks(
    const std::vector<TaskValues>& tasks,
    int cpu_count);

// The sum of the processes. A value is absent when no process reports it.
BrowserValues BrowserFromProcesses(const std::vector<ProcessValues>& processes);

// The speed between two readings of the network service's counters. Absent
// when no time passed, or when a count went down because the network service
// restarted.
std::optional<NetworkValues> NetworkSpeed(const NetworkCounters& before,
                                          const NetworkCounters& after);

// The battery from the battery sampler's state: absent when there is no
// state or no battery, never a level of 0.
std::optional<BatteryValues> BatteryFromState(
    const std::optional<base::BatteryLevelProvider::BatteryState>& state);

// The time left from the device service's battery status: only while not
// charging, and only a finite, positive estimate.
std::optional<base::TimeDelta> TimeLeftFromStatus(bool charging,
                                                  double discharging_seconds);

// The rows the viewer of profile `profile_id` may see (design D12): its own
// tabs and extensions, each with its values; incognito tabs as one row;
// other profiles as one row each. An extension that runs in several
// processes has their sum.
UsageLists ListsForProfile(const HealthSnapshot& snapshot,
                           std::string_view profile_id);

// The heaviest of the viewer's tabs and extensions, at most `count`, in
// `order`. Rows without that value come last, in the other order.
std::vector<UsageRow> Heaviest(const UsageLists& lists,
                               UsageOrder order,
                               size_t count = kHeaviestCount);

// What "Sleep inactive tabs" would do now (design D7): the viewer's tabs
// that can sleep, and the sum of their current memory.
struct SleepPreview {
  int tabs = 0;
  // Absent when none of them has a memory value.
  std::optional<uint64_t> memory_bytes;
};

SleepPreview SleepInactivePreview(const UsageLists& lists);

// The browser's parts that are not a tab or an extension, by kind: the
// browser process, the graphics process, the utilities with the network
// service, and the rest, such as workers and spare renderers (design D5,
// the page's "Other parts of the browser").
struct PartValues {
  TaskKind kind = TaskKind::kOther;
  int processes = 0;
  std::optional<double> cpu_percent;
  std::optional<uint64_t> memory_bytes;
};

// The parts that have a process, in the order of TaskKind.
std::vector<PartValues> BrowserParts(const HealthSnapshot& snapshot);

// Who receives the values: the panel shows the heaviest rows, the page all
// of them (design D5).
enum class Viewer { kPanel, kPage };

// What a panel or a page of profile `profile_id` receives. An absent value
// has no key, so that a page never shows a value the platform cannot give
// as 0 (spec resource-monitoring, platform-support). Titles only for the
// viewer's own profile; no address.
base::DictValue SnapshotToValue(const HealthSnapshot& snapshot,
                                std::string_view profile_id,
                                Viewer viewer);

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_HEALTH_VALUES_H_
