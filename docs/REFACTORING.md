# Refactoring spec: independent modules

Status: draft, not started. Facts about the code were taken from version
1.69.1 with `grep` over includes and SQL, so treat the dependency lists as a
starting inventory and re-check them when a stage begins.

## 1. Goal

Life OS is an API-first layer on top of a base service template. Every API
section is a module in its own directory that can be added or removed without
touching other modules. Heavy work runs in the worker.

Done means:

1. No module includes code of another module.
2. No module reads or writes another module's tables.
3. Deleting a module directory and its one registration line leaves a build
   that compiles and passes tests.
4. The API process runs no schedules.

## 2. Decisions

1. API and worker share one Postgres. Isolation is between modules, not
   between processes.
2. Each module owns a Postgres schema named after it (`tasks.items`,
   `money.accounts`).
3. `now`, `ani`, `metrics` and `parse` are retired and will be redesigned
   later.
4. Cross-module links are cut first. No `contract/`, events or other
   interface is added by this refactoring; that is designed afterwards.
5. No microservices, runtime plugins, Kafka or database per module.
6. `practice` is renamed to `freelance` everywhere (below).
7. `fitness` (with the Mi band sync), `workout`, `food`, `medical` and body
   measurements become one module, `health`.

## 3. Target layout

```
src/platform/          infrastructure, knows nothing about modules
src/account/           base template: users, auth, billing, integrations, wallpapers
src/modules/<name>/
  module.cpp           the only registration point
  api/ domain/ data/ jobs/
  migrations/
  openapi.yaml
src/app/Modules.cpp    one line per module
```

A module may include `platform/`, `account/` and itself. `platform/` and
`account/` include no module. A foreign key to `users` is the only one allowed
to leave a module's schema.

`module.cpp` registers routes, job handlers, schedules, config keys, owned
tables (for account deletion) and health checks.

Modules after the refactoring: `freelance`, `github`, `goals`, `habits`,
`health`, `leetcode`, `money`, `notes`, `tasks`, `travel`.

`files` is used as a storage service by `medical`, so it moves to
`platform/`.

### The `health` module

```
src/modules/health/
  module.cpp      one registration, one switch: HEALTH_ENABLED
  metrics/        Mi Fitness sync, body data and measurements (the former fitness)
  workout/        the former workout
  nutrition/      the former food
  medical/        the former medical
```

The parts may use each other's code and tables. The rules of §1 apply to
`health` as a whole. `HEALTH_ENABLED` replaces `FITNESS_ENABLED`,
`WORKOUT_ENABLED`, `FOOD_ENABLED` and `MEDICAL_ENABLED`.

"Measurements" means recording them, which the fitness routes already do. The
`metrics` series reader is still retired (§4).

All routes move under `/api/v1/health/` in 2.0.0, with no alias, named after
the parts:

| Now | Becomes |
|---|---|
| `/api/v1/fitness/*` (band, body data, measurements) | `/api/v1/health/metrics/*` |
| `/api/v1/workout/*` | `/api/v1/health/workout/*` |
| `/api/v1/food/*` | `/api/v1/health/nutrition/*` |
| `/api/v1/medical/*` | `/api/v1/health/medical/*` |

Before the move, list every route with its new path. Update `public_paths` and
`protected_paths` in the config by hand (no gate compares them with the
registry), the frontend, and the external clients (the Claude skills for
health, day and workout). The unversioned probe `/health` is unrelated and
does not change.

### Renaming `practice` to `freelance`

Covers the directory and namespaces, routes (`/api/v1/practice` becomes
`/api/v1/freelance`), the switch (`PRACTICE_ENABLED` becomes
`FREELANCE_ENABLED` in every place `check-config-sync.sh` looks), tests, the
spec, the frontend and, in stage 5, the tables (`practice_deals` becomes
`freelance.deals`, and likewise for the other `practice_*` tables). The route
change is breaking, so it ships in 2.0.0 under the same exception as §4, with
no alias. External clients, the Claude skill for freelance included, have to
move to the new routes. The tables below use the current name `practice`.

## 4. Retiring `now`, `ani`, `metrics`, `parse`

Their code is deleted, not switched off: a disabled module would still have to
compile against the others. Git history keeps it.

- Database tables and data stay. Their tables with an `owner_id` must remain
  covered by account deletion, through a list of retired tables in `account/`.
- Delete the controllers, jobs, schedules, config keys (all places listed by
  `check-config-sync.sh`), tests, spec paths and frontend pages.
- Delete every module's `now/` digest directory.
- Remove the `ani` includes from `account/api/AuthController.cpp`,
  `app/Core.cpp` and `worker_main.cpp`.
- Production: stop the agent pods in `life-os-agents` first, then uninstall
  the `life-os-ani-worker` release and remove `deploy/values-ani-worker-prod.yaml`.
- Lost until redesigned: the Now screen and `GET /api/v1/today`, focus of the
  day and focus sessions, the day note, the agent with its webhook and MCP
  server, metric series, the unified text parse. External clients of these
  routes (including the Claude skills) stop working.
- `food`, `money` and `tasks` keep their own text parse.
- `/now` is the landing screen. The frontend lands on `/tasks` instead, and
  the shell (`GlassShell`, `Backdrop`, the account menu) is detached from the
  Now hooks.

Removing routes fails `check-openapi-breaking.sh` and contradicts
`docs/ARCHITECTURE.md` §7. This is a deliberate one-time exception: decide how
the gate allows it in that PR, and release it as 2.0.0.

### Wallpapers and sounds survive `now`

They are not a module. The library and the user's choice move to the base
template before `now` is deleted:

- backend in `account/`, tables `wallpapers` and `sounds` with their media
  sweep job;
- the library is managed in the admin area (`/admin/library`);
- each user picks in the settings on the `/account` page, and the choice is
  stored with the account. Find where it is kept today before moving it.

Routes `/api/v1/wallpapers`, `/api/v1/sounds` and `/api/v1/admin/...` keep
their paths. The focus mode that plays sounds is retired, so until it is
redesigned a sound can be chosen and previewed but has no other player.

### Calendar and Telegram move to the base template

The Google Calendar link and the Telegram gateway client are not modules. Their
backend and tables move to `account/`, and linking and settings live on the
`/account` page, where the two cards already are. API paths do not change. The
`telegram_poll` job belongs to `ani` and is deleted with it, and `now` and
`ani` were the other consumers, so until they are redesigned the integrations
offer linking and their own routes only.

## 5. Cutting the remaining links

Spec fields that came from another module stay in the schema where possible
and return null or are absent. Link columns (`task_items.goal_id` and the
like) and their values stay; foreign keys between modules are dropped so that a
later interface can restore the behaviour without moving data.

| Module | Depends on | How it is cut | What is lost for now |
|---|---|---|---|
| tasks | goals, practice, travel, money | drop the title subqueries and existence checks | goal and deal titles on a task, validation of linked ids |
| goals | tasks, habits | drop the task counts and automatic sources | progress from tasks and from habit or metric data |
| habits | tasks, metrics | move the timezone check to `platform/utils`; drop automatic sources | habits ticked from data |
| travel | money, tasks | drop expense queries, linking and task counts | trip spending and task counter |
| practice | money, tasks | move the ISO currency table to `platform/utils`; drop task counts | open tasks on a deal |
| notes | tasks, practice | drop title subqueries | project and deal titles |
| health | tasks | drop task creation and lookup in the medical part (`files` is in `platform/` by then) | follow-up and end-of-course tasks |
| github | tasks | drop "task from item" | creating a task from a repository item |

Links between the former `fitness`, `workout` and `food` stay: they are inside
`health` now, so band data in workouts and nutrition goals keep working.

Small shared vocabularies (task areas, currencies) move to `platform/utils`
when two modules need them. Business logic does not move there.

The account deletion code calls `FitnessData::delete_in` directly. It switches
to the owned-tables registration, with a per-module delete hook for data that
is not keyed by `owner_id`.

## 6. Database

- Move tables with `ALTER TABLE ... SET SCHEMA` and drop the redundant prefix
  from the name. Data is not copied.
- Old pods query the old names during a rollout. Leave views under the old
  names for one release, and test writes through them (including
  `ON CONFLICT`) before relying on them.
- Applied migrations in `migrations/` are not edited. New ones live in the
  module directory; the runner has to track them by module and file.
- The `health` schema already holds the band data. Tables of the former
  `mi` schema and of `workout`, `food` and `medical` move into it, renamed
  where they would collide (`health.workout` is the band's workout, so logged
  sessions need another name).

## 7. API and worker

- The API validates, reads and writes its module's rows, and queues jobs.
- The worker runs LLM calls, synchronisations, bulk recalculation, file
  processing and all schedules. A schedule takes a lock so that two replicas
  do not queue the same run.
- A request that starts such work answers `202` with a job id.
- `calendar` and `telegram` proxy calls stay synchronous on the outbound pool,
  because a person is waiting for the answer.

## 8. API spec and frontend

- Each module keeps its own `openapi.yaml`; a script assembles
  `docs/openapi.yaml`. The drift, breaking and generated-file gates keep
  working on the assembled file.
- The frontend mirrors the layout: `frontend/src/modules/<name>/` with pages,
  hooks and routes, importing only the shared kit and its own folder.

## 9. Stages

Each stage is one or more PRs and leaves `master` releasable.

| Stage | Work | Accepted when |
|---|---|---|
| 1 | Move `calendar` and `telegram` to `account/`; retire `ani` | calendar and Telegram work from `account/`; no `ani` code, routes, config or release; account deletion still covers its tables |
| 2 | Move wallpapers and sounds to `account/`; retire `metrics`, `parse`, `now`; rename `practice` to `freelance`; move the health routes under `/api/v1/health/` | no code or routes left for the retired ones; `/api/v1/freelance` serves the former `practice` data; the frontend lands on `/tasks` |
| 3 | Cut links (§5), move `files` to `platform/` | a gate fails on any cross-module include or cross-module table in SQL, with no allowlist |
| 4 | `module.cpp`, starting with `github`; merge the four sections into `health` | `app/` has no other per-module code; removing any module builds and passes tests |
| 5 | Schemas and per-module migrations (§6) | a fresh database and an upgraded copy of production end with the same structure |
| 6 | Schedules and heavy work to the worker | the API registers no schedule |
| 7 | Spec and frontend split (§8) | assembled spec shows no diff; frontend gates pass |

`docs/ARCHITECTURE.md`, `docs/module-deps.txt` and the scaffolding scripts are
updated in the stage that changes what they describe.
