import test from 'node:test';
import assert from 'node:assert/strict';
import { formatPlaytime, formatPlaytimeShort, formatLastPlayed, formatLastPlayedDay } from '../src/features/library/playtime.ts';

test('playtime preserves seconds, minutes and hours without wrapping at one day', () => {
  assert.equal(formatPlaytime(0, 'en'), '0s');
  assert.equal(formatPlaytime(59, 'en'), '59s');
  assert.equal(formatPlaytime(60, 'en'), '1m');
  assert.equal(formatPlaytime(3661, 'en'), '1h 1m 1s');
  assert.equal(formatPlaytime(90000, 'en'), '25h');
  assert.equal(formatPlaytime(null, 'en'), '—');
  for (const locale of ['th', 'zh-CN', 'zh-TW']) assert.ok(formatPlaytime(3661, locale).length > 0);
});
test('last played uses the recorded timestamp and never invents a missing date', () => {
  assert.equal(formatLastPlayed(0, 'en'), null);
  assert.equal(formatLastPlayed(NaN, 'en'), null);
  assert.equal(formatLastPlayed(1e20, 'en'), null);
  const timestamp = Date.UTC(2026, 9, 9, 12, 30);
  assert.equal(formatLastPlayed(timestamp, 'en'), new Intl.DateTimeFormat('en', { dateStyle: 'medium', timeStyle: 'short' }).format(timestamp));
});
test('short playtime drops seconds once there is a minute to show', () => {
  assert.equal(formatPlaytimeShort(3661, 'en'), '1h 1m');
  assert.equal(formatPlaytimeShort(59, 'en'), '59s');
  assert.equal(formatPlaytimeShort(60, 'en'), '1m');
});
test('last played counts calendar days, not hours, and turns into a date after two weeks', () => {
  const now = new Date(2026, 11, 20, 0, 30).getTime();
  const at = (day: number, hour: number) => formatLastPlayedDay(new Date(2026, 11, day, hour).getTime(), 'en', now);
  assert.equal(at(20, 0), 'today');
  assert.equal(at(19, 23), 'yesterday');
  assert.equal(at(17, 12), '3 days ago');
  assert.equal(at(6, 12), '14 days ago');
  assert.equal(at(5, 12), 'Dec 5, 2026');
  assert.equal(at(25, 12), 'today');
  assert.equal(formatLastPlayedDay(0, 'en', now), null);
  assert.equal(formatLastPlayedDay(NaN, 'en', now), null);
});
