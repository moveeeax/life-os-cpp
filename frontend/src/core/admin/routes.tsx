// Managing others and the system.
import { lazy } from 'react';
import { Navigate } from 'react-router';
import { Shield, ScrollText } from 'lucide-react';

import { Permission } from '@/lib/auth/permissions';
import { lazyPage, type AdminPage, type RouteEntry } from '@/lib/routes';

// Admin pages are code-split: a logged-out visitor on /login should not pull
// the whole admin bundle. App.tsx wraps these routes in a <Suspense> boundary.
const AdminDashboardPage = lazy(() =>
  import('@/core/admin/pages/Dashboard').then((m) => ({ default: m.AdminDashboardPage })),
);
const AdminUsersPage = lazyPage(() => import('@/core/admin/pages/Users'), 'AdminUsersPage');
const AdminUserDetailPage = lazyPage(
  () => import('@/core/admin/pages/UserDetail'),
  'AdminUserDetailPage',
);
const AdminInviteUserPage = lazyPage(
  () => import('@/core/admin/pages/InviteUser'),
  'AdminInviteUserPage',
);
const AdminRolesPage = lazyPage(() => import('@/core/admin/pages/Roles'), 'AdminRolesPage');
const AdminJobsPage = lazyPage(() => import('@/core/admin/pages/Jobs'), 'AdminJobsPage');
const AdminAuditPage = lazyPage(() => import('@/core/admin/pages/Audit'), 'AdminAuditPage');
const AdminLibraryPage = lazyPage(() => import('@/core/admin/pages/Library'), 'AdminLibraryPage');
const AdminBillingPage = lazyPage(() => import('@/core/admin/pages/Billing'), 'AdminBillingPage');

/** @p pages are the modules' administration pages. */
export const adminRoutes = (pages: AdminPage[]): RouteEntry[] => [
  // ── Admin — gated by Permission.Administer (0x40000000 sentinel) ────────
  {
    path: '/admin',
    element: <AdminDashboardPage pages={pages} />,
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
  ...pages.map((p): RouteEntry => ({ path: p.path, element: p.element, guard: 'admin' })),
];
