// The Health Center's values (add-health-center, design D3). See
// health_values.h.

#include "vietbrowser/browser/health/health_values.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>

#include "base/containers/flat_map.h"
#include "base/containers/flat_set.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/utf_string_conversions.h"

namespace vietbrowser::health {

namespace {

// Adds `value` to `sum`, which stays absent until a value is present.
template <typename T>
void AddTo(std::optional<T>& sum, const std::optional<T>& value) {
  if (value) {
    sum = sum.value_or(T()) + *value;
  }
}

// Byte counts for the page. A double holds them exactly up to 8 PB.
double AsNumber(uint64_t bytes) {
  return static_cast<double>(bytes);
}

// Adds a row's values to a group's totals.
template <typename Row>
void AddToGroup(GroupRow& group, const Row& row) {
  AddTo(group.cpu_percent, row.cpu_percent);
  AddTo(group.memory_bytes, row.memory_bytes);
}

// The value a row is ordered by, if it has it.
std::optional<double> OrderValue(const UsageRow& row, UsageOrder order) {
  if (order == UsageOrder::kCpu) {
    return row.cpu_percent;
  }
  if (row.memory_bytes) {
    return static_cast<double>(*row.memory_bytes);
  }
  return std::nullopt;
}

// Whether `a` comes before `b`: higher first, then a present value before
// an absent one.
bool Before(const std::optional<double>& a, const std::optional<double>& b) {
  if (a && b) {
    return *a > *b;
  }
  return a.has_value() && !b.has_value();
}

base::DictValue RowValue(const UsageRow& row) {
  base::DictValue value;
  if (row.kind == UsageRow::Kind::kTab) {
    value.Set("kind", "tab");
    value.Set("id", row.tab_id.id());
  } else {
    value.Set("kind", "extension");
    value.Set("id", row.extension_id);
  }
  value.Set("title", row.title);
  if (row.cpu_percent) {
    value.Set("cpuPercent", *row.cpu_percent);
  }
  if (row.memory_bytes) {
    value.Set("memory", AsNumber(*row.memory_bytes));
  }
  value.Set("network", AsNumber(row.network_bytes_per_second));
  if (row.kind == UsageRow::Kind::kTab) {
    value.Set("sleep", SleepStateName(row.sleep));
    if (row.window > 0) {
      value.Set("window", row.window);
    }
  }
  return value;
}

const char* PartName(TaskKind kind) {
  switch (kind) {
    case TaskKind::kBrowser:
      return "browser";
    case TaskKind::kGpu:
      return "gpu";
    case TaskKind::kUtility:
      return "utility";
    default:
      return "other";
  }
}

base::ListValue RowsValue(const std::vector<UsageRow>& rows) {
  base::ListValue list;
  for (const UsageRow& row : rows) {
    list.Append(RowValue(row));
  }
  return list;
}

// A group's counts and totals; no title or address.
base::DictValue GroupValue(const GroupRow& group) {
  base::DictValue value;
  if (!group.profile_name.empty()) {
    value.Set("name", group.profile_name);
  }
  value.Set("tabs", group.tabs);
  value.Set("extensions", group.extensions);
  if (group.cpu_percent) {
    value.Set("cpuPercent", *group.cpu_percent);
  }
  if (group.memory_bytes) {
    value.Set("memory", AsNumber(*group.memory_bytes));
  }
  return value;
}

}  // namespace

std::string_view SleepStateName(SleepState state) {
  switch (state) {
    case SleepState::kCanSleep:
      return "canSleep";
    case SleepState::kAsleep:
      return "asleep";
    case SleepState::kCurrentTab:
      return "currentTab";
    case SleepState::kPlayingAudio:
      return "playingAudio";
    case SleepState::kPlayedAudioRecently:
      return "playedAudioRecently";
    case SleepState::kUsingCameraOrMicrophone:
      return "usingCameraOrMicrophone";
    case SleepState::kSharingScreen:
      return "sharingScreen";
    case SleepState::kPictureInPicture:
      return "pictureInPicture";
    case SleepState::kUnsavedInput:
      return "unsavedInput";
    case SleepState::kPdf:
      return "pdf";
    case SleepState::kConnectedToDevice:
      return "connectedToDevice";
    case SleepState::kPinned:
      return "pinned";
    case SleepState::kSendsNotifications:
      return "sendsNotifications";
    case SleepState::kUpdatesInBackground:
      return "updatesInBackground";
    case SleepState::kDeveloperTools:
      return "developerTools";
    case SleepState::kKeptActive:
      return "keptActive";
    case SleepState::kCannotSleep:
      return "cannotSleep";
  }
  return "cannotSleep";
}

ProcessValues::ProcessValues() = default;
ProcessValues::ProcessValues(const ProcessValues&) = default;
ProcessValues& ProcessValues::operator=(const ProcessValues&) = default;
ProcessValues::~ProcessValues() = default;

PageValues::PageValues() = default;
PageValues::PageValues(const PageValues&) = default;
PageValues& PageValues::operator=(const PageValues&) = default;
PageValues::~PageValues() = default;

UsageRow::UsageRow() = default;
UsageRow::UsageRow(const UsageRow&) = default;
UsageRow& UsageRow::operator=(const UsageRow&) = default;
UsageRow::~UsageRow() = default;

GroupRow::GroupRow() = default;
GroupRow::GroupRow(const GroupRow&) = default;
GroupRow& GroupRow::operator=(const GroupRow&) = default;
GroupRow::~GroupRow() = default;

UsageLists::UsageLists() = default;
UsageLists::UsageLists(const UsageLists&) = default;
UsageLists& UsageLists::operator=(const UsageLists&) = default;
UsageLists::~UsageLists() = default;

HealthSnapshot::HealthSnapshot() = default;
HealthSnapshot::HealthSnapshot(const HealthSnapshot&) = default;
HealthSnapshot& HealthSnapshot::operator=(const HealthSnapshot&) = default;
HealthSnapshot::~HealthSnapshot() = default;

base::flat_map<SessionID, uint64_t> TabNetworkFromTasks(
    const std::vector<TaskValues>& tasks) {
  base::flat_map<SessionID, uint64_t> network;
  for (const TaskValues& task : tasks) {
    if (task.tab_id.is_valid()) {
      network[task.tab_id] += task.network_bytes_per_second;
    }
  }
  return network;
}

std::vector<ProcessValues> ProcessesFromTasks(
    const std::vector<TaskValues>& tasks,
    int cpu_count) {
  const double cores = std::max(cpu_count, 1);
  std::vector<ProcessValues> processes;
  base::flat_map<base::ProcessId, size_t> index_of;
  for (const TaskValues& task : tasks) {
    auto [it, is_new] = index_of.emplace(task.process_id, processes.size());
    if (is_new) {
      ProcessValues& process = processes.emplace_back();
      process.process_id = task.process_id;
      process.kind = task.kind;
    }
    ProcessValues& process = processes[it->second];
    // The process's own values: the same for each of its tasks, so taken
    // from the first that reports them.
    if (!process.cpu_percent && task.process_cpu_percent_of_core) {
      process.cpu_percent = *task.process_cpu_percent_of_core / cores;
    }
    if (!process.memory_bytes) {
      process.memory_bytes = task.process_memory_bytes;
    }
    if (!process.gpu_memory_bytes) {
      process.gpu_memory_bytes = task.process_gpu_memory_bytes;
    }
    if (!process.extension) {
      process.extension = task.extension;
    }
    // The task's own values.
    process.kind = std::min(process.kind, task.kind);
    if (task.tab_id.is_valid() &&
        !std::ranges::contains(process.tab_ids, task.tab_id)) {
      process.tab_ids.push_back(task.tab_id);
    }
    process.network_bytes_per_second += task.network_bytes_per_second;
  }
  return processes;
}

BrowserValues BrowserFromProcesses(
    const std::vector<ProcessValues>& processes) {
  BrowserValues browser;
  for (const ProcessValues& process : processes) {
    AddTo(browser.cpu_percent, process.cpu_percent);
    AddTo(browser.memory_bytes, process.memory_bytes);
    AddTo(browser.gpu_memory_bytes, process.gpu_memory_bytes);
  }
  return browser;
}

std::optional<NetworkValues> NetworkSpeed(const NetworkCounters& before,
                                          const NetworkCounters& after) {
  const base::TimeDelta elapsed = after.time - before.time;
  if (!elapsed.is_positive() || after.bytes_received < before.bytes_received ||
      after.bytes_sent < before.bytes_sent) {
    return std::nullopt;
  }
  const double seconds = elapsed.InSecondsF();
  return NetworkValues{
      .download_bytes_per_second = base::ClampRound<uint64_t>(
          (after.bytes_received - before.bytes_received) / seconds),
      .upload_bytes_per_second = base::ClampRound<uint64_t>(
          (after.bytes_sent - before.bytes_sent) / seconds)};
}

std::optional<BatteryValues> BatteryFromState(
    const std::optional<base::BatteryLevelProvider::BatteryState>& state) {
  if (!state || state->battery_count == 0) {
    return std::nullopt;
  }
  BatteryValues battery;
  battery.on_external_power = state->is_external_power_connected;
  // Both capacities are set only when there is exactly one battery.
  if (state->current_capacity && state->full_charged_capacity &&
      *state->full_charged_capacity > 0) {
    const double ratio = static_cast<double>(*state->current_capacity) /
                         static_cast<double>(*state->full_charged_capacity);
    battery.percent = std::clamp(base::ClampRound<int>(ratio * 100), 0, 100);
  }
  return battery;
}

std::optional<base::TimeDelta> TimeLeftFromStatus(bool charging,
                                                  double discharging_seconds) {
  if (charging || !std::isfinite(discharging_seconds) ||
      discharging_seconds <= 0) {
    return std::nullopt;
  }
  return base::Seconds(discharging_seconds);
}

UsageLists ListsForProfile(const HealthSnapshot& snapshot,
                           std::string_view profile_id) {
  UsageLists lists;
  // Other profiles, in the order they first appear.
  std::map<std::string, size_t> other_index;
  auto other_profile = [&](const ProfileRef& profile) -> GroupRow& {
    auto [it, is_new] =
        other_index.emplace(profile.id, lists.other_profiles.size());
    if (is_new) {
      lists.other_profiles.emplace_back().profile_name =
          profile.name.empty() ? base::UTF8ToUTF16(profile.id) : profile.name;
    }
    return lists.other_profiles[it->second];
  };

  for (const PageValues& page : snapshot.pages) {
    if (page.profile.incognito) {
      if (!lists.incognito) {
        lists.incognito.emplace();
      }
      ++lists.incognito->tabs;
      AddToGroup(*lists.incognito, page);
      continue;
    }
    if (page.profile.id != profile_id) {
      GroupRow& group = other_profile(page.profile);
      ++group.tabs;
      AddToGroup(group, page);
      continue;
    }
    UsageRow& row = lists.tabs.emplace_back();
    row.kind = UsageRow::Kind::kTab;
    row.tab_id = page.tab_id;
    row.title = page.title;
    row.cpu_percent = page.cpu_percent;
    row.memory_bytes = page.memory_bytes;
    row.sleep = page.sleep;
    row.window = page.window;
    if (const auto it = snapshot.tab_network_bytes_per_second.find(page.tab_id);
        it != snapshot.tab_network_bytes_per_second.end()) {
      row.network_bytes_per_second = it->second;
    }
  }

  // Extensions: the sum of their processes, each process counted once
  // already. Another profile's extension is counted once in its row.
  std::map<std::string, size_t> extension_index;
  base::flat_set<std::pair<std::string, std::string>> other_extensions;
  for (const ProcessValues& process : snapshot.processes) {
    if (!process.extension) {
      continue;
    }
    const ExtensionRef& extension = *process.extension;
    if (extension.profile.id != profile_id) {
      GroupRow& group = other_profile(extension.profile);
      if (other_extensions.emplace(extension.profile.id, extension.id)
              .second) {
        ++group.extensions;
      }
      AddToGroup(group, process);
      continue;
    }
    auto [it, is_new] =
        extension_index.emplace(extension.id, lists.extensions.size());
    if (is_new) {
      UsageRow& row = lists.extensions.emplace_back();
      row.kind = UsageRow::Kind::kExtension;
      row.extension_id = extension.id;
      row.title = extension.name;
    }
    UsageRow& row = lists.extensions[it->second];
    AddTo(row.cpu_percent, process.cpu_percent);
    AddTo(row.memory_bytes, process.memory_bytes);
    row.network_bytes_per_second += process.network_bytes_per_second;
  }
  return lists;
}

std::vector<UsageRow> Heaviest(const UsageLists& lists,
                               UsageOrder order,
                               size_t count) {
  std::vector<UsageRow> rows = lists.tabs;
  rows.insert(rows.end(), lists.extensions.begin(), lists.extensions.end());
  const UsageOrder other =
      order == UsageOrder::kMemory ? UsageOrder::kCpu : UsageOrder::kMemory;
  std::ranges::stable_sort(rows, [&](const UsageRow& a, const UsageRow& b) {
    const std::optional<double> a_value = OrderValue(a, order);
    const std::optional<double> b_value = OrderValue(b, order);
    if (a_value != b_value) {
      return Before(a_value, b_value);
    }
    return Before(OrderValue(a, other), OrderValue(b, other));
  });
  if (rows.size() > count) {
    rows.resize(count);
  }
  return rows;
}

SleepPreview SleepInactivePreview(const UsageLists& lists) {
  SleepPreview preview;
  for (const UsageRow& row : lists.tabs) {
    if (row.sleep != SleepState::kCanSleep) {
      continue;
    }
    ++preview.tabs;
    AddTo(preview.memory_bytes, row.memory_bytes);
  }
  return preview;
}

std::vector<PartValues> BrowserParts(const HealthSnapshot& snapshot) {
  std::vector<PartValues> parts;
  for (TaskKind kind : {TaskKind::kBrowser, TaskKind::kGpu, TaskKind::kUtility,
                        TaskKind::kOther}) {
    PartValues part;
    part.kind = kind;
    for (const ProcessValues& process : snapshot.processes) {
      if (process.kind != kind) {
        continue;
      }
      ++part.processes;
      AddTo(part.cpu_percent, process.cpu_percent);
      AddTo(part.memory_bytes, process.memory_bytes);
    }
    if (part.processes > 0) {
      parts.push_back(part);
    }
  }
  return parts;
}

base::DictValue SnapshotToValue(const HealthSnapshot& snapshot,
                                std::string_view profile_id,
                                Viewer viewer) {
  base::DictValue computer;
  const ComputerValues& c = snapshot.computer;
  if (c.cpu_percent) {
    computer.Set("cpuPercent", *c.cpu_percent);
  }
  if (c.memory_total_bytes) {
    computer.Set("memoryTotal", AsNumber(*c.memory_total_bytes));
  }
  if (c.memory_available_bytes) {
    computer.Set("memoryAvailable", AsNumber(*c.memory_available_bytes));
  }
  if (c.disk_free_bytes) {
    computer.Set("diskFree", AsNumber(*c.disk_free_bytes));
  }

  base::DictValue result;
  result.Set("computer", std::move(computer));

  if (snapshot.battery) {
    const BatteryValues& b = *snapshot.battery;
    base::DictValue battery;
    if (b.percent) {
      battery.Set("percent", *b.percent);
    }
    battery.Set("onExternalPower", b.on_external_power);
    if (b.time_left) {
      battery.Set("minutesLeft",
                  base::saturated_cast<int>(b.time_left->InMinutes()));
    }
    result.Set("battery", std::move(battery));
  }

  if (snapshot.browser) {
    const BrowserValues& b = *snapshot.browser;
    base::DictValue browser;
    if (b.cpu_percent) {
      browser.Set("cpuPercent", *b.cpu_percent);
    }
    if (b.memory_bytes) {
      browser.Set("memory", AsNumber(*b.memory_bytes));
    }
    if (b.gpu_memory_bytes) {
      browser.Set("gpuMemory", AsNumber(*b.gpu_memory_bytes));
    }
    result.Set("browser", std::move(browser));
  }

  if (snapshot.network) {
    result.Set(
        "network",
        base::DictValue()
            .Set("downloadPerSecond",
                 AsNumber(snapshot.network->download_bytes_per_second))
            .Set("uploadPerSecond",
                 AsNumber(snapshot.network->upload_bytes_per_second)));
  }

  const UsageLists lists = ListsForProfile(snapshot, profile_id);
  if (viewer == Viewer::kPanel) {
    result.Set("heaviest",
               base::DictValue()
                   .Set("memory",
                        RowsValue(Heaviest(lists, UsageOrder::kMemory)))
                   .Set("cpu", RowsValue(Heaviest(lists, UsageOrder::kCpu))));
  } else {
    result.Set("tabs", RowsValue(lists.tabs));
    result.Set("extensions", RowsValue(lists.extensions));
    base::ListValue parts;
    for (const PartValues& part : BrowserParts(snapshot)) {
      base::DictValue value;
      value.Set("kind", PartName(part.kind));
      value.Set("processes", part.processes);
      if (part.cpu_percent) {
        value.Set("cpuPercent", *part.cpu_percent);
      }
      if (part.memory_bytes) {
        value.Set("memory", AsNumber(*part.memory_bytes));
      }
      parts.Append(std::move(value));
    }
    result.Set("parts", std::move(parts));
  }
  const SleepPreview preview = SleepInactivePreview(lists);
  base::DictValue sleep_inactive;
  sleep_inactive.Set("tabs", preview.tabs);
  if (preview.memory_bytes) {
    sleep_inactive.Set("memory", AsNumber(*preview.memory_bytes));
  }
  result.Set("sleepInactive", std::move(sleep_inactive));
  if (lists.incognito) {
    result.Set("incognito", GroupValue(*lists.incognito));
  }
  base::ListValue other_profiles;
  for (const GroupRow& group : lists.other_profiles) {
    other_profiles.Append(GroupValue(group));
  }
  result.Set("otherProfiles", std::move(other_profiles));
  return result;
}

}  // namespace vietbrowser::health
