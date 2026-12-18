# Ideas from other projects

VietBrowser's own code sometimes takes an idea from another open-source project. This page credits those projects, says which ideas were taken and where, and keeps their licence notices. No code from these projects is shipped in VietBrowser unless a row below says so.

Outside projects cloned for reference live in `external/`, which git ignores (`.gitignore`), so they are never committed.

## The AI agent (`add-ai-agent`, design D2)

The change [`add-ai-agent`](../../openspec/changes/add-ai-agent/design.md) lets Claude Code, on the user's own computer, control VietBrowser through a connector that speaks the Model Context Protocol (MCP). On 2026-12-18 the developer pointed to two projects that do something similar for Chrome. They were cloned into `external/` that day.

| Project | Commit | Licence | Used by VietBrowser |
|---|---|---|---|
| [browser-use/browser-harness](https://github.com/browser-use/browser-harness) | `7e378be413d4d16eefd72b7592453b8d5cafea17` (2026-12-08) | MIT (its `LICENSE`, notice below) | Ideas only, listed below. No code is shipped. |
| open-claude-in-chrome | `6a37c291f92c038f85807b77afe6ab1205d7752c` (2026-09-22) | Its README says MIT, but its `LICENSE` file is the PolyForm Noncommercial License 1.0.0 (recorded in the proposal of `add-ai-agent`, 2026-12-18) | **Not used.** Only its README was read. |

### browser-harness: the ideas taken

browser-harness drives Chrome over the DevTools Protocol (CDP), from Python, through Chromium's own remote debugging. VietBrowser does not use that path (design D1), and none of browser-harness's code is copied, adapted or shipped. Its telemetry, its cloud sign-in, its CAPTCHA solver and its "stealth" features are not reproduced. Three ideas from its documentation (`SKILL.md`) shaped VietBrowser's tools:

| Idea | Where in VietBrowser |
|---|---|
| Finding elements through the accessibility tree (`Accessibility.getFullAXTree`), each node carrying its `backendDOMNodeId`, instead of from screenshots; and clicking at the centre of the element's box (`DOM.getBoxModel`) | The tools `read_page` and `find`, and the references that `click`, `type`, `scroll` and `set_value` take (`fork/src/vietbrowser/browser/ai_agent/agent_tools.cc`) |
| Typing text with `Input.insertText`, so that any text, Vietnamese with diacritics included, arrives exactly, without an input method | The tool `type` (same file) |
| Marking a tab for the person to act in ("handoff") rather than having the agent push through a sign-in or a challenge | The tool `hand_over` and the bar's "Tiếp tục" button (`agent_session.cc`, `agent_bar.cc`) |

The MIT licence notice of browser-harness:

```
MIT License

Copyright (c) 2026 Browser Use

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### open-claude-in-chrome: why it is not used

- **Licence.** Its `LICENSE` file is the PolyForm Noncommercial License 1.0.0, although its README says MIT. A noncommercial licence does not allow VietSoft to ship it, or work derived from it, in a product.
- **What it is.** Its README describes it as a reimplementation of Anthropic's Claude in Chrome extension with Anthropic's site blocklist removed ("No blocklist. Navigate anywhere."). VietBrowser does the opposite: the browser enforces a built-in list of blocked sites (design D7).
- **Clean room.** No file of `external/open-claude-in-chrome/` other than its README was opened, copied or adapted (design D2, tasks of `add-ai-agent`). VietBrowser's tool set, tool names and schemas come from the MCP specification and the public DevTools Protocol documentation.
