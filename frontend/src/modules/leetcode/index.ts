import { lazyPage, type AppModule } from '@/lib/routes';

const LeetCodeCard = lazyPage(() => import('./components/LeetCodeCard'), 'LeetCodeCard');

export const appModule: AppModule = {
  routes: [],
  accountCards: [{ id: 'leetcode', Card: LeetCodeCard }],
};
