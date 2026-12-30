// The shape of a route, shared by the manifest and each module's routes.tsx.
import { lazy, type ComponentType, type ReactElement } from 'react';

/**
 * React.lazy over a page's named export: lazy needs a module with a `default`
 * export, so the factory maps the name. The import() stays a literal at each
 * call site, so Vite still splits every page into its own chunk.
 */
export function lazyPage<K extends string, M extends Record<K, ComponentType>>(
  load: () => Promise<M>,
  name: K,
) {
  return lazy(() => load().then((m) => ({ default: m[name] })));
}

export type RouteGuard = 'public' | 'auth' | 'confirmed' | 'admin';
export type RouteLayout = 'classic' | 'shell' | 'bare';

/** A card a module adds to the /account page. */
export interface AccountCard {
  id: string;
  Card: ComponentType;
  /** Show it only to a user who holds this permission bit. */
  permission?: number;
}

/** A page a module adds under /admin: its route and its tile on the dashboard. */
export interface AdminPage {
  path: string;
  element: ReactElement;
  title: string;
  description: string;
  icon: ComponentType<{ className?: string }>;
}

/** What modules/<name>/index.ts declares. */
export interface AppModule {
  routes: RouteEntry[];
  accountCards?: AccountCard[];
  adminPages?: AdminPage[];
}

export interface RouteEntry {
  path: string;
  element: ReactElement;
  guard: RouteGuard;
  /** When present, the route shows up in the top nav with this label. */
  navLabel?: string;
  /** Optional lucide icon component rendered before the nav label. */
  navIcon?: React.ComponentType<{ className?: string }>;
  /** Extra permission bit a non-admin route must carry (rare). */
  requirePermission?: number;
  /**
   * Which frame the page renders in. 'classic' (default): the top-nav Layout
   * of the admin and account pages. 'shell': the glass shell with the pill
   * nav. 'bare': no frame (the full-screen sign-in page).
   */
  layout?: RouteLayout;
}

/** A dashboard section: signed in and confirmed, in the glass shell. */
export const shell = (path: string, element: ReactElement): RouteEntry => ({
  path,
  element,
  guard: 'confirmed',
  layout: 'shell',
});
