import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

const GoalsPage = lazyPage(() => import('@/modules/goals/pages/Goals'), 'GoalsPage');

export const routes: RouteEntry[] = [
  // ── Goals — any confirmed user; the module switch is the only gate ───────
  shell('/goals', <GoalsPage />),
];
