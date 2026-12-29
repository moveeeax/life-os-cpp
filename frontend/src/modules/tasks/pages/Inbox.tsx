import { useState, type FormEvent } from 'react';

import { Modal } from '@/components/Modal';
import { useCreateNote, useUpdateNote } from '@/modules/tasks/hooks/useTasks';
import type { TaskNote } from '@/modules/tasks/lib';

import { modalPanel } from '@/shell/kit/styles';
import { Capture } from './Capture';
import { useTasksDay } from './counts';
import { LoadError, Placeholder, Section, TasksFrame } from './frame';

/** Thoughts and links that are not tasks yet; each becomes a task or goes to the archive. */
export function TasksInboxPage() {
  const { notes, counts } = useTasksDay();
  const [text, setText] = useState('');
  const [turning, setTurning] = useState<TaskNote | null>(null);
  const add = useCreateNote();
  const update = useUpdateNote();

  // The input clears at once, so a second Enter has nothing to post; a
  // failed post puts the words back unless something new was typed.
  const submit = (e: FormEvent) => {
    e.preventDefault();
    const t = text.trim();
    if (!t || add.isPending) return;
    setText('');
    add.mutate(t, { onError: () => setText((cur) => cur || t) });
  };

  return (
    <TasksFrame counts={counts}>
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
          maxLength={1000}
          placeholder="A thought or a link for later"
          aria-label="New note"
          autoComplete="off"
          className="min-w-0 flex-1 bg-transparent py-1.5 text-theme-sm text-gray-800 outline-none placeholder:k-muted dark:text-white/90"
        />
      </form>
      {notes.isPending ? (
        <Placeholder className="h-32" />
      ) : notes.isError ? (
        <LoadError error={notes.error} onRetry={() => void notes.refetch()} />
      ) : notes.data.length === 0 ? (
        <p className="text-theme-sm k-muted">Inbox is empty.</p>
      ) : (
        <Section title="Not tasks yet">
          <ul className="k-divide">
            {notes.data.map((n) => (
              <li
                key={n.id}
                className="grid grid-cols-[minmax(0,1fr)_auto] items-center gap-3.5 py-2.5"
              >
                <span className="text-theme-sm break-words" data-num-ok>
                  {n.text}
                </span>
                <span className="flex gap-3.5 text-theme-sm">
                  <button
                    type="button"
                    onClick={() => setTurning(n)}
                    className="font-medium text-brand-500"
                  >
                    Task
                  </button>
                  <button
                    type="button"
                    disabled={update.isPending}
                    onClick={() => update.mutate({ id: n.id, status: 'archived' })}
                    className="k-muted"
                  >
                    Archive
                  </button>
                </span>
              </li>
            ))}
          </ul>
        </Section>
      )}
      {(add.error || update.error) && (
        <p role="alert" className="text-theme-sm k-error-text">
          {add.error ?? update.error}
        </p>
      )}
      {turning && (
        <Modal onClose={() => setTurning(null)} className="max-w-lg">
          <div className={modalPanel}>
            <h2 className="mb-4 text-lg font-semibold">Make it a task</h2>
            <Capture
              initial={turning.text}
              noteId={turning.id}
              autoStart
              onDone={() => setTurning(null)}
            />
          </div>
        </Modal>
      )}
    </TasksFrame>
  );
}
