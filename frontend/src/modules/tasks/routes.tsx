import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

const TasksTodayPage = lazyPage(() => import('@/modules/tasks/pages/Today'), 'TasksTodayPage');
const TasksLaterPage = lazyPage(() => import('@/modules/tasks/pages/Later'), 'TasksLaterPage');
const TasksInboxPage = lazyPage(() => import('@/modules/tasks/pages/Inbox'), 'TasksInboxPage');
const TasksProjectsPage = lazyPage(
  () => import('@/modules/tasks/pages/Projects'),
  'TasksProjectsPage',
);
const TasksProjectPage = lazyPage(
  () => import('@/modules/tasks/pages/Project'),
  'TasksProjectPage',
);
const LearningPage = lazyPage(() => import('@/modules/tasks/pages/learning/List'), 'LearningPage');
const LearningCoursePage = lazyPage(
  () => import('@/modules/tasks/pages/learning/Course'),
  'LearningCoursePage',
);

export const routes: RouteEntry[] = [
  // ── Tasks — any confirmed user; the module switch is the only gate ───────
  shell('/tasks', <TasksTodayPage />),
  shell('/tasks/later', <TasksLaterPage />),
  shell('/tasks/inbox', <TasksInboxPage />),
  shell('/tasks/projects', <TasksProjectsPage />),
  shell('/tasks/projects/:id', <TasksProjectPage />),
  // ── Learning — courses are projects of Tasks; the tasks switch gates it ──
  shell('/learning', <LearningPage />),
  shell('/learning/:id', <LearningCoursePage />),
];
