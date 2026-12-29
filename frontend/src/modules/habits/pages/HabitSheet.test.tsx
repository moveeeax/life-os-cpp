// @vitest-environment jsdom
import { cleanup, fireEvent, render, screen } from '@testing-library/react';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import type { Habit } from '@/modules/habits/lib';

/** The habit form: no source to pick; a stored one goes back unchanged or is dropped. */

const { mutate } = vi.hoisted(() => ({ mutate: vi.fn() }));

vi.mock('@/modules/habits/hooks/useHabits', () => ({
  useSaveHabit: () => ({ mutate, isPending: false, error: null }),
}));

import { HabitSheet } from './HabitSheet';

beforeEach(() => mutate.mockReset());
afterEach(cleanup);

const sourced = {
  id: 'h1',
  name: 'Calories',
  schedule: 'daily',
  per_week: null,
  goal: 2200,
  unit: 'kcal',
  source: 'food:kcal',
  direction: 'at_most',
  target: null,
  position: 0,
  archived_at: null,
  created_at: '2026-10-01T00:00:00Z',
} satisfies Habit;

describe('HabitSheet', () => {
  it('creates a habit by hand', () => {
    render(<HabitSheet onClose={() => {}} />);
    fireEvent.change(screen.getByLabelText('Name'), { target: { value: 'Run' } });
    fireEvent.click(screen.getByRole('button', { name: 'Add' }));
    expect(mutate.mock.calls[0][0]).toMatchObject({ source: 'manual', goal: null });
  });

  it('keeps a stored source on save', () => {
    render(<HabitSheet habit={sourced} onClose={() => {}} />);
    expect(screen.getByText(/gives no data for now/)).toBeTruthy();
    fireEvent.click(screen.getByRole('button', { name: 'Save' }));
    expect(mutate.mock.calls[0][0]).toMatchObject({
      source: 'food:kcal',
      goal: 2200,
      unit: 'kcal',
      direction: 'at_most',
    });
  });

  it('drops the stored source on request', () => {
    render(<HabitSheet habit={sourced} onClose={() => {}} />);
    fireEvent.click(screen.getByRole('button', { name: /Drop the source/ }));
    fireEvent.click(screen.getByRole('button', { name: 'Save' }));
    expect(mutate.mock.calls[0][0]).toMatchObject({
      source: 'manual',
      goal: null,
      direction: 'at_least',
    });
  });
});
