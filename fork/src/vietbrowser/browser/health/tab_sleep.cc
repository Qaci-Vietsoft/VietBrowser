// Putting tabs to sleep (add-health-center, design D7). See tab_sleep.h.

#include "vietbrowser/browser/health/tab_sleep.h"

#include <vector>

#include "base/memory/weak_ptr.h"
#include "chrome/browser/performance_manager/policies/cannot_discard_reason.h"
#include "chrome/browser/performance_manager/policies/discard_eligibility_policy.h"
#include "chrome/browser/performance_manager/public/user_tuning/user_tuning_utils.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/resource_coordinator/lifecycle_unit_state.mojom-shared.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/performance_manager/public/graph/page_node.h"
#include "components/performance_manager/public/performance_manager.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"

namespace vietbrowser::health {

namespace {

using performance_manager::PageNode;
using performance_manager::PerformanceManager;
using performance_manager::policies::CanDiscardResult;
using performance_manager::policies::CannotDiscardReason;
using performance_manager::policies::DiscardEligibilityPolicy;

// A reason of Chromium's in the user's words. The reasons that a tab the
// user can see on the panel never has fall under "cannot sleep".
SleepState FromReason(CannotDiscardReason reason) {
  switch (reason) {
    case CannotDiscardReason::kAlreadyDiscarded:
      return SleepState::kAsleep;
    case CannotDiscardReason::kVisible:
    case CannotDiscardReason::kRecentlyVisible:
    case CannotDiscardReason::kActiveTab:
      return SleepState::kCurrentTab;
    case CannotDiscardReason::kAudible:
      return SleepState::kPlayingAudio;
    case CannotDiscardReason::kRecentlyAudible:
      return SleepState::kPlayedAudioRecently;
    case CannotDiscardReason::kCapturingVideo:
    case CannotDiscardReason::kCapturingAudio:
      return SleepState::kUsingCameraOrMicrophone;
    case CannotDiscardReason::kBeingMirrored:
    case CannotDiscardReason::kCapturingWindow:
    case CannotDiscardReason::kCapturingDisplay:
      return SleepState::kSharingScreen;
    case CannotDiscardReason::kPictureInPicture:
      return SleepState::kPictureInPicture;
    case CannotDiscardReason::kFormInteractions:
    case CannotDiscardReason::kUserEdits:
      return SleepState::kUnsavedInput;
    case CannotDiscardReason::kPdf:
      return SleepState::kPdf;
    case CannotDiscardReason::kConnectedToBluetooth:
    case CannotDiscardReason::kConnectedToUSB:
      return SleepState::kConnectedToDevice;
    case CannotDiscardReason::kPinnedTab:
      return SleepState::kPinned;
    case CannotDiscardReason::kNotificationsEnabled:
      return SleepState::kSendsNotifications;
    case CannotDiscardReason::kBackgroundActivity:
      return SleepState::kUpdatesInBackground;
    case CannotDiscardReason::kDevToolsOpen:
      return SleepState::kDeveloperTools;
    // The "always keep these sites active" setting or policy, an
    // extension, a shared Gemini view or an installed web app.
    case CannotDiscardReason::kOptedOut:
    case CannotDiscardReason::kExtensionProtected:
    case CannotDiscardReason::kGlicShared:
    case CannotDiscardReason::kWebApp:
      return SleepState::kKeptActive;
    case CannotDiscardReason::kNotATab:
    case CannotDiscardReason::kDiscardAttempted:
    case CannotDiscardReason::kNoMainFrame:
    case CannotDiscardReason::kNotWebOrInternal:
    case CannotDiscardReason::kInvalidURL:
      return SleepState::kCannotSleep;
  }
  return SleepState::kCannotSleep;
}

// The tabs of `profile`'s own windows. Handles, since putting one tab to
// sleep replaces its contents.
std::vector<tabs::TabHandle> TabsOf(Profile* profile) {
  std::vector<tabs::TabHandle> handles;
  for (BrowserWindowInterface* window : GetAllBrowserWindowInterfaces()) {
    if (window->GetProfile() != profile) {
      continue;
    }
    TabStripModel* const tabs = window->GetTabStripModel();
    if (!tabs) {
      continue;
    }
    for (int index = 0; index < tabs->count(); ++index) {
      handles.push_back(tabs->GetTabAtIndex(index)->GetHandle());
    }
  }
  return handles;
}

SleepResult Sleep(const std::vector<tabs::TabHandle>& handles) {
  SleepResult result;
  for (const tabs::TabHandle handle : handles) {
    tabs::TabInterface* const tab = handle.Get();
    if (!tab || SleepStateOf(tab->GetContents()) != SleepState::kCanSleep) {
      continue;
    }
    const base::WeakPtr<PageNode> page =
        PerformanceManager::GetPrimaryPageNodeForWebContents(
            tab->GetContents());
    if (!page) {
      continue;
    }
    const uint64_t estimate =
        performance_manager::user_tuning::GetDiscardedMemoryEstimateForPage(
            page.get())
            .InBytes();
    // The external reason is the one for a discard the user asks for; it
    // skips Chromium's rules, which SleepStateOf has just applied.
    performance_manager::user_tuning::DiscardPage(
        page.get(), ::mojom::LifecycleUnitDiscardReason::EXTERNAL,
        /*ignore_minimum_time_in_background=*/true);
    if (tab->GetContents()->WasDiscarded()) {
      ++result.tabs;
      result.memory_bytes += estimate;
    }
  }
  return result;
}

}  // namespace

bool IsAsleep(content::WebContents* contents) {
  return contents->WasDiscarded() ||
         (contents->GetController().NeedsReload() && !contents->IsCrashed());
}

std::vector<content::WebContents*> AsleepTabs() {
  std::vector<content::WebContents*> asleep;
  for (BrowserWindowInterface* window : GetAllBrowserWindowInterfaces()) {
    TabStripModel* const tabs = window->GetTabStripModel();
    if (!tabs) {
      continue;
    }
    for (int index = 0; index < tabs->count(); ++index) {
      content::WebContents* const contents = tabs->GetWebContentsAt(index);
      if (contents && IsAsleep(contents)) {
        asleep.push_back(contents);
      }
    }
  }
  return asleep;
}

SleepState SleepStateOf(content::WebContents* contents) {
  if (!contents) {
    return SleepState::kCannotSleep;
  }
  if (IsAsleep(contents)) {
    return SleepState::kAsleep;
  }
  if (!PerformanceManager::IsAvailable()) {
    return SleepState::kCannotSleep;
  }
  const base::WeakPtr<PageNode> page =
      PerformanceManager::GetPrimaryPageNodeForWebContents(contents);
  const DiscardEligibilityPolicy* const policy =
      DiscardEligibilityPolicy::GetFromGraph(PerformanceManager::GetGraph());
  if (!page || !policy) {
    return SleepState::kCannotSleep;
  }
  // Memory Saver's rules: they also keep the tabs that send notifications
  // or change their title in the background.
  std::vector<CannotDiscardReason> reasons;
  if (policy->CanDiscard(page.get(),
                         DiscardEligibilityPolicy::DiscardReason::PROACTIVE,
                         /*ignore_recent_visibility=*/true,
                         &reasons) == CanDiscardResult::kEligible) {
    return SleepState::kCanSleep;
  }
  return reasons.empty() ? SleepState::kCannotSleep : FromReason(reasons[0]);
}

SleepResult SleepTab(Profile* profile, SessionID tab_id) {
  for (const tabs::TabHandle handle : TabsOf(profile)) {
    tabs::TabInterface* const tab = handle.Get();
    if (tab &&
        sessions::SessionTabHelper::IdForTab(tab->GetContents()) == tab_id) {
      return Sleep({handle});
    }
  }
  return SleepResult();
}

SleepResult SleepInactiveTabs(Profile* profile) {
  return Sleep(TabsOf(profile));
}

}  // namespace vietbrowser::health
