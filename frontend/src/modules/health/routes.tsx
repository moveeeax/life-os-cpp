import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

const HealthPage = lazyPage(() => import('@/modules/health/pages/Health'), 'HealthPage');
const WorkoutHomePage = lazyPage(
  () => import('@/modules/health/pages/workout/Home'),
  'WorkoutHomePage',
);
const WorkoutSessionPage = lazyPage(
  () => import('@/modules/health/pages/workout/Session'),
  'WorkoutSessionPage',
);
const WorkoutHistoryPage = lazyPage(
  () => import('@/modules/health/pages/workout/History'),
  'WorkoutHistoryPage',
);
const WorkoutHistoryDetailPage = lazyPage(
  () => import('@/modules/health/pages/workout/HistoryDetail'),
  'WorkoutHistoryDetailPage',
);
const WorkoutExercisesPage = lazyPage(
  () => import('@/modules/health/pages/workout/Exercises'),
  'WorkoutExercisesPage',
);
const WorkoutRoutinesPage = lazyPage(
  () => import('@/modules/health/pages/workout/Routines'),
  'WorkoutRoutinesPage',
);
const WorkoutRoutineEditorPage = lazyPage(
  () => import('@/modules/health/pages/workout/RoutineEditor'),
  'WorkoutRoutineEditorPage',
);
const FoodDayPage = lazyPage(() => import('@/modules/health/pages/food/Day'), 'FoodDayPage');
const FoodWeekPage = lazyPage(() => import('@/modules/health/pages/food/Week'), 'FoodWeekPage');
const FoodItemsPage = lazyPage(() => import('@/modules/health/pages/food/Items'), 'FoodItemsPage');
const FoodGoalsPage = lazyPage(() => import('@/modules/health/pages/food/Goals'), 'FoodGoalsPage');
const MedicalRecordsPage = lazyPage(
  () => import('@/modules/health/pages/medical/Records'),
  'MedicalRecordsPage',
);
const MedicalVisitsPage = lazyPage(
  () => import('@/modules/health/pages/medical/Visits'),
  'MedicalVisitsPage',
);
const MedicalMedicinesPage = lazyPage(
  () => import('@/modules/health/pages/medical/Medicines'),
  'MedicalMedicinesPage',
);
const MedicalFamilyPage = lazyPage(
  () => import('@/modules/health/pages/medical/Family'),
  'MedicalFamilyPage',
);

export const routes: RouteEntry[] = [
  shell('/health', <HealthPage />),
  // The medical archive: tabs of Body; the medical module switch is the only gate.
  shell('/health/records', <MedicalRecordsPage />),
  shell('/health/visits', <MedicalVisitsPage />),
  shell('/health/medicines', <MedicalMedicinesPage />),
  shell('/health/family', <MedicalFamilyPage />),
  shell('/workout', <WorkoutHomePage />),
  shell('/workout/session', <WorkoutSessionPage />),
  shell('/workout/history', <WorkoutHistoryPage />),
  shell('/workout/history/:id', <WorkoutHistoryDetailPage />),
  shell('/workout/exercises', <WorkoutExercisesPage />),
  shell('/workout/routines', <WorkoutRoutinesPage />),
  // `new` is a reserved id: the editor makes a fresh one and creates on save.
  shell('/workout/routines/:id', <WorkoutRoutineEditorPage />),
  // ── Food — any confirmed user; the module switch is the only gate ────────
  shell('/food', <FoodDayPage />),
  shell('/food/week', <FoodWeekPage />),
  shell('/food/items', <FoodItemsPage />),
  shell('/food/goals', <FoodGoalsPage />),
];
