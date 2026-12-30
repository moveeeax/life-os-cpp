// The signed-in user about themselves.
import { lazy } from 'react';

import { lazyPage, type AccountCard, type RouteEntry } from '@/lib/routes';

const ProfilePage = lazy(() =>
  import('@/core/account/pages/Profile').then((m) => ({ default: m.ProfilePage })),
);
const ChangePasswordPage = lazyPage(
  () => import('@/core/account/pages/ChangePassword'),
  'ChangePasswordPage',
);
const ChangeEmailPage = lazyPage(
  () => import('@/core/account/pages/ChangeEmail'),
  'ChangeEmailPage',
);
const BillingPage = lazyPage(() => import('@/core/account/pages/Billing'), 'BillingPage');
const BillingReturnPage = lazyPage(
  () => import('@/core/account/pages/BillingReturn'),
  'BillingReturnPage',
);
const BillingCancelPage = lazyPage(
  () => import('@/core/account/pages/BillingCancel'),
  'BillingCancelPage',
);

/** @p cards are the modules' cards on /account. */
export const accountRoutes = (cards: AccountCard[]): RouteEntry[] => [
  { path: '/account', element: <ProfilePage cards={cards} />, guard: 'confirmed' },
  { path: '/account/change-password', element: <ChangePasswordPage />, guard: 'confirmed' },
  { path: '/account/change-email', element: <ChangeEmailPage />, guard: 'confirmed' },
  // Billing (wallet / PayPal top-up). No navLabel — the wallet-balance
  // indicator in Nav's account cluster is the entry point (it only renders
  // when GET /billing/wallet succeeds, i.e. when the billing module is
  // enabled on the backend, so a disabled module leaves zero dangling UI).
  // /billing/return and /billing/cancel are PayPal's redirect targets
  // (billing.paypal.return_url / cancel_url, docs/CONFIG.md).
  { path: '/billing', element: <BillingPage />, guard: 'confirmed' },
  { path: '/billing/return', element: <BillingReturnPage />, guard: 'confirmed' },
  { path: '/billing/cancel', element: <BillingCancelPage />, guard: 'confirmed' },
];
