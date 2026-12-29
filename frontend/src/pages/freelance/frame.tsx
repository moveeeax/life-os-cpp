import type { ReactNode } from 'react';

import { LoadError as KitLoadError, SectionFrame, type TabItem } from '@/shell/kit';

export { Placeholder } from '@/shell/kit';

const TABS: TabItem[] = [
  { to: '/freelance', label: 'Deals', end: true },
  { to: '/freelance/money', label: 'Money' },
  { to: '/freelance/months', label: 'Months' },
  { to: '/freelance/clients', label: 'Clients' },
];

/** Frame of every Freelance page on the calm sheet. */
export function FreelanceFrame({
  headline,
  sub,
  actions,
  children,
}: {
  headline: ReactNode;
  sub?: ReactNode;
  actions?: ReactNode;
  children: ReactNode;
}) {
  return (
    <SectionFrame eyebrow="Freelance" headline={headline} sub={sub} tabs={TABS} tools={actions}>
      {children}
    </SectionFrame>
  );
}

/** A failed query of Freelance (a 404 names the module). */
export function LoadError({
  error,
  onRetry,
  notFound,
}: {
  error: unknown;
  onRetry: () => void;
  notFound?: string;
}) {
  return <KitLoadError error={error} onRetry={onRetry} module="freelance" notFound={notFound} />;
}

/** The tools row: a spacer, then the section's main button. */
export function Tools({ children }: { children: ReactNode }) {
  return (
    <>
      <span className="k-grow" />
      {children}
    </>
  );
}
