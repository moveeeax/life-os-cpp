#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <gtest/gtest.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <nlohmann/json.hpp>

#include "app/Modules.hpp"
#include "app/Runtime.hpp"
#include "core/shared/module/Registry.hpp"
#include "core/shared/users/model/Role.hpp"
#include "e2e/openapi_check.hpp"
#include "platform/cache/Cache.hpp"
#include "platform/database/Database.hpp"
#include "platform/database/Migrations.hpp"
#include "platform/jobs/Jobs.hpp"
#include "platform/observability/Observability.hpp"
#include "platform/security/Auth.hpp"
#include "platform/utils/Config.hpp"
#include "platform/utils/Retry.hpp"
#include "platform/utils/Tasks.hpp"

// Core::initialize registers the modules; a suite that opens the database alone still needs
// their owned tables and switches, so the list is there from the start of the binary.
inline const bool kModulesRegistered = (Account::registered_modules() = Core::modules(), true);

namespace TestHelpers {

// Test key prefix for Redis isolation
inline const std::string TEST_KEY_PREFIX = "test:";

inline std::string test_key(const std::string& name) {
    return TEST_KEY_PREFIX + name;
}

// Read infrastructure hostnames from env vars (for Docker network)
inline std::string pg_host() {
    const char* h = std::getenv("TEST_PG_HOST");
    return h ? h : "localhost";
}

inline std::string redis_host() {
    const char* h = std::getenv("TEST_REDIS_HOST");
    return h ? h : "127.0.0.1";
}

inline int pg_port() {
    const char* p = std::getenv("TEST_PG_PORT");
    return p ? std::atoi(p) : 5432;
}

inline int redis_port() {
    const char* p = std::getenv("TEST_REDIS_PORT");
    return p ? std::atoi(p) : 6379;
}

inline std::string pg_conn_string() {
    return "postgresql://postgres:postgres@" + pg_host() + ":" + std::to_string(pg_port()) + "/appdb";
}

inline std::string redis_url() {
    return "tcp://" + redis_host() + ":" + std::to_string(redis_port());
}

/// JWT secret minimal_config() bakes in. >= 32 chars (Auth::load_config
/// rejects shorter). Suites that mint real tokens with their own kSecret
/// keep overriding auth.jwt.secret in config_overrides().
inline constexpr const char* kTestJwtSecret = "test-jwt-secret-for-minimal-config-pad-40";

/**
 * @brief Process-wide metrics-port allocator, for the FEW tests that
 *        deliberately bind a real Prometheus exposer (tests/unit/
 *        test_observability.cpp). Every such test must use a fresh port:
 *        rebinding the same one immediately after the previous test's
 *        shutdown races the socket's TIME_WAIT. One counter (instead of
 *        per-fixture statics with magic disjoint bases) can't collide as
 *        suites grow.
 *
 *        Do NOT reach for this in a normal fixture — see minimal_config().
 */
inline int next_metrics_port() {
    static std::atomic<int> port{19100};
    return port.fetch_add(1);
}

/**
 * @brief Minimal config JSON for tests (uses env-aware hosts).
 *
 * `observability.metrics_address` is deliberately EMPTY, which
 * Observability::Metrics::initialize() reads as "build the registry, start
 * no HTTP exposer". This is the single biggest lever on suite runtime:
 *
 *   prometheus-cpp's Exposer is a CivetWeb HTTP server. Its listener thread
 *   parks in poll() with CivetWeb's SOCKET_TIMEOUT_QUANTUM (2000 ms), and
 *   the destructor (`exposer.reset()` in Metrics::shutdown) blocks until
 *   that thread observes the stop flag — i.e. until the current 2 s quantum
 *   expires. Because every Core-backed fixture boots Core (and therefore an
 *   exposer) per test, EVERY service-backed test would pay a flat ~2.01 s
 *   in TearDown, whatever it actually did.
 *
 * Nothing under test scrapes the exposer: /metrics is served ONLY by the
 * exposer itself (no Drogon route), so no test loses coverage. The exposer
 * bind path stays covered directly, on a real port, by
 * tests/unit/test_observability.cpp. src/main.cpp does the same thing for
 * CLI subcommands (`setenv("METRICS_ADDRESS", "")`).
 *
 * `auth.mode` is jwt (with kTestJwtSecret) rather than "none": with mode
 * none every API_REQUIRE_ADMIN / *_PERMISSION guard is a no-op, so RBAC
 * tests pass vacuously. Suites
 * that mint real tokens with their own kSecret keep overriding
 * auth.jwt.secret in config_overrides().
 *
 * `jobs.retry_backoff_base_ms` is 0: the app defaults to a 2 s backoff, and
 * the queue tests pick a failed job again at once. A suite that tests the
 * backoff turns it on itself (set_retry_backoff).
 */
inline std::string minimal_config() {
    return R"({
    "logging": {
        "name": "test",
        "file": "logs/test.log",
        "level": "warn"
    },
    "observability": {
        "metrics_address": "",
        "service_name": "test_service"
    },
    "async": {
        "thread_count": 2
    },
    "auth": {
        "mode": "jwt",
        "jwt": {
            "secret": ")" +
           std::string(kTestJwtSecret) +
           R"("
        }
    },
    "database": {
        "primary": ")" +
           pg_conn_string() + R"(",
        "pool_size": 2
    },
    "cache": {
        "url": ")" +
           redis_url() + R"(",
        "pool_size": 2,
        "use_sentinel": false
    },
    "jobs": {
        "retry_backoff_base_ms": 0
    }
})";
}

/**
 * @brief RAII env-var override: sets on construction, restores the previous
 *        value (or unsets) on destruction — exception-safe, unlike raw
 *        setenv/unsetenv pairs scattered through test bodies.
 */
class ScopedEnv {
public:
    ScopedEnv(std::string name, const std::string& value) : name_(std::move(name)) {
        save_();
        ::setenv(name_.c_str(), value.c_str(), /*overwrite=*/1);
    }

    /// Unset variant: removes the variable for the scope's lifetime.
    explicit ScopedEnv(std::string name) : name_(std::move(name)) {
        save_();
        ::unsetenv(name_.c_str());
    }
    ~ScopedEnv() {
        if (had_previous_)
            ::setenv(name_.c_str(), previous_.c_str(), 1);
        else
            ::unsetenv(name_.c_str());
    }
    ScopedEnv(const ScopedEnv&) = delete;
    ScopedEnv& operator=(const ScopedEnv&) = delete;

private:
    void save_() {
        const char* prev = std::getenv(name_.c_str());
        if (prev) {
            had_previous_ = true;
            previous_ = prev;
        }
    }

    std::string name_;
    std::string previous_;
    bool had_previous_ = false;
};

// Counter for unique logger names after reset
inline int reset_counter_ = 0;

/**
 * @brief Re-install a default spdlog logger. Needed after anything calls
 *        spdlog::shutdown() (Observability teardown) — subsequent
 *        spdlog::info() would otherwise touch a dead default logger.
 */
inline void restore_default_spdlog() {
    try {
        auto fallback = spdlog::stdout_color_mt("fallback_" + std::to_string(reset_counter_++));
        fallback->set_level(spdlog::level::warn);
        spdlog::set_default_logger(fallback);
    } catch (...) {}
}

// Force-teardown all singletons in reverse init order.
// Each module's shutdown() is a no-op when the global is already null, so we
// call them unconditionally — the is_initialized() guards miss the case where
// a previous test left a non-null global with initialized=false (e.g. after
// a partial Core::initialize() that threw).
inline void reset_all_globals() {
    try {
        Core::shutdown();
    } catch (...) {}
    // Clear the graceful-shutdown latch — otherwise a test that called
    // Core::begin_shutdown() leaves every later /ready returning 503.
    Core::shutting_down_flag.store(false);
    try {
        Jobs::shutdown();
    } catch (...) {}
    try {
        Tasks::shutdown();
    } catch (...) {}
    try {
        Cache::shutdown();
    } catch (...) {}
    try {
        Migrations::shutdown();
    } catch (...) {}
    try {
        Database::shutdown();
    } catch (...) {}
    // Unbind Retry's metric sink BEFORE Observability::shutdown so any
    // subsequent retry event doesn't deref the freed Prometheus family.
    try {
        Retry::reset_metrics();
    } catch (...) {}
    try {
        Database::reset_query_metrics();
    } catch (...) {}
    try {
        Observability::shutdown();
    } catch (...) {}
    try {
        Config::shutdown();
    } catch (...) {}

    // Restore a default spdlog logger so subsequent code using spdlog::info() etc.
    // doesn't segfault after Observability::shutdown() called spdlog::shutdown()
    restore_default_spdlog();
}

// Infrastructure connectivity checks
inline bool is_postgres_available() {
    try {
        pqxx::connection conn(pg_conn_string());
        pqxx::nontransaction ntxn(conn);
        ntxn.exec("SELECT 1");
        return true;
    } catch (...) {
        return false;
    }
}

inline bool is_redis_available() {
    try {
        sw::redis::ConnectionOptions opts;
        opts.host = redis_host();
        opts.port = redis_port();
        opts.socket_timeout = std::chrono::milliseconds(500);
        sw::redis::Redis redis(opts);
        redis.ping();
        return true;
    } catch (...) {
        return false;
    }
}

/// Whether CI_REQUIRE_INFRA asks for the Postgres/Redis sidecars: set to
/// anything but "", "0" or "false".
inline bool infra_required() {
    const char* v = std::getenv("CI_REQUIRE_INFRA");
    if (v == nullptr) {
        return false;
    }
    const std::string s(v);
    return !s.empty() && s != "0" && s != "false";
}

/**
 * @brief The one answer to "the sidecars are not there": skip locally, FAIL
 *        when CI_REQUIRE_INFRA is set. In CI a skip is a trap — a mis-wired
 *        integration job (no Postgres/Redis service) would SKIP every suite
 *        and report all-green. Call it from SetUp or a test body and return
 *        right after (`return skip_or_fail_without_infra(...)`): both
 *        outcomes only end this helper, not its caller.
 */
inline void skip_or_fail_without_infra(const std::string& what) {
    if (infra_required()) {
        FAIL() << "CI_REQUIRE_INFRA is set but " << what
               << " is unavailable. This suite would have SKIPPED — failing instead so a mis-configured "
                  "integration job can't report all-green.";
    }
    GTEST_SKIP() << what << " not available";
}

// Temp config file helpers. Pass a distinct filename when suites may run
// interleaved in the same process/working dir.
inline std::string create_temp_config(const std::string& content, const std::string& path = "test_temp_config.json") {
    std::ofstream file(path);
    file << content;
    file.close();
    return path;
}

inline std::string create_temp_config() {
    return create_temp_config(minimal_config());
}

inline void remove_temp_config(const std::string& path = "test_temp_config.json") {
    if (std::filesystem::exists(path)) {
        std::filesystem::remove(path);
    }
}

// ---------------------------------------------------------------------------
// Shared cleanup helpers — one definition instead of per-suite copies that
// drift (an early copy forgot the jobs:index zsets and leaked into the
// global index).
// ---------------------------------------------------------------------------

/// Wipe the users table between tests. Requires Database to be initialized.
/// CASCADE so tables with an FK to users (api_keys, and any owner-scoped
/// resource added later) are cleared too — plain TRUNCATE errors on a referenced
/// table.
inline void truncate_users() {
    Database::get().execute_write([](auto& txn) {
        txn.exec("TRUNCATE TABLE users CASCADE");
        return 0;
    });
}

/**
 * @brief Wipe ALL app data between tests, in one write transaction — the ONE
 *        place that knows the cleanup order. Fixtures that used to hand-roll
 *        multi-table TRUNCATE/DELETE sequences call this instead, so a new
 *        FK-ordered table only ever needs to be added here once.
 *
 *        Order matters twice:
 *        - `TRUNCATE users CASCADE` runs FIRST: api_keys (and any owner-scoped
 *          table) go with it via ON DELETE CASCADE, and users must be gone
 *          before extra roles can be dropped (users.role_id is ON DELETE
 *          RESTRICT).
 *        - `DELETE FROM roles WHERE name NOT IN (...)` keeps migration 001's
 *          two seed roles; the ON CONFLICT re-insert below makes the wipe
 *          self-healing even if a test dropped them outright.
 *        audit_log / used_tokens carry no FKs and ride in one TRUNCATE.
 */
inline void wipe_app_data() {
    Database::get().execute_write([](auto& txn) {
        txn.exec("TRUNCATE TABLE users CASCADE");
        txn.exec("TRUNCATE TABLE audit_log, used_tokens");
        txn.exec("DELETE FROM roles WHERE name NOT IN ('User', 'Administrator')");
        // Mirror migration 001's seed exactly, so a suite can rely on the two
        // roles existing no matter what ran before it.
        txn.exec(
            "INSERT INTO roles (name, permissions, is_default) VALUES"
            " ('User', 1, TRUE), ('Administrator', 255, FALSE)"
            " ON CONFLICT (name) DO NOTHING");
        return 0;
    });
}

/**
 * @brief Drain job state for the given queue types: queued ids, their job
 *        blobs, the per-type queue/DLQ/index keys, and the ids' entries in
 *        the global jobs:index. Requires Cache to be initialized.
 */
inline void drain_jobs(const std::vector<std::string>& types) {
    auto& redis = Cache::get().get_client();
    for (const auto& type : types) {
        std::vector<std::string> ids;
        try {
            redis.lrange(Jobs::queue_key(type), 0, -1, std::back_inserter(ids));
            redis.lrange(Jobs::dlq_key(type), 0, -1, std::back_inserter(ids));
            redis.zrange(Jobs::index_key_for(type), 0, -1, std::back_inserter(ids));
        } catch (...) {}
        for (const auto& id : ids) {
            try {
                redis.del(Jobs::job_key(id));
                redis.zrem(Jobs::index_key(), id);
                redis.srem(Jobs::kDlqAllKey, id);
            } catch (...) {}
        }
        try {
            redis.del(Jobs::queue_key(type));
            redis.del(Jobs::dlq_key(type));
            redis.del(Jobs::index_key_for(type));
        } catch (...) {}
    }
}

// ---------------------------------------------------------------------------
// Request builders — drive controllers via these instead of hand-rolling
// HttpRequest construction in every test (the CONVENTIONS gotchas).
// ---------------------------------------------------------------------------

/// Bare request with the given method.
inline drogon::HttpRequestPtr make_request(drogon::HttpMethod method = drogon::Get) {
    auto req = drogon::HttpRequest::newHttpRequest();
    req->setMethod(method);
    return req;
}

/// JSON-body request (defaults to POST). Sets Content-Type.
inline drogon::HttpRequestPtr make_request(drogon::HttpMethod method, const nlohmann::json& body) {
    auto req = make_request(method);
    req->setBody(body.dump());
    req->addHeader("Content-Type", "application/json");
    return req;
}

inline drogon::HttpRequestPtr post_json(const nlohmann::json& body) {
    return make_request(drogon::Post, body);
}

/// Stamp a principal onto a request, mirroring what the auth middleware
/// does after verifying an access token.
inline drogon::HttpRequestPtr with_principal(drogon::HttpRequestPtr req, const Security::Auth::AuthPrincipal& p) {
    req->attributes()->insert(Security::Auth::kPrincipalAttr, p);
    return req;
}

inline drogon::HttpRequestPtr authed(const Security::Auth::AuthPrincipal& p, drogon::HttpMethod method = drogon::Get) {
    return with_principal(make_request(method), p);
}

inline drogon::HttpRequestPtr authed_json(const Security::Auth::AuthPrincipal& p,
                                          const nlohmann::json& body,
                                          drogon::HttpMethod method = drogon::Post) {
    return with_principal(make_request(method, body), p);
}

/// A signed-in app user (sub = @p id) holding the general permission: the
/// principal the module API suites sign their requests with.
inline Security::Auth::AuthPrincipal user(const std::string& id) {
    Security::Auth::AuthPrincipal p;
    p.subject = id;
    p.raw_claims = nlohmann::json{{"sub", id}, {"permissions", Domain::Permission::kGeneral}};
    return p;
}

/**
 * @brief The one response a handler gives, also when it gives it from another
 *        thread: the fitness routes hand their Xiaomi calls to
 *        Utils::BlockingPool and answer from there. The state is shared, so a
 *        callback that arrives after a timed-out wait touches nothing dead.
 */
class AwaitedResponse {
public:
    std::function<void(const drogon::HttpResponsePtr&)> callback() {
        return [state = state_](const drogon::HttpResponsePtr& r) {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->resp = r;
            state->thread = std::this_thread::get_id();
            state->done = true;
            state->ready.notify_all();
        };
    }

    /// The response, or nullptr when none arrived within @p limit.
    drogon::HttpResponsePtr get(std::chrono::seconds limit = std::chrono::seconds(30)) {
        std::unique_lock<std::mutex> lock(state_->mutex);
        state_->ready.wait_for(lock, limit, [this] { return state_->done; });
        return state_->resp;
    }

    /// The thread that called the callback (valid after get()).
    std::thread::id thread() const {
        std::lock_guard<std::mutex> lock(state_->mutex);
        return state_->thread;
    }

private:
    struct State {
        std::mutex mutex;
        std::condition_variable ready;
        drogon::HttpResponsePtr resp;
        std::thread::id thread;
        bool done = false;
    };
    std::shared_ptr<State> state_ = std::make_shared<State>();
};

/// The JSON body of a handler's response.
inline nlohmann::json body_of(const drogon::HttpResponsePtr& resp) {
    return nlohmann::json::parse(std::string(resp->body()));
}

/**
 * @brief Validate an in-process handler response against the response schema
 *        docs/openapi.yaml declares for (method, spec path template, ACTUAL
 *        status). Same validator the e2e bucket uses over the wire
 *        (tests/e2e/openapi_check.hpp, reads tests/e2e/openapi.gen.json from
 *        the repo root, which is the cwd of every test run); the api bucket
 *        calls controllers directly, so this is the only place the bodies
 *        they return meet the published contract. The spec path is the
 *        template as written in the spec ("/api/v1/admin/jobs/{id}"), not the
 *        Drogon pattern ("/api/v1/admin/jobs/{1}").
 */
inline void expect_matches_schema(const drogon::HttpResponsePtr& resp,
                                  const std::string& method,
                                  const std::string& spec_path) {
    ASSERT_NE(resp, nullptr) << "no response captured for " << method << " " << spec_path;
    OpenApiCheck::expect_matches_schema(
        std::string(resp->body()), method, spec_path, static_cast<int>(resp->statusCode()));
}

/**
 * @brief expect_matches_schema for helpers whose callers assert the status
 *        themselves: validates 2xx bodies, leaves every other status to the
 *        caller's own assertions (error envelopes are asserted field by field
 *        in the suites, and not every provoked 4xx is documented).
 */
inline void expect_2xx_matches_schema(const drogon::HttpResponsePtr& resp,
                                      const std::string& method,
                                      const std::string& spec_path) {
    ASSERT_NE(resp, nullptr) << "no response captured for " << method << " " << spec_path;
    const int status = static_cast<int>(resp->statusCode());
    if (status >= 200 && status < 300)
        expect_matches_schema(resp, method, spec_path);
}

/// The spelling of @p m the spec uses ("GET", "POST", ...), for the fixtures
/// that drive handlers by member pointer and carry the method as a value.
inline const char* method_name(drogon::HttpMethod m) {
    switch (m) {
        case drogon::Post:
            return "POST";
        case drogon::Put:
            return "PUT";
        case drogon::Patch:
            return "PATCH";
        case drogon::Delete:
            return "DELETE";
        case drogon::Head:
            return "HEAD";
        case drogon::Options:
            return "OPTIONS";
        default:
            return "GET";
    }
}

inline void expect_2xx_matches_schema(const drogon::HttpResponsePtr& resp,
                                      drogon::HttpMethod method,
                                      const std::string& spec_path) {
    expect_2xx_matches_schema(resp, std::string(method_name(method)), spec_path);
}

// ---------------------------------------------------------------------------
// Shared fixture base: boots Core from minimal_config() + per-suite overrides,
// skips when Postgres/Redis sidecars are unreachable, and tears everything
// down. Derive and override config_overrides() to flip feature flags.
// ---------------------------------------------------------------------------

class CoreBackedTest : public ::testing::Test {
protected:
    std::string config_path_;

    /// Override to patch the minimal config (e.g. cfg["jobs"]["enabled"] = true).
    virtual void config_overrides(nlohmann::json& /*cfg*/) {}

    /// Override to use a distinct file name when suites run interleaved.
    virtual std::string config_file_name() const { return "core_backed_test_config.json"; }

    /// Override to false for suites that only need Redis (e.g. pure job-queue
    /// tests) — they then run in Redis-only environments too.
    virtual bool requires_postgres() const { return true; }

    /// Hook running right after Core::initialize — e.g. to attach a dedicated
    /// blocking Redis client for BRPOP-based tests.
    virtual void post_init() {}

    void SetUp() override {
        const bool pg_ok = !requires_postgres() || is_postgres_available();
        const bool redis_ok = is_redis_available();
        if (!pg_ok || !redis_ok) {
            return skip_or_fail_without_infra(std::string("Postgres or Redis (postgres_ok=") + (pg_ok ? "1" : "0") +
                                              ", redis_ok=" + (redis_ok ? "1" : "0") + ")");
        }
        // Defensive: if the previous suite died before its TearDown,
        // Core::initialize would throw "already initialized" and cascade the
        // whole suite. reset_all_globals() is idempotent by design.
        reset_all_globals();
        nlohmann::json cfg = nlohmann::json::parse(minimal_config());
        config_overrides(cfg);
        config_path_ = config_file_name();
        std::ofstream(config_path_) << cfg.dump(2);
        Core::initialize(config_path_);
        post_init();
    }

    void TearDown() override {
        reset_all_globals();
        if (!config_path_.empty() && std::filesystem::exists(config_path_))
            std::filesystem::remove(config_path_);
    }
};

}  // namespace TestHelpers
