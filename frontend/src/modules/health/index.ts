import { Permission } from '@/lib/auth/permissions';
import { lazyPage, type AppModule } from '@/lib/routes';

import { routes } from './routes';

const MiAccountCard = lazyPage(() => import('./components/MiAccountCard'), 'MiAccountCard');

export const appModule: AppModule = {
  routes,
  accountCards: [{ id: 'mi-account', Card: MiAccountCard, permission: Permission.FitnessSync }],
};
