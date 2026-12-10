"""The pages a warning links to (add-scam-and-login-protection, task 4.4, D2).

  GET  /help/<name>?hl=<locale>   a help page from docs/help/<name>.<vi|en>.md,
                                  in Vietnamese for a "vi" locale, else English
  GET  /report?url=<address>&hl=  the "report a mistake" page for a blocked
                                  address: which list has it and from which
                                  source, and a form to report it as safe
  POST /report                    the form: address, comment, language

The browser opens these pages only when the user clicks a link on a warning
page (patch 0020): nothing about a warning reaches the server otherwise.

The server keeps received reports in memory only, without the sender's
address, and forwards them nowhere: where reports go and who reviews them is
an open owner decision (fork-decisions.md). The access log names the page,
never the reported address or the comment.
"""
from __future__ import annotations

import html
import re
from pathlib import Path

from . import proto

# docs/help in the repository: services/security-server/vbsecurity/pages.py
DEFAULT_HELP_DIR = Path(__file__).resolve().parents[3] / "docs" / "help"
HELP_NAME_RE = re.compile(r"^[a-z][a-z0-9-]{0,40}$")
MAX_URL = 2048
MAX_COMMENT = 1000
MAX_FORM_BYTES = 8192

# Headers for every page: no scripts, no outside resources, forms post here.
PAGE_HEADERS = {
    "Content-Security-Policy": "default-src 'none'; style-src 'unsafe-inline'; "
                               "form-action 'self'; base-uri 'none'; frame-ancestors 'none'",
    "X-Content-Type-Options": "nosniff",
    "Referrer-Policy": "no-referrer",
}

STYLE = """
body { font: 16px/1.5 system-ui, sans-serif; margin: 0; color: #202124; }
main { max-width: 42rem; margin: 2rem auto; padding: 0 1rem; }
h1 { font-size: 1.6rem; } h2 { font-size: 1.25rem; margin-top: 2rem; }
h3 { font-size: 1.05rem; }
blockquote { margin: 1rem 0; padding: .5rem 1rem; background: #fef7e0;
             border-left: 4px solid #f9ab00; }
.address { font-family: monospace; word-break: break-all; padding: .5rem;
           background: #f1f3f4; }
textarea { width: 100%; min-height: 6rem; font: inherit; }
button { font: inherit; padding: .5rem 1.25rem; }
"""

TEXT = {
    "en": {
        "report_title": "Report a wrong warning",
        "intro": "VietBrowser warned you about this address:",
        "no_address": "No address was given.",
        "listed": "It is on VietBrowser's list of {kinds}. Source: {sources}.",
        "not_listed": "This address is not on VietBrowser's lists now.",
        "draft": "Draft: VietBrowser has not yet set up the review of reports. "
                 "This page is for testing.",
        "explain": "If you think the site is safe, you can report it here.",
        "what_is_sent": "Sending the report sends the address above and your comment "
                        "to VietBrowser's security server. The server does not record "
                        "your IP address.",
        "comment": "Why do you think the site is safe? (optional)",
        "send": "Send report",
        "thanks_title": "Thank you",
        "thanks": "Your report was received.",
        "bad_report": "The report could not be read. Go back and try again.",
        "help_link": "How VietBrowser protects you",
        "not_found": "Page not found.",
    },
    "vi": {
        "report_title": "Báo cáo cảnh báo sai",
        "intro": "VietBrowser đã cảnh báo bạn về địa chỉ này:",
        "no_address": "Không có địa chỉ nào được gửi kèm.",
        "listed": "Địa chỉ này nằm trong danh sách {kinds} của VietBrowser. "
                  "Nguồn: {sources}.",
        "not_listed": "Hiện địa chỉ này không có trong danh sách của VietBrowser.",
        "draft": "Bản nháp: VietBrowser chưa thiết lập quy trình xem xét báo cáo. "
                 "Trang này dùng để thử nghiệm.",
        "explain": "Nếu bạn cho rằng trang web này an toàn, bạn có thể báo cáo tại đây.",
        "what_is_sent": "Khi gửi báo cáo, địa chỉ trên và ghi chú của bạn được gửi đến "
                        "máy chủ bảo mật của VietBrowser. Máy chủ không ghi lại địa chỉ "
                        "IP của bạn.",
        "comment": "Vì sao bạn cho rằng trang web này an toàn? (không bắt buộc)",
        "send": "Gửi báo cáo",
        "thanks_title": "Cảm ơn bạn",
        "thanks": "Chúng tôi đã nhận được báo cáo của bạn.",
        "bad_report": "Không đọc được báo cáo. Hãy quay lại và thử lại.",
        "help_link": "Cách VietBrowser bảo vệ bạn",
        "not_found": "Không tìm thấy trang.",
    },
}

LANGUAGE_NAMES = {"vi": "Tiếng Việt", "en": "English"}

# What each list holds, for the report page.
KINDS = {
    "en": {"SOCIAL_ENGINEERING": "scam and phishing sites", "MALWARE_THREAT": "malware sites",
           "UNWANTED_SOFTWARE": "sites with harmful software",
           "MALICIOUS_BINARY": "malware downloads"},
    "vi": {"SOCIAL_ENGINEERING": "trang web lừa đảo",
           "MALWARE_THREAT": "trang web phát tán phần mềm độc hại",
           "UNWANTED_SOFTWARE": "trang web có phần mềm gây hại",
           "MALICIOUS_BINARY": "tệp tải xuống chứa phần mềm độc hại"},
}


def language(hl: str | None) -> str:
    """"vi" for a Vietnamese locale (vi, vi-VN), else "en"."""
    return "vi" if (hl or "").lower().replace("_", "-").split("-")[0] == "vi" else "en"


def page(lang: str, title: str, body: str) -> bytes:
    return (f'<!DOCTYPE html>\n<html lang="{lang}"><head><meta charset="utf-8">'
            f'<meta name="viewport" content="width=device-width, initial-scale=1">'
            f"<title>{html.escape(title)}</title><style>{STYLE}</style></head>"
            f"<body><main>{body}</main></body></html>\n").encode("utf-8")


# --- Help pages ---------------------------------------------------------------

def _inline(text: str) -> str:
    def link(match: re.Match) -> str:
        label, href = match.group(1), html.unescape(match.group(2))
        other = re.fullmatch(r"([a-z][a-z0-9-]*)\.(vi|en)\.md", href)
        if other:  # another language's file of a help page: its address here
            href = f"/help/{other.group(1)}?hl={other.group(2)}"
            if label == html.escape(match.group(2), quote=False):
                label = LANGUAGE_NAMES[other.group(2)]
        if not re.match(r"^(https://|/|#)", href):
            return label
        return f'<a href="{html.escape(href)}">{label}</a>'
    text = html.escape(text, quote=False)
    text = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", text)
    text = re.sub(r"`([^`]+)`", r"<code>\1</code>", text)
    return re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", link, text)


def render_markdown(text: str) -> tuple[str, str]:
    """The help pages' Markdown (headings, paragraphs, "- " lists, "> "
    quotes, bold, code, links) as HTML, and the first heading."""
    out: list[str] = []
    title = ""
    block: list[str] = []
    kind = ""  # "p", "ul" or "quote"

    def flush() -> None:
        nonlocal block, kind
        if kind == "ul":
            out.append("<ul>" + "".join(f"<li>{_inline(i)}</li>" for i in block) + "</ul>")
        elif kind == "quote":
            out.append(f"<blockquote><p>{_inline(' '.join(block))}</p></blockquote>")
        elif kind == "p":
            out.append(f"<p>{_inline(' '.join(block))}</p>")
        block, kind = [], ""

    for raw in text.splitlines():
        line = raw.rstrip()
        stripped = line.strip()
        heading = re.match(r"^(#{1,3}) (.+)$", line)
        if not stripped:
            flush()
        elif heading:
            flush()
            level = len(heading.group(1))
            title = title or heading.group(2)
            out.append(f"<h{level}>{_inline(heading.group(2))}</h{level}>")
        elif line.startswith("> ") or line == ">":
            if kind != "quote":
                flush()
                kind = "quote"
            block.append(line[2:])
        elif line.startswith("- "):
            if kind != "ul":
                flush()
                kind = "ul"
            block.append(line[2:])
        elif kind == "ul" and raw.startswith("  "):
            block[-1] += " " + stripped
        else:
            if kind != "p":
                flush()
                kind = "p"
            block.append(stripped)
    flush()
    return "\n".join(out), title


def help_page(name: str, hl: str | None, help_dir: Path = DEFAULT_HELP_DIR
              ) -> tuple[int, bytes]:
    lang = language(hl)
    path = help_dir / f"{name}.{lang}.md"
    if not HELP_NAME_RE.match(name) or not path.is_file():
        return 404, page(lang, TEXT[lang]["not_found"],
                         f"<p>{TEXT[lang]['not_found']}</p>")
    body, title = render_markdown(path.read_text(encoding="utf-8"))
    return 200, page(lang, title, body)


# --- The report page -----------------------------------------------------------

def reported_address(value: str | None) -> str:
    """The address to report, if it is a plausible web address."""
    value = (value or "").strip()
    if len(value) > MAX_URL or not re.match(r"^https?://[^\s/]+", value):
        return ""
    return value


def report_page(url: str, hl: str | None, listings: list[tuple[str, list[str]]]) -> bytes:
    """`listings`: (threat type name, sources) for each list that has an entry
    that makes the browser warn about `url`."""
    lang = language(hl)
    t = TEXT[lang]
    parts = [f"<h1>{t['report_title']}</h1>", f"<blockquote><p>{t['draft']}</p></blockquote>"]
    if not url:
        parts.append(f"<p>{t['no_address']}</p>")
    else:
        parts.append(f"<p>{t['intro']}</p>")
        parts.append(f'<p class="address">{html.escape(url)}</p>')
        if listings:
            kinds = ", ".join(KINDS[lang].get(name, name) for name, _ in listings)
            sources = ", ".join(sorted({s for _, ss in listings for s in ss}))
            parts.append("<p>" + html.escape(t["listed"].format(kinds=kinds,
                                                                sources=sources)) + "</p>")
        else:
            parts.append(f"<p>{t['not_listed']}</p>")
        parts.append(f"<p>{t['explain']}</p>")
        parts.append(
            '<form method="post" action="/report">'
            f'<input type="hidden" name="url" value="{html.escape(url)}">'
            f'<input type="hidden" name="hl" value="{lang}">'
            f'<p><label for="comment">{t["comment"]}</label><br>'
            f'<textarea id="comment" name="comment" maxlength="{MAX_COMMENT}"></textarea></p>'
            f"<p>{t['what_is_sent']}</p>"
            f'<p><button type="submit">{t["send"]}</button></p></form>')
    parts.append(f'<p><a href="/help/safe-browsing?hl={lang}">{t["help_link"]}</a></p>')
    return page(lang, t["report_title"], "\n".join(parts))


def report_received_page(hl: str | None, ok: bool) -> bytes:
    lang = language(hl)
    t = TEXT[lang]
    body = (f"<h1>{t['thanks_title']}</h1><p>{t['thanks']}</p>" if ok
            else f"<h1>{t['report_title']}</h1><p>{t['bad_report']}</p>")
    body += f'<p><a href="/help/safe-browsing?hl={lang}">{t["help_link"]}</a></p>'
    return page(lang, t["thanks_title"] if ok else t["report_title"], body)


def threat_name(threat_type: int) -> str:
    return {v: k for k, v in proto.THREAT_TYPES.items()}.get(threat_type, str(threat_type))
