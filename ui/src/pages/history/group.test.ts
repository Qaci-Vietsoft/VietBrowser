import { describe, expect, it } from 'vitest';
import { groupByDay } from './group';

const TZ = 'Asia/Ho_Chi_Minh';
// 2026-01-15 10:00 in Asia/Ho_Chi_Minh (UTC+7).
const NOW = Date.UTC(2026, 0, 15, 3, 0);
const HOUR = 3_600_000;

const entry = (id: number, visitMs: number) => ({ id, url: `https://e${id}.example/`, title: `E${id}`, visitMs });

describe('groupByDay', () => {
  it('groups newest-first visits under Today, Yesterday and long dates', () => {
    const entries = [entry(1, NOW - HOUR), entry(2, NOW - 2 * HOUR), entry(3, NOW - 14 * HOUR), entry(4, NOW - 72 * HOUR)];
    const vi = groupByDay(entries, NOW, 'vi', TZ);
    expect(vi.map((g) => g.heading)).toEqual(['Hôm nay', 'Hôm qua', 'Thứ Hai, 12 tháng 1, 2026']);
    expect(vi.map((g) => g.entries.map((e) => e.id))).toEqual([[1, 2], [3], [4]]);
    const en = groupByDay(entries, NOW, 'en', TZ);
    expect(en.map((g) => g.heading)).toEqual(['Today', 'Yesterday', 'Monday, January 12, 2026']);
  });

  it('returns no groups for no visits', () => {
    expect(groupByDay([], NOW, 'vi', TZ)).toEqual([]);
  });
});
