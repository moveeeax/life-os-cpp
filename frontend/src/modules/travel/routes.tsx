import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

const TravelTripsPage = lazyPage(() => import('@/modules/travel/pages/Trips'), 'TravelTripsPage');
const TravelDaysPage = lazyPage(() => import('@/modules/travel/pages/Days'), 'TravelDaysPage');
const TravelRulesPage = lazyPage(() => import('@/modules/travel/pages/Rules'), 'TravelRulesPage');
const TravelDocumentsPage = lazyPage(
  () => import('@/modules/travel/pages/Documents'),
  'TravelDocumentsPage',
);
const TravelTripPage = lazyPage(() => import('@/modules/travel/pages/Trip'), 'TravelTripPage');

export const routes: RouteEntry[] = [
  // ── Travel — any confirmed user; the module switch is the only gate ──────
  shell('/travel', <TravelTripsPage />),
  shell('/travel/days', <TravelDaysPage />),
  shell('/travel/rules', <TravelRulesPage />),
  shell('/travel/documents', <TravelDocumentsPage />),
  shell('/travel/trips/:id', <TravelTripPage />),
];
