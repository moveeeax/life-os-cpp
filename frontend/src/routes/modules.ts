// Every frontend module, one line each. The order is the order of their routes
// and of their cards on /account.
import { appModule as health } from '@/modules/health';
import { appModule as money } from '@/modules/money';
import { appModule as tasks } from '@/modules/tasks';
import { appModule as goals } from '@/modules/goals';
import { appModule as habits } from '@/modules/habits';
import { appModule as notes } from '@/modules/notes';
import { appModule as freelance } from '@/modules/freelance';
import { appModule as github } from '@/modules/github';
import { appModule as leetcode } from '@/modules/leetcode';
import { appModule as travel } from '@/modules/travel';

import type { AccountCard, AdminPage, RouteEntry } from '@/lib/routes';

const modules = [health, money, tasks, goals, habits, notes, freelance, github, leetcode, travel];

export const moduleRoutes: RouteEntry[] = modules.flatMap((m) => m.routes);
export const accountCards: AccountCard[] = modules.flatMap((m) => m.accountCards ?? []);
export const adminPages: AdminPage[] = modules.flatMap((m) => m.adminPages ?? []);
