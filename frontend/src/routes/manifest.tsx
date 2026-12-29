import { Navigate } from 'react-router';
import { Shield, ScrollText } from 'lucide-react';

import { Permission } from '@/lib/auth/permissions';

import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

import { routes as healthRoutes } from '@/modules/health/routes';
import { routes as moneyRoutes } from '@/modules/money/routes';
import { routes as tasksRoutes } from '@/modules/tasks/routes';
import { routes as goalsRoutes } from '@/modules/goals/routes';
import { routes as habitsRoutes } from '@/modules/habits/routes';
import { routes as notesRoutes } from '@/modules/notes/routes';
import { routes as freelanceRoutes } from '@/modules/freelance/routes';
import { routes as githubRoutes } from '@/modules/github/routes';
import { routes as travelRoutes } from '@/modules/travel/routes';
import { LoginRedirect, PracticeRedirect, RootPage } from '@/pages/Root';

// The account, sign-up and billing pages are code-split too: they carry zod
// and react-hook-form, which a signed-in visit to a section never needs.
// Layout wraps their Outlet in a <Suspense> boundary.
const AboutPage = lazyPage(() => import('@/pages/About'), 'AboutPage');
const PrivacyPage = lazyPage(() => import('@/pages/Privacy'), 'PrivacyPage');
const RegisterPage = lazyPage(() => import('@/pages/Register'), 'RegisterPage');
const CheckEmailPage = lazyPage(() => import('@/pages/CheckEmail'), 'CheckEmailPage');
const ConfirmEmailPage = lazyPage(() => import('@/pages/ConfirmEmail'), 'ConfirmEmailPage');
const ConfirmChangeEmailPage = lazyPage(
  () => import('@/pages/ConfirmChangeEmail'),
  'ConfirmChangeEmailPage',
);
const UnconfirmedPage = lazyPage(() => import('@/pages/Unconfirmed'), 'UnconfirmedPage');
const ProfilePage = lazyPage(() => import('@/pages/Profile'), 'ProfilePage');
const ChangePasswordPage = lazyPage(() => import('@/pages/ChangePassword'), 'ChangePasswordPage');
const ChangeEmailPage = lazyPage(() => import('@/pages/ChangeEmail'), 'ChangeEmailPage');
const RequestResetPage = lazyPage(() => import('@/pages/RequestReset'), 'RequestResetPage');
const ResetPasswordPage = lazyPage(() => import('@/pages/ResetPassword'), 'ResetPasswordPage');
const JoinFromInvitePage = lazyPage(() => import('@/pages/JoinFromInvite'), 'JoinFromInvitePage');
const BillingPage = lazyPage(() => import('@/pages/Billing'), 'BillingPage');
const BillingReturnPage = lazyPage(() => import('@/pages/BillingReturn'), 'BillingReturnPage');
const BillingCancelPage = lazyPage(() => import('@/pages/BillingCancel'), 'BillingCancelPage');

// Admin pages are code-split: a logged-out visitor on /login should not pull
// the whole admin bundle. lazyPage maps each page's named export to the
// `default` React.lazy needs, without per-page barrel files. App.tsx wraps
// these routes in a <Suspense> boundary.
// The Health section pulls in the chart library; keep it out of the sign-in bundle.
const AdminDashboardPage = lazyPage(() => import('@/pages/admin/Dashboard'), 'AdminDashboardPage');
const AdminUsersPage = lazyPage(() => import('@/pages/admin/Users'), 'AdminUsersPage');
const AdminUserDetailPage = lazyPage(
  () => import('@/pages/admin/UserDetail'),
  'AdminUserDetailPage',
);
const AdminInviteUserPage = lazyPage(
  () => import('@/pages/admin/InviteUser'),
  'AdminInviteUserPage',
);
const AdminRolesPage = lazyPage(() => import('@/pages/admin/Roles'), 'AdminRolesPage');
const AdminJobsPage = lazyPage(() => import('@/pages/admin/Jobs'), 'AdminJobsPage');
const AdminAuditPage = lazyPage(() => import('@/pages/admin/Audit'), 'AdminAuditPage');
const AdminLibraryPage = lazyPage(() => import('@/pages/admin/Library'), 'AdminLibraryPage');
const AdminBillingPage = lazyPage(() => import('@/pages/admin/Billing'), 'AdminBillingPage');

/**
 * Single routes manifest — THE source of truth for both:
 *   - App.tsx, which renders <Route>s grouped by `guard`, and
 *   - Nav.tsx, which renders the (permission-filtered) nav links.
 *
 * Keeping route ↔ nav in one array kills the drift where a page was
 * mounted but never linked (or linked but mounted under the wrong guard).
 * Add a page by appending one entry here; `scripts/new-react-page.sh`
 * automates the append.
 *
 * Guard semantics (mirror App.tsx's old layout-route groups 1:1):
 *   - 'public'    — no auth required.
 *   - 'auth'      — any signed-in user (confirmed or not). Used by
 *                   /unconfirmed so an unconfirmed user can still land.
 *   - 'confirmed' — signed in AND email-confirmed.
 *   - 'admin'     — signed in, confirmed, AND Permission.Administer
 *                   (the 0x40000000 sentinel bit, not 0xff).
 *
 * `navLabel` opts a route into the top nav. `navIcon` (a lucide icon
 * component) renders before the label. Routes with a dynamic `:param`
 * segment never belong in the nav, so they simply omit `navLabel`.
 *
 * `requirePermission` lets a non-admin route still gate on a specific
 * bit; admin routes imply Permission.Administer via their guard, so they
 * don't repeat it.
 */
export type { RouteEntry, RouteGuard, RouteLayout } from '@/lib/routes';

export const routes: RouteEntry[] = [
  // ── Public ────────────────────────────────────────────────────────────
  // `/` is the sign-in form for a guest and a redirect to the dashboard for
  // a signed-in user. It keeps the 'Home' nav label so the classic top nav
  // still has a way back to the dashboard.
  { path: '/', element: <RootPage />, guard: 'public', navLabel: 'Home', layout: 'bare' },
  { path: '/about', element: <AboutPage />, guard: 'public', navLabel: 'About' },
  { path: '/privacy', element: <PrivacyPage />, guard: 'public' },
  { path: '/login', element: <LoginRedirect />, guard: 'public', layout: 'bare' },
  { path: '/register', element: <RegisterPage />, guard: 'public' },
  { path: '/account/check-email', element: <CheckEmailPage />, guard: 'public' },
  { path: '/account/confirm/:token', element: <ConfirmEmailPage />, guard: 'public' },
  // Public on purpose: the link lands in the NEW mailbox, where the user
  // may not have a session. The token itself authenticates. v6 ranks the
  // static /account/change-email (confirmed, below) above this :token
  // segment, so they don't conflict.
  {
    path: '/account/change-email/:token',
    element: <ConfirmChangeEmailPage />,
    guard: 'public',
  },
  { path: '/account/reset-password', element: <RequestResetPage />, guard: 'public' },
  { path: '/account/reset-password/:token', element: <ResetPasswordPage />, guard: 'public' },
  {
    path: '/account/join-from-invite/:token',
    element: <JoinFromInvitePage />,
    guard: 'public',
  },

  // ── Authenticated but possibly unconfirmed ──────────────────────────────
  { path: '/unconfirmed', element: <UnconfirmedPage />, guard: 'auth' },

  // ── Authenticated + confirmed ───────────────────────────────────────────
  { path: '/account', element: <ProfilePage />, guard: 'confirmed' },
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

  // ── Dashboard shell ─────────────────────────────────────────────────────
  // Sections of the dashboard. A section checks its own permission and shows
  // a "no access" card: the guards' permission fallback is `/`, which would
  // bounce a signed-in user straight back here.
  // Releases before 2.0.0 had the Now screen here and Freelance under /practice.
  shell('/now', <Navigate to="/tasks" replace />),
  shell('/practice/*', <PracticeRedirect />),

  // ── Modules (modules/<name>/routes.tsx) ─────────────────────────────────
  ...healthRoutes,
  ...moneyRoutes,
  ...tasksRoutes,
  ...goalsRoutes,
  ...habitsRoutes,
  ...notesRoutes,
  ...freelanceRoutes,
  ...githubRoutes,
  ...travelRoutes,

  // ── Admin — gated by Permission.Administer (0x40000000 sentinel) ────────
  {
    path: '/admin',
    element: <AdminDashboardPage />,
    guard: 'admin',
    navLabel: 'Admin',
    navIcon: Shield,
  },
  { path: '/admin/users', element: <AdminUsersPage />, guard: 'admin' },
  { path: '/admin/users/:id', element: <AdminUserDetailPage />, guard: 'admin' },
  { path: '/admin/invite', element: <AdminInviteUserPage />, guard: 'admin' },
  { path: '/admin/roles', element: <AdminRolesPage />, guard: 'admin' },
  { path: '/admin/jobs', element: <AdminJobsPage />, guard: 'admin' },
  { path: '/admin/library', element: <AdminLibraryPage />, guard: 'admin' },
  // The library had only wallpapers before; old links land on it.
  { path: '/admin/wallpapers', element: <Navigate to="/admin/library" replace />, guard: 'admin' },

  // ── Audit — read-only, gated on kAuditRead (0x02) rather than full ──────
  // Administer. A 'confirmed' guard + requirePermission means App.tsx wraps
  // it in a ProtectedRoute for the AuditRead bit and Nav filters the link by
  // it; full admins (the Administer sentinel) satisfy every check, so they
  // see it too.
  {
    path: '/admin/audit',
    element: <AdminAuditPage />,
    guard: 'confirmed',
    requirePermission: Permission.AuditRead,
    navLabel: 'Audit',
    navIcon: ScrollText,
  },
  // No navLabel — tiles-only (the /admin dashboard tile is
  // the entry point, not the top nav).
  { path: '/admin/billing', element: <AdminBillingPage />, guard: 'admin' },
];

/** The permission a guard implies, for nav-link filtering in Nav.tsx. */
export function guardPermission(entry: RouteEntry): number {
  if (entry.guard === 'admin') return Permission.Administer;
  return entry.requirePermission ?? Permission.None;
}
