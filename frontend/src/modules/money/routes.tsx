import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

const MoneyLedgerPage = lazyPage(() => import('@/modules/money/pages/Ledger'), 'MoneyLedgerPage');
const MoneySummaryPage = lazyPage(
  () => import('@/modules/money/pages/Summary'),
  'MoneySummaryPage',
);
const MoneyAccountsPage = lazyPage(
  () => import('@/modules/money/pages/Accounts'),
  'MoneyAccountsPage',
);
const MoneyCategoriesPage = lazyPage(
  () => import('@/modules/money/pages/Categories'),
  'MoneyCategoriesPage',
);
const MoneyCurrenciesPage = lazyPage(
  () => import('@/modules/money/pages/Currencies'),
  'MoneyCurrenciesPage',
);
const MoneyReportsPage = lazyPage(
  () => import('@/modules/money/pages/Reports'),
  'MoneyReportsPage',
);
const MoneyAdvisorPage = lazyPage(
  () => import('@/modules/money/pages/Advisor'),
  'MoneyAdvisorPage',
);

export const routes: RouteEntry[] = [
  // ── Money — any confirmed user; the module switch is the only gate ───────
  shell('/money', <MoneyLedgerPage />),
  shell('/money/summary', <MoneySummaryPage />),
  shell('/money/accounts', <MoneyAccountsPage />),
  shell('/money/categories', <MoneyCategoriesPage />),
  shell('/money/currencies', <MoneyCurrenciesPage />),
  shell('/money/reports', <MoneyReportsPage />),
  shell('/money/advisor', <MoneyAdvisorPage />),
];
