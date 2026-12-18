// The Memory Saver and Energy Saver switches (add-health-center, design
// D10): the same Local State settings as Settings > Performance, read and
// written through Chromium's two managers, so both always agree.

#ifndef VIETBROWSER_BROWSER_HEALTH_SAVERS_H_
#define VIETBROWSER_BROWSER_HEALTH_SAVERS_H_

#include "base/functional/callback.h"
#include "base/scoped_observation.h"
#include "chrome/browser/performance_manager/public/user_tuning/battery_saver_mode_manager.h"
#include "chrome/browser/performance_manager/public/user_tuning/user_performance_tuning_manager.h"

namespace vietbrowser::health {

struct SaverSwitch {
  // Whether the panel shows it: Energy Saver only on a computer with a
  // battery.
  bool shown = false;
  bool on = false;
  // Set by an administrator's policy: shown read-only.
  bool managed = false;
};

SaverSwitch MemorySaverSwitch();
SaverSwitch EnergySaverSwitch();

// Turns Memory Saver on or off. Its level stays Chromium's default,
// Balanced. Returns false, and changes nothing, when a policy sets it.
bool SetMemorySaver(bool on);

// Turns Energy Saver on, at Chromium's default of 20% battery, or off.
// Turning it on keeps "on whenever unplugged" if Settings has it. Returns
// false, and changes nothing, when a policy sets it or the computer has no
// battery.
bool SetEnergySaver(bool on);

// Calls `changed` when either switch changes, from the panel, Settings or a
// policy, and when it becomes known whether the computer has a battery.
class SaversObserver
    : public performance_manager::user_tuning::UserPerformanceTuningManager::
          Observer,
      public performance_manager::user_tuning::BatterySaverModeManager::
          Observer {
 public:
  explicit SaversObserver(base::RepeatingClosure changed);
  SaversObserver(const SaversObserver&) = delete;
  SaversObserver& operator=(const SaversObserver&) = delete;
  ~SaversObserver() override;

 private:
  // UserPerformanceTuningManager::Observer:
  void OnMemorySaverModeChanged() override;

  // BatterySaverModeManager::Observer:
  void OnBatterySaverModeChanged(bool is_enabled) override;
  void OnDeviceHasBatteryChanged(bool device_has_battery) override;
  void OnBatterySaverModeManagerDestroyed() override;

  base::RepeatingClosure changed_;
  base::ScopedObservation<
      performance_manager::user_tuning::UserPerformanceTuningManager,
      performance_manager::user_tuning::UserPerformanceTuningManager::Observer>
      memory_saver_{this};
  base::ScopedObservation<
      performance_manager::user_tuning::BatterySaverModeManager,
      performance_manager::user_tuning::BatterySaverModeManager::Observer>
      energy_saver_{this};
};

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_SAVERS_H_
