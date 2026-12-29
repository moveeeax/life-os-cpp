// The areas of life, with their colour: tasks and goals file their rows under them.
import type { components } from '@/lib/api/schema.gen';

export type Area = components['schemas']['Task']['area'];

export const AREAS: { key: Area; label: string; dot: string }[] = [
  { key: 'finance', label: 'Finance', dot: 'bg-success-500' },
  { key: 'travel', label: 'Travel', dot: 'bg-blue-500' },
  { key: 'health', label: 'Health', dot: 'bg-error-500' },
  { key: 'growth', label: 'Growth', dot: 'bg-violet-500' },
  { key: 'relationships', label: 'Relationships', dot: 'bg-orange-500' },
  { key: 'projects', label: 'Projects', dot: 'bg-gray-400' },
];

export const areaOf = (key: Area) => AREAS.find((a) => a.key === key) ?? AREAS[AREAS.length - 1];
