import { useQuery } from '@tanstack/react-query';
import { useState } from 'react';

import { Alert, AlertDescription } from '@/components/ui/alert';
import { Button } from '@/components/ui/button';
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '@/components/ui/card';
import { useApiMutation } from '@/hooks/useApiMutation';
import { api } from '@/lib/api/client';
import { qk } from '@/lib/api/queryKeys';
import type { components } from '@/lib/api/schema.gen';

type Status = components['schemas']['TelegramStatus'];
const PATH = '/api/v1/account/integrations/telegram';

/**
 * The owner's Telegram (admin only): link the gateway account to yourself,
 * unlink it after a confirm.
 */
export function TelegramCard() {
  const status = useQuery({
    queryKey: qk.telegram(),
    queryFn: async ({ signal }) => (await api.getJson<{ data: Status }>(PATH, { signal })).data,
  });
  const link = useApiMutation(async () => await api.putJson(PATH), {
    invalidate: [qk.telegram()],
  });
  const unlink = useApiMutation(async () => await api.deleteJson(PATH), {
    invalidate: [qk.telegram()],
  });
  const [sure, setSure] = useState(false);
  const review = useApiMutation(
    async (body: { review_to_self: boolean }) => await api.putJson(`${PATH}/settings`, { body }),
    { invalidate: [qk.telegram()] },
  );
  const s = status.data;
  const l = s?.link;

  return (
    <Card>
      <CardHeader>
        <CardTitle>Telegram</CardTitle>
        <CardDescription>
          Link your Telegram account to send the weekly review to Saved Messages.
        </CardDescription>
      </CardHeader>
      <CardContent className="space-y-3 text-sm">
        {!s ? null : !s.configured ? (
          <p className="text-muted-foreground">
            The server has no gateway token yet (ANI_TELEGRAM_TOKEN in the Secret
            life-os-ani-agent).
          </p>
        ) : s.elsewhere ? (
          <p className="text-muted-foreground">The account is linked to another user.</p>
        ) : !s.linked ? (
          <Button variant="outline" disabled={link.isPending} onClick={() => link.mutate()}>
            Link my Telegram
          </Button>
        ) : (
          <>
            <p>Linked{l?.username ? ` to @${l.username}` : ''}.</p>
            <label className="flex items-center gap-2">
              <input
                type="checkbox"
                checked={l?.review_to_self ?? false}
                disabled={review.isPending}
                onChange={(e) => review.mutate({ review_to_self: e.target.checked })}
              />
              Weekly review to Saved Messages
            </label>
            {l?.last_error && (
              <Alert variant="destructive">
                <AlertDescription>Telegram failed: {l.last_error}</AlertDescription>
              </Alert>
            )}
            {sure ? (
              <div className="flex flex-wrap items-center gap-2">
                <span>The weekly review stops going to Telegram.</span>
                <Button
                  variant="destructive"
                  size="sm"
                  disabled={unlink.isPending}
                  onClick={() => unlink.mutate(undefined, { onSuccess: () => setSure(false) })}
                >
                  Unlink
                </Button>
                <Button variant="ghost" size="sm" onClick={() => setSure(false)}>
                  Keep
                </Button>
              </div>
            ) : (
              <Button variant="outline" size="sm" onClick={() => setSure(true)}>
                Unlink…
              </Button>
            )}
          </>
        )}
        {(link.error || unlink.error) && (
          <Alert variant="destructive">
            <AlertDescription>{link.error || unlink.error}</AlertDescription>
          </Alert>
        )}
      </CardContent>
    </Card>
  );
}
