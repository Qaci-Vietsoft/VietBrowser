// The Health Center's status from its four inputs (add-health-center,
// design D6), as a pure function: it calls no Chromium source, so that
// vietbrowser_unittests can test each input and level. health_status.h
// follows the inputs and gives the words.

#ifndef VIETBROWSER_BROWSER_HEALTH_HEALTH_LEVEL_H_
#define VIETBROWSER_BROWSER_HEALTH_HEALTH_LEVEL_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "base/memory/memory_pressure_level.h"

namespace vietbrowser::health {

// "Ổn định", "Hơi chậm" and "Đang quá tải" (design D5).
enum class HealthLevel {
  kHealthy,
  kDegraded,
  kUnhealthy,
};

// What the status line names, when the level is not healthy. On a tie, the
// first in this order (design D6).
enum class StatusCause {
  kNone,
  kMemoryPressure,  // The operating system is short of memory.
  kTabCpu,          // Tabs use much of the processor.
  kCpu,             // The processor is busy, and no tab is to blame.
  kTabMemory,       // Tabs use much memory.
  kTabNetwork,      // Tabs use much of the network.
  kDisk,            // The profiles' disk is almost full.
  kBattery,         // On battery, and the battery is nearly empty.
};

// The free space under which the disk makes the status "Hơi chậm", and
// "Đang quá tải" (design D6, [P]).
inline constexpr uint64_t kDiskDegradedBytes = uint64_t{5} << 30;
inline constexpr uint64_t kDiskUnhealthyBytes = uint64_t{1} << 30;
// The battery level at or under which, on battery, the status is
// "Đang quá tải": Chromium's Energy Saver threshold.
inline constexpr int kBatteryLowPercent = 20;

// The resources of the browser's heavy-tab check, in the order of
// PerformanceDetectionManager::ResourceType (checked in health_status.cc).
enum class HeavyTabResource {
  kMemory = 0,
  kCpu = 1,
  kNetwork = 2,
};

// The four inputs of design D6.
struct StatusInputs {
  // The heavy-tab check, for one resource.
  struct HeavyTab {
    HealthLevel level = HealthLevel::kHealthy;
    // Whether acting on tabs would help, that is, whether tabs are the
    // cause.
    bool actionable = false;
  };

  // Indexed by HeavyTabResource.
  std::array<HeavyTab, 3> heavy_tab;
  base::MemoryPressureLevel memory_pressure =
      base::MEMORY_PRESSURE_LEVEL_NONE;
  // Absent until read, or when the system cannot tell.
  std::optional<uint64_t> disk_free_bytes;
  // Absent without a battery, or when the system gives no single level.
  std::optional<int> battery_percent;
  bool on_battery = false;

  HeavyTab& heavy_tab_for(HeavyTabResource resource) {
    return heavy_tab[static_cast<size_t>(resource)];
  }
  const HeavyTab& heavy_tab_for(HeavyTabResource resource) const {
    return heavy_tab[static_cast<size_t>(resource)];
  }
};

struct StatusResult {
  HealthLevel level = HealthLevel::kHealthy;
  StatusCause cause = StatusCause::kNone;

  friend bool operator==(const StatusResult&, const StatusResult&) = default;
};

// The worst input, and the cause it names:
// - memory pressure: moderate makes "Hơi chậm", critical "Đang quá tải";
// - each resource of the heavy-tab check: its own level;
// - free disk space: under 5 GB "Hơi chậm", under 1 GB "Đang quá tải";
// - on battery: at or under 20%, "Đang quá tải".
StatusResult StatusFrom(const StatusInputs& inputs);

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_HEALTH_LEVEL_H_
