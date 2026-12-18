// The one adapter over Chromium's measurements (add-health-center, design
// D3). See metrics_source.h.

#include "vietbrowser/browser/health/metrics_source.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/byte_size.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/power_monitor/battery_state_sampler.h"
#include "base/power_monitor/power_monitor_buildflags.h"
#include "base/scoped_observation.h"
#include "base/strings/utf_string_conversions.h"
#include "base/system/sys_info.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/task_manager/providers/task.h"
#include "chrome/browser/task_manager/task_manager_interface.h"
#include "chrome/browser/task_manager/task_manager_observer.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/chrome_paths.h"
#include "components/performance_manager/public/resource_attribution/cpu_proportion_tracker.h"
#include "components/performance_manager/public/resource_attribution/page_context.h"
#include "components/performance_manager/public/resource_attribution/queries.h"
#include "components/performance_manager/public/resource_attribution/query_results.h"
#include "components/performance_manager/public/resource_attribution/resource_contexts.h"
#include "components/performance_manager/public/resource_attribution/resource_types.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/system_cpu/cpu_probe.h"
#include "components/system_cpu/cpu_sample.h"
#include "content/public/browser/network_service_instance.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/child_process_id.h"
#include "extensions/browser/process_map.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "services/network/public/mojom/network_service.mojom.h"
#include "vietbrowser/browser/health/tab_sleep.h"

#if BUILDFLAG(HAS_BATTERY_LEVEL_PROVIDER_IMPL)
#include "content/public/browser/device_service.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/device/public/mojom/battery_monitor.mojom.h"
#include "services/device/public/mojom/battery_status.mojom.h"
#include "services/device/public/mojom/device_service.mojom.h"
#endif

namespace vietbrowser::health {

namespace {

using task_manager::Task;
using task_manager::TaskId;
using task_manager::TaskIdList;
using task_manager::TaskManagerInterface;
using task_manager::TaskManagerObserver;

// What the Task Manager refreshes for us (design D3). Network usage is
// measured only while someone observes it, which matches design D4. It is
// each task's, for the rows; the browser's speed comes from the network
// service's counters
// (fork/patches/0041-health-center-network-activity.patch).
constexpr int64_t kTaskManagerValues =
    task_manager::REFRESH_TYPE_CPU | task_manager::REFRESH_TYPE_MEMORY_FOOTPRINT |
    task_manager::REFRESH_TYPE_GPU_MEMORY |
    task_manager::REFRESH_TYPE_NETWORK_USAGE;

TaskKind KindOf(Task::Type type, SessionID tab_id) {
  switch (type) {
    case Task::BROWSER:
      return TaskKind::kBrowser;
    case Task::GPU:
      return TaskKind::kGpu;
    case Task::UTILITY:
    case Task::ZYGOTE:
    case Task::SANDBOX_HELPER:
      return TaskKind::kUtility;
    case Task::EXTENSION:
      return TaskKind::kExtension;
    case Task::RENDERER:
    case Task::GUEST:
      return tab_id.is_valid() ? TaskKind::kTab : TaskKind::kOther;
    default:
      // Workers, and kinds a later Chromium adds.
      return TaskKind::kOther;
  }
}

// The profile of a tab or an extension (design D12). An incognito window's
// tabs carry their original profile's folder, and are counted, never named.
ProfileRef RefFor(Profile* profile) {
  return ProfileRef{
      .id = profile->GetOriginalProfile()->GetBaseName().AsUTF8Unsafe(),
      .name = Task::GetProfileNameFromProfile(profile),
      .incognito = profile->IsIncognitoProfile()};
}

// Each tab's window, numbered among its profile's windows in the order they
// opened, from 1, as the page's tabs table shows it.
std::map<content::WebContents*, int> WindowNumbers() {
  std::map<Profile*, int> windows;
  std::map<content::WebContents*, int> numbers;
  for (BrowserWindowInterface* window : GetAllBrowserWindowInterfaces()) {
    const int number = ++windows[window->GetProfile()];
    TabStripModel* const tabs = window->GetTabStripModel();
    for (int index = 0; tabs && index < tabs->count(); ++index) {
      numbers[tabs->GetWebContentsAt(index)] = number;
    }
  }
  return numbers;
}

int WindowOf(const std::map<content::WebContents*, int>& numbers,
             content::WebContents* contents) {
  const auto it = numbers.find(contents);
  return it == numbers.end() ? 0 : it->second;
}

// The extension the user installed that runs in a renderer process, if any.
// Chromium's own extensions, such as the PDF viewer, count as the browser.
std::optional<ExtensionRef> ExtensionOf(content::ChildProcessId process_id) {
  content::RenderProcessHost* const host =
      content::RenderProcessHost::FromID(process_id);
  if (!host) {
    return std::nullopt;
  }
  Profile* const profile =
      Profile::FromBrowserContext(host->GetBrowserContext());
  const extensions::ProcessMap* const process_map =
      extensions::ProcessMap::Get(profile);
  const extensions::Extension* const extension =
      process_map ? process_map->GetEnabledExtensionByProcessID(process_id)
                  : nullptr;
  if (!extension ||
      extensions::Manifest::IsComponentLocation(extension->location())) {
    return std::nullopt;
  }
  ProfileRef owner = RefFor(profile);
  // An extension's incognito process is still the extension of its profile.
  owner.incognito = false;
  return ExtensionRef{.id = extension->id(),
                      .name = base::UTF8ToUTF16(extension->name()),
                      .profile = std::move(owner)};
}

// Memory and disk. On a thread that may block: both read the system.
ComputerValues ReadMemoryAndDisk(const base::FilePath& user_data_dir) {
  ComputerValues values;
  // SysInfo gives 0 when it cannot tell.
  if (const uint64_t total =
          base::SysInfo::AmountOfTotalPhysicalMemory().InBytes()) {
    values.memory_total_bytes = total;
  }
  if (const uint64_t available =
          base::SysInfo::AmountOfAvailablePhysicalMemory().InBytes()) {
    values.memory_available_bytes = available;
  }
  if (!user_data_dir.empty()) {
    const std::optional<int64_t> free =
        base::SysInfo::AmountOfFreeDiskSpace(user_data_dir);
    if (free && *free >= 0) {
      values.disk_free_bytes = static_cast<uint64_t>(*free);
    }
  }
  return values;
}

class ChromiumMetricsSource : public MetricsHub::Source,
                              public TaskManagerObserver,
                              public base::BatteryStateSampler::Observer {
 public:
  ChromiumMetricsSource()
      : TaskManagerObserver(MetricsHub::kInterval, kTaskManagerValues) {}
  ChromiumMetricsSource(const ChromiumMetricsSource&) = delete;
  ChromiumMetricsSource& operator=(const ChromiumMetricsSource&) = delete;
  ~ChromiumMetricsSource() override { Stop(); }

  // MetricsHub::Source:
  void Start(TasksCallback on_tasks, BatteryCallback on_battery) override {
    on_tasks_ = std::move(on_tasks);
    on_battery_ = std::move(on_battery);
    TaskManagerInterface::GetTaskManager()->AddObserver(this);
    cpu_probe_ = system_cpu::CpuProbe::Create();
    if (cpu_probe_) {
      cpu_probe_->StartSampling();
    }
    // Absent on Linux: the battery stays absent (design D3).
    if (base::BatteryStateSampler* sampler = base::BatteryStateSampler::Get()) {
      // Sends the last state at once, if there is one.
      battery_observation_.Observe(sampler);
    }
  }

  void Stop() override {
    if (TaskManagerInterface* task_manager = observed_task_manager()) {
      // The last observer stops the Task Manager's refreshing.
      task_manager->RemoveObserver(this);
    }
    cpu_probe_.reset();
    computer_read_once_ = false;
    // Not tracking yet when the last viewer left before the first page
    // reading came back: a panel closed at once (seen on Windows).
    if (page_cpu_.IsTracking()) {
      page_cpu_.Stop();
    }
    battery_observation_.Reset();
    battery_.reset();
#if BUILDFLAG(HAS_BATTERY_LEVEL_PROVIDER_IMPL)
    battery_monitor_.reset();
    time_left_.reset();
#endif
    on_tasks_.Reset();
    on_battery_.Reset();
    weak_ptr_factory_.InvalidateWeakPtrs();
  }

  void ReadComputer(
      base::OnceCallback<void(ComputerValues values)> done) override {
    base::FilePath user_data_dir;
    base::PathService::Get(chrome::DIR_USER_DATA, &user_data_dir);
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE,
        {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
         base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
        base::BindOnce(&ReadMemoryAndDisk, user_data_dir),
        base::BindOnce(&ChromiumMetricsSource::OnMemoryAndDisk,
                       weak_ptr_factory_.GetWeakPtr(), std::move(done)));
  }

  void ReadPages(
      base::OnceCallback<void(std::vector<PageValues> pages)> done) override {
    resource_attribution::QueryBuilder()
        .AddAllContextsOfType<resource_attribution::PageContext>()
        .AddResourceType(resource_attribution::ResourceType::kCPUTime)
        .AddResourceType(resource_attribution::ResourceType::kMemorySummary)
        .QueryOnce(base::BindOnce(&ChromiumMetricsSource::OnPageResults,
                                  weak_ptr_factory_.GetWeakPtr(),
                                  std::move(done)));
  }

  void ReadNetwork(
      base::OnceCallback<void(std::optional<NetworkCounters> counters)> done)
      override {
    // A network service that restarts drops the call; the reading is then
    // absent rather than never ending.
    content::GetNetworkService()->GetNetworkActivity(
        mojo::WrapCallbackWithDefaultInvokeIfNotRun(
            base::BindOnce(&ChromiumMetricsSource::OnNetworkActivity,
                           std::move(done)),
            kNoAnswer, kNoAnswer));
  }

  int CpuCount() const override { return base::SysInfo::NumberOfProcessors(); }

  // TaskManagerObserver: CPU and memory are background calculations, so
  // this is the refresh that has them.
  void OnTasksRefreshedWithBackgroundCalculations(
      const TaskIdList& task_ids) override {
    TaskManagerInterface* const task_manager = observed_task_manager();
    if (!task_manager || !on_tasks_) {
      return;
    }
    std::vector<TaskValues> tasks;
    tasks.reserve(task_ids.size());
    // Each process looked up once.
    std::map<base::ProcessId, std::optional<ExtensionRef>> extension_of;
    for (const TaskId id : task_ids) {
      TaskValues& task = tasks.emplace_back();
      task.tab_id = task_manager->GetTabId(id);
      task.kind = KindOf(task_manager->GetType(id), task.tab_id);
      task.process_id = task_manager->GetProcessId(id);
      // An extension's service worker, background or offscreen page. A tab
      // that shows an extension's page stays a tab.
      if (!task.tab_id.is_valid() && task.kind != TaskKind::kBrowser &&
          task.kind != TaskKind::kGpu && task.kind != TaskKind::kUtility) {
        auto [it, is_new] = extension_of.try_emplace(task.process_id);
        if (is_new) {
          it->second =
              ExtensionOf(task_manager->GetChildProcessUniqueId(id));
        }
        task.extension = it->second;
        if (task.extension) {
          task.kind = TaskKind::kExtension;
        }
      }
      // NaN until the process has been sampled twice.
      const double cpu = task_manager->GetPlatformIndependentCPUUsage(id);
      if (std::isfinite(cpu)) {
        task.process_cpu_percent_of_core = cpu;
      }
      if (const std::optional<base::ByteSize> memory =
              task_manager->GetMemoryFootprintUsage(id)) {
        task.process_memory_bytes = memory->InBytes();
      }
      bool has_duplicates = false;
      if (const std::optional<base::ByteSize> gpu_memory =
              task_manager->GetGpuMemoryUsage(id, &has_duplicates)) {
        task.process_gpu_memory_bytes = gpu_memory->InBytes();
      }
      task.network_bytes_per_second =
          task_manager->GetNetworkUsage(id).InBytes();
    }
    on_tasks_.Run(std::move(tasks));
  }

  // base::BatteryStateSampler::Observer:
  void OnBatteryStateSampled(
      const std::optional<base::BatteryLevelProvider::BatteryState>&
          battery_state) override {
    battery_ = BatteryFromState(battery_state);
#if BUILDFLAG(HAS_BATTERY_LEVEL_PROVIDER_IMPL)
    if (battery_) {
      WatchTimeLeft();
      battery_->time_left = time_left_;
    } else {
      battery_monitor_.reset();
      time_left_.reset();
    }
#endif
    if (on_battery_) {
      on_battery_.Run(battery_);
    }
  }

 private:
  // No count reaches it: it would take 584 years at 1 GB/s.
  static constexpr uint64_t kNoAnswer = std::numeric_limits<uint64_t>::max();

  static void OnNetworkActivity(
      base::OnceCallback<void(std::optional<NetworkCounters> counters)> done,
      uint64_t bytes_received,
      uint64_t bytes_sent) {
    if (bytes_received == kNoAnswer) {
      std::move(done).Run(std::nullopt);
      return;
    }
    std::move(done).Run(NetworkCounters{.bytes_received = bytes_received,
                                        .bytes_sent = bytes_sent,
                                        .time = base::TimeTicks::Now()});
  }

  void OnMemoryAndDisk(base::OnceCallback<void(ComputerValues values)> done,
                       ComputerValues values) {
    // The probe took its baseline at Start; the first reading would cover
    // only the moments since.
    if (!cpu_probe_ || !computer_read_once_) {
      computer_read_once_ = true;
      std::move(done).Run(std::move(values));
      return;
    }
    cpu_probe_->RequestSample(base::BindOnce(
        &ChromiumMetricsSource::OnCpuSample, weak_ptr_factory_.GetWeakPtr(),
        std::move(done), std::move(values)));
  }

  void OnCpuSample(base::OnceCallback<void(ComputerValues values)> done,
                   ComputerValues values,
                   std::optional<system_cpu::CpuSample> sample) {
    if (sample) {
      values.cpu_percent = sample->cpu_utilization * 100;
    }
    std::move(done).Run(std::move(values));
  }

  void OnPageResults(
      base::OnceCallback<void(std::vector<PageValues> pages)> done,
      const resource_attribution::QueryResultMap& results) {
    const base::TimeTicks now = base::TimeTicks::Now();
    // The share of one core each page used since the last reading.
    std::map<resource_attribution::ResourceContext, double> cpu;
    if (page_cpu_.IsTracking()) {
      cpu = page_cpu_.StartNextInterval(now, results);
    } else {
      page_cpu_.StartFirstInterval(now, results);
    }
    const double cores = std::max(CpuCount(), 1);
    const std::map<content::WebContents*, int> windows = WindowNumbers();
    std::vector<PageValues> pages;
    for (const auto& [context, result] : results) {
      const std::optional<resource_attribution::PageContext> page =
          resource_attribution::AsOptionalContext<
              resource_attribution::PageContext>(context);
      content::WebContents* const contents =
          page ? page->GetWebContents() : nullptr;
      if (!contents) {
        continue;
      }
      // Only tabs: not the panel itself, nor an extension's page.
      const SessionID tab_id = sessions::SessionTabHelper::IdForTab(contents);
      if (!tab_id.is_valid()) {
        continue;
      }
      PageValues& values = pages.emplace_back();
      values.tab_id = tab_id;
      values.profile =
          RefFor(Profile::FromBrowserContext(contents->GetBrowserContext()));
      // An incognito tab's title is never read (design D12), and its tabs are
      // never offered to sleep (design D7).
      if (!values.profile.incognito) {
        values.title = contents->GetTitle();
        values.sleep = SleepStateOf(contents);
        values.window = WindowOf(windows, contents);
      }
      if (result.memory_summary_result) {
        values.memory_bytes =
            result.memory_summary_result->private_footprint.InBytes();
      }
      if (const auto it = cpu.find(context); it != cpu.end()) {
        values.cpu_percent = it->second * 100 / cores;
      }
    }
    // A tab asleep has no renderer, so resource attribution has no reading
    // for it; it still has its row, using nothing (design D7).
    std::set<SessionID> measured;
    for (const PageValues& page : pages) {
      measured.insert(page.tab_id);
    }
    for (content::WebContents* contents : AsleepTabs()) {
      const SessionID tab_id = sessions::SessionTabHelper::IdForTab(contents);
      if (!tab_id.is_valid() || measured.contains(tab_id)) {
        continue;
      }
      PageValues& values = pages.emplace_back();
      values.tab_id = tab_id;
      values.profile =
          RefFor(Profile::FromBrowserContext(contents->GetBrowserContext()));
      if (!values.profile.incognito) {
        values.title = contents->GetTitle();
        values.window = WindowOf(windows, contents);
      }
      values.sleep = SleepState::kAsleep;
      values.cpu_percent = 0;
      values.memory_bytes = 0;
    }
    std::move(done).Run(std::move(pages));
  }

#if BUILDFLAG(HAS_BATTERY_LEVEL_PROVIDER_IMPL)
  // The battery sampler gives no time left; the device service's battery
  // monitor, which serves the web's Battery Status API, does on Windows and
  // macOS. Asked only once the sampler has found a battery: with none, the
  // monitor reports a full, charging one.
  void WatchTimeLeft() {
    if (battery_monitor_.is_bound()) {
      return;
    }
    content::GetDeviceService().BindBatteryMonitor(
        battery_monitor_.BindNewPipeAndPassReceiver());
    QueryTimeLeft();
  }

  // The first answer comes at once, later ones when the status changes.
  void QueryTimeLeft() {
    battery_monitor_->QueryNextStatus(
        base::BindOnce(&ChromiumMetricsSource::OnBatteryStatus,
                       weak_ptr_factory_.GetWeakPtr()));
  }

  void OnBatteryStatus(device::mojom::BatteryStatusPtr status) {
    time_left_ =
        TimeLeftFromStatus(status->charging, status->discharging_time);
    if (battery_) {
      battery_->time_left = time_left_;
      if (on_battery_) {
        on_battery_.Run(battery_);
      }
    }
    if (battery_monitor_.is_bound()) {
      QueryTimeLeft();
    }
  }

  mojo::Remote<device::mojom::BatteryMonitor> battery_monitor_;
  std::optional<base::TimeDelta> time_left_;
#endif

  TasksCallback on_tasks_;
  BatteryCallback on_battery_;

  std::unique_ptr<system_cpu::CpuProbe> cpu_probe_;
  bool computer_read_once_ = false;
  resource_attribution::CPUProportionTracker page_cpu_;

  base::ScopedObservation<base::BatteryStateSampler,
                          base::BatteryStateSampler::Observer>
      battery_observation_{this};
  std::optional<BatteryValues> battery_;

  base::WeakPtrFactory<ChromiumMetricsSource> weak_ptr_factory_{this};
};

}  // namespace

std::unique_ptr<MetricsHub::Source> CreateChromiumMetricsSource() {
  return std::make_unique<ChromiumMetricsSource>();
}

MetricsHub& GetMetricsHub() {
  static base::NoDestructor<MetricsHub> hub(CreateChromiumMetricsSource());
  return *hub;
}

}  // namespace vietbrowser::health
