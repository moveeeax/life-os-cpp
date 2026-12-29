import { useQuery } from '@tanstack/react-query';

import { listQuery, useDeleteEntity, useSaveEntity } from '@/hooks/crud';
import { useApiMutation } from '@/hooks/useApiMutation';
import { api } from '@/lib/api/client';
import { qk } from '@/lib/api/queryKeys';
import type {
  FreelanceClient,
  FreelanceClientInput,
  FreelanceDeal,
  FreelanceDealInput,
  FreelanceEntry,
  FreelanceEntryInput,
  FreelanceMonths,
  FreelanceMonthView,
} from '@/modules/freelance/lib';
import type { Task, TaskInput } from '@/bridges/tasks';

const BASE = '/api/v1/freelance';

/** A freelance write moves every list of the section (a deal's received, a client's income). */
const WRITES = [qk.freelance.all()] as const;

export function useClients() {
  return useQuery(listQuery<FreelanceClient>(qk.freelance.clients(), `${BASE}/clients`));
}

export function useSaveClient(id: string | null, onSuccess?: (c: FreelanceClient) => void) {
  return useSaveEntity<FreelanceClientInput, FreelanceClient>(`${BASE}/clients`, id, {
    invalidate: WRITES,
    onSuccess,
  });
}

export function useDeleteClient(onSuccess?: () => void) {
  return useDeleteEntity(`${BASE}/clients`, { invalidate: WRITES, onSuccess });
}

export function useDeals() {
  return useQuery(listQuery<FreelanceDeal>(qk.freelance.deals(), `${BASE}/deals`));
}

export function useSaveDeal(id: string | null, onSuccess?: (d: FreelanceDeal) => void) {
  return useSaveEntity<FreelanceDealInput, FreelanceDeal>(`${BASE}/deals`, id, {
    invalidate: WRITES,
    onSuccess,
  });
}

/** A deleted deal leaves its tasks unlinked: the task lists move too. */
export function useDeleteDeal(onSuccess?: () => void) {
  return useDeleteEntity(`${BASE}/deals`, { invalidate: [...WRITES, qk.tasks.all()], onSuccess });
}

export interface EntryFilter {
  kind?: 'income' | 'expense';
  month?: string;
  client?: string;
  deal?: string;
}

export function useEntries(filter: EntryFilter) {
  const query: Record<string, string | number> = { limit: 200 };
  for (const [k, v] of Object.entries(filter)) if (v) query[k] = v;
  return useQuery({
    queryKey: qk.freelance.entries(JSON.stringify(query)),
    queryFn: async ({ signal }) =>
      await api.getJson<{ data: FreelanceEntry[]; total: number }>(`${BASE}/entries`, {
        query,
        signal,
      }),
  });
}

export function useSaveEntry(id: string | null, onSuccess?: () => void) {
  return useSaveEntity<FreelanceEntryInput, FreelanceEntry>(`${BASE}/entries`, id, {
    invalidate: WRITES,
    onSuccess,
  });
}

export function useDeleteEntry(onSuccess?: () => void) {
  return useDeleteEntity(`${BASE}/entries`, { invalidate: WRITES, onSuccess });
}

export function useMonths(year: number) {
  return useQuery({
    queryKey: qk.freelance.months(year),
    queryFn: async ({ signal }) =>
      await api.getJson<FreelanceMonths>(`${BASE}/months`, { query: { year }, signal }),
  });
}

export function useMonth(month: string, enabled = true) {
  return useQuery({
    queryKey: qk.freelance.month(month),
    enabled,
    queryFn: async ({ signal }) =>
      (await api.getJson<{ data: FreelanceMonthView }>(`${BASE}/months/${month}`, { signal })).data,
  });
}

/** The tasks of one deal (its next steps), open ones first; loaded when the row opens. */
export function useDealTasks(id: string, enabled: boolean) {
  return useQuery({
    queryKey: qk.tasks.byDeal(id),
    enabled,
    queryFn: async ({ signal }) =>
      (
        await api.getJson<{ data: Task[]; total: number }>('/api/v1/tasks/items', {
          query: { deal: id, limit: 50 },
          signal,
        })
      ).data,
  });
}

/** A next step of a deal is a task with its deal_id. */
export function useAddNextStep(onSuccess?: () => void) {
  return useApiMutation(
    async (body: TaskInput) =>
      (await api.postJson<{ data: Task }>('/api/v1/tasks/items', { body })).data,
    { invalidate: [qk.tasks.all(), ...WRITES], onSuccess },
  );
}
