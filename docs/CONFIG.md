# Configuration reference

Every knob has three ways in, tried in order:

1. **Environment variable** (highest priority — for containers).
2. **`config/config.json`** value, with `${VAR}` / `${VAR:-default}` expansion.
3. **Built-in default** baked into the code.

Set `CONFIG_FILE` to point at a different JSON file (e.g.
`config/worker.json` for the worker binary).

The Default column shows the built-in code default, what the binary uses
when neither the env var nor the JSON key is set. `config/config.json` may
set a different placeholder for the compose stack (`${MAIL_SMTP_HOST:-mailpit}`
for example); where it does, the Notes column says so.

---

## App

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `APP_NAME` | `app.name` | string | `App` | Display name used in email subjects / templates |
| `APP_BASE_URL` | `app.base_url` | string | `http://localhost:8080` | Public origin used to build links in account emails (confirm / reset / change-email) |
| `APP_ENV` | `app.env` | string | `development` | Environment label used by boot-time config validation. `production` / `prod` makes `AUTH_MODE=none` a fatal boot error and warns on insecure combinations (cookie `secure=false`, rate limit off / fail-open, docs on, cookie auth without CSRF) |

## Server

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `SERVER_HOST` | `server.host` | string | `0.0.0.0` | Listen address |
| `SERVER_PORT` | `server.port` | int | `8080` | |
| `SERVER_THREADS` | `server.threads` | int | `0` (auto = #cores) | Drogon event-loop threads. Under the **synchronous** pqxx model the in-flight DB-call count is capped by THIS, not by `database.pool_size` — it's the real concurrency knob. `0`/unset auto-sizes to the CPU count; keep `database.pool_size` ≥ threads (the app warns at boot if not). |
| `SERVER_MAX_BODY_BYTES` | `server.max_body_bytes` | int | `10485760` | 10 MB cap on request bodies — prevents memory blow-up from a single client. Bump for file uploads. |
| `SERVER_SSL_ENABLED` | `server.ssl.enabled` | bool | `false` | Off by default — production terminates TLS at the ingress/reverse proxy (the Helm chart assumes this). Exposing the app directly (bare-metal, no proxy)? set `true` + cert/key, else traffic is plain HTTP. |
| `SSL_CERT_FILE` | `server.ssl.cert` | string | — | PEM cert path when SSL on |
| `SSL_KEY_FILE` | `server.ssl.key` | string | — | PEM key path when SSL on |
| `SHUTDOWN_PRE_STOP_DELAY_SEC` | `shutdown.pre_stop_delay_sec` | int | `5` | Seconds between "readiness = 503" and Drogon quit |

## API & middleware

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `API_PUBLIC_PATHS` | `api.public_paths` | csv | `/`, the probes (`/healthz,/ready,/health,/metrics`), `/api/v1/docs`, `/api/v1/openapi.yaml`, `/api/v1/auth/{login,register,refresh,logout,registration}`, `/api/v1/account/confirm/*`, `/api/v1/account/reset-password-request`, `/api/v1/account/reset-password/*`, `/api/v1/account/change-email/*`, `/api/v1/account/join-from-invite/*` (`Utils::Strings::kDefaultPublicPathsCsv`) | Paths that bypass auth. Exact-match; a trailing `*` is a prefix match (used for the token-bearing account routes). FULL OVERRIDE of the built-in default — prefer the extra key below for additions. |
| `API_PUBLIC_PATHS_EXTRA` | `api.public_paths_extra` | csv | — | ADDITIVE companion to `API_PUBLIC_PATHS`: entries are appended to the resolved public-paths set (built-in default or override), same matching rules. Use it to open extra routes (a payment-provider webhook, a public feed) without re-listing — and risking silently dropping — the default set. |
| `CORS_ALLOWED_ORIGINS` | `cors.allowed_origins` | csv | — | Empty disables CORS |

## Auth

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `AUTH_MODE` | `auth.mode` | enum | `none` | `none` \| `bearer` \| `jwt` |
| `AUTH_BEARER_TOKEN` | `auth.bearer_token` | string | — | Required when `mode=bearer` |
| `REGISTRATION_OPEN` | `auth.registration_open` | bool | `true` | Self sign-up. `false` makes the instance invite-only: `POST /api/v1/auth/register` answers 403 `registration_closed`, `GET /api/v1/auth/registration` reports `{"data":{"open":false}}`, and admin invites (`POST /api/v1/admin/invite` + `/api/v1/account/join-from-invite/{token}`) keep working. Read per request. Prod sets `false` (`deploy/values-prod.yaml`). |
| `JWT_SECRET` | `auth.jwt.secret` | string | — | Required when `mode=jwt` |
| `JWT_ISSUER` | `auth.jwt.issuer` | string | — | Checked if non-empty |
| `JWT_AUDIENCE` | `auth.jwt.audience` | string | — | Checked if non-empty |
| `JWT_LEEWAY_SEC` | `auth.jwt.leeway_sec` | int | `30` | Clock skew tolerance |
| `JWT_ROLES_CLAIM` | `auth.jwt.roles_claim` | string | `roles` | JSON claim for RBAC |
| `JWT_SCOPES_CLAIM` | `auth.jwt.scopes_claim` | string | `scope` | Space-separated per OAuth2 |
| `AUTH_COOKIES_ENABLED` | `auth.cookies.enabled` | bool | `false` | Cookie sessions for the SPA (access+refresh) |
| `AUTH_COOKIE_ACCESS` | `auth.cookies.access_name` | string | `__Host-access` | Strip `__Host-` prefix for plain-http dev |
| `AUTH_COOKIE_REFRESH` | `auth.cookies.refresh_name` | string | `__Host-refresh` | |
| `AUTH_COOKIE_ACCESS_TTL_SEC` | `auth.cookies.access_ttl_sec` | int | `900` | 15 min |
| `AUTH_COOKIE_REFRESH_TTL_SEC` | `auth.cookies.refresh_ttl_sec` | int | `604800` | 7 days |
| `AUTH_COOKIE_SECURE` | `auth.cookies.secure` | bool | `true` | Set `false` only for http://localhost |
| `AUTH_COOKIE_SAMESITE` | `auth.cookies.samesite` | enum | `Lax` | `Lax` \| `Strict` \| `None` |
| `AUTH_COOKIE_REVOCATION_PREFIX` | `auth.cookies.refresh_revocation_prefix` | string | `auth:refresh:` | Redis prefix for refresh-JTI revocation |

## Rate limit

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `RATE_LIMIT_ENABLED` | `rate_limit.enabled` | bool | `false` | |
| `RATE_LIMIT_REQUESTS` | `rate_limit.requests` | int | `60` | Max per window |
| `RATE_LIMIT_WINDOW_SEC` | `rate_limit.window_sec` | int | `60` | |
| `RATE_LIMIT_SCOPE` | `rate_limit.scope` | enum | `ip_or_user` | `ip` \| `ip_or_user` |
| `RATE_LIMIT_TRUST_PROXY` | `rate_limit.trust_proxy` | bool | `false` | Use `X-Forwarded-For` |
| `RATE_LIMIT_TRUSTED_PROXY_COUNT` | `rate_limit.trusted_proxy_count` | int | `1` | With `trust_proxy` on: number of trusted hops appended to XFF (indexed from the right); values < 1 are clamped to 1 |
| `RATE_LIMIT_FAIL_OPEN` | `rate_limit.fail_open` | bool | `true` | Allow if Redis is down |
| `RATE_LIMIT_WHITELIST` | `rate_limit.whitelist` | csv | — | IPs / user IDs that bypass |
| `RATE_LIMIT_PROTECTED_REQUESTS` | `rate_limit.protected_requests` | int | `10` | Stricter budget for the auth-public brute-force surfaces (login/register/refresh, token-bearing account links, public content — `Utils::Strings::kDefaultProtectedPathsCsv`), which the general limiter skips as public paths |
| `RATE_LIMIT_PROTECTED_WINDOW_SEC` | `rate_limit.protected_window_sec` | int | `60` | Window for the protected-path budget |
| `RATE_LIMIT_AUTH_FAIL_REQUESTS` | `rate_limit.auth_fail_requests` | int | `20` | Rejected credentials (unknown API key, forged or broken JWT; not an expired or missing token) allowed per client IP per window; past it a request with credentials gets 429 before the key lookup or signature check |
| `RATE_LIMIT_AUTH_FAIL_WINDOW_SEC` | `rate_limit.auth_fail_window_sec` | int | `60` | Window for the rejected-credentials budget |
| `RATE_LIMIT_LOGIN_EMAIL_REQUESTS` | `rate_limit.login_email_requests` | int | `5` | Failed logins allowed per email address (any IP) per window; past it the login answers 429, right password included |
| `RATE_LIMIT_LOGIN_EMAIL_WINDOW_SEC` | `rate_limit.login_email_window_sec` | int | `900` | Window for the per-email login budget |
| `RATE_LIMIT_PROTECTED_PATHS` | `rate_limit.protected_paths` | csv | `Utils::Strings::kDefaultProtectedPathsCsv` | The protected-budget path set (same matching rules as public paths). FULL override of the built-in default — env or code default only; deliberately NOT in `config/*.json` (a present-but-empty string value would silently empty the set, see `docs/config-sync-allowlist.txt`) |

## Security headers & CSRF

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `SECURITY_CSRF_ENABLED` | `security.csrf.enabled` | bool | `false` | Double-submit CSRF check for cookie-auth mutations; production config validation warns if cookie auth is on without it |
| `SECURITY_CSRF_COOKIE` | `security.csrf.cookie_name` | string | `csrf-token` | Readable (non-HttpOnly) cookie the SPA mirrors |
| `SECURITY_CSRF_HEADER` | `security.csrf.header_name` | string | `X-CSRF-Token` | Header the mirrored token must arrive in |
| `SECURITY_HSTS` | `security.hsts` | bool | `false` | Emit `Strict-Transport-Security` (only makes sense behind TLS). Helm: `security.hsts`; production sets `true` |
| `SECURITY_HSTS_MAX_AGE` | `security.hsts_max_age` | int | `31536000` | `max-age` in seconds (1 year) |

## Idempotency

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `IDEMPOTENCY_ENABLED` | `idempotency.enabled` | bool | `false` | |
| `IDEMPOTENCY_TTL_SEC` | `idempotency.ttl_sec` | int | `86400` | |
| `IDEMPOTENCY_MAX_BODY_KB` | `idempotency.max_body_kb` | int | `1024` | Reject oversized request bodies (413) |
| `IDEMPOTENCY_MAX_RESPONSE_KB` | `idempotency.max_response_kb` | int | `256` | Skip caching oversized responses (no replay) |
| `IDEMPOTENCY_LOCK_TTL_SEC` | `idempotency.lock_ttl_sec` | int | `30` | In-flight lock for concurrent same-key requests |

Off in `config/config.json` and in the chart's defaults, on in
`deploy/values-prod.yaml`. A local run keeps it off on purpose: resending a
request by hand with the same key would get the stored answer back instead of
reaching the handler. Turn it on locally (`IDEMPOTENCY_ENABLED=true`, Redis up)
when testing a client's offline queue. With Redis unreachable the middleware
fails open and every retry reaches the handler. The prod check is in
`docs/RUNBOOK.md` ([Idempotency on prod](RUNBOOK.md#idempotency)).

## Docs / Swagger UI

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `DOCS_ENABLED` | `docs.enabled` | bool | `false` | Mount `/api/v1/docs` + `/api/v1/openapi.yaml` — dev only. Helm: `docs.enabled`; `scripts/check-helm-render.sh` refuses a production render with it on |
| `DOCS_OPENAPI_PATH` | `docs.openapi_path` | string | `docs/openapi.yaml` | Path served at `/api/v1/openapi.yaml` |

## Observability

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `LOG_NAME` | `logging.name` | string | `life_os_cpp` | |
| `LOG_FILE` | `logging.file` | string | `logs/app.log` | |
| `LOG_LEVEL` | `logging.level` | enum | `info` | trace/debug/info/warn/error/critical |
| `LOG_FORMAT` | `logging.format` | enum | `text` | `text` (human) or `json` (one JSON object per line for Loki/ELK) |
| `METRICS_ADDRESS` | `observability.metrics_address` | string | `0.0.0.0:9090` | |
| `SERVICE_NAME` | `observability.service_name` | string | `life_os_cpp_service` | Also emitted as `service` field in JSON logs |
| `OTLP_ENDPOINT` | `observability.otlp_endpoint` | string | — | OTLP HTTP traces endpoint. Empty + `trace_stdout=false` → no-op tracer |
| `TRACE_STDOUT` | `observability.trace_stdout` | bool | `false` | Synchronous stdout span exporter for debugging. When `OTLP_ENDPOINT` is empty and this is off, tracing is a no-op |

## Database

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `DATABASE_PRIMARY_URL` | `database.primary` | string | `""` | Full connection string. Empty (the code default) makes the server assemble a DSN from `DATABASE_HOST` (`localhost`), `DATABASE_PORT` (`5432`), `DATABASE_USER` (`app`), `DATABASE_NAME` (`app`) and `DATABASE_PASSWORD`, so the password never sits in a URL env var. `config.json` builds `postgresql://${DATABASE_USER:-postgres}:${DATABASE_PASSWORD}@${DATABASE_HOST:-localhost}:${DATABASE_PORT:-5432}/${DATABASE_NAME:-appdb}`; `--verify-migrations` alone falls back to `postgresql://localhost:5432/app` |
| `DATABASE_REPLICA_URLS` | `database.replicas` | csv | — | Read replicas (full URLs) |
| `DATABASE_REPLICA_HOSTS` | — | csv | — | Replica HOSTS only (env-only; checked when `DATABASE_REPLICA_URLS` is unset): each host is assembled into a DSN with the primary's `DATABASE_PORT`/`DATABASE_USER`/`DATABASE_NAME`/`DATABASE_PASSWORD`, so the password is never baked into a URL env var |
| `DB_POOL_SIZE` | `database.pool_size` | int | `10` | Per-pool connections (primary + each replica). Keep ≥ `server.threads`: a smaller pool makes IO threads queue on `acquire()`; a much larger pool leaves the extra connections inert (and the `db_pool` saturation gauge under-reports). |
| `DB_ACQUIRE_TIMEOUT_MS` | `database.acquire_timeout_ms` | int | `5000` | |
| `DB_STATEMENT_TIMEOUT_MS` | `database.statement_timeout_ms` | int | `30000` | Per-connection PostgreSQL `statement_timeout`. `0` disables. |
| `DB_MIGRATIONS_ENABLED` | `database.migrations_enabled` | bool | `true` | Set `false` when init-container runs them |
| `DB_MIGRATIONS_DIR` | `database.migrations_dir` | string | `migrations` | |
| `DB_RETRY_MAX_ATTEMPTS` | `database.retry.max_attempts` | int | `2` | |
| `DB_RETRY_BASE_DELAY_MS` | `database.retry.base_delay_ms` | int | `20` | |
| `DB_RETRY_MAX_DELAY_MS` | `database.retry.max_delay_ms` | int | `200` | |
| `DB_RETRY_JITTER` | `database.retry.jitter` | bool | `true` | Full-jitter backoff |
| `DB_POOL_METRIC_REFRESH_SEC` | `database.pool_metric_refresh_sec` | int | `10` | Refresh interval for the `db_pool_active_connections` / `db_pool_size` gauges |

For individual Postgres URL components used by the sample config:
`DATABASE_USER`, `DATABASE_PASSWORD`, `DATABASE_HOST`, `DATABASE_PORT`, `DATABASE_NAME`.

`DATABASE_REQUIRE_SECURE_PASSWORD` (env-only flag): an empty or known-weak DB
password normally logs a warning at boot; set this to `true` to make it fatal.

### Read replicas and `DB_POOL_SIZE`

Setting `DATABASE_REPLICA_URLS` routes most reads to a replica, but a few
paths deliberately read from the **primary** to get read-after-write
consistency (via `Database::execute_read_primary`), regardless of the replica
config: the account email worker, the admin "update-echo" read-back after a
mutation, and `--verify-migrations`. So sizing `DB_POOL_SIZE` (the primary
pool) only for HTTP traffic under-counts: the background email worker competes
for the same primary connections. Budget primary `DB_POOL_SIZE` for request
handlers **plus** the worker, even when replicas absorb the bulk of reads.

## Cache (Redis)

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `REDIS_URL` | `cache.url` | string | `tcp://127.0.0.1:6379` | Standalone mode |
| `REDIS_PASSWORD` | `cache.password` | string | — | |
| `REDIS_DB` | `cache.db` | int | `0` | Logical Redis DB index (`SELECT n`, via `ConnectionOptions.db`). **Set this whenever the Redis instance is shared with another application** — job-queue (`jobs:queue:*`), rate-limit, idempotency and refresh-token-revocation keys aren't prefixed per app, so two apps on the same DB collide. Applies to standalone AND Sentinel connections, and to the worker's separate blocking-BRPOP client — API and worker must use the same value. `parse_redis_url()` does NOT read a trailing `/N` from `REDIS_URL` — use `REDIS_DB`, not the URL. |
| `CACHE_POOL_SIZE` | `cache.pool_size` | int | `10` | |
| `REDIS_USE_SENTINEL` | `cache.use_sentinel` | bool | `false` | |
| `REDIS_MASTER_NAME` | `cache.sentinel.master_name` | string | `mymaster` | |
| `REDIS_SENTINEL_NODES` | `cache.sentinel.nodes` | csv | `localhost:26379` | Env: `host:port,host:port,...`. The JSON key is an array of `{host, port}` objects, not a csv string |
| `REDIS_SENTINEL_PASSWORD` | `cache.sentinel.password` | string | falls back to `REDIS_PASSWORD` | |
| `REDIS_SOCKET_TIMEOUT_MS` | `cache.socket_timeout_ms` | int | `500` | Per-command timeout; tighten under low-latency hot paths, loosen for large values / EVAL. |
| `REDIS_POOL_WAIT_TIMEOUT_MS` | `cache.pool_wait_timeout_ms` | int | `500` | Max wait for a free connection from the pool. |

For URL components: `REDIS_HOST`, `REDIS_PORT`.

## Jobs

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `JOBS_ENABLED` | `jobs.enabled` | bool | `false` | |
| `JOBS_RESULT_TTL` | `jobs.result_ttl` | int | `86400` | |
| `JOBS_MAX_RETRIES` | `jobs.max_retries` | int | `3` | |
| `JOBS_RETRY_BACKOFF_BASE_MS` | `jobs.retry_backoff_base_ms` | int | `2000` | Delay before a failed job is retried (exponential, capped by the max below). `0` brings back the immediate requeue, which lets a job spend its retries within milliseconds |
| `JOBS_RETRY_BACKOFF_MAX_MS` | `jobs.retry_backoff_max_ms` | int | `60000` | Cap on the retry backoff |
| `JOBS_VISIBILITY_TIMEOUT_SEC` | `jobs.visibility_timeout_sec` | int | `0` | Processing lease: a job whose worker dies is re-queued after this many seconds. The worker renews the lease of a running job every third of it, so a handler may run longer. `0` disables leases (legacy behaviour). Helm: `jobs.visibilityTimeoutSec` on the worker chart; production sets `300` (`deploy/values-worker-prod.yaml`) |
| `JOBS_DLQ_METRIC_REFRESH_SEC` | `jobs.dlq_metric_refresh_sec` | int | `10` | Exports `jobs_dlq_depth{type="..."}` plus an aggregate `type="_total"` |
| `JOBS_QUEUE_METRIC_REFRESH_SEC` | `jobs.queue_metric_refresh_sec` | int | `10` | Same bookkeeping for the waiting queue: `jobs_queue_depth{type="..."}` plus `type="_total"` |
| `OUTBOX_DRAIN_INTERVAL_SEC` | `outbox.drain_interval_sec` | int | `0` | Transactional outbox (`src/platform/jobs/Outbox.hpp`): how often the API pod relays `outbox` table rows to the job queue. `0` (default) disables draining — the pattern is opt-in; rows written via `Outbox::enqueue` sit in Postgres until a deploy enables this. Needs `jobs.enabled=true`. Helm: `outbox.drainIntervalSec` on the API chart; production sets `5` (`deploy/values-prod.yaml`) |
| `DB_REPLICA_LAG_METRIC_REFRESH_SEC` | `database.replica_lag_metric_refresh_sec` | int | `15` | Refresh interval for the `db_replica_lag_seconds` gauge. Only registered when read replicas are configured (primary has no replay timestamp). |

## Billing module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `BILLING_ENABLED` | `billing.enabled` | bool | `false` | Master switch for the billing module (`Core::billing_enabled()`) — same on/off pattern as `JOBS_ENABLED`; routes stay registered, handlers 404 while off. `Billing::initialize()` (called from `Core::initialize()`) throws at boot if this is `true` and `client_id`/`client_secret`/`webhook_id` are empty. |
| `BILLING_CURRENCY` | `billing.currency` | string | `USD` | ISO 4217; must be a 2-decimal currency (the cents parser rejects others) |
| `BILLING_CREDITS_PER_UNIT` | `billing.credits_per_unit` | int | `100` | Credits minted per currency unit (100 cents) captured. Config default only — the live value is the `billing_settings` row (migration 008), editable at runtime by the admin API |
| `BILLING_MIN_AMOUNT_CENTS` | `billing.min_amount_cents` | int | `100` | Custom top-up lower bound; live value in `billing_settings` |
| `BILLING_MAX_AMOUNT_CENTS` | `billing.max_amount_cents` | int | `100000` | Custom top-up upper bound; live value in `billing_settings` |
| `PAYPAL_ENV` | `billing.paypal.environment` | enum | `sandbox` | `sandbox` \| `live`; unknown values fail safe to sandbox |
| `PAYPAL_CLIENT_ID` | `billing.paypal.client_id` | string | — | Public; not a credential |
| `PAYPAL_CLIENT_SECRET` | `billing.paypal.client_secret` | string | — | Never logged; the only true secret in this block — sourced from the chart Secret, never a plaintext value in tracked files |
| `PAYPAL_WEBHOOK_ID` | `billing.paypal.webhook_id` | string | — | Identifies which PayPal webhook subscription to verify signatures against — an identifier, not a credential, but required when billing is enabled (an unset value 5xxs every webhook delivery forever) |
| `PAYPAL_RETURN_URL` | `billing.paypal.return_url` | string | — | Where PayPal redirects on approved checkout |
| `PAYPAL_CANCEL_URL` | `billing.paypal.cancel_url` | string | — | Where PayPal redirects on cancelled checkout |

The webhook path (`/api/v1/billing/paypal/webhook`) is auth-public in the
shipped defaults (PayPal's own servers call it directly, not an
authenticated user). A deployment that overrides `api.public_paths` must
re-expose it through the ADDITIVE `api.public_paths_extra` /
`API_PUBLIC_PATHS_EXTRA` — never by re-listing the full override (see the
warning above).

Billing's transactional emails (top-up receipt, refund/reversal notice,
failed-payment notice, and the admin adjust `notify` flag's adjustment
notice) have no config keys of their own: they ride the generic
`email.send` job type and the Mail settings below (`mail.enabled`,
`mail.via_jobs`, SMTP block). Delivery is best-effort by contract — a mail
outage can never affect the money path.

## Fitness module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `FITNESS_ENABLED` | `fitness.enabled` | bool | `false` | Master switch for the fitness module (`Core::fitness_enabled()`) — same on/off pattern as `BILLING_ENABLED`; routes stay registered, handlers 404 while off. |
| `MI_FITNESS_TOKEN_KEY` | `fitness.xiaomi.token_key` | string | `""` | Base64 of the 32-byte libsodium secretbox key that seals the rotated Mi Fitness passToken in Postgres. Empty means the Xiaomi module is not configured; the probe endpoint answers 503 `not_configured`. Never log or commit this value |
| `MI_FITNESS_CHUNK_DAYS` | `fitness.xiaomi.sync_chunk_days` | int | `7` | Width of one sync window in days |
| `MI_FITNESS_SYNC_TYPE_TIMEOUT` | `fitness.xiaomi.sync_type_timeout_seconds` | int | `180` | Wall-clock budget per data type, checked between chunks. Raise for deep backfills. daily_activity aggregates over the whole range and writes once at the end, so a budget overrun for that type stores nothing for the run |
| `MI_FITNESS_HTTP_TIMEOUT` | `fitness.xiaomi.http_timeout_seconds` | int | `20` | libcurl budget for ONE cloud request. Deep backfill responses take longer than the default |
| `MI_FITNESS_SYNC_SCHEDULE_HOURS` | `fitness.xiaomi.sync_schedule_hours` | int | `0` | Recurring sync period in hours, runs in the API pod and enqueues a job. `0` (default) disables the schedule |
| `MI_FITNESS_SYNC_WINDOW_DAYS` | `fitness.xiaomi.sync_window_days` | int | `2` | How many recent days each scheduled sync covers, dates in the region zone |


## Workout module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `WORKOUT_ENABLED` | `workout.enabled` | bool | `false` | Master switch for the workout module (`Core::workout_enabled()`): exercise library, routines, workout log. Same on/off pattern as `FITNESS_ENABLED`; routes stay registered, handlers 404 while off. The links to Mi Fitness data need the fitness module as well. |

## Food module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `FOOD_ENABLED` | `food.enabled` | bool | `false` | Master switch for the food module (`Core::food_enabled()`): products, the diary, goals, Open Food Facts search, the LLM parse job. Routes stay registered, handlers 404 while off. Needs no fitness permission; the weight for the goals and the active kcal of a day come from the user's Mi account when one is linked. |
| `FOOD_LLM_BASE_URL` | `food.llm.base_url` | string | `""` | Base URL of an OpenAI-compatible chat completions API for the `food_parse` job, e.g. `https://api.openai.com/v1`. The worker calls `{base_url}/chat/completions`. With any of the four `FOOD_LLM_*` settings below empty the parse is `not_configured` and the add form hides it. Prod: ConfigMap `life-os-food-llm` |
| `FOOD_LLM_API_KEY` | `food.llm.api_key` | string | `""` | Bearer token of the provider. Prod: Secret `life-os-food-llm`. Never log or commit |
| `FOOD_LLM_MODEL` | `food.llm.model` | string | `""` | Model name as the provider expects it |
| `FOOD_LLM_PROMPT` | `food.llm.prompt` | string | `""` | The system prompt of the parse, whole; `docs/food/prompt.example.md` has the one prod uses |
| `FOOD_LLM_TIMEOUT_SECONDS` | `food.llm.timeout_seconds` | int | `60` | Limit of one request to the provider |
| `FOOD_LLM_MAX_TOKENS` | `food.llm.max_tokens` | int | `1500` | `max_tokens` of the request; 50 lines of the answer schema fit |

## Money module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `MONEY_ENABLED` | `money.enabled` | bool | `false` | Master switch for the money module (`Core::money_enabled()`): currencies, accounts, the ledger, transfers, categories with budgets, merchant memory, reports per currency, daily rates (`money_rates` job). Routes stay registered, handlers 404 while off. Every confirmed user has it for their own data. |
| `MONEY_RATES_SCHEDULE_HOURS` | `money.rates_schedule_hours` | int | `0` | Period in hours of the `money_rates` job that stores the day's quotes against the US dollar (runs in the API pod, enqueues the job). `0` (default) disables the schedule. |
| `MONEY_LLM_BASE_URL` | `money.llm.base_url` | string | `""` | Base URL of an OpenAI-compatible chat completions API for the `money_parse` job (and the advisor later). With any of base URL, key, model or the parse prompt empty the parse is `not_configured`. Prod: ConfigMap `life-os-money-llm` |
| `MONEY_LLM_API_KEY` | `money.llm.api_key` | string | `""` | Bearer key of that API. Prod: Secret `life-os-money-llm` |
| `MONEY_LLM_MODEL` | `money.llm.model` | string | `""` | Model of the money jobs |
| `MONEY_LLM_MODEL_VISION` | `money.llm.model_vision` | string | `""` | Model for receipt photos; empty uses `MONEY_LLM_MODEL` |
| `MONEY_LLM_PROMPT_PARSE` | `money.llm.prompt_parse` | string | `""` | System prompt of the parse job; example in `docs/money/prompt-parse.example.md` |
| `MONEY_LLM_PROMPT_ADVISOR` | `money.llm.prompt_advisor` | string | `""` | System prompt of the weekly advisor (`money_advisor` job); example in `docs/money/prompt-advisor.example.md`. Empty: the advisor is not configured |
| `MONEY_ADVISOR_HOUR_UTC` | `money.advisor_hour_utc` | int | `7` | Hour (UTC) the API pod enqueues each user's weekly review on their weekday; `-1` switches the schedule off ("Run now" still works) |
| `MONEY_LLM_TIMEOUT_SECONDS` | `money.llm.timeout_seconds` | int | `60` | Provider timeout per call (at least 5) |
| `MONEY_LLM_MAX_TOKENS` | `money.llm.max_tokens` | int | `2500` | Token cap of an answer (at least 100) |

## Tasks module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `TASKS_ENABLED` | `tasks.enabled` | bool | `false` | Master switch for the tasks module (`Core::tasks_enabled()`): personal tasks, the day's agenda, the inbox, the one-phrase parse (`tasks_parse` job). Routes stay registered, handlers 404 while off. Every confirmed user has it for their own data. |
| `TASKS_LLM_BASE_URL` | `tasks.llm.base_url` | string | `""` | Provider of the `tasks_parse` job. With base URL, key or model empty the job uses the money provider (`MONEY_LLM_BASE_URL`, `MONEY_LLM_API_KEY`, `MONEY_LLM_MODEL`) with the tasks prompt |
| `TASKS_LLM_API_KEY` | `tasks.llm.api_key` | string | `""` | Bearer key of that provider; prod leaves it empty and shares the money key |
| `TASKS_LLM_MODEL` | `tasks.llm.model` | string | `""` | Model of the tasks parse |
| `TASKS_LLM_PROMPT_PARSE` | `tasks.llm.prompt_parse` | string | `""` | System prompt of the tasks parse; example in `docs/tasks/prompt-parse.example.md`. Empty: the parse is `not_configured` and the page saves tasks as typed. Prod: ConfigMap `life-os-tasks-llm` |
| `TASKS_LLM_TIMEOUT_SECONDS` | `tasks.llm.timeout_seconds` | int | `60` | Provider timeout per call (at least 5) |
| `TASKS_LLM_MAX_TOKENS` | `tasks.llm.max_tokens` | int | `1500` | Token cap of an answer (at least 100) |

## Goals module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `GOALS_ENABLED` | `goals.enabled` | bool | `false` | Master switch for the goals module (`Core::goals_enabled()`): goals of four kinds, check-ins, sections, milestones, the progress and pace computed at the caller's date, and the goal link of tasks. Routes stay registered, handlers 404 while off. Every confirmed user has it for their own data. |

## Travel module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `TRAVEL_ENABLED` | `travel.enabled` | bool | `false` | Master switch for the travel module (`Core::travel_enabled()`): border crossings, day counters for tax residency, Schengen and visa limits, trips with a day plan, packing tasks and linked spends. Routes stay registered, handlers 404 while off. Every confirmed user has it for their own data. |
| `TRAVEL_DOCUMENTS_WARN_DAYS` | `travel.documents_warn_days` | int | `180` | Days ahead the `documents` part of `/api/v1/today` (the Documents widget on Now) lists a document: one valid until at most this many days after the day shows, the soonest first, holder and kind without the number. Only each holder's latest passport and latest insurance count, and they keep showing once run out; a visa or another document that has run out is quiet. Below `0` the part is never shown. Read by the API pod. |

## Habits module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `HABITS_ENABLED` | `habits.enabled` | bool | `false` | Master switch for the habits module (`Core::habits_enabled()`): habits every day or N times a week, ticked by hand or from Mi Fitness (sleep, steps, active kcal, a weigh-in on the scales) and Training sessions, their streaks, and the habits part of `/api/v1/today`. Routes stay registered, handlers 404 while off. Every confirmed user has it for their own data. |

## Notes module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `NOTES_ENABLED` | `notes.enabled` | bool | `false` | Master switch for the notes module (`Core::notes_enabled()`): private Markdown notes with the fields of a tarassov.me blog post, linked to a project, course or task. Routes stay registered, handlers 404 while off. Every confirmed user has it for their own data. |
| `PRACTICE_ENABLED` | `practice.enabled` | bool | `false` | Master switch for the practice module (`Core::practice_enabled()`): the freelance practice's clients, deals with stages, incomes and expenses, and a month view with totals per currency. Routes stay registered, handlers 404 while off. Every confirmed user has it for their own data. |
| `MEDICAL_ENABLED` | `medical.enabled` | bool | `false` | Master switch for the medical module (`Core::medical_enabled()`): the family medical archive (people, doctors and clinics, visits, records, medications) under `/api/v1/medical`, and the files of its records under `/api/v1/files`. Routes stay registered, handlers 404 while off. The files need `S3_*` and a key with rights on `<prefix>private/*` (docs/RUNBOOK.md, private files); without them the file routes answer 503 and the rest works. |

## GitHub module

The user's GitHub repositories, their own and their organisations', with
what needs attention (`src/github/`, docs/RUNBOOK.md "GitHub section"). A
user links their account through an OAuth App of the site; the token is
sealed server-side and the worker job `github_sync` keeps the list fresh.
The switch and the callback URL come from the chart; the three keys below
come from the Secret `life-os-app` in prod, into both the API and the
worker (the worker unseals the tokens and refuses to sync while any of the
three is empty).

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `GITHUB_ENABLED` | `github.enabled` | bool | `false` | Master switch for the github module (`Core::github_enabled()`): the caller's GitHub repositories under `/api/v1/github`, synced by the worker job `github_sync` every six hours and on demand, with what needs attention per repository. Routes stay registered, handlers 404 while off. Linking needs the three keys below; without them `GET /api/v1/github` answers `configured: false` and Connect answers 404 `github_not_configured`. |
| `GITHUB_CLIENT_ID` | `github.client_id` | string | empty | The Client ID of the site's GitHub OAuth App (registered by the owner, docs/RUNBOOK.md "Register the OAuth App"). Sent to GitHub when the browser is redirected to the consent page and at the code exchange. |
| `GITHUB_CLIENT_SECRET` | `github.client_secret` | string | empty | The app's client secret, shown once by GitHub. Used when a link is made (the code exchange) and undone (the revoke call at GitHub), never by the sync, so a rotation has no gap for the users. |
| `GITHUB_REDIRECT_URL` | `github.redirect_url` | string | `https://life-os.tarassov.me/api/v1/github/oauth/callback` | Where GitHub sends the browser back with the code. Must equal the app's Authorization callback URL character for character, or the consent fails with `redirect_uri_mismatch`. The path is public (`api.public_paths`): the one-time state names the user, who must be the one signed in. The chart sets it from `github.redirectUrl`. |
| `GITHUB_TOKEN_KEY` | `github.token_key` | string | empty | 32 random bytes, base64url without padding (`openssl rand -base64 32 \| tr '+/' '-_' \| tr -d '='`), that seal the users' GitHub tokens in `github_links` (platform/utils/Seal.hpp). A key of its own, not `CALENDAR_TOKEN_KEY` or `MI_FITNESS_TOKEN_KEY`. No re-keying path: a new key drops every link and each user connects again (docs/RUNBOOK.md "Rotation"). |

## Now module

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `NOW_ENABLED` | `now.enabled` | bool | `false` | Master switch for the now module (`Core::now_enabled()`): `GET /api/v1/today` (the day's digest for the Now screen), the focus of the day, and the wallpaper library. Routes stay registered, handlers 404 while off. |
| `ANI_VOICE_API_KEY` | `now.ani_voice.api_key` | string | empty | OpenAI API key for talking with Ani on Now: `POST /api/v1/now/voice-session` mints a short-lived Realtime client secret with it (30 per user and hour); the key itself never reaches the browser. Empty: the route answers 503 `not_configured`. In prod it comes from the Secret `life-os-ani-voice`. |
| `ANI_VOICE_MODEL` | `now.ani_voice.model` | string | `gpt-realtime-mini` | The Realtime model of those sessions. |
| `ANI_VOICE_TTS_MODEL` | `now.ani_voice.tts_model` | string | `gpt-4o-mini-tts` | The text-to-speech model that reads the replies of Ani's agent aloud (`GET /api/v1/ani/turns/{id}/speech`), in `ANI_VOICE_VOICE`. |
| `ANI_VOICE_VOICE` | `now.ani_voice.voice` | string | `marin` | Ani's voice in those sessions (a Realtime voice name). |

## Ani agent

Ani's agent on Now: an OpenClaw pod per user in its own namespace, started by
the worker when the user wakes it and stopped on logout, after the idle limit
or the age limit; its state is saved to S3 (`<prefix>private/<owner>/ani/`)
when it stops and restored when it starts. The worker alone talks to the
Kubernetes API (its service account, see the worker chart's `aniAgents`) and
serves the pods' model proxy on its health port (`POST
/ani/llm/v1/chat/completions`); the API only changes the state and queues the
jobs. In prod the knobs come from the Secret `life-os-ani-agent`: the ani
worker takes it whole, the API key by key (`aniAgentSecret` of the API
chart) without `ANI_AGENT_UPSTREAM_KEY` and `ANI_AGENT_PROXY_URL`.

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `ANI_AGENT_ENABLED` | `ani.agent.enabled` | bool | `false` | Master switch. Off: `/api/v1/ani/agent*` answer 404, no reconcile tick, no proxy route. |
| `ANI_AGENT_IMAGE` | `ani.agent.image` | string | `ghcr.io/openclaw/openclaw:2026.10.7-slim` | The OpenClaw image of the pods (arm64 and amd64). |
| `ANI_AGENT_KEEPER_IMAGE` | `ani.agent.keeper_image` | string | `curlimages/curl:8.17.0` | The image of the restore init container and the keeper sidecar (sh, tar, curl). |
| `ANI_AGENT_NAMESPACE` | `ani.agent.namespace` | string | `life-os-agents` | Where the pods and their Secrets live; the worker's Role is bound there. |
| `ANI_AGENT_NODE_LABEL` | `ani.agent.node_label` | string | `node-role.kubernetes.io/worker` | A node label key the pods require (node affinity, `Exists`), so they stay off the control-plane nodes. Empty: any node. |
| `ANI_AGENT_MAX_RUNNING` | `ani.agent.max_running` | int | `8` | Agents not stopped at once, across users; a wake past it answers 503 `busy`. |
| `ANI_AGENT_IDLE_MINUTES` | `ani.agent.idle_minutes` | int | `20` | A running agent with no wake and no model call this long is stopped. |
| `ANI_AGENT_MAX_HOURS` | `ani.agent.max_hours` | int | `12` | A run is stopped this long after its start, busy or not (its presigned snapshot URL lives one hour more). |
| `ANI_AGENT_MODEL` | `ani.agent.model` | string | `gpt-6-luna` | The upstream model every proxied call is pinned to. |
| `ANI_AGENT_UPSTREAM_URL` | `ani.agent.upstream_url` | string | `https://api.openai.com/v1` | An OpenAI-compatible base URL the proxy forwards to (`/chat/completions`). |
| `ANI_AGENT_UPSTREAM_KEY` | `ani.agent.upstream_key` | string | empty | The upstream's key. Only the ani worker has it (the API pod does not get it); the pods get a per-run proxy token. Empty in the worker: no pod is started and the proxy route is not served. |
| `ANI_AGENT_PROXY_URL` | `ani.agent.proxy_url` | string | empty | The proxy as the pods reach it, ending in `/v1`, e.g. `http://life-os-ani-worker.life-os.svc.cluster.local:9091/ani/llm/v1` in prod. Worker only, like the key; empty in the worker: no pod is started. |
| `ANI_AGENT_API_URL` | `ani.agent.api_url` | string | empty | The site's API as the worker reaches it, e.g. `http://life-os-cpp.life-os.svc.cluster.local:8080`: the agent's tools read the user's data there with a five-minute token of the user. Empty: the agent chats without tools. |
| `ANI_AGENT_MONTHLY_TOKENS` | `ani.agent.monthly_tokens` | int | `20000000` | Prompt plus completion tokens per user and calendar month (UTC); past it the proxy answers 429 `insufficient_quota`. |
| `ANI_TELEGRAM_URL` | `ani.telegram.url` | string | `https://tg.tarassov.me` | The owner's telegram-rest-gateway (REST), which Ani's Telegram tools and the minutely poll call (src/telegram/). |
| `ANI_TELEGRAM_TOKEN` | `ani.telegram.token` | string | empty | The gateway client token of the owner's account (`<accountId>.<secret>`, scopes read and write), kept in the Secret `life-os-ani-agent`; Life OS never hands it to the agent. Empty: Telegram is off everywhere. |
| `GOOGLE_CALENDAR_CLIENT_ID` | `calendar.google.client_id` | string | empty | The Google OAuth Web client of the site (Secret `life-os-app`). Empty: Google Calendar is off. |
| `GOOGLE_CALENDAR_CLIENT_SECRET` | `calendar.google.client_secret` | string | empty | Its secret (Secret `life-os-app`). |
| `GOOGLE_CALENDAR_REDIRECT_URL` | `calendar.google.redirect_url` | string | `https://life-os.tarassov.me/api/v1/calendar/oauth/callback` | Where Google's consent comes back; must match the client's authorized redirect exactly. |
| `CALENDAR_TOKEN_KEY` | `calendar.google.token_key` | string | empty | 32 random bytes, base64url without padding, that seal the users' refresh tokens (platform/utils/Seal.hpp), in the Secret `life-os-app`; the API and the ani worker (Ani's calendar tools) read it. Changing it disconnects every calendar (docs/RUNBOOK.md, Rotate a secret). |

## Storage (S3)

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `S3_ENDPOINT` | `storage.s3.endpoint` | string | `""` | Origin of the S3-compatible store, e.g. `https://storage.example.com`, no trailing slash. Setup in `docs/wallpapers.md` |
| `S3_REGION` | `storage.s3.region` | string | `""` | Region used in the SigV4 signature |
| `S3_BUCKET` | `storage.s3.bucket` | string | `""` | Bucket of the wallpapers. Empty: the wallpaper routes answer 503 `storage_not_configured` and the app paints a gradient |
| `S3_PREFIX` | `storage.s3.prefix` | string | `life-os/` | Key prefix; objects go to `<prefix>wallpapers/<id>/` |
| `S3_ACCESS_KEY_ID` | `storage.s3.access_key_id` | string | `""` | Access key with write and delete on the prefix. Prod: a Secret (`storage.s3.credentialsSecret` in the chart). Never log or commit |
| `S3_SECRET_ACCESS_KEY` | `storage.s3.secret_access_key` | string | `""` | Its secret. Never log or commit |
| `S3_PUBLIC_BASE_URL` | `storage.s3.public_base_url` | string | `""` | Origin the browser reads objects from (public bucket or CDN); a wallpaper's URL is this plus the object key. Empty: 503 as above |
| `S3_PATH_STYLE` | `storage.s3.path_style` | bool | `true` | `true`: `endpoint/bucket/key` (MinIO and most S3-compatible stores); `false`: `bucket.endpoint-host/key` |

## Mail (SMTP)

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `MAIL_ENABLED` | `mail.enabled` | bool | `false` | Off → links are logged at INFO instead of sent |
| `MAIL_VIA_JOBS` | `mail.via_jobs` | bool | `true` | Route account emails through the `account_email` job queue when Jobs is enabled (worker must subscribe to that type); falls back to inline send when Jobs is off or enqueue fails |
| `MAIL_SMTP_HOST` | `mail.smtp_host` | string | `localhost` | `config.json` sets `${MAIL_SMTP_HOST:-mailpit}` so the compose stack hits the Mailpit sidecar |
| `MAIL_SMTP_PORT` | `mail.smtp_port` | int | `1025` | |
| `MAIL_SMTP_USERNAME` | `mail.smtp_username` | string | — | Empty → anonymous |
| `MAIL_SMTP_PASSWORD` | `mail.smtp_password` | string | — | |
| `MAIL_SMTP_USE_TLS` | `mail.smtp_use_tls` | bool | `false` | STARTTLS; implicit TLS on port 465 |
| `MAIL_FROM` | `mail.from` | string | `noreply@example.com` | |
| `MAIL_FROM_NAME` | `mail.from_name` | string | `App` | |
| `MAIL_SUBJECT_PREFIX` | `mail.subject_prefix` | string | `[App] ` | Note the trailing space. If the prefix doesn't end in a space, one is inserted between prefix and subject automatically |
| `MAIL_TEMPLATES_DIR` | `mail.templates_dir` | string | `templates/email` | Relative to the working directory |
| `MAIL_TIMEOUT_SEC` | `mail.timeout_sec` | int | `30` | |

## Worker (second binary, `life_os_cpp_worker`)

| Env | JSON key | Type | Default | Notes |
|---|---|---|---|---|
| `WORKER_ID` | `worker.id` | string | `worker-1` | Names the Redis processing list of this instance. Helm: the pod name (`metadata.name`) unless `worker.id` is set, so replicas never share a list |
| `WORKER_TYPES` | `worker.types` | csv | all registered handler types | Queues the worker pulls from. Unset → every type with a registered handler. The fourteen handlers this binary registers besides Ani's agent: `account_email`, `email.send`, `webhook.deliver`, `fitness_sync`, `leetcode_sync`, `github_sync`, `food_parse`, `money_parse`, `money_rates`, `money_advisor`, `tasks_parse`, `unified_parse`, `now_media_sweep`, `files_sweep`; the agent's nine (`ani_agent_start`, `ani_agent_stop`, `ani_agents_reconcile`, `ani_turn`, `ani_action`, `ani_hook_event`, `ani_inbox_purge`, `ani_reminders_due`, `telegram_poll`) run in the ani worker (`deploy/values-ani-worker-prod.yaml`, checked by `scripts/check-helm-render.sh`). Production sets the list in both worker charts' `worker.types`. When you DO set it, a type left out piles up undrained: the compose stack lists the fourteen, `config.json` ships `default` (no handler of that name; the startup guard warns). |
| `WORKER_STRICT_TYPES` | `worker.strict_types` | bool | `false` | A `WORKER_TYPES` entry without a registered handler logs a warning; `true` upgrades it to a refusal to start |
| `WORKER_CONCURRENCY` | `worker.concurrency` | int | `2` | |
| `WORKER_PRIORITY_TYPES` | `worker.priority_types` | csv | empty | Types that also get one worker thread of their own (`<WORKER_ID>-p`) beside the `WORKER_CONCURRENCY` shared ones, so a job a user waits for on screen never waits behind a long job of another type. Prod's main worker sets `food_parse,money_parse,tasks_parse,unified_parse` (its single shared thread also runs `fitness_sync`, up to 30 minutes per data type). |
| `WORKER_HEALTH_PORT` | `worker.health_port` | int | `9091` | |
| `WORKER_BRPOP_TIMEOUT` | `worker.brpop_timeout` | int | `5` | |

## Conventions

- `csv`: comma-separated values (whitespace around commas is trimmed). Empty components dropped.
- `bool`: truthy values are exactly `true`, `1`, `yes` (`Utils::Strings::flag_true`);
  anything else is false. The same rule applies to standalone env flags like
  `RUN_MIGRATIONS_ONLY` and `DATABASE_REQUIRE_SECURE_PASSWORD`.
- `enum`: invalid values fall back to the default, never throw.
- Passwords and secrets must never be committed to `config/*.json` — use `${VAR}`
  placeholders so the checked-in file stays safe.
- Config files live under `/app/config` in the Docker image; mount a volume or
  set `CONFIG_FILE` to point at something else.

## Local override pattern

```bash
# config/local.json (gitignored)
{
  "server": { "port": 8081 },
  "auth":   { "mode": "jwt" }
}

CONFIG_FILE=config/local.json ./life_os_cpp
```
