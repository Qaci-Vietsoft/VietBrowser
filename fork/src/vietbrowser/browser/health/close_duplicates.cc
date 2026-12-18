// Closing duplicate tabs, and reopening them (add-health-center, design
// D8). See close_duplicates.h.

#include "vietbrowser/browser/health/close_duplicates.h"

#include <memory>
#include <optional>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/ui/browser_live_tab_context.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/live_tab.h"
#include "components/sessions/core/live_tab_context.h"
#include "components/sessions/core/tab_restore_service.h"
#include "components/sessions/core/tab_restore_types.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "vietbrowser/browser/health/tab_sleep.h"

namespace vietbrowser::health {

namespace {

// The windows whose tabs count: `profile`'s normal windows, not incognito
// ones, apps or pop-ups.
std::vector<BrowserWindowInterface*> NormalWindowsOf(Profile* profile) {
  std::vector<BrowserWindowInterface*> windows;
  for (BrowserWindowInterface* window : GetAllBrowserWindowInterfaces()) {
    if (window->GetProfile() == profile &&
        window->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
        window->GetTabStripModel()) {
      windows.push_back(window);
    }
  }
  return windows;
}

// Records the tab-restore entry of one tab as the tab strip removes it.
class RemovalRecorder : public TabStripModelObserver {
 public:
  RemovalRecorder(TabStripModel* tabs, content::WebContents* contents)
      : contents_(contents) {
    tabs->AddObserver(this);
  }

  bool removed() const { return removed_; }
  const std::optional<SessionID>& entry() const { return entry_; }

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tabs,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override {
    if (change.type() != TabStripModelChange::kRemoved) {
      return;
    }
    for (const TabStripModelChange::RemovedTab& tab :
         change.GetRemove()->contents) {
      if (tab.contents == contents_) {
        removed_ = true;
        entry_ = tab.session_id;
      }
    }
  }

 private:
  const raw_ptr<content::WebContents> contents_;
  bool removed_ = false;
  std::optional<SessionID> entry_;
};

}  // namespace

CloseDuplicatesResult::CloseDuplicatesResult() = default;
CloseDuplicatesResult::CloseDuplicatesResult(const CloseDuplicatesResult&) =
    default;
CloseDuplicatesResult& CloseDuplicatesResult::operator=(
    const CloseDuplicatesResult&) = default;
CloseDuplicatesResult::~CloseDuplicatesResult() = default;

bool InUse(SleepState state) {
  switch (state) {
    case SleepState::kCurrentTab:
    case SleepState::kPlayingAudio:
    case SleepState::kUsingCameraOrMicrophone:
    case SleepState::kSharingScreen:
    case SleepState::kPictureInPicture:
    case SleepState::kUnsavedInput:
    case SleepState::kPdf:
    case SleepState::kConnectedToDevice:
    case SleepState::kDeveloperTools:
      return true;
    case SleepState::kCanSleep:
    case SleepState::kAsleep:
    case SleepState::kPlayedAudioRecently:
    case SleepState::kPinned:
    case SleepState::kSendsNotifications:
    case SleepState::kUpdatesInBackground:
    case SleepState::kKeptActive:
    case SleepState::kCannotSleep:
      return false;
  }
  return false;
}

std::vector<DuplicateGroup> DuplicateTabsOf(
    Profile* profile,
    BrowserWindowInterface* window_in_use) {
  std::vector<TabFacts> facts;
  for (BrowserWindowInterface* window : NormalWindowsOf(profile)) {
    TabStripModel* const tabs = window->GetTabStripModel();
    content::WebContents* const active = tabs->GetActiveWebContents();
    for (int index = 0; index < tabs->count(); ++index) {
      tabs::TabInterface* const tab = tabs->GetTabAtIndex(index);
      content::WebContents* const contents = tab->GetContents();
      TabFacts& fact = facts.emplace_back();
      fact.tab_id = sessions::SessionTabHelper::IdForTab(contents);
      fact.url = contents->GetLastCommittedURL();
      fact.pinned = tab->IsPinned();
      fact.active_in_active_window =
          window == window_in_use && contents == active;
      fact.last_active = contents->GetLastActiveTimeTicks();
      fact.in_use = InUse(SleepStateOf(contents));
    }
  }
  return FindDuplicates(facts);
}

CloseDuplicatesResult CloseDuplicateTabs(
    Profile* profile,
    BrowserWindowInterface* window_in_use) {
  CloseDuplicatesResult result;
  std::vector<SessionID> to_close;
  for (const DuplicateGroup& group : DuplicateTabsOf(profile, window_in_use)) {
    result.in_use += static_cast<int>(group.in_use.size());
    to_close.insert(to_close.end(), group.close.begin(), group.close.end());
  }
  for (const SessionID tab_id : to_close) {
    // Looked up again each time: closing a tab moves the others.
    for (BrowserWindowInterface* window : NormalWindowsOf(profile)) {
      TabStripModel* const tabs = window->GetTabStripModel();
      int index = 0;
      while (index < tabs->count() &&
             sessions::SessionTabHelper::IdForTab(
                 tabs->GetWebContentsAt(index)) != tab_id) {
        ++index;
      }
      if (index == tabs->count()) {
        continue;
      }
      RemovalRecorder removal(tabs, tabs->GetWebContentsAt(index));
      // The close button's path: the page's own steps run first, and the
      // tab goes to Recently closed.
      tabs->CloseWebContentsAt(index,
                               TabCloseTypes::CLOSE_USER_GESTURE |
                                   TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
      if (!removal.removed()) {
        ++result.waiting;
      } else {
        ++result.closed;
        if (removal.entry()) {
          result.entries.push_back(*removal.entry());
        }
      }
      break;
    }
  }
  return result;
}

int ReopenClosedTabs(Profile* profile,
                     BrowserWindowInterface* window_in_use,
                     const std::vector<SessionID>& entries) {
  sessions::TabRestoreService* const service =
      TabRestoreServiceFactory::GetForProfile(profile);
  if (!service) {
    return 0;
  }
  // The window to reopen a tab in if its own window has closed since.
  sessions::LiveTabContext* const window_in_use_context =
      window_in_use ? BrowserLiveTabContext::FindContextWithID(
                          window_in_use->GetSessionID())
                    : nullptr;
  int reopened = 0;
  for (auto id = entries.rbegin(); id != entries.rend(); ++id) {
    // The entry, if Recently closed still holds it: the user may have
    // reopened or deleted it since.
    const sessions::tab_restore::Tab* tab = nullptr;
    for (const std::unique_ptr<sessions::tab_restore::Entry>& entry :
         service->entries()) {
      if (entry->id == *id &&
          entry->type == sessions::tab_restore::Type::TAB) {
        tab = static_cast<const sessions::tab_restore::Tab*>(entry.get());
        break;
      }
    }
    if (!tab) {
      continue;
    }
    sessions::LiveTabContext* context = BrowserLiveTabContext::FindContextWithID(
        SessionID::FromSerializedValue(tab->browser_id));
    if (!context) {
      context = window_in_use_context;
    }
    if (!context) {
      continue;
    }
    // At its place, behind the tab in front. RestoreEntryById() would select
    // each tab and bring its window forward, as Ctrl+Shift+T does: that
    // takes the user away from the tab they are looking at, and closes the
    // panel they clicked Undo in.
    const int index = tab->tabstrip_index >= 0 &&
                              tab->tabstrip_index <= context->GetTabCount()
                          ? tab->tabstrip_index
                          : context->GetTabCount();
    if (context->AddRestoredTab(*tab, index, /*select=*/false,
                                /*is_restoring_group_or_window=*/false,
                                sessions::tab_restore::Type::TAB)) {
      ++reopened;
    }
    // Reopened: no longer in Recently closed.
    service->RemoveEntryById(*id);
  }
  return reopened;
}

}  // namespace vietbrowser::health
