import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

const GithubAttentionPage = lazyPage(
  () => import('@/modules/github/pages/List'),
  'GithubAttentionPage',
);
const GithubAllPage = lazyPage(() => import('@/modules/github/pages/List'), 'GithubAllPage');
const GithubArchivedPage = lazyPage(
  () => import('@/modules/github/pages/List'),
  'GithubArchivedPage',
);

export const routes: RouteEntry[] = [
  // ── GitHub — any confirmed user; the module switch is the only gate ──────
  shell('/github', <GithubAttentionPage />),
  shell('/github/all', <GithubAllPage />),
  shell('/github/archived', <GithubArchivedPage />),
];
