# Spec: reorganising the base template (3.0.0)

Status: done. `docs/REFACTORING.md` split the sections into
modules; this spec does the same for what is left, the base template.

## 1. Problem

- `src/account/` holds both self-service and administration.
- The admin job queue lives in `src/api/` under `/api/v1/jobs`.
- Signing in is split between `/api/v1/auth` and `/api/v1/account`.
- Billing, wallpapers, sounds, Calendar and Telegram settings sit at the root
  of the API.

## 2. Rule

The first segment after `/api/v1/` says who is calling and why.

| Segment | What is there |
|---|---|
| `auth` | Getting in: the caller has no session yet, or proves something with a mailed token |
| `account` | Everything a user sets about themselves |
| `admin` | Everything that manages other users or the system |
| a module name | The module's own data |

## 3. Source layout

```
src/
  platform/          infrastructure, unchanged
  core/              shared entities, no HTTP
    users/           users, roles, permissions, API keys, account emails
    billing/         wallet, payments, PayPal
    library/         wallpapers, sounds, their sweep
    audit/
    module/          the module contract and registry
  auth/              api/ openapi.yaml
  account/           openapi.yaml
    profile/  security/  appearance/  billing/  library/
    integrations/    calendar/  telegram/
  admin/             openapi.yaml
    users/  roles/  audit/  jobs/  billing/  library/
  system/            idempotency, files, openapi.yaml
  api/               the route registry, health and discovery
  modules/           unchanged
  app/  http/
```

Each section keeps the module anatomy where it needs it: `api/`, `domain/`,
`data/`, `jobs/`.

### Dependencies

- `auth`, `account`, `admin` and `system` may include `core`, `platform` and
  `http`. They do not include each other.
- `core` includes `platform` only.
- A module may include `core`, `platform`, `http` and itself.
- `check-module-deps.sh` fails an edge that breaks these rules. Today it checks
  declared edges and cycles, so the direction rule is a new check with a
  selftest case.

Users and the wallet are read by both `account` and `admin`. That is why they
are in `core`: without it one side would include the other.

`src/api/` stays: the route gates read `Endpoints.hpp` there, and the health
controller sits next to it because it includes both the registry and the
composition root.

A controller that serves two segments (`AccountController`, `AuthController`,
the wallpaper and sound controllers) stays whole in one section until stage 2
splits it along with its routes.

Tables and migrations stay where they are. This spec moves code and routes.

## 4. Routes

No aliases: the old paths stop answering in 3.0.0. All paths are under
`/api/v1`.

### auth

| Method | Now | Becomes |
|---|---|---|
| POST | `/auth/register`, `/auth/login`, `/auth/logout`, `/auth/refresh` | unchanged |
| GET | `/auth/registration` | unchanged |
| POST | `/account/confirm-resend` | `/auth/confirm-resend` |
| POST | `/account/confirm/{token}` | `/auth/confirm/{token}` |
| POST | `/account/reset-password-request` | `/auth/password-reset` |
| POST | `/account/reset-password/{token}` | `/auth/password-reset/{token}` |
| POST | `/account/join-from-invite/{token}` | `/auth/invite/{token}` |
| POST | `/account/change-email/{token}` | `/auth/email-change/{token}` |

### account

| Method | Now | Becomes |
|---|---|---|
| GET | `/auth/me` | `/account/me` |
| POST | `/account/change-password` | `/account/password` |
| POST | `/account/change-email-request` | `/account/email` |
| GET, PUT | `/account/preferences` | unchanged |
| GET, POST, DELETE | `/account/api-keys`, `/account/api-keys/{id}` | unchanged |
| GET | `/billing/packages`, `/billing/wallet` | `/account/billing/…` |
| POST | `/billing/topup`, `/billing/capture` | `/account/billing/…` |
| GET | `/wallpapers`, `/sounds` | `/account/library/wallpapers`, `/account/library/sounds` |
| GET, DELETE | `/calendar` | `/account/integrations/calendar` |
| POST | `/calendar/connect` | `/account/integrations/calendar/connect` |
| GET, PUT, DELETE | `/telegram` | `/account/integrations/telegram` |
| GET | `/telegram/quiet` | `/account/integrations/telegram/quiet` |
| PUT, DELETE | `/telegram/quiet/{id}` | `/account/integrations/telegram/quiet/{id}` |
| PUT | `/telegram/settings` | `/account/integrations/telegram/settings` |

Linking Telegram stays admin-only.

### admin

| Method | Now | Becomes |
|---|---|---|
| all | `/admin/users…`, `/admin/roles…`, `/admin/audit`, `/admin/billing…` | unchanged |
| POST | `/admin/invite` | `/admin/invites` |
| GET, POST | `/jobs` | `/admin/jobs` |
| GET, DELETE | `/jobs/{id}` | `/admin/jobs/{id}` |
| GET | `/jobs/dlq` | `/admin/jobs/dlq` |
| POST | `/jobs/dlq/{id}/requeue` | `/admin/jobs/dlq/{id}/requeue` |
| GET, POST | `/admin/wallpapers`, `/admin/sounds` | `/admin/library/wallpapers`, `/admin/library/sounds` |
| POST | `/admin/wallpapers/{id}/ready`, `/admin/sounds/{id}/ready` | under `/admin/library/…` |
| DELETE | `/admin/wallpapers/{id}`, `/admin/sounds/{id}` | under `/admin/library/…` |

### Unchanged

- Integration data: `/calendar/events…`, `/calendar/free`, and the Telegram
  chats, messages, search, waiting and self routes. API keys reach the
  calendar there.
- `/calendar/oauth/callback`, `/github/oauth/callback` and
  `/billing/paypal/webhook`: the addresses are registered with Google, GitHub
  and PayPal.
- `/files…`, `/modules`, `/idempotency/seen`, `/`, `/healthz`, `/ready`,
  `/health`.
- Every module route, `/github` and `/health/metrics/account` included.

Links in emails point to SPA pages, not to the API, so mails already sent keep
working.

## 5. API keys

`Security::ApiKeys::path_allows_key` refuses keys on `account` and `admin`.
Moving routes under `account` would take these from keys:

| Route | Decision |
|---|---|
| `GET /account/me` | Allowed to a key: clients use it to check the key |
| `GET /account/integrations/calendar` | Allowed to a key: it says whether the calendar is linked |
| `/account/billing/…`, `/account/library/…` | Refused: no key client needs them |

The two exceptions are exact method and path pairs in the key rule, with tests.
Telegram data routes keep the access they have today.

## 6. Places that match paths

None of these is covered by the route gates, so each is checked by hand:

- the default public and protected paths in `src/platform/utils/Strings.hpp`;
- `config/config.json`, `config/config.sample.json`, the charts and the
  production values;
- `path_allows_key` and `read_key_allows`;
- `frontend/src/lib/api/client.ts` (requests that skip the token refresh);
- `scripts/smoke.sh`, `scripts/bench*.sh`, `scripts/check-selftest.sh`;
- the alert texts in `helm/*/templates/prometheusrule.yaml`;
- `check-openapi-breaking.sh`: the removals go into
  `scripts/oasdiff-err-ignore.txt` for this release.

## 7. Frontend

```
frontend/src/
  auth/      pages, hooks, routes.tsx
  account/   pages, hooks, components, routes.tsx
  admin/     pages, hooks, routes.tsx
  modules/   unchanged
  routes/    the manifest that composes them
```

A module declares what it adds to the shared pages:

```ts
// modules/github/index.ts
export const module = { routes, accountCards: [GithubCard], adminPages: [] };
```

`src/routes/modules.ts` is the registry, one line per module; the export is
`appModule`. `/account` and `/admin` render what it holds, so no page of the
base template imports a module by name (the search palette in `shell/` composes
the app and still does). The cards of the base template come first on
`/account`, then the modules'. What the shell, the sections and the modules
share stays in `components/`, `hooks/` and `lib/`. SPA page addresses do not
change. `modules/isolation.test.ts` checks the same direction rules as §3.

## 8. Stages

| Stage | Work | Accepted when |
|---|---|---|
| 1 | Move the files to the layout of §3, split the base spec by section | the assembled spec is equal, the new direction check passes |
| 2 | Move the routes (§4, §5, §6) and the frontend calls, release 3.0.0 | every row of §4 answers at the new path and 404 at the old; a key reads `/account/me` and is refused on `/account/api-keys` |
| 3 | Frontend layout and module cards (§7) | frontend gates pass, no base page imports a module by name |

Each stage is its own pull request. Stage 2 ships API, worker and frontend
together.

## 9. Outside the repository

- The Claude skills that call `/auth/me` move to `/account/me`.
- Scripts that call `/api/v1/jobs` move to `/api/v1/admin/jobs`.
