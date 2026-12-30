# Architecture

How life-os-cpp is put together and why. This file describes the current
design only. Code comments point here by section number (`docs/ARCHITECTURE.md §4`),
so keep the numbering stable: append new sections, do not renumber.

When a decision changes, rewrite the section in place. History lives in git
and `CHANGELOG.md`.

## 1. System shape

One codebase produces three images from the same git tag:

- `life_os_cpp`, the HTTP API (`src/main.cpp`);
- `life_os_cpp_worker`, the background-job consumer (`src/worker_main.cpp`);
- the React SPA from `frontend/`, served by nginx.

Both binaries link the same static library, `app_core`, and differ only in
their entry point and in the `InitMode` they pass to `Core::initialize()`.
State lives in Postgres (system of record) and Redis (cache, sessions, rate
limits, idempotency keys, the job queue).

Feature modules are compiled in always and switched at runtime. Each has a
`Core::<name>_enabled()` switch in `src/platform/utils/Modules.hpp` that reads the
config (`<name>.enabled`, env `<NAME>_ENABLED`, default off): `billing`,
`fitness`, `workout`, `food`, `money`, `tasks`, `goals`, `now` (the Now
screen, with the wallpaper and sound library behind it), `travel`, `habits`,
`notes`, `freelance`, `medical` and `github`. Projects and learning have no switch of their own: projects
(courses are projects of kind course) are part of `tasks`. A disabled module
answers 404 from its handlers. There are no plugins, no `dlopen`, no per-feature deployables.
A single program keeps one init/shutdown lifecycle, whole-program sanitizers
and LTO, and one chart per binary.

Each feature module keeps its code in `src/modules/<name>/`: `api/`
(controllers), `data/` (repositories), `domain/`, `jobs/` and `module.cpp`,
the module's registration. `health` is split into `metrics/` (which also has
`model/`, `xiaomi/` and `sync/`), `workout/`, `nutrition/` and `medical/`.
A module's controllers are linked through its `module.cpp`, the base
template's own through `src/app/ModuleControllers.hpp`; the helpers
controllers share are in `src/platform/http/`. The composition root and job
registration are in `src/app/`.

Infrastructure (database, cache, jobs, security, storage, net, llm, email,
webhooks, observability, utils) lives in `src/platform/` and includes nothing
of the application; `check-module-deps.sh` enforces that.

The base template is `src/core/` and is layered (`docs/BASE-TEMPLATE.md`):
`core/shared/` holds users, billing, the media library, audit and the module
registry and serves no HTTP; `core/auth`, `account`, `admin` and `system` are
the sections, which include `core/shared/` and never each other. `src/app/`
composes the application and holds the route registry and the health and
discovery controller.

Allowed include edges between `src/` directories are declared in
`docs/module-deps.txt` and enforced by `scripts/check-module-deps.sh`. Three
rules are hard-coded in the gate: `utils/` includes nothing outside itself,
`app/Runtime.hpp` is included only by the entry points (everything else uses
`platform/utils/Modules.hpp`, which keeps the `Core::` namespace), and `webhooks`
never includes `email`. The directory graph is a DAG: `core/` is the
composition root and may name every module, a module never names `core/`.

### Integrations of the base template

`src/core/account/integrations/calendar/` is the Google Calendar link, with the refresh tokens
sealed in `calendar_links`. `src/core/account/integrations/telegram/` is the client of the
owner's Telegram gateway behind the Telegram routes. The agent that used both
was removed; `docs/REFACTORING.md` describes the direction.

## 2. HTTP layer

The API runs on Drogon: an event-loop server with a controller-class routing
API, TLS and WebSocket support.

- Each controller is an `HttpController<>` whose routes are declared with
  `ADD_METHOD_TO` inside `METHOD_LIST_BEGIN/END`, one line per endpoint.
- Cross-cutting behaviour (request id and tracing, auth, rate limiting,
  idempotency, CORS, metrics) is attached in `src/platform/http/Middleware.cpp` through
  Drogon's advice hooks (`registerSyncAdvice`, `registerPreHandlingAdvice`,
  `registerPostHandlingAdvice`). There is no separate filter framework.

Cost: controllers and middleware are written against Drogon's request and
response types, so replacing the framework means touching every controller
and `src/platform/http/Middleware.cpp`.

Rejected: Crow (weaker middleware story), Pistache (smaller community),
Boost.Beast (no controllers or middleware, everything by hand), cpprestsdk
(unmaintained).

## 3. JSON

Application code uses `nlohmann::json` only.

- Request bodies are parsed with `json::parse(req->body())`.
- Response bodies are built as `nlohmann::json`, serialized with `.dump()` and
  handed to the response as a string.
- `req->getJsonObject()` and any `Json::Value` are off limits: they are
  jsoncpp, which Drogon links for its own use.

Two JSON libraries end up in the binary. That is accepted so that every
handler, error builder and test works with one API. Replacing jsoncpp inside
Drogon would cost more than the duplicate does.

## 4. Module layout

A module is a header plus, when it has heavy bodies, a paired `.cpp`.

A feature module lives in `src/modules/<name>/` and does not know the others:
`scripts/check-module-isolation.sh` fails on an include of another module and
on SQL that names another module's schema: a module's tables live in the
Postgres schema named after it, and its migrations in
`src/modules/<name>/migrations/`, tracked in `module_migrations`. `fitness`, `workout`, `food` and `medical`
are the four parts of one module, `health`. The base template,
`platform/` and `http/` include no module; in `src/app` only `Modules.cpp`
does, one line per module. A module describes itself in its `module.cpp`
(`src/core/shared/module/Module.hpp`): its switch, job handlers, schedules, owned
tables and account-delete hook, and the controller headers that link its
routes. Config keys and switches stay in `platform/utils`. No foreign key
crosses a module boundary, so a link column may point at a row that is gone.

A feature module is spread over a fixed set of directories, each a node of
the include graph (`docs/module-deps.txt`):

- `src/<module>/`: the domain of the module (parsers, field tables, period
  and progress arithmetic). It depends on `utils/`, `llm/`, `net/` and
  nothing above them; `repositories/<module>/` depends on it, not the
  reverse.
- `src/repositories/<module>/`: the SQL of the module.
- `src/<module>/jobs/`: the module's job handlers (`modules/health/nutrition/jobs/ParseJob.hpp`,
  `modules/money/jobs/RatesJob.hpp`, `modules/health/metrics/jobs/SyncJob.hpp`, ...) and a
  `Register.hpp` declaring `<Module>::register_jobs(Jobs::Dispatcher&)`.
  Handlers depend on `jobs/` (the queue), on the module's domain and its
  repositories. `src/jobs/` itself holds the queue, the dispatcher, the
  outbox and the queue's own built-ins (`webhook.deliver`, the echo / slow
  / fail demo handlers); it includes no module. The email handlers
  (`account_email`, `email.send`) register from `src/email/jobs/`.
  `Core::register_job_handlers()` (`src/app/JobHandlers.cpp`) calls the
  `register_jobs` of every listed module once at worker startup.
  `scripts/new-job.sh <module> <job-type>` scaffolds a handler in this shape.
- `src/app/<Module>Controller.hpp` + `.cpp`: the routes (declarations in the
  header, bodies in the `.cpp`).

`src/github/` is this shape with a small domain: `Settings.hpp` (the OAuth
App, the scopes, the sync interval) and `Rules.hpp` (the six attention
rules, pure functions over the facts a row stores and its mutes), the SQL
in `repositories/github/` (the link with the sealed token, the
repositories, the mutes), the routes in `api/GithubController`. The worker
job `github_sync` (`src/github/jobs/`) is the only code that talks to
GitHub's API: it unseals the user's token, pulls the repositories over
GraphQL and writes each row together with the rules' verdict, so the
controller reads rows and never calls GitHub beyond the OAuth round (the
code exchange at link time, the revoke at unlink). A mute recomputes the
verdict from the stored facts without a new sync. The worker's timer
queues the job every six hours per linked user; `POST /api/v1/github/sync`
queues one at most once a minute.

The module switches (`Core::<name>_enabled()`) and the shutdown flag live in
`src/platform/utils/Modules.hpp` so that a handler or a facade can read them without
an edge to `core/`.

Stays in the `.hpp`:

- all template code (`Database::execute_*`, `Config::get<T>`, `Retry::run`,
  `CrudBase`);
- domain structs, repositories and leaf utilities;
- Drogon route macros (`ADD_METHOD_TO`, `METHOD_LIST_*`), because the route
  gates in `scripts/` read controller headers only.

Goes into `src/<dir>/<Module>.cpp`:

- non-template bodies of modules that are expensive to compile or that would
  drag third-party headers (OpenTelemetry SDK, OpenSSL, curl, inja, redis++)
  into every including translation unit.

Every `src/**/*.cpp` except the two entry points is globbed into the
`app_core` STATIC library in `CMakeLists.txt`, so a new module `.cpp` needs no
build-file edit and compiles once for the server, the worker and the tests.

When to move a body out of a header: `scripts/bench-incremental.sh` touches
each hot header and times the warm rebuild. A header whose rebuild takes more
than 30 seconds gets its non-template bodies moved to a `.cpp`. Below that
threshold a module stays header-only, which keeps it to one file.

Rules that follow from headers being included everywhere: helpers go in
anonymous namespaces or are marked `inline`, and a non-`inline` global in a
header is an ODR violation.

## 5. Subsystem lifecycle

Every subsystem is a process-wide singleton behind free functions in its
namespace:

```cpp
namespace MyModule {
void initialize(...);      // throws if already initialized
Impl& get();               // throws if not initialized
bool is_initialized();
void shutdown();
}
```

`Core::initialize()` (`src/app/Runtime.cpp`) is the only production call site
and fixes the order:

Config, Observability, config validation, Database, Migrations, Cache,
Tasks (server only), Security (Auth, RateLimit, Idempotency),
Jobs, Email, Billing.

`InitMode::Worker` skips Tasks. `InitMode::MigrateOnly` stops
after Migrations. `Core::shutdown()` tears the same list down in reverse.

Handlers reach a subsystem in one line (`Database::get().execute_read(...)`),
with no constructor injection and no parameter threaded through every
controller method.

Substitution in tests goes through an `install_for_testing` function on the
modules that talk to the outside world: `Database`, `Cache`, `Security::Auth`,
`Billing` (the PayPal client) and the Xiaomi transport in
`src/modules/health/metrics/xiaomi/Service.hpp`. A new module with external I/O follows the
same shape. Tests that need the real thing call `initialize()` against the
compose Postgres and Redis.

Known limits:

- one instance per process, so two differently configured copies of a
  subsystem cannot coexist;
- a wrong initialization order shows up as an exception at boot, not as a
  compile error.

If per-tenant or per-test instances are ever needed, the singleton becomes
the default instance of a regular class and `get()` returns it.

## 6. Frontend boundary

The sections of the base template live in `frontend/src/core/{auth,account,admin}/`
and import only the shared kit and their own folder. A module declares its
routes, account cards and admin pages in `modules/<name>/index.ts`;
`routes/modules.ts` lists the modules.

A module's pages, hooks, logic and routes live in `frontend/src/modules/<name>/`.
It imports the shared kit (`components/`, `hooks/`, `lib/`, `shell/kit`), its own
folder and `bridges/`, the list of links between modules. `pages/`, `routes/`
and `shell/` compose the app. `modules/isolation.test.ts` checks the rule.

The backend speaks JSON under `/api/*` and renders no HTML. The only
server-side templates are the email bodies in `templates/email/`.

- The frontend is a Vite + React + TypeScript SPA in `frontend/`, shipped as
  its own nginx image.
- `docs/openapi.yaml` is the contract, assembled by
  `scripts/assemble-openapi.sh` from `docs/openapi/base.yaml` and each
  module's `openapi.yaml`. `npm run gen:api` generates
  `schema.gen.ts` from it with openapi-typescript, and the hand-written fetch
  wrapper in `frontend/src/lib/api/client.ts` uses those types.
- Sessions are HttpOnly cookies (`__Host-access`, `__Host-refresh`) set by the
  login route. JavaScript never reads them. Each refresh token carries a JTI
  stored in Redis, which makes revocation immediate.
- Everything is same-origin: Vite proxies `/api` in development, nginx proxies
  it to the API in the frontend image. Cookies are `SameSite=Lax`, with CSRF
  protection available through `SECURITY_CSRF_ENABLED`.

Rejected: server-rendered fragments (HTMX), which would tie the UI to the C++
binary; an SSR proxy, which adds a third service; JWTs in `localStorage`,
which any XSS can read.

## 7. API versioning

Every API route is the literal `/api/v<N>/<resource>...`, currently `v1`.

- The version is written out in each route string. There is no shared prefix
  constant, because the route gates extract `(method, path)` pairs with a
  regex and a macro would hide the path from them.
- Probe and infra routes stay unversioned: `/`, `/healthz`, `/ready`,
  `/health`, `/metrics`. Swagger UI and the spec are served at
  `/api/v1/docs` and `/api/v1/openapi.yaml`.
- Inside a major version, changes are additive: new fields, endpoints and
  optional parameters. Nothing is removed, renamed, retyped or tightened.
- A breaking change gets `/api/v2` for the affected routes only, next to v1,
  which keeps running.
- There is no alias from unversioned `/api/...`. All known clients (the SPA
  and API-key consumers of the fitness routes) are deployed by the owner. If
  that stops being true, add the alias as a sync advice registered ahead of
  auth and rate limiting.

A route lives in three places, kept in sync by machine:

| Surface | File | Checked by |
|---|---|---|
| Drogon registration | `src/app/*Controller.hpp` | `scripts/check-routes-registered.sh` |
| Route registry | `src/app/Endpoints.hpp` (`Api::get_endpoints()`) | both scripts |
| Spec | `docs/openapi.yaml` | `scripts/check-openapi-drift.sh` |

`check-routes-registered.sh` also fails on any `/api/` route without a version
segment. `scripts/new-resource.sh` derives paths from one `API_VERSION`
variable, and `scripts/new-endpoint.sh` rejects an unversioned `/api/` path.

The auth and rate-limit allowlists (`public_paths`, `protected_paths` in
`config/config*.json`, defaults in `src/platform/utils/Strings.hpp`) also contain route
paths and are read at runtime. No gate compares them with the registry, so
they are updated by hand when a route moves.

Additive-only is a gate, not a review rule: the `openapi-drift` job runs
`scripts/check-openapi-breaking.sh`, which diffs the PR's `docs/openapi.yaml`
against the spec on the merge base with `master` with `oasdiff breaking
--fail-on WARN`. A removed path or operation, a response property that is no
longer required, a tightened type or a removed enum value fails the job;
adding is free, a new value of a response enum included (oasdiff rates it a
warning; `scripts/oasdiff-severity-levels.txt` lowers it to info). The same job runs `scripts/check-openapi-gen-fresh.sh`, so
`tests/e2e/openapi.gen.json` cannot lag behind the YAML. Response bodies meet
the schemas in the tests: the e2e suite over the wire and the api bucket
in-process, both through `OpenApiCheck::expect_matches_schema`
(`tests/e2e/openapi_check.hpp`, wrapped for handler responses in
`tests/test_helpers.hpp`). Added in wave 3 of the 2026-10-14 review, once the
route count had passed the point where a review catches a removed field
reliably (§8).

## 8. What is deliberately absent

These come up in every review. The answer stays no until the stated condition
changes.

Plugins or separately deployable feature modules. See §1: runtime module
switches already give per-feature on/off, and a C++ plugin boundary would add
ABI fragility while giving up whole-program sanitizers and LTO.

A DI container, or passing subsystem references through every handler. See
§5: `install_for_testing` already provides the substitution points the tests
use, and a container would add ceremony on top of them.

A DSL or code generator as the single source of routes. This answer was
written at roughly 75 routes in 10 controllers with the condition "reconsider
if the route count grows several-fold, or if drift in request and response
schemas (which the gates do not check) becomes a recurring source of bugs".
On 2026-10-14 the registry holds 243 routes served by 22 controllers (255
`ADD_METHOD_TO` lines in `src/app/*Controller.hpp`), and `docs/openapi.yaml`
describes 169 paths with 243 operations. The count condition has fired. The
decision stays no for the generator: the scaffolder still writes the three
surfaces from §7 and the two gates still catch method-and-path drift at
this size. What the size changes is the second condition: the (method,
path) gates do not see a renamed field or a tightened type, so the
`openapi-drift` job now runs `check-openapi-breaking.sh` (§7), which checks
the schemas against master instead of generating them, and the api bucket
validates handler bodies against the same schemas.

Registering Drogon routes from `Endpoints.hpp`. The registry holds only
`{method, path, description}` strings. Wiring handlers through it would make
it include every controller, or would replace `HttpController` with lambda
registration everywhere. Deferred, same as the DSL: it would buy nothing
`check-openapi-breaking.sh` does not, and it costs the controller layout.
