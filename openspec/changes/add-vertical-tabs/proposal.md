# Proposal: Add Vertical Tabs

## Why

People who keep many tabs open cannot read their titles in a horizontal tab strip: past roughly 15 tabs, titles shrink to icons. Edge offers vertical tabs for this, and the feature comparison for VietBrowser (2026-12-09) listed it as "not planned" only because it was missing from the capability map. The owner has now asked for it in milestone M3, alongside the other tab work (`add-tab-productivity`, `add-tab-lifecycle-policy`).

## What Changes

- A **tab layout setting** with two values: horizontal (today's tab strip, still the default) and vertical. The user can switch it from the browser menu, from a button on the tab panel, or on the settings page. The switch takes effect at once in every window, without a restart.
- A **vertical tab panel** on the left side of each window, beside the toolbar and the web content. It shows the same tabs in the same order as the horizontal strip, and supports the same actions: activate, close, reorder, open a new tab, and show loading, crash and blocked-popup state.
- **Expanded and collapsed panel**: when expanded, the panel shows favicons and titles and can be resized by dragging its edge. When collapsed, it shows favicons only, and each tab still has an accessible name and a tooltip. The width and the collapsed state are remembered.
- **Layout rules**: web content never sits under the panel. The panel collapses automatically when the window is too narrow, hides in fullscreen, and returns when fullscreen ends.
- **Switching keeps state**: tabs, the active tab, unsubmitted omnibox text and loaded pages survive a layout switch. No page is reloaded.
- **Keyboard and assistive technology**: the panel is a vertical tab list. Up and Down move between tabs, and Ctrl+Shift+Up and Ctrl+Shift+Down move a tab. F6 includes the panel in its focus cycle, and every new string is translated into Vietnamese and English.
- **Product documents**: the capability map and the roadmap gain a vertical-tabs row (P1, M3).

Out of scope: tab groups (`add-tab-groups`, P2); pinned tabs, tab search and the command palette (`add-tab-productivity`); a panel that expands over the page on hover; a panel on the right side; a separate layout per window; and a default keyboard shortcut for switching layouts.

## Capabilities

### New Capabilities

- `vertical-tabs`: The vertical tab panel as an alternative presentation of a window's tabs: the layout setting, the panel's expanded and collapsed states and its width, layout and fullscreen rules, keyboard and assistive-technology behavior, and keeping state when the layout switches.

### Modified Capabilities

None. The capabilities this change builds on (`tab-management`, `browser-shell`, `browser-settings`, `accessibility`, `localization`) are introduced by `establish-vietbrowser-foundation` and are not yet in `openspec/specs/`. This change adds no requirement to them and changes none of theirs. Their rules still apply in the vertical layout: content never covers the chrome, the tab model and its commands stay the same, settings are typed and validated, and the chrome stays keyboard-operable and accessible.

## Impact

- **Depends on** `establish-vietbrowser-foundation`: the tab strip, the `layout.setContentInsets` command, the settings framework and settings page, and Linux content hosting (task 5.6). Apply this change after those tasks land.
- **Frontend** (`ui/src/chrome/`): a vertical tab panel that shares the tab strip's reorder, keyboard and drag logic; a chrome layout that reports the panel's width as the left content inset; a menu item; a settings-page control; and new Vietnamese and English strings.
- **Core** (`vb-core` settings schema and its TypeScript mirror): three new settings (`tabs.layout`, `tabs.verticalCollapsed`, `tabs.verticalWidth`). No protocol change: `layout.setContentInsets` already carries a `left` inset, and the tab commands and events are unchanged.
- **Engine adapters**: no change. Both adapters already size the content area from the reported insets (foundation design D2).
- **Tests**: UI tests on the mock protocol (L2), Linux end-to-end tests in the built app (L4-linux), and accessibility checks in both layouts. Windows verification is deferred with the other Windows gates and is never reported as passed.
- **Documents**: `docs/product/capability-map.md`, `docs/product/roadmap.md`, `docs/quality/traceability.md`.
