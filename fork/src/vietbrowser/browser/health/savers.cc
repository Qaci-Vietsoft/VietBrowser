#include "vietbrowser/browser/health/savers.h"

#include <utility>

#include "chrome/browser/browser_process.h"
#include "components/performance_manager/public/user_tuning/prefs.h"
#include "components/prefs/pref_service.h"

namespace vietbrowser::health {
namespace {

using performance_manager::user_tuning::BatterySaverModeManager;
using performance_manager::user_tuning::UserPerformanceTuningManager;
using performance_manager::user_tuning::prefs::BatterySaverModeState;
using performance_manager::user_tuning::prefs::kBatterySaverModeState;

}  // namespace

SaverSwitch MemorySaverSwitch() {
  SaverSwitch saver;
  if (!UserPerformanceTuningManager::HasInstance()) {
    return saver;
  }
  UserPerformanceTuningManager* manager =
      UserPerformanceTuningManager::GetInstance();
  saver.shown = true;
  saver.on = manager->IsMemorySaverModeActive();
  saver.managed = manager->IsMemorySaverModeManaged();
  return saver;
}

SaverSwitch EnergySaverSwitch() {
  SaverSwitch saver;
  if (!BatterySaverModeManager::HasInstance()) {
    return saver;
  }
  BatterySaverModeManager* manager = BatterySaverModeManager::GetInstance();
  saver.shown = manager->DeviceHasBattery();
  saver.on = manager->IsBatterySaverModeEnabled();
  saver.managed = manager->IsBatterySaverModeManaged();
  return saver;
}

bool SetMemorySaver(bool on) {
  const SaverSwitch saver = MemorySaverSwitch();
  if (!saver.shown || saver.managed) {
    return false;
  }
  UserPerformanceTuningManager::GetInstance()->SetMemorySaverModeEnabled(on);
  return true;
}

bool SetEnergySaver(bool on) {
  const SaverSwitch saver = EnergySaverSwitch();
  if (!saver.shown || saver.managed) {
    return false;
  }
  if (on == saver.on) {
    return true;
  }
  // The manager has no setter: Settings > Performance writes this Local
  // State setting, and the manager follows it.
  g_browser_process->local_state()->SetInteger(
      kBatterySaverModeState,
      static_cast<int>(on ? BatterySaverModeState::kEnabledBelowThreshold
                          : BatterySaverModeState::kDisabled));
  return true;
}

SaversObserver::SaversObserver(base::RepeatingClosure changed)
    : changed_(std::move(changed)) {
  if (UserPerformanceTuningManager::HasInstance()) {
    memory_saver_.Observe(UserPerformanceTuningManager::GetInstance());
  }
  if (BatterySaverModeManager::HasInstance()) {
    energy_saver_.Observe(BatterySaverModeManager::GetInstance());
  }
}

SaversObserver::~SaversObserver() = default;

void SaversObserver::OnMemorySaverModeChanged() {
  changed_.Run();
}

void SaversObserver::OnBatterySaverModeChanged(bool is_enabled) {
  changed_.Run();
}

void SaversObserver::OnDeviceHasBatteryChanged(bool device_has_battery) {
  changed_.Run();
}

void SaversObserver::OnBatterySaverModeManagerDestroyed() {
  energy_saver_.Reset();
}

}  // namespace vietbrowser::health
