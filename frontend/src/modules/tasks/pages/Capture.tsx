import { useEffect, useState, type FormEvent } from 'react';

import { useProjects } from '@/modules/tasks/hooks/useProjects';
import { todayLocal } from '@/lib/dates';
import { captureBody } from '@/modules/tasks/lib/bodies';
import {
  useAcceptTasksParse,
  useCreateTask,
  useTasksParse,
  useTasksStatus,
  useUpdateNote,
} from '@/modules/tasks/hooks/useTasks';
import {
  areaOf,
  dueLabel,
  EFFORT_LABEL,
  parseErrorText,
  takeProjectCode,
  type TaskParseLine,
} from '@/modules/tasks/lib';

const PLACEHOLDER = 'Call the dentist tomorrow';

function lineMeta(line: TaskParseLine, today: string): string {
  const parts: string[] = [areaOf(line.area).label];
  if (line.effort) parts.push(EFFORT_LABEL[line.effort]);
  const due = dueLabel(line.due ?? null, today);
  parts.push(due ? `due ${due.text}` : 'no date');
  if (line.next_step) parts.push(`next: ${line.next_step}`);
  return parts.join(' · ');
}

/**
 * One line: Enter starts the parse and the draft shows under it with Add and
 * Discard. Without a configured parse, Enter saves the phrase as typed.
 */
export function Capture({
  initial,
  noteId,
  onDone,
  autoFocus,
  autoStart,
  defaultDue,
}: {
  initial?: string;
  noteId?: string;
  onDone?: () => void;
  autoFocus?: boolean;
  /** Read `initial` at once (a note turned into a task). */
  autoStart?: boolean;
  /** The date a task gets when the phrase names none (Now's Tasks corner: today). */
  defaultDue?: string;
}) {
  const status = useTasksStatus().data;
  const parse = useTasksParse();
  const [text, setText] = useState(initial ?? '');
  const [lines, setLines] = useState<TaskParseLine[] | null>(null);
  // "#code" in the phrase files the task (or every parsed line) under that project.
  const projects = useProjects().data ?? [];
  const [projectId, setProjectId] = useState<string | null>(null);
  const project = projects.find((p) => p.id === projectId) ?? null;
  const today = todayLocal();
  const finish = () => {
    setLines(null);
    setText('');
    parse.cancel();
    onDone?.();
  };
  const archive = useUpdateNote();
  // A note saved as typed leaves the inbox too (the parse accept does this on the server).
  const create = useCreateTask(() => {
    if (noteId) archive.mutate({ id: noteId, status: 'archived' });
    finish();
  });
  const accept = useAcceptTasksParse(parse.job?.id, finish);
  const plain = status?.llm_available === false;

  useEffect(() => {
    if (parse.state === 'done' && parse.job?.result)
      setLines(parse.job.result.map((l) => ({ ...l, due: l.due ?? defaultDue ?? null })));
  }, [parse.state, parse.job, defaultDue]);

  const { start } = parse;
  useEffect(() => {
    if (autoStart && initial?.trim() && status?.llm_available) void start(initial.trim(), noteId);
  }, [autoStart, initial, noteId, start, status?.llm_available]);

  const asTyped = () => {
    const taken = takeProjectCode(text, projects);
    if (taken.text)
      create.mutate({
        ...captureBody(taken.text, defaultDue),
        ...(taken.projectId ? { project_id: taken.projectId } : {}),
      });
  };

  const submit = (e: FormEvent) => {
    e.preventDefault();
    if (!text.trim()) return;
    if (plain) {
      asTyped();
      return;
    }
    setLines(null);
    const taken = takeProjectCode(text, projects);
    setProjectId(taken.projectId);
    void parse.start(taken.text || text.trim(), noteId);
  };

  const busy = parse.state === 'starting' || parse.state === 'running';
  return (
    <div className="grid gap-2.5">
      <form
        onSubmit={submit}
        className="flex items-center gap-2.5 border-b border-gray-200 pb-3 dark:border-white/10"
      >
        <span className="text-xl leading-none text-brand-500" aria-hidden="true">
          +
        </span>
        <input
          value={text}
          onChange={(e) => setText(e.target.value)}
          placeholder={PLACEHOLDER}
          aria-label="New task in one phrase"
          autoComplete="off"
          autoFocus={autoFocus}
          disabled={busy}
          className="min-w-0 flex-1 bg-transparent py-1.5 text-theme-sm text-gray-800 outline-none placeholder:k-muted dark:text-white/90"
        />
      </form>
      {plain && (
        <p className="text-theme-xs k-muted">
          Typed tasks are saved as written: the phrase reader is not set up.
        </p>
      )}
      {busy && <p className="text-theme-sm k-muted">Reading…</p>}
      {parse.state === 'failed' && (
        <p role="alert" className="text-theme-sm k-error-text">
          {parseErrorText(parse.error)}{' '}
          <button type="button" onClick={asTyped} className="font-medium text-brand-500">
            Add as typed
          </button>
        </p>
      )}
      {lines && (
        <div className="grid gap-2">
          {lines.map((l, i) => (
            <div
              key={i}
              className="grid gap-0.5 rounded-lg bg-brand-50 px-3.5 py-3 dark:bg-brand-500/15"
            >
              <p className="text-theme-sm font-medium">{l.title}</p>
              <p className="text-theme-xs k-muted">
                {lineMeta(l, today)}
                {project && ` · ${project.name}`}
              </p>
              {l.possible_duplicate && (
                <p className="text-theme-xs text-warning-600">An open task has the same title.</p>
              )}
            </div>
          ))}
          <div className="flex gap-3.5 text-theme-sm">
            <button
              type="button"
              disabled={accept.isPending}
              onClick={() =>
                accept.mutate(
                  projectId ? lines.map((l) => ({ ...l, project_id: projectId })) : lines,
                )
              }
              className="font-medium text-brand-500"
            >
              {accept.isPending ? 'Adding…' : lines.length > 1 ? `Add ${lines.length}` : 'Add'}
            </button>
            <button
              type="button"
              onClick={() => {
                setLines(null);
                parse.cancel();
              }}
              className="k-muted"
            >
              Discard
            </button>
          </div>
        </div>
      )}
      {(create.error || accept.error) && (
        <p role="alert" className="text-theme-sm k-error-text">
          {create.error ?? accept.error}
        </p>
      )}
    </div>
  );
}
