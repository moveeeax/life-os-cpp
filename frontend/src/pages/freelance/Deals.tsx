import { useState } from 'react';

import { useConfirmDelete } from '@/hooks/useConfirmDelete';
import { useErrorToast } from '@/hooks/useErrorToast';
import { useDealTasks, useDeals, useDeleteDeal, useMonth } from '@/hooks/useFreelance';
import {
  amountsLine,
  dealDates,
  dealsByStage,
  money,
  monthOf,
  OPEN_STAGES,
  STAGE_GROUP,
  STAGE_LABEL,
  shortDay,
  todayLocal,
  type FreelanceDeal,
} from '@/lib/freelance';
import { Facts, Group, Num, Row } from '@/shell/kit';

import { LoadError, Placeholder, FreelanceFrame, Tools } from './frame';
import { DealSheet, EntrySheet, NextStepSheet } from './Sheets';

/** The open tasks of a deal, read when its row opens. */
function NextSteps({ deal, today }: { deal: FreelanceDeal; today: string }) {
  const tasks = useDealTasks(deal.id, true);
  const open = (tasks.data ?? []).filter((t) => t.status !== 'done');
  if (tasks.isPending) return <span className="k-muted">Loading the next steps…</span>;
  if (open.length === 0) return <span className="k-muted">No next step yet.</span>;
  return (
    <ul className="k-plain-list">
      {open.map((t) => (
        <li key={t.id}>
          {t.title}
          {t.due && (
            <span className="k-muted" data-num-ok>
              {' '}
              · {shortDay(t.due, today)}
            </span>
          )}
        </li>
      ))}
    </ul>
  );
}

function DealRow({
  deal,
  today,
  onEdit,
  onDelete,
  onStep,
  onIncome,
}: {
  deal: FreelanceDeal;
  today: string;
  onEdit: () => void;
  onDelete: () => void;
  onStep: () => void;
  onIncome: () => void;
}) {
  const [open, setOpen] = useState(false);
  const dates = dealDates(deal, today);
  return (
    <Row
      title={deal.title}
      sub={
        <>
          {deal.client_name}
          {dates && <span data-num-ok> · {dates}</span>}
        </>
      }
      right={
        deal.value != null && deal.currency ? (
          <Num>{money(deal.value, deal.currency)}</Num>
        ) : undefined
      }
      open={open}
      onToggle={setOpen}
    >
      <Facts
        items={[
          { label: 'Stage', value: STAGE_LABEL[deal.stage] },
          {
            label: 'Received',
            value: deal.received.length ? <Num>{amountsLine(deal.received)}</Num> : 'nothing yet',
          },
          { label: 'Open tasks', value: <Num>{deal.open_tasks}</Num> },
        ]}
      />
      {open && <NextSteps deal={deal} today={today} />}
      {deal.note && <span>{deal.note}</span>}
      <span className="k-actions">
        <button type="button" className="k-link" onClick={onStep}>
          Add a next step
        </button>
        <button type="button" className="k-link" onClick={onIncome}>
          Add an income
        </button>
        <button type="button" className="k-link" onClick={onEdit}>
          Edit
        </button>
        <button type="button" className="k-link k-error-text" onClick={onDelete}>
          Delete
        </button>
      </span>
    </Row>
  );
}

/** The deals by stage, open ones first; this month's income in the line under the headline. */
export function FreelanceDealsPage() {
  const today = todayLocal();
  const deals = useDeals();
  const month = useMonth(monthOf(today));
  const [editing, setEditing] = useState<FreelanceDeal | 'new' | null>(null);
  const [step, setStep] = useState<FreelanceDeal | null>(null);
  const [income, setIncome] = useState<FreelanceDeal | null>(null);
  const deleting = useConfirmDelete<FreelanceDeal>();
  const remove = useDeleteDeal(deleting.close);
  useErrorToast(remove.error);
  const list = deals.data ?? [];
  const openCount = list.filter((d) => OPEN_STAGES.includes(d.stage)).length;
  const earned = (month.data?.totals ?? [])
    .filter((t) => t.income > 0)
    .map((t) => ({ currency: t.currency, amount: t.income }));
  return (
    <FreelanceFrame
      headline={
        openCount === 0 ? (
          'Freelance'
        ) : (
          <>
            <Num>{openCount}</Num> {openCount === 1 ? 'open deal' : 'open deals'}
          </>
        )
      }
      sub={
        earned.length > 0 ? (
          <>
            this month <Num>{amountsLine(earned)}</Num>
          </>
        ) : (
          'clients, deals and the money of the freelance'
        )
      }
      actions={
        <Tools>
          <button type="button" className="k-btn k-solid" onClick={() => setEditing('new')}>
            New deal
          </button>
        </Tools>
      }
    >
      {deals.isPending ? (
        <Placeholder />
      ) : deals.isError ? (
        <LoadError error={deals.error} onRetry={() => void deals.refetch()} />
      ) : list.length === 0 ? (
        <p className="k-empty">
          No deals yet. A deal is a piece of work for a client, from a lead to done.
        </p>
      ) : (
        dealsByStage(list).map((g) => (
          <Group key={g.stage} label={STAGE_GROUP[g.stage]}>
            {g.deals.map((d) => (
              <DealRow
                key={d.id}
                deal={d}
                today={today}
                onEdit={() => setEditing(d)}
                onDelete={() => deleting.ask(d)}
                onStep={() => setStep(d)}
                onIncome={() => setIncome(d)}
              />
            ))}
          </Group>
        ))
      )}
      {editing && (
        <DealSheet
          deal={editing === 'new' ? undefined : editing}
          onClose={() => setEditing(null)}
        />
      )}
      {step && <NextStepSheet deal={step} onClose={() => setStep(null)} />}
      {income && (
        <EntrySheet
          initial={{
            kind: 'income',
            deal_id: income.id,
            currency: income.currency ?? 'USD',
          }}
          onClose={() => setIncome(null)}
        />
      )}
      {deleting.dialog(remove, (d) => ({
        title: `Delete ${d.title}?`,
        description:
          'Its incomes, expenses and tasks stay, without the deal. This cannot be undone.',
      }))}
    </FreelanceFrame>
  );
}
