export function formatPlaytime(seconds: number | null, locale: string): string {
  if (seconds === null || !Number.isFinite(seconds) || seconds < 0) return '—';
  const total = Math.floor(seconds);
  const units: [string, number][] = [['hour', Math.floor(total / 3600)], ['minute', Math.floor(total / 60) % 60], ['second', total % 60]];
  return units.filter(([unit, value]) => value > 0 || (unit === 'second' && total === 0))
    .map(([unit, value]) => new Intl.NumberFormat(locale, { style: 'unit', unit, unitDisplay: 'narrow' }).format(value)).join(' ');
}

/** Whole minutes, for rows where seconds are noise. Under a minute keeps its seconds. */
export function formatPlaytimeShort(seconds: number, locale: string): string {
  return formatPlaytime(seconds >= 60 ? Math.floor(seconds / 60) * 60 : seconds, locale);
}

export function formatLastPlayed(timestamp: number, locale: string): string | null {
  if (!Number.isFinite(timestamp) || timestamp <= 0 || !Number.isFinite(new Date(timestamp).getTime())) return null;
  return new Intl.DateTimeFormat(locale, { dateStyle: 'medium', timeStyle: 'short' }).format(timestamp);
}

const day = 86_400_000;
const relative = new Map<string, Intl.RelativeTimeFormat>();
const dates = new Map<string, Intl.DateTimeFormat>();
/** "today", "yesterday", "5 days ago", then a plain date once it is more than two weeks back. */
export function formatLastPlayedDay(timestamp: number, locale: string, now = Date.now()): string | null {
  const played = new Date(timestamp);
  if (!Number.isFinite(timestamp) || timestamp <= 0 || !Number.isFinite(played.getTime())) return null;
  const midnight = (value: number) => { const date = new Date(value); return Date.UTC(date.getFullYear(), date.getMonth(), date.getDate()); };
  const days = Math.max(0, Math.round((midnight(now) - midnight(timestamp)) / day));
  if (days <= 14) {
    let format = relative.get(locale);
    if (!format) relative.set(locale, format = new Intl.RelativeTimeFormat(locale, { numeric: 'auto' }));
    return format.format(-days, 'day');
  }
  let format = dates.get(locale);
  if (!format) dates.set(locale, format = new Intl.DateTimeFormat(locale, { dateStyle: 'medium' }));
  return format.format(played);
}
