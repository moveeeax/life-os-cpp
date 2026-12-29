import type { components } from '@/lib/api/schema.gen';

type S = components['schemas'];
export type FreelanceAmount = S['FreelanceAmount'];
export type FreelanceTotal = S['FreelanceTotal'];
export type FreelanceClient = S['FreelanceClient'];
export type FreelanceClientInput = S['FreelanceClientInput'];
export type FreelanceDealStage = S['FreelanceDealStage'];
export type FreelanceDeal = S['FreelanceDeal'];
export type FreelanceDealInput = S['FreelanceDealInput'];
export type FreelanceEntry = S['FreelanceEntry'];
export type FreelanceEntryInput = S['FreelanceEntryInput'];
export type FreelanceMonth = S['FreelanceMonth'];
export type FreelanceClientTotal = S['FreelanceClientTotal'];

export interface FreelanceMonths {
  year: number;
  data: FreelanceMonth[];
  totals: FreelanceTotal[];
}

export interface FreelanceMonthView {
  month: string;
  totals: FreelanceTotal[];
  by_client: FreelanceClientTotal[];
  entries: FreelanceEntry[];
}
