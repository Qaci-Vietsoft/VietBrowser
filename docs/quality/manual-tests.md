# Manual test procedures

Procedures for scenarios that cannot be automated, or whose evidence needs a person (screen
readers, input methods, Windows accessibility settings). `tools/trace` reads this file (design
D12). A procedure counts as tracing its scenarios as soon as it is written. It counts as
`verified` evidence on its platform only when the last row of its results table is `pass`.

## Format

Each procedure is a level-2 heading `## M-<AREA>-<NN>: <title>` followed by:

- `- **Level:** m-linux` or `- **Level:** m-win`
- `- **Covers:**` one or more scenario keys in backticks
- `- **Prerequisites:**` the machine, tools and settings
- Numbered steps and the expected result of each
- A results table. Record every run, including failures:

  | Date | Commit | Environment | Result | Tester |
  |---|---|---|---|---|
  | 2026-12-31 | 0123abcd | Ubuntu 22.04 host, Orca 42.0 | pass | name |

  `Result` is `pass` or `fail`. Keep earlier rows; the last row decides the status.

Procedures are added by the tasks that need them (Group 5 for M-linux, task 6.12 for M-win).

## Procedures

No procedures yet.
