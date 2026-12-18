// When the Health Center measures (add-health-center, design D4). See
// metrics_hub.h.

#include "vietbrowser/browser/health/metrics_hub.h"

#include <utility>

#include "base/barrier_closure.h"
#include "base/functional/bind.h"

namespace vietbrowser::health {

MetricsHub::MetricsHub(std::unique_ptr<Source> source)
    : source_(std::move(source)) {
  viewers_.set_removal_callback(base::BindRepeating(
      &MetricsHub::OnViewerRemoved, base::Unretained(this)));
}

MetricsHub::~MetricsHub() {
  if (sampling_) {
    Stop();
  }
}

base::CallbackListSubscription MetricsHub::Subscribe(
    SnapshotCallback callback) {
  base::CallbackListSubscription subscription =
      viewers_.Add(std::move(callback));
  if (!sampling_) {
    Start();
  }
  return subscription;
}

base::CallbackListSubscription MetricsHub::SubscribeForTesting(
    SnapshotCallback callback) {
  return test_listeners_.Add(std::move(callback));
}

void MetricsHub::OnViewerRemoved() {
  if (sampling_ && viewers_.empty()) {
    Stop();
  }
}

void MetricsHub::Start() {
  sampling_ = true;
  source_->Start(base::BindRepeating(&MetricsHub::OnTasks,
                                     weak_ptr_factory_.GetWeakPtr()),
                 base::BindRepeating(&MetricsHub::OnBattery,
                                     weak_ptr_factory_.GetWeakPtr()));
  // The first values come at once: memory, disk and battery. The CPU, the
  // network speed and the browser's values follow with the Task Manager's
  // first refresh.
  Read();
}

void MetricsHub::Stop() {
  source_->Stop();
  weak_ptr_factory_.InvalidateWeakPtrs();
  sampling_ = false;
  reading_ = false;
  round_done_.Reset();
  // Nothing measured is kept (spec resource-monitoring, "Nothing kept,
  // nothing sent").
  current_ = HealthSnapshot();
  network_counters_.reset();
}

void MetricsHub::OnTasks(std::vector<TaskValues> tasks) {
  current_.processes = ProcessesFromTasks(tasks, source_->CpuCount());
  current_.browser = BrowserFromProcesses(current_.processes);
  current_.tab_network_bytes_per_second = TabNetworkFromTasks(tasks);
  Read();
}

void MetricsHub::OnBattery(std::optional<BatteryValues> battery) {
  // Shown with the next snapshot.
  current_.battery = std::move(battery);
}

void MetricsHub::Read() {
  if (reading_) {
    // The round under way publishes the newest values.
    return;
  }
  reading_ = true;
  round_done_ = base::BarrierClosure(
      3, base::BindOnce(&MetricsHub::Publish, weak_ptr_factory_.GetWeakPtr()));
  source_->ReadComputer(
      base::BindOnce(&MetricsHub::OnComputer, weak_ptr_factory_.GetWeakPtr()));
  source_->ReadPages(
      base::BindOnce(&MetricsHub::OnPages, weak_ptr_factory_.GetWeakPtr()));
  source_->ReadNetwork(
      base::BindOnce(&MetricsHub::OnNetwork, weak_ptr_factory_.GetWeakPtr()));
}

void MetricsHub::OnComputer(ComputerValues values) {
  current_.computer = std::move(values);
  RoundPartDone();
}

void MetricsHub::OnPages(std::vector<PageValues> pages) {
  current_.pages = std::move(pages);
  RoundPartDone();
}

void MetricsHub::OnNetwork(std::optional<NetworkCounters> counters) {
  current_.network = network_counters_ && counters
                         ? NetworkSpeed(*network_counters_, *counters)
                         : std::nullopt;
  network_counters_ = counters;
  RoundPartDone();
}

void MetricsHub::RoundPartDone() {
  // A copy: publishing may stop the measuring, which resets `round_done_`.
  base::RepeatingClosure done = round_done_;
  done.Run();
}

void MetricsHub::Publish() {
  reading_ = false;
  // A viewer may leave while it is notified, which stops the measuring and
  // clears `current_`: notify with a copy.
  const HealthSnapshot snapshot = current_;
  viewers_.Notify(snapshot);
  test_listeners_.Notify(snapshot);
}

}  // namespace vietbrowser::health
