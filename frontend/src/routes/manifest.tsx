import { Navigate } from 'react-router';

import { Permission } from '@/lib/auth/permissions';

import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

import { accountRoutes } from '@/core/account/routes';
import { adminRoutes } from '@/core/admin/routes';
import { routes as authRoutes } from '@/core/auth/routes';
import { LoginRedirect, PracticeRedirect, RootPage } from '@/pages/Root';
import { accountCards, adminPages, moduleRoutes } from '@/routes/modules';

const AboutPage = lazyPage(() => import('@/pages/About'), 'AboutPage');
const PrivacyPage = lazyPage(() => import('@/pages/Privacy'), 'PrivacyPage');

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
  ...authRoutes,
  ...accountRoutes(accountCards),

  // ── Dashboard shell ─────────────────────────────────────────────────────
  // Sections of the dashboard. A section checks its own permission and shows
  // a "no access" card: the guards' permission fallback is `/`, which would
  // bounce a signed-in user straight back here.
  // Releases before 2.0.0 had the Now screen here and Freelance under /practice.
  shell('/now', <Navigate to="/tasks" replace />),
  shell('/practice/*', <PracticeRedirect />),

  // ── Modules (modules/<name>/index.ts, listed in ./modules.ts) ───────────
  ...moduleRoutes,

  ...adminRoutes(adminPages),
];

/** The permission a guard implies, for nav-link filtering in Nav.tsx. */
export function guardPermission(entry: RouteEntry): number {
  if (entry.guard === 'admin') return Permission.Administer;
  return entry.requirePermission ?? Permission.None;
}
