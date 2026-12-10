# Spec Delta

## Purpose

Defines how VietBrowser's window frame looks: the tab strip, the toolbar buttons and the address bar. The frame follows the VietSoft style from the owner's screenshot, with line icons, a neutral grey frame with indigo accents, and rounded shapes, and it stays readable and overridable by the user and administrators.

## ADDED Requirements

### Requirement: VietSoft icons in the frame
The toolbar and tab strip SHALL draw VietSoft line icons in the design pack's style: 2 px strokes with round caps and joins, on a 24-unit grid. This covers back, forward, reload, stop, the app menu (≡), bookmarks, download, the star inside the address bar, the address bar's search icon, new tab and the tab close button. Back and forward SHALL point the other way in right-to-left languages.

#### Scenario: Icons in a new window
- **GIVEN** a new profile
- **WHEN** a test reads the icons the toolbar and tab-strip buttons draw
- **THEN** each one is the VietSoft icon for that button, not Chromium's

#### Scenario: Menu button
- **WHEN** a window opens
- **THEN** the app menu button shows ≡ (three horizontal lines), and its name for screen readers is unchanged

#### Scenario: Right-to-left language
- **GIVEN** the interface language is a right-to-left language
- **WHEN** a window opens
- **THEN** the back arrow points right and the forward arrow points left

#### Scenario: Button states
- **GIVEN** a tab with no forward history
- **WHEN** the toolbar is drawn
- **THEN** the forward icon uses the toolbar's disabled icon colour, and the back and reload icons use its normal icon colour

### Requirement: Recorded icon sources
Every frame icon SHALL be generated from an SVG source kept in the repository, either from the VietSoft design pack or drawn for VietBrowser in the pack's style. The origin and licence of each source SHALL be recorded. No icon SHALL be taken from another browser.

#### Scenario: Generated file differs from its source
- **GIVEN** an icon file in the build that differs from what the generator makes from its SVG source
- **WHEN** release verification runs
- **THEN** it fails and names the file

#### Scenario: Source without a recorded origin
- **GIVEN** an icon source with no recorded origin or licence
- **WHEN** release verification runs
- **THEN** it fails and names the source

### Requirement: Neutral grey frame in light mode
While the profile uses VietBrowser's default appearance and the system is in light mode, the frame SHALL use these colours:
- tab strip #EFEFF2;
- active tab and toolbar #FFFFFF;
- address bar #F5F5F7;
- icons, tab titles and address text #1D1D1F;
- the address-bar hint and search icon #626267.

The same colours SHALL apply when the window is not in focus.

#### Scenario: New profile in light mode
- **GIVEN** a new profile and an operating system in light mode
- **WHEN** a window opens
- **THEN** the tab strip, the active tab, the toolbar, the address bar, the icons, the tab titles and the hint have the listed colours

#### Scenario: Window not in focus
- **GIVEN** a new profile in light mode with two windows
- **WHEN** the other window takes the focus
- **THEN** the first window's tab strip, active tab and toolbar keep the listed colours

### Requirement: Neutral grey frame in dark mode
While the profile uses VietBrowser's default appearance and the system is in dark mode, the frame SHALL use these colours:
- tab strip #000000;
- active tab and toolbar #1C1C1E;
- address bar #2C2C2E;
- icons, tab titles and address text #F5F5F7;
- the address-bar hint and search icon #A1A1A6.

#### Scenario: New profile in dark mode
- **GIVEN** a new profile and an operating system in dark mode
- **WHEN** a window opens
- **THEN** the tab strip, the active tab, the toolbar, the address bar, the icons, the tab titles and the hint have the listed colours

#### Scenario: System switches mode
- **GIVEN** a window open in light mode
- **WHEN** the operating system switches to dark mode
- **THEN** the window takes the dark-mode colours without a restart

### Requirement: Indigo accents
While the profile uses VietBrowser's default appearance, the frame SHALL use indigo for:
- keyboard focus indicators;
- the outline of the focused address bar;
- selected text in the address bar.

Indigo is #4338CA in light mode and #A5A4F7 in dark mode. Dialogs and buttons SHALL keep the indigo palette that visual-identity derives from #4338CA.

#### Scenario: Keyboard focus on a toolbar button
- **GIVEN** a new profile in light mode
- **WHEN** the user moves the keyboard focus to the reload button
- **THEN** a focus indicator in #4338CA is drawn around it

#### Scenario: Focused address bar
- **GIVEN** a new profile in dark mode
- **WHEN** the user focuses the address bar with the keyboard
- **THEN** the address bar's outline is #A5A4F7

### Requirement: User, theme and policy colours take precedence
VietBrowser's frame colours SHALL apply only while the profile uses VietBrowser's default appearance. Each of these SHALL take precedence over them:
- a colour or the grey theme chosen by the user;
- an installed theme;
- the GTK theme on Linux;
- a colour set by policy;
- high-contrast or forced colours.

Resetting the appearance to the default SHALL bring them back.

#### Scenario: User chooses a colour
- **GIVEN** a new profile
- **WHEN** the user picks another browser colour
- **THEN** the frame takes Chromium's colours derived from the user's colour, not VietBrowser's greys

#### Scenario: Installed theme
- **GIVEN** a profile with an installed theme
- **WHEN** a window opens
- **THEN** the frame uses the theme's colours

#### Scenario: GTK theme on Linux
- **GIVEN** a Linux profile where the user chose the GTK theme
- **WHEN** a window opens
- **THEN** the frame uses the GTK colours

#### Scenario: Colour set by policy
- **GIVEN** a browser colour set by policy
- **WHEN** a window opens in a new profile
- **THEN** the frame uses the colours derived from the policy's colour

#### Scenario: Reset to default
- **GIVEN** a profile with a colour the user chose
- **WHEN** the user resets the appearance to the default
- **THEN** the frame uses VietBrowser's colours again

### Requirement: Rounded active tab without curved feet
The active tab SHALL have rounded top corners with an 8 dip radius. It SHALL sit flat on the toolbar, with no outward curve at its bottom corners. Inactive tabs SHALL have no fill of their own, and an inactive tab under the pointer SHALL get a fill that differs from the tab strip. A tab SHALL be 30 dip tall.

#### Scenario: Active tab outline
- **WHEN** a test reads the outline of the active tab
- **THEN** its top corners are arcs with an 8 dip radius, and no part of the outline lies outside the tab's own width

#### Scenario: Inactive tab
- **GIVEN** a window with two tabs
- **WHEN** a test reads the inactive tab's fill colour, before and while the pointer is over it
- **THEN** it equals the tab-strip colour before, and differs from it while the pointer is over the tab

#### Scenario: Tab height
- **WHEN** a test reads the height of a tab in a new window
- **THEN** it is 30 dip

### Requirement: Pill-shaped address bar
The address bar SHALL have fully rounded ends: a corner radius equal to half its height. It SHALL be as tall as the toolbar buttons.

#### Scenario: Address bar shape
- **WHEN** a test reads the address bar's corner radius and height, and the toolbar buttons' height
- **THEN** the radius is half the address bar's height, and the address bar is as tall as the buttons

### Requirement: Address-bar hint
An empty address bar SHALL show the hint "Tìm kiếm hoặc nhập địa chỉ" in Vietnamese and "Search or type an address" in English. The hint SHALL not name the search engine. It SHALL be shown in the same cases as Chromium's hint. A keyword mode's own hint, such as a site search, SHALL be shown as before.

#### Scenario: Vietnamese
- **GIVEN** the interface language is Vietnamese
- **WHEN** a new tab opens and the address bar loses the focus
- **THEN** the address bar shows "Tìm kiếm hoặc nhập địa chỉ"

#### Scenario: English
- **GIVEN** the interface language is English
- **WHEN** a new tab opens and the address bar loses the focus
- **THEN** the address bar shows "Search or type an address"

#### Scenario: Any search engine
- **GIVEN** a default search engine other than the first one
- **WHEN** the address bar shows its hint
- **THEN** the hint is the same, with no engine name

#### Scenario: Keyword mode
- **GIVEN** a search engine with a keyword
- **WHEN** the user types the keyword and presses Tab
- **THEN** the address bar shows that keyword mode's hint, as in Chromium

### Requirement: Bookmarks and download buttons shown by default
A new profile SHALL show a bookmarks button and a download button on the toolbar, to the right of the address bar. The bookmarks button SHALL open the bookmark list in the side panel. The download button SHALL open the downloads bubble. The user SHALL be able to unpin either one, and the choice SHALL persist.

#### Scenario: New profile
- **GIVEN** a new profile
- **WHEN** a window opens
- **THEN** the bookmarks and download buttons are on the toolbar, before the menu button

#### Scenario: Bookmarks button
- **WHEN** the user presses the bookmarks button
- **THEN** the side panel opens with the bookmark list

#### Scenario: Unpinned button
- **GIVEN** the user unpinned the download button
- **WHEN** the browser restarts
- **THEN** the download button is not pinned, and it still appears while a download is in progress, as in Chromium

### Requirement: Readable frame
The frame's colours SHALL meet WCAG 2.2 level AA in light and dark mode:
- 4.5:1 for tab titles, address text and the hint against their backgrounds;
- 3:1 for icons and focus indicators against theirs.

Disabled buttons are exempt, as WCAG allows. The address bar's fill and edge are decorative: its search icon and hint identify it.

#### Scenario: Contrast check
- **WHEN** verification reads the frame's colours from the browser, in light and in dark mode
- **THEN** every listed foreground and background pair meets its minimum ratio, and verification names any pair that does not

### Requirement: Same frame on every desktop platform
The frame's icons, colours, tab shape, address-bar shape and hint SHALL be the same on Linux, Windows and macOS. Window controls SHALL stay the platform's.

#### Scenario: Windows and macOS packages
- **GIVEN** a Windows or macOS development package
- **WHEN** it is installed and started with a new profile
- **THEN** the frame shows the VietSoft icons, the light or dark colours above, the tab shape, the pill address bar and the hint
