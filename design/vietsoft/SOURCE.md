# Where this design system comes from

This folder is the VietSoft design system, vendored as delivered. VietBrowser's brand files are generated from it by `fork/scripts/brand.py` (change `add-vietsoft-visual-identity`, design D1 and D2).

| | |
|---|---|
| Delivered by | The project owner, on 2026-12-10, as the folder `VietSoft/` |
| Taken from | The VietSoft store's running code, as the pack's `README.md` states: `services/feco-server/templates/base.html`, branch `dev`, commit `a28296b`, 2026-12-09 |
| Changed on import | Only the macOS `.DS_Store` files were removed. `SOURCE.md` and `licenses/ISC-lucide.txt` were added |

## Rules

- Don't edit files here. A newer pack replaces the whole folder; then run `fork/scripts/brand.py generate` and commit the regenerated files with it.
- `fork/scripts/brand.py check` fails when a file the generator reads has changed since the last generation, so a new pack can't go in without regenerating.
- The pack's own rules apply to VietBrowser: use the logos unchanged, load fonts only from VietBrowser's own servers, and state only what is confirmed.

## Licences

- **Be Vietnam Pro** (`fonts/`): SIL Open Font License 1.1, in `licenses/OFL-be-vietnam-pro.txt`. No Reserved Font Name is declared. The woff2 files are used as delivered, without re-subsetting.
- **Line icons** (`assets/Icons/`): Lucide's ISC licence, with the MIT notice for icons derived from Feather, in `licenses/ISC-lucide.txt`. The pack calls them "Lucide-style, ISC". The designer is asked to confirm their origin. No line icon ships in VietBrowser yet.
- **Logos** (`assets/Apps/`, `assets/Logos/`): the owner's own artwork.

## VietBrowser's departures from the pack

These are generated into VietBrowser's files instead of the pack's values, because the pack's values fall below WCAG 2.2 AA:

| Where | Pack | VietBrowser | Why |
|---|---|---|---|
| Text-field border on the server pages | `vs-border` (1.32:1 light, 1.45:1 dark against `vs-card`) | `vs-muted-fg` (6.1:1 light, 6.6:1 dark) | WCAG 1.4.11 asks for 3:1 for the boundary of a form control |
| Keyboard focus on text fields | `outline: none` and a 25% tinted glow | `outline: 3px solid var(--vs-ring)`, offset 3px, as on every other control | A visible focus indicator with at least 3:1 contrast |

Generated icons that are mechanical variants of the artwork, not drawings supplied by the designer (design D3, marked [A] there):
- the macOS asset-catalog images, which place the artwork at 824/1024 of the canvas from 64 px up, without a shadow;
- the 22 px Linux status-tray icon: one dark colour, with the globe and cursor cut out of the square;
- the logo-and-name images: the icon, then "VietBrowser" in Be Vietnam Pro 700;
- the document and PDF icons for Windows, which use the app icon.

The designer can supply replacements at the paths given in design D3.

## Reported to the pack's owner

Not sent yet (2026-12-10). To send, as generated into the server pages' stylesheet by `fork/scripts/brand.py` (rules `DEPARTURES` and `DARK_MODE_RULES`):

1. **Field borders.** `input[type=text], textarea { border-color: var(--vs-muted-fg); }`. The pack's `vs-border` gives 1.32:1 in light mode and 1.45:1 in dark against `vs-card`; WCAG 2.2 asks for 3:1 for a form control's boundary. `vs-muted-fg` gives 6.1:1 and 6.6:1.
2. **Focus outline on text fields.** `input:focus-visible, textarea:focus-visible { outline: 3px solid var(--vs-ring); outline-offset: 3px; }`, as every other control already has, instead of `outline: none` and a 25% tinted glow.
3. **Dark-mode links.** `@media (prefers-color-scheme: dark) { a:not([class]) { color: var(--vs-secondary); } }`. The pack does this for `data-theme=dark` and `data-theme=system`; VietBrowser's pages have no theme switch, so the rule applies under the system's dark setting alone. This follows the pack rather than departing from it: `vs-primary-strong` on a dark card is only 3.36:1.
