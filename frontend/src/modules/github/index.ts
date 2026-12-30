import { lazyPage, type AppModule } from '@/lib/routes';

import { routes } from './routes';

const GithubCard = lazyPage(() => import('./components/GithubCard'), 'GithubCard');

export const appModule: AppModule = {
  routes,
  accountCards: [{ id: 'github', Card: GithubCard }],
};
