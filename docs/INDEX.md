# Documentation index

One-line navigator across every doc and config in life-os-cpp. Start
here when you need the right file for a question instead of grepping the
tree.

## Top-level guides

| File | What's there |
|---|---|
| [`../README.md`](../README.md) | Getting started, what's in the box, quickstart, repo layout |
| [`../CONTRIBUTING.md`](../CONTRIBUTING.md) | Pre-commit setup, dev workflow, commit-message convention, release flow |
| [`../SECURITY.md`](../SECURITY.md) | Disclosure policy + production-hardening checklist |
| [`../CHANGELOG.md`](../CHANGELOG.md) | Versioned change log (semver; authored via `changelog.d/` fragments — parallel-safe, see [`../changelog.d/README.md`](../changelog.d/README.md) — or directly under `## [Unreleased]`) |
| [`WRITING-STYLE.md`](WRITING-STYLE.md) | Rules for every text in the repo and for the owner: facts with sources, the stop-lists, rhythm and typography (pulled into `../CLAUDE.md`) |

## Guides & deep-dives

| File | What's there |
|---|---|
| [`ARCHITECTURE.md`](ARCHITECTURE.md) | Current design and its reasons: system shape, Drogon, JSON, module layout, subsystem lifecycle, SPA boundary, API versioning, what is deliberately absent |
| [`REFACTORING.md`](REFACTORING.md) | Draft spec: independent modules, per-module schemas, retired sections |
| [`BASE-TEMPLATE.md`](BASE-TEMPLATE.md) | Spec for 3.0.0: the base template as `auth`, `account`, `admin` over a shared `core`, and the routes that move |
| [`CONVENTIONS.md`](CONVENTIONS.md) | Canonical "add a domain entity" checklist (what `new-resource.sh` follows) + what NOT to abstract |
| [`CONFIG.md`](CONFIG.md) | Single table mapping every JSON key ↔ env var ↔ default |
| [`TESTING.md`](TESTING.md) | Test buckets (unit/integration/api/e2e), day-to-day loops incl. the `.devcontainer` zero-setup inner loop, coverage, nightly libFuzzer targets (`tests/fuzz/`), the disabled-race note |
| [`DEVPOD.md`](DEVPOD.md) | Build and debug in Kubernetes: a DevPod workspace pod (arm64 `devbox` image, gdb) next to a throwaway `cpp-env` with Postgres, Redis and Mailpit; `scripts/devpod-up.sh`, what is and is not verified |
| [`fitness/2026-09-29-mi-fitness-api-cpp-design.md`](fitness/2026-09-29-mi-fitness-api-cpp-design.md) | Historical design (2026-09-29) of the C++ port of mi-fitness-api; the shipped module differs (MIT, per-user accounts, `src/fitness/xiaomi/`), see its banner and the README's fitness section |
| [`wallpapers.md`](wallpapers.md) | Wallpapers and focus sounds: S3 settings, bucket CORS and policy, file limits, the prod MinIO setup, a manual check |
| [`BENCHMARKS.md`](BENCHMARKS.md) | How to measure latency/throughput/footprint (`make bench` + presets) + a results template |
| [`../src/core/shared/billing/domain/Wallet.hpp`](../src/core/shared/billing/domain/Wallet.hpp) | Billing module core (PayPal top-ups → credit wallet): append-only ledger, idempotent capture/refund — the canonical example of the no-self-referencing-upsert accumulation pattern. Controllers in `src/core/shared/billing/domain/api/BillingController.hpp` / `AdminBillingController.hpp`, transactional emails in `src/core/shared/billing/emails/BillingEmails.hpp` |
| [`openapi.yaml`](openapi.yaml) | OpenAPI 3.1 spec for every registered route. `scripts/check-openapi-drift.sh` keeps the (method, path) set honest, `scripts/check-openapi-breaking.sh` refuses a breaking change against master, `scripts/check-openapi-gen-fresh.sh` keeps `tests/e2e/openapi.gen.json` regenerated; `frontend/npm run gen:api` consumes it for typed client |
| [`module-deps.txt`](module-deps.txt) | Allowed include edges between `src/` directories — the declared architecture `scripts/check-module-deps.sh` enforces (utils is the bottom layer; `app/Runtime.hpp` only from binary entry points; no `webhooks -> email`; the declared graph is a DAG except for the cycles in `module-cycles-allowlist.txt`) |
| [`module-cycles-allowlist.txt`](module-cycles-allowlist.txt) | Include cycles between `src/` directories that `scripts/check-module-deps.sh` tolerates (one per line, members sorted and comma-joined, a comment each); none is allowlisted today |
| [`config-sync-allowlist.txt`](config-sync-allowlist.txt) | Commented exceptions for `scripts/check-config-sync.sh`: config reads the extractor regex can't see, and keys deliberately absent from the config jsons |
| [`Doxyfile`](Doxyfile) | Doxygen configuration; there is no make target, run `doxygen docs/Doxyfile` from the repo root and read `docs/html/` (gitignored). `PROJECT_NUMBER` is bumped by hand, `release.sh` does not touch it |

## Frontend

| File | What's there |
|---|---|
| [`../frontend/package.json`](../frontend/package.json) | Dependency manifest (Vite + React + Tailwind + shadcn + TanStack + zod) |
| [`../frontend/Dockerfile`](../frontend/Dockerfile) | Multi-stage build → nginx static + /api/ proxy |
| [`../frontend/nginx.conf`](../frontend/nginx.conf) | SPA fallback + /api/ proxy_pass to app:8080 |
| [`../frontend/src/routes/manifest.tsx`](../frontend/src/routes/manifest.tsx) | The route manifest: every path with its page, guard (`public` / `auth` / `confirmed` / `admin`) and layout. New pages go here |
| [`../frontend/src/App.tsx`](../frontend/src/App.tsx) | Renders the manifest's routes grouped by guard, each group behind `<ProtectedRoute>` |
| [`../frontend/src/lib/api/client.ts`](../frontend/src/lib/api/client.ts) | Hand-written fetch wrapper (`api.getJson/postJson/...`); domain types generated by openapi-typescript into `schema.gen.ts` via `npm run gen:api`, re-exported flat from `lib/api/types.ts` |
| [`../frontend/src/lib/auth/permissions.ts`](../frontend/src/lib/auth/permissions.ts) | Permission bits + `userCan` / `userIsAdmin`, mirroring `src/core/shared/users/model/Role.hpp`. Auth state comes from `useMe()` (TanStack Query) — no Zustand store. |

## Migrations

| File | What's there |
|---|---|
| [`../migrations/README.md`](../migrations/README.md) | Migration conventions, NNN_*.sql naming, runner behaviour, seed flow |
| [`../scripts/new-migration.sh`](../scripts/new-migration.sh) | Generate the next numbered migration (NO BEGIN/COMMIT — the runner wraps each file in one advisory-locked transaction) |

## Build & test

| File | What's there |
|---|---|
| [`../CMakeLists.txt`](../CMakeLists.txt) | Build graph, common libs, ASan/coverage/Werror options |
| [`../CMakePresets.json`](../CMakePresets.json) | Seven configure presets on the vcpkg toolchain: `base` (hidden parent), `dev`, `devcontainer`, `dev-asan`, `release`, `ci`, `coverage`; build presets for all but `base` and `ci` |
| [`../vcpkg.json`](../vcpkg.json) | Manifest-mode dependency list with pinned baseline |
| [`../Makefile`](../Makefile) | Single entry point — `make help` lists every target |
| [`../envrc.sample`](../envrc.sample) | Sample direnv config for native build (VCPKG_ROOT, TEST_PG_HOST, etc.) |

## CI / Ops

| File | What's there |
|---|---|
| [`../.github/workflows/ci.yml`](../.github/workflows/ci.yml) | GitHub Actions CI, eleven jobs: `build-and-test`, `lint-format` (clang-format, shellcheck), `secret-scan` (gitleaks), `openapi-drift` (every `check-*` gate, the changelog fragment check and the Spectral lint), `gate-selftest`, `runtime-smoke`, `helm-charts`, `frontend`, `clang-tidy`, `sanitizers`, `tsan`; the heavy jobs scope themselves to the diff (`CI-PROFILES.md`) |
| [`CI-PROFILES.md`](CI-PROFILES.md) | Hosted vs self-hosted runner profiles: serialize-vs-parallel, cache layers, honest timeouts, retry policy, arm64 on native runners, never QEMU |
| [`../.github/workflows/release.yml`](../.github/workflows/release.yml) | Tag-driven image build (tag on master, CI green on its SHA) → Trivy gate (fixable CRITICAL/HIGH) → SPDX SBOM + cosign keyless sign/attest → promote → GitHub Release (verify: [`../SECURITY.md`](../SECURITY.md)) |
| [`RUNBOOK.md`](RUNBOOK.md) | Operator runbook: what to do when an alert fires (each alert's `runbook_url` anchors here) |
| [`SLO.md`](SLO.md) | SLOs + alert thresholds — the rationale behind the Prometheus rules |
| [`../helm/life-os-cpp/`](../helm/life-os-cpp/) | API Helm chart |
| [`../helm/life-os-cpp-worker/`](../helm/life-os-cpp-worker/) | Worker Helm chart |
| [`../helm/cpp-frontend/`](../helm/cpp-frontend/) | Frontend (nginx SPA) Helm chart |
| [`../helm/cpp-env/`](../helm/cpp-env/) | Umbrella chart — full environment (api + worker + frontend), rendered by `make helm-validate` |

## Tools (`tools/`)

| File | What's there |
|---|---|
| [`../tools/fitness/gen_crypto_vectors.py`](../tools/fitness/gen_crypto_vectors.py) | One-off snapshot of the upstream Mi Fitness crypto as fixed input/output pairs, run against the Python bridge; the C++ port's crypto tests compare against them |
| [`../tools/newtab-extension/`](../tools/newtab-extension/) | Chrome extension (Manifest V3) that opens `/now` of Life OS in every new tab; install steps in its README |

## Scripts (`scripts/`)

| Script | Purpose |
|---|---|
| `new-resource.sh` | Scaffold a FULL CRUD resource (domain + repository + controller + registry + openapi + test) per docs/CONVENTIONS.md; `--owned` scaffolds a per-user resource |
| `new-endpoint.sh` | Scaffold a single controller + registry row + optional test + optional OpenAPI patch |
| `new-job.sh` | Scaffold a module's job handler in `src/<module>/jobs/` and wire it into the module's `register_jobs()` (and that into `app/JobHandlers.cpp` for a first handler) |
| `new-module.sh` | Scaffold a feature-module master switch (config flag + `Core::<name>_enabled()` + compose, both charts, docs/CONFIG.md), wired like the habits and notes modules; handlers open with `API_MODULE_USER_GUARD` |
| `new-migration.sh` | Generate the next `NNN_<slug>.sql` |
| `new-react-page.sh` | Scaffold a section page on the glass shell from the kit (`SectionFrame`, `Placeholder`) + a lazy shell route in the manifest, optional query-key branch |
| `gen-exercise-seed.py` | Generate the exercise-library seed migration of the workout module from a pinned commit of yuhonas/free-exercise-db (a newer dataset goes into a new migration number) |
| `gen-openapi-json.sh` | Convert `docs/openapi.yaml` into the committed `tests/e2e/openapi.gen.json` that the e2e binary validates response bodies against (needs pyyaml) |
| `check-openapi-drift.sh` | Verify `Api::get_endpoints()` (src/app/Endpoints.hpp) ↔ `docs/openapi.yaml` (method, path) |
| `check-openapi-breaking.sh` | Verify `docs/openapi.yaml` is additive against the merge base with `origin/master` (`oasdiff breaking --fail-on WARN`: a removed path or operation, a required response property made optional, a tightened type or a removed enum value fail); `OPENAPI_BASE_SPEC` names a baseline file instead of git; exit 2 when oasdiff is missing (never a silent pass; the pin is in the `openapi-drift` CI job) |
| `check-openapi-gen-fresh.sh` | Verify the committed `tests/e2e/openapi.gen.json` is byte-identical to a fresh `gen-openapi-json.sh` run over `docs/openapi.yaml` (needs pyyaml; exit 2 without it) |
| `check-routes-registered.sh` | Verify every controller ADD_METHOD_TO route is in `Api::get_endpoints()` (symmetric to the OpenAPI drift check) |
| `check-test-buckets.sh` | Verify test suites sit in the right bucket — classified by DIRECTORY, fails on a suite-name clash across unit/integration |
| `check-version-sync.sh` | Verify `project(VERSION …)` in CMakeLists.txt, the helm image-tag pins (`helm/cpp-env/values.yaml` and the three `deploy/values-*prod.yaml`), the four `Chart.yaml` `appVersion` fields, `docs/openapi.yaml` `info.version` and the `frontend/package.json` + `package-lock.json` root versions all match the newest released CHANGELOG heading (`[Unreleased]` on top stays green) |
| `release.sh` | One-command release: folds `changelog.d/` fragments into `[Unreleased]`, retitles it to `## [<ver>] - date` (accepts a hand-retitled heading too), bumps every version point (CMakeLists, the helm tag pins incl. `deploy/values-*prod.yaml`, the four appVersions, `docs/openapi.yaml` `info.version` with `tests/e2e/openapi.gen.json` regenerated, `frontend/package.json` + `package-lock.json`); verifies with check-version-sync.sh, commits nothing |
| `assemble-changelog.sh` | Fold `changelog.d/<topic>.<type>.md` fragments into CHANGELOG's `[Unreleased]` (creates `###` sections in Keep-a-Changelog order, deletes consumed fragments); `--check` validates fragment format only, run by the gates job (`openapi-drift` in ci.yml); fragments themselves stay optional |
| `check-frontend-nginx-sync.sh` | Verify `frontend/nginx.conf` and the helm cpp-frontend ConfigMap agree on the proxied backend routes |
| `check-module-deps.sh` | Verify every cross-directory `#include` in `src/` is an edge declared in `docs/module-deps.txt`; hard-forbids `utils -> *`, non-entry-point includes of `app/Runtime.hpp`, and `webhooks -> email`; then Tarjan over the declared edges fails on any strongly connected component of size > 1 not covered by `docs/module-cycles-allowlist.txt` (and names an allowlist line no cycle needs any more) |
| `check-config-sync.sh` | Verify every config read in `src/` (`cfg.get<T>("path", "ENV", …)` + getenv) exists in `config/config.json` AND `config/config.sample.json` and is documented in `docs/CONFIG.md`; flags stale doc rows and stale helm env lines (exceptions: `docs/config-sync-allowlist.txt`) |
| `check-helm-render.sh` | Render the cpp-env umbrella with CI values and assert deploy-path invariants (ports, hosts, empty credential defaults); render the prod releases from `deploy/values-*prod.yaml` and assert the prod security floor (rate limit on and fail-closed, CSRF, idempotency, JWT, Secure cookies) |
| `check-selftest.sh` | Prove the gate scripts bite (the `check-*` gates + `assemble-changelog.sh --check`): plant known breakages in scratch copies, require each gate to fail AND name it (control-pass first, counted mutators, a no-op mutation is itself a failure; needs helm+yq; the oasdiff and pyyaml cases print a visible SELFTEST SKIP line where those tools are absent and the verdict counts them apart) |
| `prod-check.sh` | `make prod-check`: renders the production release (`helm/life-os-cpp` + `deploy/values-prod.yaml`) and asserts the floor on the rendered ConfigMap and Deployment env: auth on, cookies Secure + CSRF, limiter fail-closed, docs off, HSTS on, no public-path override, credentials only from a Secret |
| `devpod-up.sh` | Bring up the DevPod workspace in Kubernetes: installs `helm/cpp-env` with `values-devpod.yaml` into `life-os-dev` (refuses `life-os`), registers the `life-os-k8s` DevPod provider and runs `devpod up`; `stop` and `destroy` subcommands (docs/DEVPOD.md) |
| `lint-openapi.sh` | Spectral lint with project ruleset |
| `make-jwt.sh` | Mint a dev HS256 JWT (no Python/Node deps) |
| `smoke.sh` | curl through critical endpoints (health, traceparent, validation, metrics) |
| `bench.sh` | wrk benchmark with config presets |
| `bench-ci.sh` | CI/nightly benchmark orchestrator — emits the JSON github-action-benchmark reads (`wrk2bench.sh` converts wrk output; `bench-incremental.sh` measures warm rebuild times) |
| `env-check.sh` | Report unset `${VAR}` placeholders in config without defaults |
