# Spec Delta

## Purpose

Defines the actions the Health panel and page offer to reduce VietBrowser's resource use: putting tabs to sleep, closing duplicate tabs, clearing cached files, and the Memory Saver and Energy Saver switches, with the protections that keep a user's work safe.

## ADDED Requirements

### Requirement: Put a tab to sleep
The system SHALL let the user put any background tab of the current profile to sleep from the panel or the page. A sleeping tab SHALL stay in the tab strip, SHALL release its page's memory, and SHALL reload when the user selects it. The visible tab of a window SHALL NOT be offered this action.

#### Scenario: Sleeping a heavy tab
- **GIVEN** a background tab uses 400 MB
- **WHEN** the user chooses "Cho ngủ" ("Sleep") on its row
- **THEN** the tab stays in the tab strip, its memory is released at the next update, and selecting it reloads the page

### Requirement: Protected tabs are not put to sleep
The system SHALL NOT put to sleep a tab that is playing audio, capturing the camera, microphone or screen, holding unsaved form input, or otherwise protected by the browser's discard rules. For such a tab, the panel and page SHALL show the reason in words instead of the action.

#### Scenario: Tab playing audio
- **GIVEN** a background tab is playing audio
- **WHEN** the user opens the panel
- **THEN** its row shows "Đang phát âm thanh" ("Playing audio") and no "Cho ngủ" button

#### Scenario: Sleeping all inactive tabs skips a form
- **GIVEN** five background tabs, one of which has text typed into a form and not submitted
- **WHEN** the user chooses "Cho 4 tab không dùng ngủ" ("Sleep 4 inactive tabs")
- **THEN** four tabs are put to sleep and the tab with the form keeps running

### Requirement: Sleep inactive tabs with a preview
The system SHALL offer one action that puts to sleep every unprotected background tab of the current profile's normal windows. Before the action, it SHALL show how many tabs it affects and an estimate of the memory freed; after the action, it SHALL show the result.

#### Scenario: Preview and result
- **GIVEN** seven unprotected background tabs using about 1.2 GB together
- **WHEN** the user opens the panel
- **THEN** the action reads "Cho 7 tab không dùng ngủ" with "khoảng 1,2 GB" ("about 1.2 GB")
- **AND WHEN** the user chooses it
- **THEN** the panel reports how much memory was freed

### Requirement: Close duplicate tabs
The system SHALL find tabs of the current profile's normal windows whose web addresses are identical, including the part after "#", and SHALL offer to close the extra ones. In each group it SHALL keep the active tab of the active window if it is in the group, otherwise a pinned tab, otherwise the most recently used one. It SHALL never close a pinned tab, and SHALL let a page's "leave site?" prompt stop its tab from closing.

#### Scenario: Same page open three times
- **GIVEN** `https://vnexpress.net/` is open in three tabs across two windows, one of them the active tab
- **WHEN** the user chooses "Đóng 2 tab trùng" ("Close 2 duplicate tabs")
- **THEN** the active tab stays open and the other two close

#### Scenario: Different fragments are not duplicates
- **GIVEN** `https://mail.example.vn/#inbox` and `https://mail.example.vn/#sent` are open
- **WHEN** the panel looks for duplicates
- **THEN** neither tab is counted as a duplicate

### Requirement: Undo closing duplicates
After closing duplicate tabs, the system SHALL offer "Hoàn tác" ("Undo") for at least 10 seconds. Undo SHALL reopen each closed tab in its original window at its original position. The closed tabs SHALL also appear in Recently closed.

#### Scenario: Undo
- **GIVEN** the user has just closed duplicate tabs
- **WHEN** the user chooses "Hoàn tác" within 10 seconds
- **THEN** each closed tab reopens in its original window at its original position

### Requirement: Clear cached files, keeping sign-ins
The system SHALL show the approximate size of the browser's cached images and files and SHALL offer to clear them after a confirmation that states what is kept. Clearing SHALL remove only cached images and files: cookies, history, saved passwords and site data SHALL be kept. For anything more, the system SHALL link to the Delete browsing data dialog.

#### Scenario: Clearing keeps the user signed in
- **GIVEN** the user is signed in to a site and the cache holds about 840 MB
- **WHEN** the user confirms "Xóa tệp lưu tạm" ("Clear cached files")
- **THEN** the cache size shown drops to near zero, and the user is still signed in to the site and the site is still in history

### Requirement: Memory Saver and Energy Saver switches
The panel SHALL show switches for Memory Saver and, on a computer with a battery, Energy Saver. Each switch SHALL change the same setting as Settings > Performance, so both always show the same state. A setting fixed by an administrator's policy SHALL be shown read-only with "Do tổ chức của bạn quản lý" ("Managed by your organization").

#### Scenario: Switch and settings agree
- **WHEN** the user turns Memory Saver on in the panel
- **THEN** Settings > Performance shows Memory Saver on

#### Scenario: Managed by policy
- **GIVEN** a policy turns Memory Saver off
- **WHEN** the user opens the panel
- **THEN** the Memory Saver switch is off, cannot be changed, and says it is managed by the organization

### Requirement: Actions stay inside the browser
The actions SHALL affect only VietBrowser's own tabs and data. The system SHALL NOT delete, close or change files or processes of other applications.

#### Scenario: No action on other applications
- **WHEN** the user uses every action in the panel and the page
- **THEN** no file outside VietBrowser's profile and cache folders is changed and no other application's process is affected
