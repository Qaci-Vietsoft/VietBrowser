// The Health Center's status line (add-health-center, design D6). See
// health_status.h.

#include "vietbrowser/browser/health/health_status.h"

#include <utility>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/path_service.h"
#include "base/system/sys_info.h"
#include "base/task/thread_pool.h"
#include "chrome/common/chrome_paths.h"
#include "ui/base/l10n/l10n_util.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/health/health_values.h"

namespace vietbrowser::health {

namespace {

using Manager = HealthStatus::Manager;

// StatusInputs::heavy_tab is indexed as the manager's resources are.
static_assert(static_cast<int>(Manager::ResourceType::kMemory) ==
              static_cast<int>(HeavyTabResource::kMemory));
static_assert(static_cast<int>(Manager::ResourceType::kCpu) ==
              static_cast<int>(HeavyTabResource::kCpu));
static_assert(static_cast<int>(Manager::ResourceType::kNetwork) ==
              static_cast<int>(HeavyTabResource::kNetwork));

HealthLevel FromManager(Manager::HealthLevel level) {
  switch (level) {
    case Manager::HealthLevel::kHealthy:
      return HealthLevel::kHealthy;
    case Manager::HealthLevel::kDegraded:
      return HealthLevel::kDegraded;
    case Manager::HealthLevel::kUnhealthy:
      return HealthLevel::kUnhealthy;
  }
  NOTREACHED();
}

// Free space on the volume that holds the profiles. On a thread that may
// block.
std::optional<uint64_t> ReadDiskFree(const base::FilePath& user_data_dir) {
  if (user_data_dir.empty()) {
    return std::nullopt;
  }
  const std::optional<int64_t> free =
      base::SysInfo::AmountOfFreeDiskSpace(user_data_dir);
  if (!free || *free < 0) {
    return std::nullopt;
  }
  return static_cast<uint64_t>(*free);
}

}  // namespace

std::u16string HealthLevelLabel(HealthLevel level) {
  switch (level) {
    case HealthLevel::kHealthy:
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_HEALTH_STATUS_HEALTHY);
    case HealthLevel::kDegraded:
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_HEALTH_STATUS_DEGRADED);
    case HealthLevel::kUnhealthy:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_HEALTH_STATUS_UNHEALTHY);
  }
  NOTREACHED();
}

std::u16string StatusCauseText(StatusCause cause) {
  switch (cause) {
    case StatusCause::kNone:
      return std::u16string();
    case StatusCause::kMemoryPressure:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_HEALTH_CAUSE_MEMORY_PRESSURE);
    case StatusCause::kTabCpu:
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_HEALTH_CAUSE_TAB_CPU);
    case StatusCause::kCpu:
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_HEALTH_CAUSE_CPU);
    case StatusCause::kTabMemory:
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_HEALTH_CAUSE_TAB_MEMORY);
    case StatusCause::kTabNetwork:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_HEALTH_CAUSE_TAB_NETWORK);
    case StatusCause::kDisk:
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_HEALTH_CAUSE_DISK);
    case StatusCause::kBattery:
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_HEALTH_CAUSE_BATTERY);
  }
  NOTREACHED();
}

// SystemStatus

// static
SystemStatus& SystemStatus::Get() {
  static base::NoDestructor<SystemStatus> status;
  return *status;
}

SystemStatus::SystemStatus() {
  // The last subscriber leaving stops the following.
  on_change_.set_removal_callback(base::BindRepeating(
      [](SystemStatus* status) {
        if (status->on_change_.empty()) {
          status->Stop();
        }
      },
      base::Unretained(this)));
}

SystemStatus::~SystemStatus() = default;

base::CallbackListSubscription SystemStatus::Subscribe(
    base::RepeatingClosure on_change) {
  const bool first = on_change_.empty();
  base::CallbackListSubscription subscription =
      on_change_.Add(std::move(on_change));
  if (first) {
    Start();
  }
  return subscription;
}

void SystemStatus::RefreshDisk() {
  if (disk_set_for_testing_ || on_change_.empty()) {
    return;
  }
  base::FilePath user_data_dir;
  base::PathService::Get(chrome::DIR_USER_DATA, &user_data_dir);
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(&ReadDiskFree, user_data_dir),
      base::BindOnce(&SystemStatus::OnDiskRead,
                     weak_ptr_factory_.GetWeakPtr()));
}

void SystemStatus::Fill(StatusInputs& inputs) const {
  inputs.memory_pressure = memory_pressure_;
  inputs.disk_free_bytes = disk_free_bytes_;
  inputs.battery_percent = battery_percent_;
  inputs.on_battery = on_battery_;
}

void SystemStatus::OnBatteryStateSampled(
    const std::optional<base::BatteryLevelProvider::BatteryState>&
        battery_state) {
  const std::optional<BatteryValues> battery = BatteryFromState(battery_state);
  const std::optional<int> percent =
      battery ? battery->percent : std::nullopt;
  const bool on_battery = battery && !battery->on_external_power;
  if (percent == battery_percent_ && on_battery == on_battery_) {
    return;
  }
  battery_percent_ = percent;
  on_battery_ = on_battery;
  Notify();
}

void SystemStatus::SetDiskFreeForTesting(std::optional<uint64_t> bytes) {
  disk_set_for_testing_ = true;
  weak_ptr_factory_.InvalidateWeakPtrs();
  OnDiskRead(bytes);
}

void SystemStatus::OnMemoryPressure(base::MemoryPressureLevel level) {
  // Repeated while the pressure lasts; only a change matters.
  if (level == memory_pressure_) {
    return;
  }
  memory_pressure_ = level;
  Notify();
}

void SystemStatus::Start() {
  registration_.emplace(
      base::MemoryPressureListenerTag::kVietBrowserHealthStatus, this);
  // The level when the registration was made.
  memory_pressure_ = memory_pressure_level();
  // Absent on Linux, where the battery stays out of the status.
  if (base::BatteryStateSampler* sampler = base::BatteryStateSampler::Get()) {
    // Sends the last state at once, if there is one.
    battery_observation_.Observe(sampler);
  }
  disk_timer_.Start(FROM_HERE, kDiskInterval,
                    base::BindRepeating(&SystemStatus::RefreshDisk,
                                        base::Unretained(this)));
  RefreshDisk();
}

void SystemStatus::Stop() {
  registration_.reset();
  battery_observation_.Reset();
  disk_timer_.Stop();
  memory_pressure_ = base::MEMORY_PRESSURE_LEVEL_NONE;
  battery_percent_.reset();
  on_battery_ = false;
  if (!disk_set_for_testing_) {
    weak_ptr_factory_.InvalidateWeakPtrs();
    disk_free_bytes_.reset();
  }
}

void SystemStatus::OnDiskRead(std::optional<uint64_t> bytes) {
  // Only crossing a threshold changes the status; the panel shows the free
  // space it measures itself (design D3).
  StatusInputs before;
  before.disk_free_bytes = disk_free_bytes_;
  StatusInputs after;
  after.disk_free_bytes = bytes;
  disk_free_bytes_ = bytes;
  if (StatusFrom(before) != StatusFrom(after)) {
    Notify();
  }
}

void SystemStatus::Notify() {
  on_change_.Notify();
}

// HealthStatus

HealthStatus::HealthStatus(base::RepeatingClosure on_change) {
  // The manager reports the current status at once, for each resource.
  if (Manager::HasInstance()) {
    Manager::GetInstance()->AddStatusObserver(Manager::ResourceTypeSet::All(),
                                              this);
    observing_ = true;
  }
  system_subscription_ = SystemStatus::Get().Subscribe(base::BindRepeating(
      &HealthStatus::OnChange, base::Unretained(this)));
  on_change_ = std::move(on_change);
}

HealthStatus::~HealthStatus() {
  if (observing_ && Manager::HasInstance()) {
    Manager::GetInstance()->RemoveStatusObserver(this);
  }
}

HealthLevel HealthStatus::level() const {
  return Result().level;
}

std::u16string HealthStatus::Cause() const {
  return StatusCauseText(Result().cause);
}

void HealthStatus::OnStatusChanged(Manager::ResourceType resource_type,
                                   Manager::HealthLevel health_level,
                                   bool actionable) {
  StatusInputs::HeavyTab& entry =
      heavy_tab_[static_cast<size_t>(resource_type)];
  entry.level = FromManager(health_level);
  entry.actionable = actionable;
  OnChange();
}

StatusResult HealthStatus::Result() const {
  StatusInputs inputs;
  inputs.heavy_tab = heavy_tab_;
  SystemStatus::Get().Fill(inputs);
  return StatusFrom(inputs);
}

void HealthStatus::OnChange() {
  if (on_change_) {
    on_change_.Run();
  }
}

}  // namespace vietbrowser::health
