# Design: Add Vertical Tabs

Labels as in the foundation design: **[V]** verified by inspecting the repository or current documentation (2026-12-09); **[K]** documented or expected behavior, confirmed by a test in this change; **[A]** assumption.

## Context

- Requirements: `specs/vertical-tabs/spec.md`. Motivation: proposal.md, Why.
- The chrome UI is one full-size Svelte webview per window (`ui/src/chrome/App.svelte`). Its header holds the horizontal `TabStrip.svelte` and the toolbar. The header reports its height through `layout.setContentInsets`, and today it always sends `left: 0` [V].
- `ContentInsets` already has `top`, `right`, `bottom` and `left` fields. Each is validated to lie between 0 and `MAX_INSET`, and the core sizes the content rectangle from them [V] (`crates/vb-protocol/src/command.rs`, foundation design D2).
- Web content is a native engine view stacked **above** the chrome webview: a child HWND on Windows, and a GTK overlay child on Linux. Anything the chrome webview draws inside the content rectangle is hidden behind the page. Popovers and menus therefore render in overlay views above the content (D2) [V] (`Popover.svelte` comment; Linux overlay glue is foundation task 5.6, still in progress).
- `TabStrip.svelte` already implements the ARIA tab pattern: roving tabindex, arrow, Home and End keys, Enter, Space and Delete, Ctrl+Shift+Left and Right moves with a live-region announcement, and pointer drag-to-reorder that never activates [V].
- Settings are declared in one Rust schema (`crates/vb-core/src/settings.rs`) with key, section, kind, default and validation. A TypeScript mirror (`ui/src/lib/mock/settings-schema.ts`) is checked by a drift test. Settings unknown to an older version are preserved and ignored [V].

## Goals / Non-Goals

**Goals:**
- Vertical tabs as a presentation change only: no new tab model, protocol command or engine behavior.
- One implementation of tab keyboard, drag and announcement logic, shared by both layouts.
- Engine-dependent behavior (content placement, overlays above content) verified in the built Linux app, not only on the mock protocol.

**Non-Goals:**
- Changing any foundation requirement or protocol message.
- Hover-to-expand over the page. It would need an overlay view the size of the panel above the content, and is out of scope (proposal).
- Pinned-tab and tab-group sections in the panel. Those changes add their own sections (VD9).

## Decisions

### VD1. Presentation only: the tab model and protocol are unchanged

The panel renders the same `ChromeState.tabs` list and calls the same `tab.activate`, `tab.close`, `tab.move` and `tab.create` commands as the strip. The layout is a chrome-side view of that state.

- **Why:** the spec's "same tabs, same order" and "switch keeps state" requirements then hold by construction. No core or adapter change means no new engine evidence is needed beyond content placement.
- **Alternative:** a per-layout tab order or a separate panel model. Rejected: two orders would diverge, and switching would have to reconcile them.

### VD2. Shared tab-list logic, two thin layouts

The orientation-independent parts of `TabStrip.svelte` move into a shared module: focus tracking, roving tabindex, close-and-refocus, keyboard moves with announcements, and drag state. The module is parameterized by orientation, which decides the key mapping (Left and Right versus Up and Down), the drag axis, and `aria-orientation`. `TabStrip.svelte` (horizontal) and a new `TabPanel.svelte` (vertical) render their own markup on top of it.

- **Why:** the keyboard and drag rules are the accessibility contract. Duplicating them would let the two layouts drift, and the existing tab-strip tests then cover both.
- **Alternatives:** a copied component (rejected: drift); one component turned vertical with CSS (rejected: the strip lives inside the header, while the panel is its own column with its own header controls, scroll container and resize edge, so the DOM and landmarks differ).

### VD3. Window layout and content insets

```
+--------------------------------------------------+
| toolbar (full width: nav, omnibox, menu)         |
+-----------+--------------------------------------+
| tab panel | web content (native engine view)     |
| (chrome)  |                                      |
|  [+ new]  |                                      |
+-----------+--------------------------------------+
```

- The toolbar keeps the full width at the top. The panel is a column below it on the left, and the content fills the rest.
- The chrome reports `top` = toolbar bottom and `left` = panel right edge, in CSS pixels at the current `scale`. It uses the same `ResizeObserver` and DPI handling that already report `top`, now also observing the panel.
- In fullscreen both insets are 0, extending today's `top` rule.
- **Why:** no protocol or adapter change, because `left` already exists and is validated, and both adapters already size the content from the insets. The omnibox keeps its full width. The header's height is the same in both layouts, so the content's top edge does not move on a switch.
- **Alternative:** a full-height panel with the toolbar to its right. Rejected: it shortens the omnibox and changes the header in both layouts for no requirement.

### VD4. Anything that crosses into the content rectangle is an overlay

- **Tooltips:** collapsed-tab tooltips extend to the right of the panel, into the content rectangle, where the chrome webview cannot be seen. They are rendered through the same overlay mechanism as popovers and menus (D2). Native `title` tooltips are not relied on: whether the engine draws them above a sibling native view is unverified on both platforms [K].
- **Drag feedback:** drag reorder stays inside the panel, so it needs no overlay.
- **Resizing:** while the user drags the edge, a guide line is drawn inside the panel, and the width is applied (new insets) on pointer release. This avoids resizing the native content view on every pointer move.
- **Why:** the content view sits above the chrome webview, so this is the only way such UI stays visible (spec: content never covers the panel; overlay UI above content).
- **Alternative:** shrinking the content while a tooltip is open. Rejected: the page would jump.

### VD5. Three settings, global to all windows

| Key | Kind | Default | Validation | Section |
|---|---|---|---|---|
| `tabs.layout` | enum | `horizontal` | `horizontal` or `vertical` | `appearance` (new) |
| `tabs.verticalCollapsed` | boolean | `false` | - | `appearance` |
| `tabs.verticalWidth` | integer (CSS px) | `240` | 180 to 480 | `appearance` |

- No restart is needed and none of these is security-sensitive.
- Values reach windows through the existing `settings.changed` event, so every window switches at once.
- The half-window limit and the narrow-window collapse are applied at display time and never stored (VD6).
- The width is written once per completed drag, and once after keyboard steps settle (debounced), not on every step.
- **Why global:** this matches the spec, keeps one source of truth, and matches how users expect the setting to behave across windows. A per-window layout is out of scope (proposal).

### VD6. Effective panel state

```
expandedWidth = min(tabs.verticalWidth, windowWidth / 2)
narrow        = windowWidth - expandedWidth < 480
collapsed     = tabs.verticalCollapsed || narrow
visible       = tabs.layout == vertical && !fullscreen
```

- The collapsed width is fixed: the favicon plus padding, about 48 CSS px, and it scales with text size [A].
- Because `narrow` is derived, widening the window restores the stored state with no write, as the spec's "Narrow windows" requirement asks.

### VD7. Controls

- **Browser menu:** a "Vertical tabs" checkbox item (`menuitemcheckbox`).
- **Tab bar control:** a button at the start of the horizontal strip, and the same button in the panel's header, which switches the layout. The panel header also holds the collapse button.
- **Settings page:** the `appearance` section shows the layout choice and the panel width.
- **No default keyboard shortcut:** common shortcut slots are taken, and the command palette (`add-tab-productivity`) can expose the toggle later.
- **Panel accessibility:**
  - The panel is `role="tablist"` with `aria-orientation="vertical"`.
  - The collapse button exposes `aria-expanded`.
  - The edge is a focusable `role="separator"` with `aria-orientation="vertical"` and `aria-valuemin`, `aria-valuemax` and `aria-valuenow`. Left and Right change the width by 20 CSS px.
  - The F6 focus-region classifier (`App.svelte`) treats the panel as the `tabStrip` region.

### VD8. Evidence

| Behavior | Level | Where |
|---|---|---|
| Settings kinds, defaults, validation, rejection | L1 | `crates/vb-core/tests/settings.rs`; TypeScript drift test |
| Panel lists, order, states, keyboard, announcements, collapse, width limits, narrow and fullscreen rules, state kept on switch, i18n | L2 (mock protocol) | `ui/src/chrome/*.test.ts` |
| Accessibility checks in both layouts, expanded and collapsed | L2 + L4-linux | existing axe check, extended |
| Content right of the panel, resize, tooltip and menu above content, drag across the content edge, no navigation on switch, fullscreen, 50-tab budget | L4-linux | `tests/e2e-linux/test_vertical_tabs.py` |
| Same on Windows; Narrator and Windows text scaling | L4-win, manual | **deferred** with the Windows gates; never reported as passed |

- A scenario whose outcome depends on real content hosting counts as verified on Linux only with L4-linux evidence (foundation D4 evidence rule).
- AT-SPI names in the panel are checked with the existing Linux accessibility probe. A manual Orca pass is recorded separately and is not automated evidence.

### VD9. Coordination with later tab changes

`add-tab-productivity` (pinned tabs, tab search) and `add-tab-groups` will add sections to the panel. Whichever of them lands after this change adds a `vertical-tabs` requirement for its section. This change only keeps the panel's list in a scroll container, with fixed header and footer slots, so that sections can be added later.

## Risks / Trade-offs

- [The pointer capture during an edge drag may not follow the pointer once it is over the native content view (GTK implicit grab, Win32 capture) [K]] → apply the width on release; L4-linux drag test across the edge; the keyboard and collapse controls remain as alternatives (also required for WCAG 2.5.7). If capture fails, limit dragging to the panel's own area and record it.
- [Overlay tooltips depend on foundation task 5.6, not yet merged] → this change is applied only after 5.6. Until then the L2 tests cover tooltip content, and the L4 overlay checks stay pending, never passed.
- [A layout switch resizes every content view at once, which may stutter with 50 tabs] → only the active view is visible and sized eagerly; hidden views are resized when activated, if the adapters allow it [A]. The 50-tab budget test decides.
- [Two layouts double the chrome UI test matrix] → the shared tab-list module (VD2) keeps behavior tests in one place; layout-specific tests cover only placement and controls.
- [Windows behavior is unverified] → recorded as deferred, like the rest of Windows (foundation D15).

## Migration Plan

- **Existing profiles:** the new settings default to horizontal, so nothing changes until the user opts in.
- **Rollback or downgrade:** an older build ignores and preserves the unknown `tabs.*` keys (browser-settings resilience), so going back to it is safe. Removing the feature is a revert of the UI and schema entries; the stored keys are then ignored.

## Open Questions

- Default expanded width: 240 CSS px is a starting point. It may be tuned after the first usability check without changing the specs, which only fix the 180-480 range.
