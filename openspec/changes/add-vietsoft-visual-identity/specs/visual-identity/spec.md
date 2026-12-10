# Spec Delta

## Purpose

Makes VietBrowser look like one product of the VietSoft family: its own application icon on every platform, the family's indigo as the browser's default colour, and the VietSoft style on the pages VietBrowser draws itself. All of it comes from a design source kept in the repository, so the look can be checked and regenerated.

## ADDED Requirements

### Requirement: Application icon from the design source
The build SHALL use VietBrowser's application icon from the design source in every place it ships an icon: the application, windows, shortcuts, the taskbar or dock, document icons, and the product logos shown inside the browser. It SHALL do so at each size and in each format the platform uses. No placeholder logo file SHALL remain in a build.

#### Scenario: Icon in the Linux build
- **GIVEN** a Linux development build
- **WHEN** a test reads the product logo images the browser loads, and the icons its desktop entry installs
- **THEN** each one equals the file generated from the design source at that size

#### Scenario: Placeholder left in a build
- **GIVEN** a branding file that still holds the placeholder logo, or that differs from what the design source generates
- **WHEN** release verification runs
- **THEN** it fails and names the file

#### Scenario: Artwork unchanged
- **WHEN** a generated icon is compared with the source artwork rendered at the same size
- **THEN** shape, colours and proportions match, except for margins a platform's icon grid requires; a size-specific drawing is used only where the designer supplied one

#### Scenario: Icon on Windows and macOS
- **GIVEN** a Windows or macOS development package
- **WHEN** it is installed and started
- **THEN** the application file, shortcut, and taskbar or dock entry show the VietBrowser icon

### Requirement: Default browser colour
A new profile SHALL use VietSoft indigo (#4338CA) as the browser colour in light and dark mode, with no setting changed by the user. Buttons, dialogs and focus indicators SHALL take their colours from it. While the profile uses the default appearance, the window frame and tabs SHALL take VietSoft greys instead, as `browser-frame` defines (owner's decision of 2026-12-10). The user SHALL be able to choose another colour or the grey theme, and resetting to the default SHALL return to indigo.

#### Scenario: New profile in light mode
- **GIVEN** a new profile and an operating system in light mode
- **WHEN** the browser opens a window
- **THEN** the browser colour is #4338CA, the buttons and focus indicators take colours derived from it, and the window frame and tabs take the light-mode greys of `browser-frame`

#### Scenario: New profile in dark mode
- **GIVEN** a new profile and an operating system in dark mode
- **WHEN** the browser opens a window
- **THEN** the buttons and focus indicators take the dark colours derived from #4338CA, and the window frame and tabs take the dark-mode greys of `browser-frame`

#### Scenario: User chooses another colour
- **WHEN** the user picks another colour, or the grey theme, and restarts the browser
- **THEN** the browser keeps the user's choice

#### Scenario: Reset to default
- **GIVEN** a profile with a colour the user chose
- **WHEN** the user resets the appearance to the default
- **THEN** the browser colour is #4338CA again

### Requirement: Policy colour takes precedence
A browser colour set by enterprise policy SHALL take precedence over VietBrowser's default colour.

#### Scenario: Theme colour set by policy
- **GIVEN** a theme colour set by policy
- **WHEN** the browser opens a window in a new profile
- **THEN** the window uses the policy's colour, not #4338CA

### Requirement: Readable browser colours
The text, icons and focus indicators the browser draws in colours derived from the default colour SHALL meet WCAG 2.2 level AA contrast in light and dark mode. That means 4.5:1 for text, and 3:1 for icons, focus indicators and control boundaries.

#### Scenario: Contrast check
- **WHEN** verification reads the colours derived from the default colour, in light and in dark mode
- **THEN** every listed foreground and background pair meets its minimum ratio, and verification names any pair that does not

### Requirement: VietSoft style on VietBrowser's own pages
Pages that VietBrowser serves or draws itself SHALL use the VietSoft colour tokens, components and the Be Vietnam Pro font. This holds in Vietnamese and in English, in light and dark mode, following the system's setting. Today these are the security server's help page, report page and "report received" page.

#### Scenario: Help page in Vietnamese
- **WHEN** the user opens a help page in Vietnamese from a warning page
- **THEN** the text is set in Be Vietnam Pro, Vietnamese diacritics such as "ặ", "ữ" and "Đ" come from that font, and the page uses the VietSoft light colours

#### Scenario: Dark mode
- **GIVEN** an operating system in dark mode
- **WHEN** the user opens one of these pages
- **THEN** the page uses the VietSoft dark colours

### Requirement: Page resources from VietBrowser's own server
Pages VietBrowser serves SHALL load their fonts, stylesheets and images only from the server that serves the page, never from a font service or another host. Their Content Security Policy SHALL NOT allow inline styles or scripts.

#### Scenario: No request to another host
- **WHEN** a browser opens the help page and the report page
- **THEN** every request goes to the page's own server, and no request goes to any other host

#### Scenario: Strict content policy
- **WHEN** the server returns one of these pages
- **THEN** its Content Security Policy allows styles, fonts and images from the same server only, and contains no `unsafe-inline`

### Requirement: Accessible VietBrowser pages
Pages VietBrowser serves SHALL meet WCAG 2.2 level AA contrast in light and dark mode: 4.5:1 for text, and 3:1 for form-control boundaries and focus indicators. They SHALL show a visible focus indicator on every control reached with the keyboard.

#### Scenario: Form field boundary
- **WHEN** the report page is shown in light mode and in dark mode
- **THEN** the comment field's border has at least 3:1 contrast against the colour around it

#### Scenario: Keyboard focus
- **WHEN** the user moves to a link or button with the Tab key
- **THEN** a visible focus outline appears around it

### Requirement: Design source in the repository
The repository SHALL keep the design system the visual identity comes from, with its origin and licences. Every brand file generated from it SHALL be reproducible. Verification SHALL fail when a committed generated file differs from what the current design source produces.

#### Scenario: Regenerating changes nothing
- **GIVEN** a checkout whose generated brand files are up to date
- **WHEN** the generator runs again
- **THEN** no file changes

#### Scenario: Design source changed without regenerating
- **GIVEN** a change to the design source's icon or colour tokens, without regenerated files
- **WHEN** verification runs
- **THEN** it fails and names the files that are out of date

#### Scenario: Origin and licences recorded
- **WHEN** a reviewer opens the design source
- **THEN** it states the repository, commit and date it came from, and includes the font's licence and the line icons' licence notice
