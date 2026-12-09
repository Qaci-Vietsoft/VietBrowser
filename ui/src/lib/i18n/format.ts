// Locale-aware formatting of dates, times and numbers (localization spec: locale-aware
// formatting). Every function takes the language explicitly and formats with its locale
// (`vi-VN` or `en-US`); `timeZone` defaults to the system time zone and exists so that tests
// are deterministic.
import { LOCALES, translate, type Lang } from './catalogs';

const DATE_LONG: Intl.DateTimeFormatOptions = { dateStyle: 'full' };
const DATE_SHORT: Intl.DateTimeFormatOptions = { day: '2-digit', month: '2-digit', year: 'numeric' };
const TIME: Intl.DateTimeFormatOptions = { timeStyle: 'short' };
const CALENDAR_DAY: Intl.DateTimeFormatOptions = {
  year: 'numeric',
  month: 'numeric',
  day: 'numeric',
  calendar: 'gregory',
  numberingSystem: 'latn',
};
const DAY_MS = 86_400_000;

const cache = new Map<string, Intl.DateTimeFormat>();

function dateTimeFormat(
  locale: string,
  kind: string,
  options: Intl.DateTimeFormatOptions,
  timeZone: string | undefined,
): Intl.DateTimeFormat {
  const key = `${locale}|${kind}|${timeZone ?? ''}`;
  let format = cache.get(key);
  if (!format) {
    format = new Intl.DateTimeFormat(locale, timeZone === undefined ? options : { ...options, timeZone });
    cache.set(key, format);
  }
  return format;
}

/** A long date with the weekday: `Thứ Năm, 15 tháng 1, 2026` / `Thursday, January 15, 2026`. */
export function formatDateLong(ms: number, lang: Lang, timeZone?: string): string {
  return dateTimeFormat(LOCALES[lang], 'date-long', DATE_LONG, timeZone).format(ms);
}

/** A numeric date with a four-digit year: `15/01/2026` / `01/15/2026`. */
export function formatDateShort(ms: number, lang: Lang, timeZone?: string): string {
  return dateTimeFormat(LOCALES[lang], 'date-short', DATE_SHORT, timeZone).format(ms);
}

/** A time of day: `14:05` / `2:05 PM`. */
export function formatTime(ms: number, lang: Lang, timeZone?: string): string {
  return dateTimeFormat(LOCALES[lang], 'time', TIME, timeZone).format(ms);
}

/** A number: `1.234.567,89` / `1,234,567.89`. */
export function formatNumber(value: number, lang: Lang, options?: Intl.NumberFormatOptions): string {
  return new Intl.NumberFormat(LOCALES[lang], options).format(value);
}

/** Days since 1970-01-01 of the calendar day that contains `ms` in `timeZone`. */
function calendarDay(ms: number, timeZone: string | undefined): number {
  const parts = dateTimeFormat('en-US', 'calendar-day', CALENDAR_DAY, timeZone).formatToParts(ms);
  const part = (type: Intl.DateTimeFormatPartTypes) => Number(parts.find((p) => p.type === type)?.value);
  return Math.round(Date.UTC(part('year'), part('month') - 1, part('day')) / DAY_MS);
}

/**
 * The history page heading for the day of a visit: the catalog's "Today" or "Yesterday"
 * (`history-today`, `history-yesterday`) relative to `nowMs`, otherwise the long date.
 * Days are calendar days in `timeZone`, so a visit at 23:50 is "Yesterday" ten minutes after
 * midnight.
 */
export function dayHeading(visitMs: number, nowMs: number, lang: Lang, timeZone?: string): string {
  const age = calendarDay(nowMs, timeZone) - calendarDay(visitMs, timeZone);
  if (age === 0) return translate(lang, 'history-today');
  if (age === 1) return translate(lang, 'history-yesterday');
  return formatDateLong(visitMs, lang, timeZone);
}
