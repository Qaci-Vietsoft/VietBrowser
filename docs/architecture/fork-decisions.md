# Owner decisions for the Chromium fork

Task 0.4 of [`establish-chromium-fork`](../../openspec/changes/establish-chromium-fork/tasks.md). Each item lists the options, the choice, the date and who decided. An undecided item stays **open**, and the tasks that depend on it stay blocked or deferred. When an item is decided, fill in its row and update the tags of the tasks in its "Blocks" column in the same change.

Last updated: 2026-12-09. **All items are open.**

| Item | Decision needed | Options | Choice | Date | Decided by | Blocks |
|---|---|---|---|---|---|---|
| (a) | Build machines | A Windows machine, or one-time access to one to make the Visual Studio and Windows SDK toolchain package for cross-compiling from Linux; and a Mac with Xcode | **open** | | | 7.1 (`DEFERRED: 0.4(a)`), 7.2 (`DEFERRED: 0.4(a)`), and through them 7.4, 7.5, 8.2 |
| (b) | Publisher name, macOS bundle identifier, Windows AppUserModelID, signing identities | The owner's legal publisher name and reverse domain; an Authenticode certificate; an Apple Developer ID and notarization account | **open** | | | 7.3 (`DEFERRED: 0.4(b)`); 2.2 uses `dev` placeholders until decided |
| (c) | Tracked Chrome channel and security-fix target (design D3) | Extended Stable, a major every 8 weeks [P]; or Stable, every 2 weeks. Fixes: Critical/High within 7 days, Medium/Low within 14 days [P] | **open**; Extended Stable is used until decided (task 1.2) | | | None blocked; 1.2 pins Extended Stable meanwhile, and 5.1 reads the channel from `fork/chromium.version` |
| (d) | Source of security data updates (design D4) | (a) Chromium's default component-update service, after the terms review (task 0.5); (b) our own update server republishing components; (c) none, which the spec does not allow | **open** | | | 3.6 (`BLOCKED: 0.4(d)`); release verification fails until set |
| (e) | Phishing-protection provider | Google Web Risk (paid, commercial); an agreement with Google for Safe Browsing; another threat feed | **open** | | | Public release; until then the setting is shown as unavailable (3.2) |
| (f) | Widevine licence application | Apply now (long lead time; other Chromium browsers report delays and refusals); apply later; do without DRM video | **open** | | | DRM video; no task in this change |
| (g) | Proprietary codec licensing (H.264, AAC) | License them and build with proprietary codecs; ship open codecs only | **open** | | | Build arguments of release builds; public release |
| (h) | Staffing for fork maintenance | Decided after gates F3 (rebase dry run) and F4 (security-update dry run) measure the work | **open** (decided after F3 and F4) | | | Public release |
| (i) | Google's other key-free services: network time (`clients2.google.com/time`) and spell-check dictionary downloads (`redirector.gvt1.com`). Found by the traffic test (task 3.8). Like the component-update service in (d), Google publishes no terms for other browsers' use of them | (a) keep Google's servers for internal builds, and decide before public release with legal advice, as recommended for (d) [P]; (b) our own server or a proxy (Brave proxies such requests); (c) turn them off: no network time, so certificate error pages cannot say the clock is wrong; dictionaries bundled with the installer instead, at least `vi` and `en-US` (Windows and macOS use the operating system's spell checker for most languages) | **open** | | | Gate F5: the traffic test fails while these hosts are `pending` in `fork/connection-list.json`; public release |

[P]: proposed in the design, for the owner to confirm.
