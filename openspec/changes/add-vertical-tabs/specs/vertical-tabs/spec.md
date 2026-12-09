# Spec Delta: vertical-tabs

## Purpose

Owns the vertical tab panel, an alternative way to present a window's tabs in a side panel instead of the horizontal tab strip. It covers the layout setting, the panel's states and size, how the panel shares the window with the toolbar and web content, and its keyboard and assistive-technology behavior. The tab model itself stays in `tab-management`.

## ADDED Requirements

### Requirement: Tab layout setting
The system SHALL provide a tab layout setting with the values horizontal and vertical. Horizontal is the default. The user SHALL be able to change the setting from the browser menu, from a control on the tab strip or the tab panel, and on the settings page. A change SHALL apply to every open window at once, without a restart, and SHALL persist across restarts. New windows SHALL open in the current layout.

#### Scenario: Default layout
- **GIVEN** a new user profile
- **WHEN** the browser starts
- **THEN** each window shows the horizontal tab strip

#### Scenario: Switch from the menu
- **GIVEN** two windows in the horizontal layout
- **WHEN** the user chooses the vertical tabs item in the browser menu of one window
- **THEN** both windows show the vertical tab panel and neither shows the horizontal tab strip
- **AND** after a restart both windows still show the vertical tab panel

#### Scenario: Switch back
- **GIVEN** the vertical layout
- **WHEN** the user turns vertical tabs off from the tab panel's control
- **THEN** every window shows the horizontal tab strip again

#### Scenario: Invalid value rejected
- **WHEN** a settings write sets the tab layout to a value other than horizontal or vertical
- **THEN** the write is rejected with a validation error naming the setting and the layout does not change

### Requirement: Vertical tab panel
In the vertical layout, each window SHALL show its tabs in a panel along the left edge of the window, below the toolbar and beside the web content. The panel SHALL list the same tabs, in the same order, with the same title, favicon, active, loading, crashed, unresponsive and blocked-popup states as the horizontal strip. It SHALL provide a new tab control that stays visible however many tabs are open. Selecting a tab SHALL activate it, and each tab SHALL offer a close action.

#### Scenario: Same tabs and order
- **GIVEN** a window with tabs A, B (active) and C in the horizontal layout
- **WHEN** the user switches to the vertical layout
- **THEN** the panel lists A, B and C from top to bottom with B shown as active

#### Scenario: Activate and close from the panel
- **GIVEN** the vertical layout with tabs A (active) and B
- **WHEN** the user selects B and then closes B from the panel
- **THEN** B is activated, then closed, and A becomes active as defined by `tab-management`

#### Scenario: New tab from the panel
- **WHEN** the user activates the panel's new tab control
- **THEN** a new tab is created as defined by `tab-management` and appears in the panel below the tab that was active

#### Scenario: Tab state shown
- **GIVEN** the vertical layout
- **WHEN** a tab is loading, its renderer has crashed, or one of its popups was blocked
- **THEN** the panel shows that state on the tab, as the horizontal strip does

### Requirement: Content beside the panel
In the vertical layout, the web content area SHALL occupy the space to the right of the panel and below the toolbar, and web content SHALL never cover the panel. When the window or the panel changes size, the content area SHALL resize to fill the remaining space with no gaps and no overlaps.

#### Scenario: Content does not cover the panel
- **GIVEN** the vertical layout and a page that positions an element at the left edge of its viewport
- **WHEN** the page renders
- **THEN** the element appears to the right of the panel and the whole panel remains visible and clickable

#### Scenario: Window resize
- **GIVEN** the vertical layout
- **WHEN** the user resizes the window
- **THEN** the content area fills the space to the right of the panel and below the toolbar, with no gaps or overlaps

#### Scenario: Overlay UI above content
- **GIVEN** the vertical layout
- **WHEN** the omnibox suggestion list or the browser menu opens
- **THEN** it is drawn above the web content and is fully visible and clickable

### Requirement: Expanded and collapsed panel
The panel SHALL have an expanded state showing each tab's favicon and title and a collapsed state showing favicons only, switched with a control on the panel. When collapsed, each tab SHALL keep its title as its accessible name and as a tooltip on hover and keyboard focus. The collapsed state SHALL persist and apply to every window, and changing it SHALL resize the content area rather than draw the panel over web content.

#### Scenario: Collapse
- **GIVEN** the expanded panel
- **WHEN** the user activates the collapse control
- **THEN** the panel shows favicons only and the content area widens to fill the freed space

#### Scenario: Title available when collapsed
- **GIVEN** the collapsed panel and a tab titled "Tin tức"
- **WHEN** keyboard focus moves to that tab
- **THEN** a tooltip shows "Tin tức" and assistive technology announces "Tin tức" as the tab's name

#### Scenario: Collapsed state remembered
- **GIVEN** the user collapsed the panel
- **WHEN** the browser restarts
- **THEN** the panel is collapsed in every window

### Requirement: Panel width
The user SHALL be able to resize the expanded panel by dragging its edge and, without a pointer, with the arrow keys on the focused edge. The width SHALL stay between 180 and 480 CSS pixels and SHALL never exceed half the window's width. The chosen width SHALL persist across restarts and SHALL apply to every window. A stored width outside the allowed range SHALL be rejected when written.

#### Scenario: Drag to resize
- **GIVEN** the expanded panel at 240 CSS pixels
- **WHEN** the user drags its edge 60 CSS pixels to the right
- **THEN** the panel is 300 CSS pixels wide and the content area starts at its new edge

#### Scenario: Resize with the keyboard
- **GIVEN** keyboard focus on the panel's edge
- **WHEN** the user presses the Right arrow key
- **THEN** the panel widens by a fixed step and the new width is announced

#### Scenario: Width limits
- **WHEN** the user drags the edge past 480 CSS pixels or past half the window's width
- **THEN** the panel stops at the smaller of the two limits

#### Scenario: Out-of-range width rejected
- **WHEN** a settings write sets the panel width to 100 CSS pixels
- **THEN** the write is rejected with a validation error naming the setting and the width does not change

### Requirement: Narrow windows
When the expanded panel would leave the web content area narrower than 480 CSS pixels, the system SHALL show the panel collapsed in that window, without changing the stored collapsed setting. When the window becomes wide enough again, the panel SHALL return to the stored state.

#### Scenario: Window made narrow
- **GIVEN** the expanded panel at 240 CSS pixels in a window 1000 CSS pixels wide
- **WHEN** the user narrows the window to 640 CSS pixels
- **THEN** the panel is shown collapsed and the stored collapsed setting is still off

#### Scenario: Window widened again
- **GIVEN** the panel was collapsed automatically because the window was narrow
- **WHEN** the user widens the window to 1000 CSS pixels
- **THEN** the panel is expanded again

### Requirement: Fullscreen in the vertical layout
When web content enters fullscreen, the panel SHALL be hidden together with the rest of the browser chrome. When fullscreen ends, the panel SHALL return in the state it had before.

#### Scenario: Page enters and leaves fullscreen
- **GIVEN** the vertical layout with the panel expanded
- **WHEN** a page enters fullscreen and the user then presses Escape
- **THEN** the panel is hidden while the page is fullscreen and is expanded again afterwards

### Requirement: Many tabs in the panel
When the tabs do not fit in the panel's height, the tab list SHALL scroll while the new tab control and the panel's controls stay visible. Activating a tab by any means, including keyboard shortcuts and creating or reopening a tab, SHALL scroll that tab into view.

#### Scenario: Shortcut activates a tab out of view
- **GIVEN** the vertical layout with 40 tabs and the first tab active and in view
- **WHEN** the user presses the shortcut for the last tab
- **THEN** the last tab becomes active and is scrolled into view in the panel

#### Scenario: New tab control stays visible
- **GIVEN** the vertical layout with more tabs than fit in the panel
- **WHEN** the user scrolls the tab list
- **THEN** the new tab control remains visible

### Requirement: Layout switch keeps state
Switching between the horizontal and vertical layouts SHALL keep every tab, the tab order, the active tab, each tab's unsubmitted omnibox text, and each loaded page. It SHALL NOT reload, re-navigate or recreate any page. If keyboard focus was on a tab, focus SHALL move to the same tab in the new layout.

#### Scenario: No page reload on switch
- **GIVEN** three tabs with loaded pages
- **WHEN** the user switches the layout twice
- **THEN** no tab starts a navigation and each page keeps its state, such as text typed into a form field

#### Scenario: Omnibox text kept
- **GIVEN** the user typed unsubmitted text in the omnibox
- **WHEN** the layout is switched
- **THEN** the omnibox still shows the unsubmitted text

#### Scenario: Focus follows the tab
- **GIVEN** keyboard focus is on tab B in the horizontal strip
- **WHEN** the layout is switched to vertical
- **THEN** keyboard focus is on tab B in the panel

### Requirement: Reorder in the panel
The user SHALL be able to reorder tabs in the panel by dragging a tab up or down and with Ctrl+Shift+Up and Ctrl+Shift+Down on the focused tab. Reordering SHALL use the same tab order as the horizontal strip and SHALL NOT change the active tab. A keyboard move SHALL announce the tab's new position.

#### Scenario: Drag reorder
- **GIVEN** the vertical layout with tabs A, B and C
- **WHEN** the user drags C above A
- **THEN** the order is C, A, B in the panel, and in the horizontal strip after switching back, and the active tab is unchanged

#### Scenario: Keyboard reorder
- **GIVEN** keyboard focus on tab B of tabs A, B and C
- **WHEN** the user presses Ctrl+Shift+Up
- **THEN** the order is B, A, C and assistive technology announces position 1 of 3

### Requirement: Panel keyboard operation and assistive technology exposure
The panel SHALL be exposed to the platform accessibility API as a vertically oriented tab list, in the current UI language. Up and Down SHALL move focus between tabs, Home and End SHALL move to the first and last tab, Enter or Space SHALL activate the focused tab, and Delete SHALL close it. The F6 focus cycle SHALL include the panel. The collapse control SHALL expose whether the panel is expanded, and the resizable edge SHALL expose its current width.

#### Scenario: Arrow keys in the panel
- **GIVEN** keyboard focus on the first tab in the panel
- **WHEN** the user presses Down and then Enter
- **THEN** focus moves to the second tab and the second tab becomes active

#### Scenario: F6 cycle includes the panel
- **GIVEN** the vertical layout and focus in the omnibox
- **WHEN** the user presses F6 repeatedly
- **THEN** focus cycles through the toolbar, the tab panel and the web content

#### Scenario: Screen reader announces orientation and state
- **GIVEN** a screen reader is running and the panel is collapsed
- **WHEN** focus moves to a loading tab titled "Tin tức"
- **THEN** the screen reader announces the tab's title, its selected state, that it is loading, and that the tab list is vertical

### Requirement: Panel visual accessibility
The panel SHALL meet WCAG 2.2 AA contrast for text and controls, SHALL follow the operating system's high-contrast and text-scaling settings, and SHALL remain usable at 200% text scaling. Titles that do not fit SHALL be truncated visibly and remain available as a tooltip and as the accessible name.

#### Scenario: Large text
- **GIVEN** text scaling is 200%
- **WHEN** the vertical layout is shown
- **THEN** panel text is enlarged, long titles are truncated with a tooltip, and no panel control is clipped or unreachable

#### Scenario: Automated checks in both layouts
- **WHEN** the automated accessibility checks run against the chrome
- **THEN** they run in both the horizontal and the vertical layout, with the panel both expanded and collapsed, and report no critical or serious findings

### Requirement: Panel text in the user's language
Every label, tooltip, menu item, setting name and announcement that the panel and the layout setting introduce SHALL be available in Vietnamese and English, and SHALL follow a UI language change immediately, without a restart.

#### Scenario: Language change
- **GIVEN** the vertical layout with the UI in English
- **WHEN** the user changes the UI language to Vietnamese
- **THEN** the panel's controls, tooltips and announcements are in Vietnamese without a restart

### Requirement: Panel responsiveness with many tabs
With 50 tabs open in one window, switching the layout and activating a tab from the panel SHALL each complete within the tab-switch budget recorded in the performance baseline.

#### Scenario: Fifty tabs
- **GIVEN** 50 tabs with typical pages open in one window
- **WHEN** the automated test switches the layout and activates tabs from the panel
- **THEN** each layout switch and each activation completes within the recorded tab-switch budget
