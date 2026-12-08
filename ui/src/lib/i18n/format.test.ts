import { describe, expect, it } from 'vitest';
import { dayHeading, formatDateLong, formatDateShort, formatNumber, formatTime } from './format';

// Explicit time zones keep the results independent of the machine running the tests.
const HCM = 'Asia/Ho_Chi_Minh'; // UTC+7, no daylight saving time
const NEW_YORK = 'America/New_York';
// 2026-01-15 14:05 in Ho Chi Minh City (a Thursday).
const VISIT = Date.UTC(2026, 0, 15, 7, 5);
const MINUTE = 60_000;
const HOUR = 60 * MINUTE;

describe('locale-aware formatting', () => {
  // covers: localization/locale-aware-formatting#vietnamese-date
  it('formats dates the Vietnamese way when the UI language is Vietnamese', () => {
    expect(formatDateLong(VISIT, 'vi', HCM)).toBe('Thứ Năm, 15 tháng 1, 2026');
    expect(formatDateShort(VISIT, 'vi', HCM)).toBe('15/01/2026');
    expect(formatTime(VISIT, 'vi', HCM)).toBe('14:05');
  });

  it('formats dates the US English way when the UI language is English', () => {
    expect(formatDateLong(VISIT, 'en', HCM)).toBe('Thursday, January 15, 2026');
    expect(formatDateShort(VISIT, 'en', HCM)).toBe('01/15/2026');
    expect(formatTime(VISIT, 'en', HCM).replace(/\s/gu, ' ')).toBe('2:05 PM');
  });

  it('formats numbers per language', () => {
    expect(formatNumber(1234567.89, 'vi')).toBe('1.234.567,89');
    expect(formatNumber(1234567.89, 'en')).toBe('1,234,567.89');
    expect(formatNumber(0.5, 'vi', { style: 'percent' })).toBe('50%');
  });

  it('uses the time zone for the calendar date', () => {
    // 14:05 in Ho Chi Minh City is 02:05 the same day in New York...
    expect(formatDateShort(VISIT, 'vi', NEW_YORK)).toBe('15/01/2026');
    // ...but 03:00 on the 15th in Ho Chi Minh City is still the 14th in New York.
    expect(formatDateShort(Date.UTC(2026, 0, 14, 20), 'vi', NEW_YORK)).toBe('14/01/2026');
  });
});

describe('history day headings', () => {
  // covers: localization/locale-aware-formatting#vietnamese-date
  it('shows Today, Yesterday, then a Vietnamese date', () => {
    const now = VISIT + 2 * HOUR;
    expect(dayHeading(VISIT, now, 'vi', HCM)).toBe('Hôm nay');
    expect(dayHeading(VISIT - 24 * HOUR, now, 'vi', HCM)).toBe('Hôm qua');
    expect(dayHeading(VISIT - 48 * HOUR, now, 'vi', HCM)).toBe('Thứ Ba, 13 tháng 1, 2026');
  });

  it('uses the English catalog for English', () => {
    const now = VISIT + 2 * HOUR;
    expect(dayHeading(VISIT, now, 'en', HCM)).toBe('Today');
    expect(dayHeading(VISIT - 24 * HOUR, now, 'en', HCM)).toBe('Yesterday');
    expect(dayHeading(VISIT - 48 * HOUR, now, 'en', HCM)).toBe('Tuesday, January 13, 2026');
  });

  it('counts calendar days, not 24-hour periods', () => {
    // 23:50 on the 14th, seen at 00:10 on the 15th (Ho Chi Minh City).
    const lateEvening = Date.UTC(2026, 0, 14, 16, 50);
    const justAfterMidnight = Date.UTC(2026, 0, 14, 17, 10);
    expect(dayHeading(lateEvening, justAfterMidnight, 'vi', HCM)).toBe('Hôm qua');
    // 00:10 and 23:50 on the same day are both today.
    expect(dayHeading(justAfterMidnight, Date.UTC(2026, 0, 15, 16, 50), 'vi', HCM)).toBe('Hôm nay');
  });

  it('handles a daylight-saving change (25-hour day) in New York', () => {
    // 2026-11-01 is 25 hours long in New York. 00:30 on Nov 1 seen at 23:30 on Nov 1.
    const start = Date.UTC(2026, 10, 1, 4, 30);
    const end = Date.UTC(2026, 10, 2, 4, 30);
    expect(dayHeading(start, end, 'en', NEW_YORK)).toBe('Today');
    expect(dayHeading(start - HOUR, end, 'en', NEW_YORK)).toBe('Yesterday');
  });

  it('shows a date for a visit in the future (clock change)', () => {
    expect(dayHeading(VISIT + 48 * HOUR, VISIT, 'vi', HCM)).toBe('Thứ Bảy, 17 tháng 1, 2026');
  });
});
