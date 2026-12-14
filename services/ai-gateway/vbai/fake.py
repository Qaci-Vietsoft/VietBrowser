"""The fake model of test mode (design D11). It never calls a provider: it
turns the first sentences of the text into points that cite them exactly, so
that the browser's source links can be tested."""
from __future__ import annotations

import re

from .summary import MAX_POINTS, ProviderError, Summary, Point

SENTENCE_RE = re.compile(r"[^.!?\n]*[^\s.!?\n][^.!?\n]*[.!?]?")


def sentences(text: str) -> list[str]:
    """Sentences in order, each exactly as it appears in the text."""
    return [m.group(0).strip() for m in SENTENCE_RE.finditer(text) if m.group(0).strip()]


class FakeModel:
    display_name = "Mô hình thử nghiệm (test mode)"
    model = "fake"

    def __init__(self, points: int = 3) -> None:
        self.points = min(points, MAX_POINTS)

    def summarize(self, title: str, text: str, language: str,
                  max_output_tokens: int) -> Summary:
        found = sentences(text)[: self.points]
        if not found:
            raise ProviderError("no_summary")
        points = tuple(Point(text=f"Ý {i}: {s[:120]}", sources=(s,))
                       for i, s in enumerate(found, start=1))
        return Summary(points=points, model=self.model,
                       input_tokens=(len(title) + len(text)) // 4,
                       output_tokens=sum(len(p.text) for p in points) // 4)
