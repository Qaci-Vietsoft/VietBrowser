// Duplicate tabs (add-health-center, design D8). See duplicate_tabs.h.

#include "vietbrowser/browser/health/duplicate_tabs.h"

#include <cstddef>
#include <map>
#include <string>
#include <utility>

#include "url/url_constants.h"

namespace vietbrowser::health {

namespace {

// Whether `a` stays rather than `b`, in the order of design D8.
bool StaysRather(const TabFacts& a, const TabFacts& b) {
  if (a.active_in_active_window != b.active_in_active_window) {
    return a.active_in_active_window;
  }
  if (a.pinned != b.pinned) {
    return a.pinned;
  }
  return a.last_active > b.last_active;
}

}  // namespace

TabFacts::TabFacts() = default;
TabFacts::TabFacts(const TabFacts&) = default;
TabFacts& TabFacts::operator=(const TabFacts&) = default;
TabFacts::~TabFacts() = default;

DuplicateGroup::DuplicateGroup() = default;
DuplicateGroup::DuplicateGroup(const DuplicateGroup&) = default;
DuplicateGroup& DuplicateGroup::operator=(const DuplicateGroup&) = default;
DuplicateGroup::~DuplicateGroup() = default;

bool CanBeDuplicate(const GURL& url) {
  return url.is_valid() &&
         (url.SchemeIsHTTPOrHTTPS() || url.SchemeIs(url::kFileScheme));
}

std::vector<DuplicateGroup> FindDuplicates(const std::vector<TabFacts>& tabs) {
  // The tabs of each address, in the order the addresses first come. The
  // address is compared whole, as the browser has it, "#" part included.
  std::map<std::string, size_t> group_of;
  std::vector<std::vector<const TabFacts*>> same_page;
  for (const TabFacts& tab : tabs) {
    if (!CanBeDuplicate(tab.url)) {
      continue;
    }
    auto [it, is_new] = group_of.emplace(tab.url.spec(), same_page.size());
    if (is_new) {
      same_page.emplace_back();
    }
    same_page[it->second].push_back(&tab);
  }

  std::vector<DuplicateGroup> groups;
  for (const std::vector<const TabFacts*>& page : same_page) {
    if (page.size() < 2) {
      continue;
    }
    const TabFacts* keep = page[0];
    for (const TabFacts* tab : page) {
      if (StaysRather(*tab, *keep)) {
        keep = tab;
      }
    }
    DuplicateGroup group;
    group.keep = keep->tab_id;
    for (const TabFacts* tab : page) {
      if (tab == keep || tab->pinned) {
        continue;
      }
      (tab->in_use ? group.in_use : group.close).push_back(tab->tab_id);
    }
    if (!group.close.empty() || !group.in_use.empty()) {
      groups.push_back(std::move(group));
    }
  }
  return groups;
}

int TabsToClose(const std::vector<DuplicateGroup>& groups) {
  int count = 0;
  for (const DuplicateGroup& group : groups) {
    count += static_cast<int>(group.close.size());
  }
  return count;
}

int TabsInUse(const std::vector<DuplicateGroup>& groups) {
  int count = 0;
  for (const DuplicateGroup& group : groups) {
    count += static_cast<int>(group.in_use.size());
  }
  return count;
}

}  // namespace vietbrowser::health
