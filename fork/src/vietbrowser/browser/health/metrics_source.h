// The one adapter over Chromium's measurements (add-health-center, design
// D3). Every Chromium API the Health Center measures with is called here
// and nowhere else, so that a rebase that changes them touches this file:
// - the Task Manager: each process, the browser's CPU, memory and graphics
//   memory, and each task's network use;
// - the network service's counters of bytes received and sent
//   (fork/patches/0041-health-center-network-activity.patch): the browser's
//   current network speed;
// - resource attribution: each page's CPU and memory;
// - CpuProbe: the computer's CPU;
// - SysInfo: the computer's memory, and free space on the disk that holds
//   the profiles;
// - the battery sampler, and on Windows and macOS the device service's
//   battery monitor for the time left.

#ifndef VIETBROWSER_BROWSER_HEALTH_METRICS_SOURCE_H_
#define VIETBROWSER_BROWSER_HEALTH_METRICS_SOURCE_H_

#include <memory>

#include "vietbrowser/browser/health/metrics_hub.h"

namespace vietbrowser::health {

// The source that reads Chromium. Use on the UI thread.
std::unique_ptr<MetricsHub::Source> CreateChromiumMetricsSource();

// The browser's one hub, reading Chromium. Created on first use; it measures
// only while the panel or the page is visible.
MetricsHub& GetMetricsHub();

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_METRICS_SOURCE_H_
