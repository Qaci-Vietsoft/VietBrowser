# Spec Delta

## Purpose

Defines the Health button, panel and page: one place where a user sees, in plain Vietnamese or English, whether VietBrowser is straining the computer and what to do about it.

## ADDED Requirements

### Requirement: Health button in the toolbar
The system SHALL provide a Health button that is pinned to the toolbar of a new profile, can be unpinned and pinned again like other toolbar actions, and is also reachable from the app menu under "Công cụ khác" ("More tools"). Pressing it SHALL open the Health panel anchored to the button; pressing it again or pressing Esc SHALL close the panel.

#### Scenario: Opening from the toolbar
- **GIVEN** a new profile
- **WHEN** the user presses the Health button
- **THEN** the Health panel opens under the button and takes the keyboard focus

#### Scenario: Unpinned button
- **GIVEN** the user has unpinned the Health button
- **WHEN** the user chooses "Công cụ khác" > "Sức khỏe trình duyệt" in the app menu
- **THEN** the Health panel opens

#### Scenario: Closing with the keyboard
- **WHEN** the panel is open and the user presses Esc
- **THEN** the panel closes and the focus returns to the Health button

### Requirement: Status line in plain words
The panel and the page SHALL start with a status line that is one of "Ổn định" ("Running smoothly"), "Hơi chậm" ("A little slow") or "Đang quá tải" ("Overloaded"), and SHALL name the main cause in words when the status is not "Ổn định". The status SHALL be the worst of: the browser's heavy-tab check for CPU, memory and network; the operating system's memory pressure; free space on the disk holding the profile; and, on battery power, the battery level.

#### Scenario: Low memory on the computer
- **GIVEN** the operating system reports critical memory pressure
- **WHEN** the user opens the panel
- **THEN** the status is "Đang quá tải" with a cause naming low memory on the computer

#### Scenario: Nothing wrong
- **GIVEN** every input is at its normal level
- **WHEN** the user opens the panel
- **THEN** the status is "Ổn định" and no cause is shown

### Requirement: Alert on the button
When the status becomes "Đang quá tải", the Health button SHALL show an alert mark and a tooltip naming the cause, without the panel being open. The mark SHALL disappear when the status recovers or when the user opens the panel. While the Health button is available, Chromium's separate performance alert button SHALL NOT appear for the same condition.

#### Scenario: A background tab becomes heavy
- **GIVEN** the panel is closed
- **WHEN** a background tab uses enough CPU for the browser's heavy-tab check to report it unhealthy
- **THEN** the Health button shows the alert mark, and no second performance alert button appears in the toolbar

#### Scenario: The user looks
- **GIVEN** the Health button shows the alert mark
- **WHEN** the user opens the panel
- **THEN** the mark disappears and the panel's status line names the heavy tab's cause

### Requirement: Full Health page
The system SHALL provide a full Health page, opened from the panel's "Xem chi tiết" ("See details"), that shows the panel's cards and actions, then one table of every tab and every extension of the current profile, with the browser's other processes as one row, and links to the Task Manager, Settings > Performance and Delete browsing data. The table SHALL show a tab's window only when the profile has more than one window.

#### Scenario: Opening the page
- **WHEN** the user chooses "Xem chi tiết" in the panel
- **THEN** the Health page opens in a new tab and lists every tab of the current profile with its memory, CPU, network use, and "Cho ngủ" or the reason it cannot sleep

#### Scenario: One window, no extension
- **GIVEN** one window and no extension
- **WHEN** the user opens the page
- **THEN** the table has no window column, and no empty section about extensions is shown

### Requirement: One card per resource
The panel and the page SHALL show each resource of the computer as a card with an icon, its name, its main value, and VietBrowser's share where the browser has one. Each value and each label SHALL appear once; no sentence SHALL repeat a card's value.

#### Scenario: Each value once
- **WHEN** the user opens the panel
- **THEN** VietBrowser's memory use appears once, on the memory card, and "Máy tính" is not repeated on every card

### Requirement: Each action where it helps
Each action and switch SHALL sit on the card of the resource it helps: putting inactive tabs to sleep and the Memory Saver switch on the memory card, clearing cached files on the disk card, and the Energy Saver switch on the battery card. An action that cannot be done at the moment SHALL NOT be shown, not even as a disabled button.

#### Scenario: Actions on their cards
- **GIVEN** background tabs that can sleep
- **WHEN** the user opens the panel
- **THEN** "Cho … tab không dùng ngủ" and the Memory Saver switch are on the memory card, and "Xóa tệp lưu tạm" is on the disk card

#### Scenario: Nothing to do
- **GIVEN** no background tab can sleep and no tab is a duplicate
- **WHEN** the user opens the panel
- **THEN** neither "Cho … tab không dùng ngủ" nor "Đóng … tab trùng" is shown, and no disabled button takes their place

### Requirement: Incognito and other profiles stay private
The panel and the page SHALL show tabs of incognito windows only as one row with their count and total use, without titles, addresses or icons. Tabs of other profiles SHALL be shown only as one row per profile with its name and total use.

#### Scenario: Incognito tabs open
- **GIVEN** two tabs are open in an incognito window
- **WHEN** the user opens the panel from a normal window
- **THEN** one row reads "2 tab ẩn danh" ("2 incognito tabs") with their total memory, and neither tab's title or address appears

### Requirement: Language and accessibility
The panel and the page SHALL follow the browser's interface language, Vietnamese or English, including number formats. Every control SHALL be reachable and usable by keyboard, SHALL have an accessible name, and SHALL NOT rely on colour alone; the panel and the page SHALL be usable in dark mode and at 200% text size.

#### Scenario: Vietnamese number format
- **GIVEN** the interface language is Vietnamese
- **WHEN** the browser uses 2.5 GB of memory
- **THEN** the panel shows "2,5 GB"

#### Scenario: Keyboard only
- **WHEN** a user opens the panel with the keyboard and presses Tab repeatedly
- **THEN** each action is reached in reading order and announced by a screen reader with its name and effect

### Requirement: No network request and no web access
The panel and the page SHALL load all their resources from inside the browser and SHALL make no network request of their own. Web pages SHALL NOT be able to open, embed or script them.

#### Scenario: Traffic while open
- **WHEN** the panel and the page are open for 60 seconds with no other tabs loading
- **THEN** the traffic test records no request caused by them
