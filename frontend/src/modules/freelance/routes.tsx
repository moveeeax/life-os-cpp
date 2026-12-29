import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

const FreelanceDealsPage = lazyPage(
  () => import('@/modules/freelance/pages/Deals'),
  'FreelanceDealsPage',
);
const FreelanceMoneyPage = lazyPage(
  () => import('@/modules/freelance/pages/Money'),
  'FreelanceMoneyPage',
);
const FreelanceMonthsPage = lazyPage(
  () => import('@/modules/freelance/pages/Months'),
  'FreelanceMonthsPage',
);
const FreelanceMonthPage = lazyPage(
  () => import('@/modules/freelance/pages/Month'),
  'FreelanceMonthPage',
);
const FreelanceClientsPage = lazyPage(
  () => import('@/modules/freelance/pages/Clients'),
  'FreelanceClientsPage',
);

export const routes: RouteEntry[] = [
  // ── Freelance — any confirmed user; the module switch is the only gate ────
  shell('/freelance', <FreelanceDealsPage />),
  shell('/freelance/money', <FreelanceMoneyPage />),
  shell('/freelance/months', <FreelanceMonthsPage />),
  shell('/freelance/months/:month', <FreelanceMonthPage />),
  shell('/freelance/clients', <FreelanceClientsPage />),
];
