"""What a provider returns, and how it fails (design D4).

A provider has a display name (shown to the user when asking for consent), a
model name, and summarize(title, text, language, max_output_tokens), which
returns a Summary or raises ProviderError with one of ERROR_CODES.
"""
from __future__ import annotations

from dataclasses import dataclass
from typing import Protocol

# Error codes the browser knows (design D4). "too_large" and "rate_limited"
# come from the gateway itself; the others from the provider.
ERROR_CODES = frozenset({
    "too_large", "rate_limited", "provider_refused", "provider_auth",
    "provider_unavailable", "no_summary", "bad_request"})

MAX_POINTS = 5


@dataclass(frozen=True)
class Point:
    text: str
    sources: tuple[str, ...]

    def to_json(self) -> dict:
        return {"text": self.text, "sources": list(self.sources)}


@dataclass(frozen=True)
class Summary:
    points: tuple[Point, ...]
    model: str
    input_tokens: int = 0
    output_tokens: int = 0

    def to_json(self) -> dict:
        return {"points": [p.to_json() for p in self.points], "model": self.model,
                "usage": {"input_tokens": self.input_tokens,
                          "output_tokens": self.output_tokens}}


class ProviderError(Exception):
    """A summary could not be made. Only the code reaches the browser and the
    log; the detail, which may come from the provider, never does."""

    def __init__(self, code: str, detail: str = "") -> None:
        if code not in ERROR_CODES:
            raise ValueError(f"unknown error code {code!r}")
        super().__init__(code)
        self.code = code
        self.detail = detail


class Provider(Protocol):
    display_name: str
    model: str

    def summarize(self, title: str, text: str, language: str,
                  max_output_tokens: int) -> Summary: ...
