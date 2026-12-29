// What other modules use from Tasks. Every frontend link between modules is a line
// in this directory (modules/isolation.test.ts).
export { useProjects } from '@/modules/tasks/hooks/useProjects';
export { useCreateTask, useCreateTasks, useUpdateTask } from '@/modules/tasks/hooks/useTasks';
export type { Task, TaskInput } from '@/modules/tasks/lib';
