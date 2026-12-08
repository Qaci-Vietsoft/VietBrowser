// Grouping of history visits by calendar day (browsing-history: history page, "grouped
// listing"). Visits arrive newest first; each group is headed "Today", "Yesterday" or the
// long date in the UI language (localization: locale-aware formatting).
import type { HistoryEntry } from '../../protocol';
import { dayHeading, type Lang } from '../../lib/i18n';

export interface DayGroup {
  heading: string;
  entries: HistoryEntry[];
}

export function groupByDay(entries: readonly HistoryEntry[], nowMs: number, lang: Lang, timeZone?: string): DayGroup[] {
  const groups: DayGroup[] = [];
  for (const entry of entries) {
    const heading = dayHeading(entry.visitMs, nowMs, lang, timeZone);
    const last = groups[groups.length - 1];
    if (last && last.heading === heading) last.entries.push(entry);
    else groups.push({ heading, entries: [entry] });
  }
  return groups;
}
