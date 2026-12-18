// The Health Center's status line and the toolbar button's alert mark
// (add-health-center, design D6): the worst of four inputs.
// - StatusFrom, in health_level.h, turns the inputs into a level and a
//   cause;
// - SystemStatus follows the three inputs that are the computer's: the
//   operating system's memory pressure, the free space on the disk that
//   holds the profiles, and the battery.
// - HealthStatus adds the browser's heavy-tab check, and tells its owner
//   when the status may have changed.

#ifndef VIETBROWSER_BROWSER_HEALTH_HEALTH_STATUS_H_
#define VIETBROWSER_BROWSER_HEALTH_HEALTH_STATUS_H_

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/memory_pressure_level.h"
#include "base/memory/memory_pressure_listener.h"
#include "base/memory/weak_ptr.h"
#include "base/power_monitor/battery_level_provider.h"
#include "base/power_monitor/battery_state_sampler.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/performance_manager/public/user_tuning/performance_detection_manager.h"
#include "vietbrowser/browser/health/health_level.h"

namespace vietbrowser::health {

// The status line's words for `level`.
std::u16string HealthLevelLabel(HealthLevel level);

// The cause's words, such as "Máy đang thiếu bộ nhớ"; empty for kNone.
std::u16string StatusCauseText(StatusCause cause);

// The computer's inputs, shared by every window, followed while anyone
// subscribes: the memory pressure and the battery as Chromium reports them,
// and the free disk space, which has no event: it is read on a background
// thread when the first subscriber comes, every 5 minutes [P], and when the
// panel opens.
class SystemStatus : public base::MemoryPressureListener,
                     public base::BatteryStateSampler::Observer {
 public:
  static constexpr base::TimeDelta kDiskInterval = base::Minutes(5);

  static SystemStatus& Get();

  SystemStatus();
  SystemStatus(const SystemStatus&) = delete;
  SystemStatus& operator=(const SystemStatus&) = delete;
  ~SystemStatus() override;

  // `on_change` runs after each change of an input.
  [[nodiscard]] base::CallbackListSubscription Subscribe(
      base::RepeatingClosure on_change);

  // Reads the free disk space now.
  void RefreshDisk();

  // Copies the computer's inputs into `inputs`.
  void Fill(StatusInputs& inputs) const;

  // base::BatteryStateSampler::Observer:
  void OnBatteryStateSampled(
      const std::optional<base::BatteryLevelProvider::BatteryState>&
          battery_state) override;

  // Tests set the free space; it is then no longer read.
  void SetDiskFreeForTesting(std::optional<uint64_t> bytes);

 private:
  // base::MemoryPressureListener:
  void OnMemoryPressure(base::MemoryPressureLevel level) override;

  void Start();
  void Stop();
  void OnDiskRead(std::optional<uint64_t> bytes);
  void Notify();

  base::RepeatingClosureList on_change_;
  std::optional<base::MemoryPressureListenerRegistration> registration_;
  base::ScopedObservation<base::BatteryStateSampler,
                          base::BatteryStateSampler::Observer>
      battery_observation_{this};
  base::RepeatingTimer disk_timer_;

  base::MemoryPressureLevel memory_pressure_ = base::MEMORY_PRESSURE_LEVEL_NONE;
  std::optional<uint64_t> disk_free_bytes_;
  bool disk_set_for_testing_ = false;
  std::optional<int> battery_percent_;
  bool on_battery_ = false;

  base::WeakPtrFactory<SystemStatus> weak_ptr_factory_{this};
};

// The status of one panel or toolbar button: the browser's heavy-tab check,
// PerformanceDetectionManager, for CPU, memory and network, with the
// computer's inputs from SystemStatus.
class HealthStatus : public performance_manager::user_tuning::
                         PerformanceDetectionManager::StatusObserver {
 public:
  using Manager = performance_manager::user_tuning::PerformanceDetectionManager;

  // `on_change` runs after each change, never during construction.
  explicit HealthStatus(base::RepeatingClosure on_change);
  HealthStatus(const HealthStatus&) = delete;
  HealthStatus& operator=(const HealthStatus&) = delete;
  ~HealthStatus() override;

  // The worst level of the four inputs.
  HealthLevel level() const;

  // The main cause in words, for example "Một tab đang dùng nhiều CPU";
  // empty when the level is healthy.
  std::u16string Cause() const;

  // Manager::StatusObserver:
  void OnStatusChanged(Manager::ResourceType resource_type,
                       Manager::HealthLevel health_level,
                       bool actionable) override;

 private:
  StatusResult Result() const;
  void OnChange();

  // The heavy-tab check's part of the inputs; SystemStatus gives the rest.
  std::array<StatusInputs::HeavyTab, 3> heavy_tab_;
  base::RepeatingClosure on_change_;
  bool observing_ = false;
  base::CallbackListSubscription system_subscription_;
};

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_HEALTH_STATUS_H_
