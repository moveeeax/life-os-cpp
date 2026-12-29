// Tasks on the page: areas with their colour, the effort words, the due label.
export * from './types';
export * from './projects';
export * from './repeat';
import { daysBetween, formatDay, isDay } from '@/lib/dates';

import type { Effort } from './types';

export { AREAS, areaOf } from '@/lib/areas';
export { safeLink } from '@/lib/links';
export { localZone } from '@/lib/zone';

export const EFFORT_LABEL: Record<Effort, string> = {
  '5min': '5 min',
  '30min': '30 min',
  deep: 'deep work',
};

export function dueLabel(
  due: string | null | undefined,
  today: string,
): { text: string; tone: 'late' | 'today' | 'plain' } | null {
  if (!due) return null;
  const d = daysBetween(today, due);
  if (d < 0) return { text: `${-d} ${d === -1 ? 'day' : 'days'} late`, tone: 'late' };
  if (d === 0) return { text: 'today', tone: 'today' };
  if (d === 1) return { text: 'tomorrow', tone: 'plain' };
  return { text: formatDay(due, { locale: 'en-GB' }), tone: 'plain' };
}

/** A due date the API takes: a real day in 1900..2100 (is_calendar_date). */
export function isDueDate(v: string): boolean {
  if (!isDay(v)) return false;
  const y = Number(v.slice(0, 4));
  return y >= 1900 && y <= 2100;
}

/** What a failed phrase parse says to a person; the raw `code: message` stays out of sight. */
export function parseErrorText(error: string | null | undefined): string {
  const code = (error ?? '').split(':')[0].trim();
  const words: Record<string, string> = {
    not_configured: 'The phrase reader is not set up.',
    invalid_answer: 'The reader answered something that is not a task.',
    provider_unavailable: 'The reader is not answering right now.',
    parse_timeout: 'The reader took too long.',
    queue_unavailable: 'The phrase could not be queued.',
    too_many_parses: 'Three phrases are still being read; wait a moment.',
    refusal: 'The reader declined this phrase.',
  };
  return words[code] ?? 'The phrase could not be read.';
}
