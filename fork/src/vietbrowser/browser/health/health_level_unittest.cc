// Tests of the Health Center's status from its four inputs
// (add-health-center, task 2.3, design D6): each input at each level, and
// the worst input named, the first in StatusCause's order on a tie.

#include "vietbrowser/browser/health/health_level.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser::health {
namespace {

constexpr uint64_t kGiB = uint64_t{1} << 30;

StatusResult Healthy() {
  return {HealthLevel::kHealthy, StatusCause::kNone};
}

// covers: health-center/status-line-in-plain-words#nothing-wrong
TEST(HealthLevelTest, NothingWrongIsHealthyWithNoCause) {
  StatusInputs inputs;
  EXPECT_EQ(StatusFrom(inputs), Healthy());

  // Every input present, each at its normal level.
  inputs.disk_free_bytes = 100 * kGiB;
  inputs.battery_percent = 80;
  inputs.on_battery = true;
  EXPECT_EQ(StatusFrom(inputs), Healthy());
}

// covers: health-center/status-line-in-plain-words#low-memory-on-the-computer
TEST(HealthLevelTest, MemoryPressure) {
  StatusInputs inputs;
  inputs.memory_pressure = base::MEMORY_PRESSURE_LEVEL_MODERATE;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kDegraded, StatusCause::kMemoryPressure}));
  inputs.memory_pressure = base::MEMORY_PRESSURE_LEVEL_CRITICAL;
  EXPECT_EQ(
      StatusFrom(inputs),
      (StatusResult{HealthLevel::kUnhealthy, StatusCause::kMemoryPressure}));
}

TEST(HealthLevelTest, HeavyTabCheck) {
  StatusInputs inputs;
  StatusInputs::HeavyTab& cpu = inputs.heavy_tab_for(HeavyTabResource::kCpu);
  cpu.level = HealthLevel::kDegraded;
  // The processor is busy, and no tab is to blame.
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kDegraded, StatusCause::kCpu}));
  cpu.actionable = true;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kDegraded, StatusCause::kTabCpu}));
  cpu.level = HealthLevel::kUnhealthy;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kUnhealthy, StatusCause::kTabCpu}));

  StatusInputs memory;
  memory.heavy_tab_for(HeavyTabResource::kMemory).level =
      HealthLevel::kUnhealthy;
  EXPECT_EQ(StatusFrom(memory),
            (StatusResult{HealthLevel::kUnhealthy, StatusCause::kTabMemory}));

  StatusInputs network;
  network.heavy_tab_for(HeavyTabResource::kNetwork).level =
      HealthLevel::kDegraded;
  EXPECT_EQ(StatusFrom(network),
            (StatusResult{HealthLevel::kDegraded, StatusCause::kTabNetwork}));
}

TEST(HealthLevelTest, FreeDiskSpace) {
  StatusInputs inputs;
  inputs.disk_free_bytes = 5 * kGiB;
  EXPECT_EQ(StatusFrom(inputs), Healthy());
  inputs.disk_free_bytes = 5 * kGiB - 1;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kDegraded, StatusCause::kDisk}));
  inputs.disk_free_bytes = 1 * kGiB;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kDegraded, StatusCause::kDisk}));
  inputs.disk_free_bytes = 1 * kGiB - 1;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kUnhealthy, StatusCause::kDisk}));
  inputs.disk_free_bytes = 0;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kUnhealthy, StatusCause::kDisk}));
  // Not read yet, or the system cannot tell.
  inputs.disk_free_bytes.reset();
  EXPECT_EQ(StatusFrom(inputs), Healthy());
}

TEST(HealthLevelTest, BatteryOnlyOnBatteryPower) {
  StatusInputs inputs;
  inputs.on_battery = true;
  inputs.battery_percent = 21;
  EXPECT_EQ(StatusFrom(inputs), Healthy());
  inputs.battery_percent = 20;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kUnhealthy, StatusCause::kBattery}));
  inputs.battery_percent = 3;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kUnhealthy, StatusCause::kBattery}));

  // Plugged in, or no single level: never a cause.
  inputs.on_battery = false;
  EXPECT_EQ(StatusFrom(inputs), Healthy());
  inputs.on_battery = true;
  inputs.battery_percent.reset();
  EXPECT_EQ(StatusFrom(inputs), Healthy());
}

TEST(HealthLevelTest, TheWorstInputIsNamed) {
  StatusInputs inputs;
  inputs.memory_pressure = base::MEMORY_PRESSURE_LEVEL_MODERATE;
  inputs.disk_free_bytes = 0;
  EXPECT_EQ(StatusFrom(inputs),
            (StatusResult{HealthLevel::kUnhealthy, StatusCause::kDisk}));
}

TEST(HealthLevelTest, OnATieTheFirstCauseIsNamed) {
  // Critical memory pressure usually comes with heavy tabs; the computer's
  // own shortage is named (spec scenario "Low memory on the computer").
  StatusInputs inputs;
  inputs.memory_pressure = base::MEMORY_PRESSURE_LEVEL_CRITICAL;
  inputs.heavy_tab_for(HeavyTabResource::kMemory).level =
      HealthLevel::kUnhealthy;
  inputs.heavy_tab_for(HeavyTabResource::kCpu).level = HealthLevel::kUnhealthy;
  EXPECT_EQ(StatusFrom(inputs).cause, StatusCause::kMemoryPressure);

  inputs.memory_pressure = base::MEMORY_PRESSURE_LEVEL_NONE;
  EXPECT_EQ(StatusFrom(inputs).cause, StatusCause::kCpu);

  StatusInputs low;
  low.disk_free_bytes = 0;
  low.on_battery = true;
  low.battery_percent = 5;
  EXPECT_EQ(StatusFrom(low).cause, StatusCause::kDisk);
}

}  // namespace
}  // namespace vietbrowser::health
