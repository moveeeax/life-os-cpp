import { useState, type FormEvent } from 'react';

import { useErrorToast } from '@/hooks/useErrorToast';
import { ConfirmDialog } from '@/components/ConfirmDialog';

import { useAddMilestone, usePutCheckin, useSaveGoal } from '@/modules/goals/hooks/useGoals';
import { parseAmount } from '@/lib/amounts';
import { daysBetween, formatDay } from '@/lib/dates';
import { axisLabels, formatValue, goalChart, type GoalDetail } from '@/modules/goals/lib';
import { Meter, Num } from '@/shell/kit';
import { inputClass } from '@/shell/kit/styles';

// Chart positions: an instant per day (noon, so a zone never shifts the day).
const day = (s: string) => Date.parse(`${s}T12:00:00Z`);
const shortDate = (s: string) => formatDay(s, { locale: 'en-GB' });
const compactInput = `${inputClass} k-compact`;
const ghost = 'k-link';

/**
 * The goal's points against the even-pace line, drawn to scale: the days of its
 * source as small dots, check-ins as hollow rings.
 */
function NumberChart({ goal, today }: { goal: GoalDetail; today: string }) {
  const W = 640;
  const H = 200;
  const P = { l: 46, r: 12, t: 12, b: 26 };
  const points = goalChart(goal);
  const from = goal.start_value ?? 0;
  const to = goal.target_value ?? 0;
  const values = points.map((p) => p.value).concat([from, to]);
  const lo = Math.min(...values);
  const hi = Math.max(...values);
  const pad = (hi - lo) * 0.08 || 1;
  const t0 = day(goal.start_date);
  const t1 = day(goal.due);
  const X = (d: string) => P.l + ((day(d) - t0) / (t1 - t0)) * (W - P.l - P.r);
  const Y = (v: number) => P.t + (1 - (v - lo + pad) / (hi - lo + 2 * pad)) * (H - P.t - P.b);
  const last = points[points.length - 1];
  const tick = (v: number) =>
    Math.abs(v) >= 10_000 ? `${Math.round(v / 1000)}k` : String(Math.round(v * 10) / 10);
  const todayIn = day(today) >= t0 && day(today) <= t1;
  const labels = axisLabels({
    start: { x: P.l, text: shortDate(goal.start_date) },
    end: { x: W - P.r, text: shortDate(goal.due) },
    today: todayIn ? X(today) : null,
  });
  return (
    <svg
      viewBox={`0 0 ${W} ${H}`}
      className="h-auto w-full"
      role="img"
      aria-label={'Check-ins against the even pace'}
    >
      {[from, (from + to) / 2, to].map((v) => (
        <g key={v}>
          <line
            x1={P.l}
            x2={W - P.r}
            y1={Y(v)}
            y2={Y(v)}
            className="stroke-gray-200 dark:stroke-white/10"
          />
          <text
            x={P.l - 6}
            y={Y(v) + 4}
            textAnchor="end"
            fontSize="11"
            className="num fill-gray-400"
          >
            {tick(v)}
          </text>
        </g>
      ))}
      <line
        x1={X(goal.start_date)}
        y1={Y(from)}
        x2={X(goal.due)}
        y2={Y(to)}
        strokeDasharray="4 4"
        className="stroke-gray-400"
      />
      {todayIn && (
        <line
          x1={X(today)}
          x2={X(today)}
          y1={P.t}
          y2={H - P.b}
          className="stroke-gray-200 dark:stroke-white/10"
        />
      )}
      {labels.map((l) => (
        <text
          key={l.text === 'today' ? 'today' : l.anchor}
          x={l.x}
          y={H - 8}
          textAnchor={l.anchor}
          fontSize="11"
          className="fill-gray-400"
        >
          {l.text}
        </text>
      ))}
      <polyline
        points={points.map((p) => `${X(p.date)},${Y(p.value)}`).join(' ')}
        fill="none"
        strokeWidth="2"
        className="stroke-brand-500"
      />
      {points.map((p) =>
        p.from === 'checkin' ? (
          <circle
            key={p.date}
            cx={X(p.date)}
            cy={Y(p.value)}
            r="3.5"
            strokeWidth="1.5"
            data-from="checkin"
            className="fill-white stroke-brand-500 dark:fill-gray-900"
          />
        ) : (
          <circle
            key={p.date}
            cx={X(p.date)}
            cy={Y(p.value)}
            r={p.from === 'source' ? 2 : 3}
            data-from={p.from}
            className="fill-brand-500"
          />
        ),
      )}
      <circle
        cx={X(last.date)}
        cy={Y(last.value)}
        r="5"
        strokeWidth="2"
        className="fill-white stroke-brand-500 dark:fill-gray-900"
      />
    </svg>
  );
}

/** A goal that follows a data source: the source gives no data for now. */
function SourceLine({ goal }: { goal: GoalDetail }) {
  if (!goal.source) return null;
  return <p className="k-sub">The data source is not read for now, only check-ins count.</p>;
}

export function NumberPart({ goal, today }: { goal: GoalDetail; today: string }) {
  const [value, setValue] = useState('');
  const [date, setDate] = useState(today);
  const put = usePutCheckin(goal.id, () => setValue(''));
  // A check-in may be negative, like the goal's own start and target.
  const v = parseAmount(value, { signed: true });
  const submit = (e: FormEvent) => {
    e.preventDefault();
    if (v !== null && date) put.mutate({ value: v, date });
  };
  return (
    <div className="grid gap-3">
      <SourceLine goal={goal} />
      <NumberChart goal={goal} today={today} />
      <form onSubmit={submit} className="k-inline-form">
        <input
          value={value}
          onChange={(e) => setValue(e.target.value)}
          inputMode="decimal"
          placeholder={goal.unit || 'value'}
          aria-label="Value"
          className={compactInput}
        />
        <input
          type="date"
          value={date}
          onChange={(e) => setDate(e.target.value)}
          aria-label="Date"
          className={compactInput}
        />
        <button
          type="submit"
          disabled={put.isPending}
          className="h-9 rounded-lg bg-brand-500 px-4 text-theme-sm font-medium text-white disabled:opacity-50"
        >
          Check in
        </button>
      </form>
      {put.error && (
        <p role="alert" className="text-theme-sm k-error-text">
          {put.error}
        </p>
      )}
      {goal.checkins.length > 0 && (
        <p className="text-theme-xs k-muted tabular-nums">
          {goal.checkins.slice(0, 4).map((c, i) => (
            <span key={c.date}>
              {i > 0 && '  ·  '}
              {shortDate(c.date)} · <span className="num">{formatValue(c.value, goal.unit)}</span>
            </span>
          ))}
        </p>
      )}
    </div>
  );
}

/** A goal measured by its tasks: tasks are not connected to goals for now. */
export function TasksPart({ goal }: { goal: GoalDetail }) {
  return (
    <div className="grid gap-1">
      {goal.sections.length > 0 && (
        <p className="text-theme-sm" data-num-ok>
          {goal.sections.map((s) => s.name).join(' · ')}
        </p>
      )}
      <p className="k-sub">
        Tasks are not connected to goals for now, so this goal shows no progress from them.
      </p>
    </div>
  );
}

export function BinaryPart({ goal, today }: { goal: GoalDetail; today: string }) {
  const save = useSaveGoal(goal.id);
  useErrorToast(save.error);
  const [confirm, setConfirm] = useState<'pass' | 'fail' | null>(null);
  const [label, setLabel] = useState('');
  const [mdate, setMdate] = useState('');
  const addMilestone = useAddMilestone(goal.id, () => {
    setLabel('');
    setMdate('');
  });
  useErrorToast(addMilestone.error);
  const total = Math.max(1, daysBetween(goal.start_date, goal.due));
  return (
    <div className="grid gap-3">
      <Meter
        label={
          <>
            {shortDate(goal.start_date)} – {shortDate(goal.due)} ·{' '}
            <Num>{goal.progress.days_left} d</Num> left
          </>
        }
        value={Math.max(0, daysBetween(goal.start_date, today))}
        max={total}
      />
      {goal.milestones.length > 0 && (
        <ol className="k-milestones">
          {[...goal.milestones]
            .sort((x, y) => (x.date < y.date ? -1 : 1))
            .map((m) => (
              <li key={m.id} className={m.date <= today ? 'k-ms-past' : undefined}>
                <span className="k-muted">{shortDate(m.date)}</span> {m.label}
              </li>
            ))}
        </ol>
      )}
      <form
        onSubmit={(e) => {
          e.preventDefault();
          if (label.trim() && mdate) addMilestone.mutate({ date: mdate, label: label.trim() });
        }}
        className="k-inline-form"
      >
        <input
          value={label}
          onChange={(e) => setLabel(e.target.value)}
          placeholder="Milestone"
          aria-label="Milestone"
          className={compactInput}
        />
        <input
          type="date"
          value={mdate}
          onChange={(e) => setMdate(e.target.value)}
          aria-label="Milestone date"
          className={compactInput}
        />
        <button type="submit" disabled={addMilestone.isPending} className={ghost}>
          Add
        </button>
      </form>
      {goal.result ? (
        <span className={goal.result === 'pass' ? 'k-pos' : 'k-error-text'}>
          {goal.result === 'pass' ? 'Passed' : 'Not passed'}
        </span>
      ) : (
        <div className="flex flex-wrap items-center gap-3">
          <span className="rounded-lg bg-brand-50 px-3 py-1.5 text-theme-sm font-medium text-brand-500 dark:bg-brand-500/15">
            Not decided yet
          </span>
          <button
            type="button"
            disabled={save.isPending}
            onClick={() => setConfirm('pass')}
            className={ghost}
          >
            Passed
          </button>
          <button
            type="button"
            disabled={save.isPending}
            onClick={() => setConfirm('fail')}
            className="text-theme-sm font-medium k-error-text disabled:opacity-50"
          >
            Not passed
          </button>
        </div>
      )}
      {confirm && (
        <ConfirmDialog
          title={confirm === 'pass' ? 'Mark as passed?' : 'Mark as not passed?'}
          description="The result closes the goal and is not taken back."
          confirmLabel={confirm === 'pass' ? 'Passed' : 'Not passed'}
          destructive={confirm === 'fail'}
          busy={save.isPending}
          onConfirm={() => {
            save.mutate({ result: confirm });
            setConfirm(null);
          }}
          onClose={() => setConfirm(null)}
        />
      )}
    </div>
  );
}
