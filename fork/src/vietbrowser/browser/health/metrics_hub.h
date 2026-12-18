// When the Health Center measures (add-health-center, design D4): from the
// first viewer, every 2 seconds, until the last viewer leaves. A viewer is
// the panel or the page while it is visible. Nothing is measured while there
// is none, and nothing measured is kept once the last one leaves.
//
// The measuring is behind MetricsHub::Source; metrics_source.cc has the one
// that reads Chromium, and vietbrowser_unittests uses a fake one.

#ifndef VIETBROWSER_BROWSER_HEALTH_METRICS_HUB_H_
#define VIETBROWSER_BROWSER_HEALTH_METRICS_HUB_H_

#include <memory>
#include <optional>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "vietbrowser/browser/health/health_values.h"

namespace vietbrowser::health {

class MetricsHub {
 public:
  using SnapshotCallback =
      base::RepeatingCallback<void(const HealthSnapshot& snapshot)>;

  // How often the values are refreshed (design D4).
  static constexpr base::TimeDelta kInterval = base::Seconds(2);

  // The measurements, behind one interface so that tests can fake them.
  class Source {
   public:
    using TasksCallback =
        base::RepeatingCallback<void(std::vector<TaskValues> tasks)>;
    using BatteryCallback =
        base::RepeatingCallback<void(std::optional<BatteryValues> battery)>;

    virtual ~Source() = default;

    // Starts the sources that keep their own time: the Task Manager, which
    // calls `on_tasks` every kInterval, and the battery, which calls
    // `on_battery` when its state is known and each time it changes.
    virtual void Start(TasksCallback on_tasks, BatteryCallback on_battery) = 0;
    // Stops every source. No callback given to the source runs after this.
    virtual void Stop() = 0;

    // One reading of the computer's CPU, memory and disk. The CPU is absent
    // on the first reading after Start.
    virtual void ReadComputer(
        base::OnceCallback<void(ComputerValues values)> done) = 0;
    // One reading of the pages' CPU and memory. The CPU is absent on the
    // first reading after Start.
    virtual void ReadPages(
        base::OnceCallback<void(std::vector<PageValues> pages)> done) = 0;
    // One reading of the network service's counters; absent if the service
    // does not answer.
    virtual void ReadNetwork(
        base::OnceCallback<void(std::optional<NetworkCounters> counters)>
            done) = 0;

    // The number of CPU cores, to turn the Task Manager's percent of one
    // core into a percent of the computer.
    virtual int CpuCount() const = 0;
  };

  explicit MetricsHub(std::unique_ptr<Source> source);
  MetricsHub(const MetricsHub&) = delete;
  MetricsHub& operator=(const MetricsHub&) = delete;
  ~MetricsHub();

  // Adds a viewer, which receives each snapshot. Measuring starts with the
  // first viewer and stops as soon as the last subscription is destroyed.
  [[nodiscard]] base::CallbackListSubscription Subscribe(
      SnapshotCallback callback);

  bool IsSampling() const { return sampling_; }

  // Tests: receives the snapshots without being a viewer, so it neither
  // starts nor prolongs the measuring.
  [[nodiscard]] base::CallbackListSubscription SubscribeForTesting(
      SnapshotCallback callback);

 private:
  void OnViewerRemoved();
  void Start();
  void Stop();

  void OnTasks(std::vector<TaskValues> tasks);
  void OnBattery(std::optional<BatteryValues> battery);

  // Reads the computer, the pages and the network, then publishes. One
  // round at a time.
  void Read();
  void OnComputer(ComputerValues values);
  void OnPages(std::vector<PageValues> pages);
  void OnNetwork(std::optional<NetworkCounters> counters);
  void RoundPartDone();
  void Publish();

  std::unique_ptr<Source> source_;
  base::RepeatingCallbackList<void(const HealthSnapshot&)> viewers_;
  base::RepeatingCallbackList<void(const HealthSnapshot&)> test_listeners_;

  bool sampling_ = false;
  bool reading_ = false;
  base::RepeatingClosure round_done_;
  HealthSnapshot current_;
  // The last reading, to turn the next one into a speed.
  std::optional<NetworkCounters> network_counters_;

  // Invalidated on Stop, so that a reading from before is dropped.
  base::WeakPtrFactory<MetricsHub> weak_ptr_factory_{this};
};

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_METRICS_HUB_H_
