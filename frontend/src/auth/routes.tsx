// Getting in: sign-up, the links from the emails and the unconfirmed screen.
import { lazyPage, type RouteEntry } from '@/lib/routes';

const RegisterPage = lazyPage(() => import('@/auth/pages/Register'), 'RegisterPage');
const CheckEmailPage = lazyPage(() => import('@/auth/pages/CheckEmail'), 'CheckEmailPage');
const ConfirmEmailPage = lazyPage(() => import('@/auth/pages/ConfirmEmail'), 'ConfirmEmailPage');
const ConfirmChangeEmailPage = lazyPage(
  () => import('@/auth/pages/ConfirmChangeEmail'),
  'ConfirmChangeEmailPage',
);
const UnconfirmedPage = lazyPage(() => import('@/auth/pages/Unconfirmed'), 'UnconfirmedPage');
const RequestResetPage = lazyPage(() => import('@/auth/pages/RequestReset'), 'RequestResetPage');
const ResetPasswordPage = lazyPage(() => import('@/auth/pages/ResetPassword'), 'ResetPasswordPage');
const JoinFromInvitePage = lazyPage(
  () => import('@/auth/pages/JoinFromInvite'),
  'JoinFromInvitePage',
);

export const routes: RouteEntry[] = [
  { path: '/register', element: <RegisterPage />, guard: 'public' },
  { path: '/account/check-email', element: <CheckEmailPage />, guard: 'public' },
  { path: '/account/confirm/:token', element: <ConfirmEmailPage />, guard: 'public' },
  // Public on purpose: the link lands in the NEW mailbox, where the user
  // may not have a session. The token itself authenticates. v6 ranks the
  // static /account/change-email (confirmed, below) above this :token
  // segment, so they don't conflict.
  {
    path: '/account/change-email/:token',
    element: <ConfirmChangeEmailPage />,
    guard: 'public',
  },
  { path: '/account/reset-password', element: <RequestResetPage />, guard: 'public' },
  { path: '/account/reset-password/:token', element: <ResetPasswordPage />, guard: 'public' },
  {
    path: '/account/join-from-invite/:token',
    element: <JoinFromInvitePage />,
    guard: 'public',
  },

  // ── Authenticated but possibly unconfirmed ──────────────────────────────
  { path: '/unconfirmed', element: <UnconfirmedPage />, guard: 'auth' },
];
