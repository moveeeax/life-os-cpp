import { Link } from 'react-router';

import { ApiKeysCard } from '@/components/ApiKeysCard';
import { AppearanceCard } from '@/components/AppearanceCard';
import { CalendarCard } from '@/components/CalendarCard';
import { GithubCard } from '@/modules/github/components/GithubCard';
import { LeetCodeCard } from '@/modules/leetcode/components/LeetCodeCard';
import { MiAccountCard } from '@/modules/health/components/MiAccountCard';
import { TelegramCard } from '@/components/TelegramCard';
import { Button } from '@/components/ui/button';
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '@/components/ui/card';
import { useMe } from '@/hooks/useMe';
import { Permission, userCan, userIsAdmin } from '@/lib/auth/permissions';

export function ProfilePage() {
  const user = useMe().data ?? null;
  if (!user) return null;
  return (
    <div className="container mx-auto max-w-2xl py-8 space-y-6">
      <Card>
        <CardHeader>
          <CardTitle>Your account</CardTitle>
          <CardDescription>{user.email}</CardDescription>
        </CardHeader>
        <CardContent className="space-y-1 text-sm">
          <div>
            <span className="text-muted-foreground">Name: </span>
            {user.full_name || '(not set)'}
          </div>
          <div>
            <span className="text-muted-foreground">Role: </span>
            {user.role?.name ?? user.role_id}
          </div>
          <div>
            <span className="text-muted-foreground">Confirmed: </span>
            {user.confirmed ? 'yes' : 'no'}
          </div>
        </CardContent>
      </Card>
      <AppearanceCard />
      {userCan(user, Permission.FitnessSync) && <MiAccountCard />}
      <CalendarCard />
      <GithubCard />
      <LeetCodeCard />
      {userIsAdmin(user) && <TelegramCard />}
      <ApiKeysCard />
      <div className="grid gap-3 sm:grid-cols-3">
        <Button variant="outline" asChild>
          <Link to="/account/change-password">Change password</Link>
        </Button>
        <Button variant="outline" asChild>
          <Link to="/account/change-email">Change email</Link>
        </Button>
      </div>
    </div>
  );
}
