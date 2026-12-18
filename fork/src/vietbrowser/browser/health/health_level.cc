// The Health Center's status from its four inputs (add-health-center,
// design D6). See health_level.h.

#include "vietbrowser/browser/health/health_level.h"

namespace vietbrowser::health {

namespace {

HealthLevel PressureLevel(base::MemoryPressureLevel level) {
  switch (level) {
    case base::MEMORY_PRESSURE_LEVEL_NONE:
      return HealthLevel::kHealthy;
    case base::MEMORY_PRESSURE_LEVEL_MODERATE:
      return HealthLevel::kDegraded;
    case base::MEMORY_PRESSURE_LEVEL_CRITICAL:
      return HealthLevel::kUnhealthy;
  }
  return HealthLevel::kHealthy;
}

HealthLevel DiskLevel(const std::optional<uint64_t>& free_bytes) {
  if (!free_bytes) {
    return HealthLevel::kHealthy;
  }
  if (*free_bytes < kDiskUnhealthyBytes) {
    return HealthLevel::kUnhealthy;
  }
  if (*free_bytes < kDiskDegradedBytes) {
    return HealthLevel::kDegraded;
  }
  return HealthLevel::kHealthy;
}

HealthLevel BatteryLevel(const StatusInputs& inputs) {
  return inputs.on_battery && inputs.battery_percent &&
                 *inputs.battery_percent <= kBatteryLowPercent
             ? HealthLevel::kUnhealthy
             : HealthLevel::kHealthy;
}

}  // namespace

StatusResult StatusFrom(const StatusInputs& inputs) {
  const StatusInputs::HeavyTab& cpu =
      inputs.heavy_tab_for(HeavyTabResource::kCpu);
  // In the order of StatusCause: the first of the worst is named.
  const StatusResult candidates[] = {
      {PressureLevel(inputs.memory_pressure), StatusCause::kMemoryPressure},
      {cpu.level, cpu.actionable ? StatusCause::kTabCpu : StatusCause::kCpu},
      {inputs.heavy_tab_for(HeavyTabResource::kMemory).level,
       StatusCause::kTabMemory},
      {inputs.heavy_tab_for(HeavyTabResource::kNetwork).level,
       StatusCause::kTabNetwork},
      {DiskLevel(inputs.disk_free_bytes), StatusCause::kDisk},
      {BatteryLevel(inputs), StatusCause::kBattery},
  };
  StatusResult worst;
  for (const StatusResult& candidate : candidates) {
    if (candidate.level > worst.level) {
      worst = candidate;
    }
  }
  return worst;
}

}  // namespace vietbrowser::health
