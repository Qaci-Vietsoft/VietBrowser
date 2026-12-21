# The model gateway, development version

How to run the gateway that the page summary talks to (change [`add-ai-page-summary`](../../openspec/changes/add-ai-page-summary/proposal.md), design D2 to D4 and D11). The gateway holds the provider key, so the browser never does (spec `model-gateway`). It lives in [`services/ai-gateway/`](../../services/ai-gateway/).

Every command here runs from the repository root unless it says otherwise.

## Rules for the key

- The key lives in `~/.config/vietbrowser-dev/ai.env`, outside the repository. The repository is public.
- Only you can read the file (`chmod 600`). The gateway refuses to start otherwise.
- Never paste the key into a chat, a command line, an issue or a file in the repository.
- `verify.py keys` fails any build that contains a key, and a unit test scans the repository's tracked files for one.

## 1. Install the gateway's packages

```sh
python3 -m venv ~/.venvs/vietbrowser-ai
~/.venvs/vietbrowser-ai/bin/pip install -r services/ai-gateway/requirements.txt
```

Test mode and `tests/test_vbai.py` need none of these. Only the Claude provider does.

## 2. Give the gateway a key

**Without a key: sign in.** Run `ant auth login` once. It signs you in to a Claude Console account in your browser. The gateway then uses that sign-in when the key file has no key. If Claude Code warns that its own `/login` is expiring or has ended, run `/login` in Claude Code first. Otherwise Claude Code can switch to this sign-in without asking, which sends the conversation so far to the Console organization and bills it.

**With an API key.** Create a key in the Claude Console (API Keys), then run this in your own terminal. The key is typed at a hidden prompt, so it is not shown and does not go into the shell history:

```sh
mkdir -p ~/.config/vietbrowser-dev && chmod 700 ~/.config/vietbrowser-dev
read -rsp "Claude API key: " K; echo
( umask 077; printf 'ANTHROPIC_API_KEY=%s\nANTHROPIC_MODEL=claude-opus-5-5\n' "$K" > ~/.config/vietbrowser-dev/ai.env )
unset K
```

Check the file without printing the key:

```sh
ls -l ~/.config/vietbrowser-dev/ai.env                                 # -rw-------
grep -c '^ANTHROPIC_API_KEY=sk-ant-' ~/.config/vietbrowser-dev/ai.env  # 1
```

### Settings in the key file

| Name | Default | Meaning |
|---|---|---|
| `ANTHROPIC_API_KEY` | empty | The key. Empty means the SDK's own lookup: `ANTHROPIC_API_KEY` in the environment, or the `ant auth login` sign-in. |
| `ANTHROPIC_MODEL` | `claude-opus-5-5` | The model. |
| `VB_AI_MAX_TEXT_CHARS` | 40000 | The longest page text accepted. The browser cuts pages to this length. |
| `VB_AI_MAX_REQUESTS_PER_HOUR` | 60 | Summaries per hour. More are refused until the hour has passed. |
| `VB_AI_MAX_OUTPUT_TOKENS` | 8000 | The cap on one answer, thinking included. |

Restart the gateway after changing a setting. The browser needs no change.

### Choosing the model, and what a summary costs

The prices are the Claude API's list prices per million tokens, input / output. The cost is for a page of about 5,000 tokens and an answer of about 600, before thinking tokens:

| `ANTHROPIC_MODEL` | Price | About per summary | Notes |
|---|---|---|---|
| `claude-opus-5-5` | 4 / 20 USD | 0.03 USD | Default; the best summaries. Refusals fall back to another model on the server side. |
| `claude-sonnet-5-5` | 2 / 10 USD | 0.016 USD | |
| `claude-haiku-5-5` | 0.10 / 0.50 USD | 0.001 USD | Fastest and cheapest. No server-side fallback. |

Vietnamese text uses more tokens than English text of the same length. The gateway's log records the real token counts of every summary.

## 3. Start the gateway

**Test mode**, with a fake model: no key, no cost, nothing leaves the machine. Test mode reads no key file unless one is given with `--env-file`, and refuses to start if it is given a key.

```sh
cd services/ai-gateway
python3 -m vbai.server --test-mode
```

From another terminal:

```sh
curl -s http://127.0.0.1:8766/v1/info
curl -s -X POST http://127.0.0.1:8766/v1/summary -H 'Content-Type: application/json' \
  --data '{"title":"Thời tiết","text":"Hà Nội có mưa lớn vào chiều nay. Gió mạnh!","language":"vi","truncated":false}'
curl -s http://127.0.0.1:8766/test/requests    # what the gateway received
curl -s -X POST http://127.0.0.1:8766/test/reset
```

**For real**, with Claude. This reads `~/.config/vietbrowser-dev/ai.env`, or the file given with `--env-file`:

```sh
cd services/ai-gateway
~/.venvs/vietbrowser-ai/bin/python -m vbai.server
```

The first line names the provider, the model and where the settings came from. The gateway listens on `127.0.0.1:8766`; `--bind` and `--port` change that. Every other program on this machine can use it too, so stop it when you are done (Ctrl+C).

What the gateway logs: the time, the endpoint, the status, the sizes, the model, the token counts and the time taken. It never logs the page text, the title, the summary, the key or any address.

## 4. Point the browser at it

A development build takes the gateway's address on the command line (task 2.2 of the change):

```sh
~/vb-chromium/src/out/linux-dev/vietbrowser --vietbrowser-ai-gateway-url=http://127.0.0.1:8766
```

Release builds take it only from the build setting `vietbrowser_ai_gateway_url` in `fork/src/vietbrowser/build/config.gni`, which must be HTTPS. It stays empty until the owner answers Q3 (who pays for AI) and approves a provider agreement. With no address, the feature shows as unavailable.

## 5. Tests

```sh
python3 -m unittest discover -s services/ai-gateway/tests                       # Claude tests skipped
~/.venvs/vietbrowser-ai/bin/python -m unittest discover -s services/ai-gateway/tests  # all
```

No test calls a paid provider: the Claude provider's tests use a fake SDK client.

## Errors the browser may show

| Gateway answer | Usual cause | What to do |
|---|---|---|
| `provider_auth` | The key is wrong, revoked, or has no access to the model. | Check the key in the Console; replace it in the key file. |
| `provider_unavailable` | No network, Anthropic overloaded or rate-limiting, or an unknown `ANTHROPIC_MODEL`. | Look at the gateway's log line: it names the error type. |
| `rate_limited` | `VB_AI_MAX_REQUESTS_PER_HOUR` reached. | Wait, or raise the limit. |
| `too_large` | The page text is over `VB_AI_MAX_TEXT_CHARS`. | The browser cuts pages before sending, so this points to a browser bug. |
| `provider_refused` | Claude declined the page. | Nothing to fix. |
| `no_summary` | The answer had no point with a source in the page. | Try again; report the page if it keeps happening. |
