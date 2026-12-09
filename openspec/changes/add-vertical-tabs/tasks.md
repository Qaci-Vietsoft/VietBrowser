# Tasks

**Evidence.** Tests carry `covers: vertical-tabs/<requirement>#<scenario>` tags (foundation design D12). Levels:
- L1: Rust unit tests and Vitest, run with `cargo xtask test --level l1`.
- L2: Playwright UI tests in `ui/e2e/` on the mock protocol, run with `cargo xtask test --level l2`.
- L4-linux: the built app under Xvfb, run with `cargo xtask test --level l4-linux`, in the dev container until host packages are installed.

A scenario whose result depends on real content hosting counts as verified on Linux only with L4-linux evidence. Windows results are deferred and are never reported as passed.

**Local gate.** `cargo xtask check` passes at the end of every group.

## 0. Prerequisites and product documents

- [ ] 0.1 Confirm that the foundation work this change builds on has landed on the base branch:
  - the tab strip (4.x);
  - the settings framework and settings page (2.15-2.16, 4.x);
  - Linux content hosting with overlay views above content (5.6).
  Verify by running `cargo xtask check` and the L4-linux smoke suite on the base commit, and record that commit here.
- [ ] 0.2 Add vertical tabs to `docs/product/capability-map.md` as one row in section A: new, P1, `add-vertical-tabs`, Custom. Add it to `docs/product/roadmap.md` as change backlog row 29 (M3, P1, scope `vertical-tabs`, depends on 0) and as a node in the dependency graph. Verify that both documents name `add-vertical-tabs` and that the roadmap's Mermaid graph still renders.

## 1. Settings

- [ ] 1.1 Add `tabs.layout` (enum `horizontal` | `vertical`, default `horizontal`), `tabs.verticalCollapsed` (boolean, default false) and `tabs.verticalWidth` (integer 180-480, default 240) to the `vb-core` settings schema, in a new `appearance` section (design VD5). Verify with `crates/vb-core/tests/settings.rs` cases:
  - the defaults;
  - rejection of an unknown layout value, and of widths 100, 500 and 240.5, each leaving the stored value unchanged;
  - persistence across reload;
  - one `settings.changed` per window.
- [ ] 1.2 Mirror the three settings in `ui/src/lib/mock/settings-schema.ts`, and add their Vietnamese and English labels in `ui/src/pages/settings/labels.ts` and the Fluent catalogs. Verify that the schema drift test, `labels.test.ts` and the catalog-completeness test pass.
- [ ] 1.3 Add the `appearance` section to the settings page: a layout choice and a panel width field. Verify with an L2 test in `ui/e2e/settings.spec.ts`: changing the layout sends `settings.set`, and an out-of-range width shows the validation error naming the setting (`tab-layout-setting#invalid-value-rejected`, `panel-width#out-of-range-width-rejected`).

## 2. Shared tab-list logic

- [ ] 2.1 Move the orientation-independent logic of `ui/src/chrome/TabStrip.svelte` into a shared module parameterized by orientation (design VD2): focus and roving tabindex, close-and-refocus, keyboard moves with announcements, and drag state. Verify that every existing tab-strip L2 test in `ui/e2e/tabs.spec.ts` passes unchanged, and that new Vitest cases cover the vertical key mapping: Up, Down, Home and End, and Ctrl+Shift+Up and Down.

## 3. Vertical tab panel

- [ ] 3.1 Create `ui/src/chrome/TabPanel.svelte`:
  - the tab list with title, favicon and active, loading, crashed, unresponsive and blocked-popup states;
  - a close action on each tab, and a new tab control;
  - a scroll container with fixed header and footer slots;
  - scroll-into-view whenever a tab is activated.
  Verify with L2 tests in a new `ui/e2e/vertical-tabs.spec.ts` covering `vertical-tab-panel` (all scenarios) and `many-tabs-in-the-panel` (all scenarios).
- [ ] 3.2 Add the collapse and expand control with `aria-expanded`. Collapsed tabs keep their title as their accessible name, and the title tooltip on hover and focus renders through the overlay mechanism (design VD4). Verify with L2 tests for `expanded-and-collapsed-panel` (all scenarios), including tooltip text and accessible name in both UI languages.
- [ ] 3.3 Add the resizable edge, a focusable `separator` exposing its current width (design VD7):
  - dragging shows a guide line and applies the width on release;
  - Left and Right change the width in 20 CSS px steps;
  - the width is clamped to 180-480 and at most half the window;
  - the width setting is written once per drag, and debounced after keyboard steps.
  Verify with L2 tests for `panel-width#drag-to-resize`, `#resize-with-the-keyboard` and `#width-limits`, plus a test that one drag writes the setting exactly once.
- [ ] 3.4 Add reordering in the panel: vertical drag, and Ctrl+Shift+Up and Down with a position announcement, through the shared module. Verify with L2 tests for `reorder-in-the-panel` (both scenarios), including that the horizontal strip shows the same order after switching back.

## 4. Chrome layout and controls

- [ ] 4.1 Update `ui/src/chrome/App.svelte` for the vertical layout (design VD3, VD6):
  - the toolbar spans the full width, with the panel below it on the left;
  - the chrome reports `top` and `left` insets, both 0 in fullscreen;
  - the effective state follows the narrow-window collapse and the half-window limit.
  Verify with L2 tests in `ui/e2e/layout.spec.ts`:
  - `layout.setContentInsets` carries the expected `left` for an expanded panel, a collapsed panel, the narrow case and fullscreen;
  - `narrow-windows` (both scenarios) leave the stored collapsed setting unchanged.
- [ ] 4.2 Make a layout switch keep state: focus follows the focused tab by id, and unsubmitted omnibox text is kept. Verify with L2 tests for `layout-switch-keeps-state#omnibox-text-kept` and `#focus-follows-the-tab`, and that the mock protocol receives no `nav.*` or `tab.*` command during a switch.
- [ ] 4.3 Add the controls: a "Vertical tabs" `menuitemcheckbox` in `MenuButton.svelte`, a layout button at the start of the horizontal strip, and the same button plus the collapse button in the panel header. Add the Vietnamese and English strings. Verify with L2 tests for `tab-layout-setting#default-layout`, `#switch-from-the-menu` (two mock windows) and `#switch-back`, `panel-text-in-the-users-language#language-change`, and the catalog-completeness test.
- [ ] 4.4 Make the panel the `tabStrip` region in the F6 focus cycle, and give it `role="tablist"` with `aria-orientation="vertical"`. Extend `ui/e2e/a11y.spec.ts` to run axe in the horizontal layout and in the vertical layout, both expanded and collapsed, and at 200% text scaling. Verify that there are no critical or serious findings, and that the tests for `panel-keyboard-operation-and-assistive-technology-exposure#arrow-keys-in-the-panel` and `#f6-cycle-includes-the-panel`, and `panel-visual-accessibility#large-text` and `#automated-checks-in-both-layouts` (L2 part), pass.

## 5. Linux end-to-end verification and traceability

- [ ] 5.1 Add `tests/e2e-linux/test_vertical_tabs.py` (L4-linux) for content placement, verified passing in the built app:
  - a probe page's element at `left: 0` appears to the right of the panel, and the panel stays clickable (`content-beside-the-panel#content-does-not-cover-the-panel`);
  - the content area follows a window resize and a panel resize (`#window-resize`);
  - the menu, omnibox suggestions and a collapsed-tab tooltip are visible and clickable above the content (`#overlay-ui-above-content`, `expanded-and-collapsed-panel#title-available-when-collapsed`).
- [ ] 5.2 Extend `test_vertical_tabs.py` for behavior during switches, verified passing:
  - switching the layout twice starts no navigation and keeps text typed into a form field (`layout-switch-keeps-state#no-page-reload-on-switch`);
  - a page entering fullscreen and Escape hide and restore the panel (`fullscreen-in-the-vertical-layout#page-enters-and-leaves-fullscreen`);
  - an edge drag that crosses into the content area resizes the panel.
  If pointer capture fails over the content view, record that, apply the design VD4 fallback, and do not mark the drag scenario passed.
- [ ] 5.3 Measure 50 tabs in one window: each layout switch and each activation from the panel completes within the recorded tab-switch budget (`panel-responsiveness-with-many-tabs#fifty-tabs`). Verify by passing L4-linux results with the numbers added to the performance baseline document.
- [ ] 5.4 Run the Linux accessibility probe on the built app: AT-SPI exposes a vertical tab list, collapsed tabs named by their titles, and the separator's value (`panel-keyboard-operation-and-assistive-technology-exposure#screen-reader-announces-orientation-and-state`, AT-SPI part). Verify that the probe output is saved with the L4-linux results. A manual Orca pass, if done, is recorded as manual evidence only.
- [ ] 5.5 Regenerate `docs/quality/traceability.md`. Verify that every `vertical-tabs` scenario maps to at least one test with its level, that engine-dependent scenarios show L4-linux evidence or "pending", that Windows columns show "deferred", and that `cargo xtask check` passes.

## 6. Windows verification (deferred)

- [ ] 6.1 DEFERRED until the Windows gates have infrastructure (foundation D15): run the Group 5 checks as L4-win on Windows 10 and 11 at 100%, 150% and 200% DPI, with a Narrator pass and Windows text scaling at 200%. Verify with recorded L4-win results. Until then, report this change's Windows status as deferred, never passed.
