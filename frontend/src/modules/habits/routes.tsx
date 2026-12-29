import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

const HabitsTodayPage = lazyPage(() => import('@/modules/habits/pages/Today'), 'HabitsTodayPage');
const HabitsWeekPage = lazyPage(() => import('@/modules/habits/pages/Week'), 'HabitsWeekPage');

export const routes: RouteEntry[] = [
  // ── Habits — any confirmed user; the module switch is the only gate ──────
  shell('/habits', <HabitsTodayPage />),
  shell('/habits/week', <HabitsWeekPage />),
];
