import { useState } from 'react';

import { useSaveHabit } from '@/modules/habits/hooks/useHabits';
import {
  habitBody,
  habitForm,
  habitProblem,
  type Habit,
  type HabitForm,
} from '@/modules/habits/lib';
import { Sheet } from '@/shell/kit';

/** New habit, or edit one: name, how often, the goal, a daily target. */
export function HabitSheet({ habit, onClose }: { habit?: Habit; onClose: () => void }) {
  const [f, setF] = useState<HabitForm>(() => habitForm(habit));
  const [problem, setProblem] = useState<string | null>(null);
  const save = useSaveHabit(habit?.id ?? null, onClose);
  const set = (k: keyof HabitForm) => (e: { target: { value: string } }) =>
    setF({ ...f, [k]: e.target.value });
  const manual = f.source === 'manual';
  return (
    <Sheet title={habit ? 'Edit the habit' : 'New habit'} onClose={onClose} width={460}>
      <form
        className="k-form"
        onSubmit={(e) => {
          e.preventDefault();
          const wrong = habitProblem(f);
          setProblem(wrong);
          if (!wrong) save.mutate(habitBody(f));
        }}
      >
        <label className="k-field">
          <span>Name</span>
          <input
            required
            maxLength={80}
            placeholder="Meditation"
            value={f.name}
            onChange={set('name')}
          />
        </label>
        <div className="k-field">
          <span id="habit-often">How often</span>
          <div className="h-often">
            <div className="k-seg" role="radiogroup" aria-labelledby="habit-often">
              {(['daily', 'weekly'] as const).map((s) => (
                <button
                  key={s}
                  type="button"
                  role="radio"
                  aria-checked={f.schedule === s}
                  className={f.schedule === s ? 'k-seg-on' : undefined}
                  onClick={() => setF({ ...f, schedule: s })}
                >
                  {s === 'daily' ? 'Every day' : 'Times a week'}
                </button>
              ))}
            </div>
            {f.schedule === 'weekly' && (
              <label className="h-per-week">
                <select value={f.per_week} onChange={set('per_week')} aria-label="Times a week">
                  {[1, 2, 3, 4, 5, 6, 7].map((n) => (
                    <option key={n} value={String(n)}>
                      {n}
                    </option>
                  ))}
                </select>
                <span>a week</span>
              </label>
            )}
          </div>
        </div>
        {manual ? (
          <>
            <div className="k-fields">
              <label className="k-field">
                <span>Goal (optional)</span>
                <input inputMode="decimal" value={f.goal} onChange={set('goal')} />
              </label>
              <label className="k-field">
                <span>Unit</span>
                <input maxLength={16} placeholder="min" value={f.unit} onChange={set('unit')} />
              </label>
            </div>
            <label className="k-field">
              <span>Daily target (optional){f.unit.trim() ? `, ${f.unit.trim()}` : ''}</span>
              <input
                inputMode="decimal"
                placeholder="2000"
                value={f.target}
                onChange={set('target')}
              />
            </label>
            <p className="k-sub">
              With a daily target, a day counts once what you add that day reaches it (water in ml).
            </p>
          </>
        ) : (
          <>
            <p className="k-sub">
              This habit follows a data source that gives no data for now, so tick it by hand.
              Saving keeps the link.
            </p>
            <div>
              <button
                type="button"
                className="k-link"
                onClick={() => setF({ ...f, source: 'manual', goal: '', unit: '' })}
              >
                Drop the source (cannot be undone)
              </button>
            </div>
          </>
        )}
        {(problem || save.error) && (
          <p role="alert" className="k-error">
            {problem ?? save.error}
          </p>
        )}
        <div className="k-dlg-actions">
          <button type="button" className="k-btn" onClick={onClose}>
            Cancel
          </button>
          <button type="submit" className="k-btn k-solid" disabled={save.isPending}>
            {save.isPending ? 'Saving…' : habit ? 'Save' : 'Add'}
          </button>
        </div>
      </form>
    </Sheet>
  );
}
