/**
 * @file test_mi_account_repository.cpp
 * @brief mi_accounts: one Xiaomi account per user, sealed token, link status,
 *        unlink with and without the account's data.
 */

#include <string>

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "modules/health/metrics/data/MiAccountRepository.hpp"
#include "modules/health/metrics/xiaomi/Errors.hpp"
#include "platform/database/Database.hpp"
#include "test_helpers.hpp"

namespace {

constexpr const char* kTestKeyB64 = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=";
constexpr const char* kOtherKeyB64 = "AQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAQE=";
constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa";
constexpr const char* kBoris = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbbb";

class MiAccountRepositoryTest : public TestHelpers::CoreBackedTest {
protected:
    std::string config_file_name() const override { return "mi_account_repository_test_config.json"; }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Database::get().execute_write([](auto& txn) {
            txn.exec("TRUNCATE TABLE health.mi_accounts, health.sync_runs, health.sync_state");
            txn.exec("TRUNCATE TABLE health.source CASCADE");
            txn.exec("TRUNCATE TABLE health.raw_record");
            txn.exec("TRUNCATE TABLE health.workout_sessions CASCADE");
            for (const char* id : {kAnna, kBoris}) {
                txn.exec_params(
                    "INSERT INTO users (id, email, confirmed, role_id) "
                    "VALUES ($1::uuid, $2, TRUE, (SELECT id FROM roles ORDER BY id LIMIT 1)) "
                    "ON CONFLICT DO NOTHING",
                    std::string(id),
                    std::string(id) + "@example.test");
            }
            return true;
        });
    }

    static Xiaomi::Credentials creds(const std::string& xiaomi_id, char fill = 'S') {
        return {xiaomi_id, std::string(347, fill), "cn"};
    }

    /// The link's current fence (what a fresh load would hold).
    static std::string fence(const char* owner) {
        return Repositories::MiAccountRepository("").rotated_at(owner).value_or("");
    }

    static long count(const std::string& sql) {
        return Database::get().execute_read([&](auto& txn) { return txn.exec(sql)[0][0].template as<long>(); });
    }

    static void exec(const std::string& sql) {
        Database::get().execute_write([&](auto& txn) {
            txn.exec(sql);
            return true;
        });
    }
};

}  // namespace

TEST_F(MiAccountRepositoryTest, EmptyMeansNoLink) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    EXPECT_FALSE(repo.load(kAnna).has_value());
    EXPECT_FALSE(repo.xiaomi_id_of(kAnna).has_value());
    EXPECT_TRUE(repo.list_syncable().empty());
    EXPECT_FALSE(repo.status(kAnna).has_value());
    EXPECT_FALSE(repo.region_of(kAnna).has_value());
    EXPECT_FALSE(repo.unlink(kAnna, true));
}

TEST_F(MiAccountRepositoryTest, LinkRoundTripsAndSealsTheToken) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);

    const auto loaded = repo.load(kAnna);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->user_id, "1111111111");
    EXPECT_EQ(loaded->pass_token, std::string(347, 'S'));
    EXPECT_EQ(loaded->region, "cn");
    EXPECT_FALSE(repo.load(kBoris).has_value());

    EXPECT_EQ(repo.xiaomi_id_of(kAnna).value_or(""), "1111111111");

    const std::string stored = Database::get().execute_read([](auto& txn) {
        return txn.exec("SELECT pass_token_sealed FROM health.mi_accounts")[0][0].template as<std::string>();
    });
    EXPECT_EQ(stored.find(std::string(20, 'S')), std::string::npos);

    const auto status = repo.status(kAnna);
    ASSERT_TRUE(status.has_value());
    EXPECT_EQ((*status)["status"], "ok");
    EXPECT_EQ((*status)["region_detected"], true);
    EXPECT_FALSE((*status)["last_ok_at"].is_null());
    EXPECT_TRUE((*status)["last_sync"].is_null());
}

TEST_F(MiAccountRepositoryTest, WrongKeyFailsLoudlyOnLoad) {
    Repositories::MiAccountRepository(kTestKeyB64).link(kAnna, creds("1111111111"), true);
    Repositories::MiAccountRepository reader(kOtherKeyB64);
    EXPECT_THROW(reader.load(kAnna), Xiaomi::MiFitnessAuthError);
}

TEST_F(MiAccountRepositoryTest, SecondUserCannotLinkTheSameXiaomiAccount) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    EXPECT_THROW(repo.link(kBoris, creds("1111111111"), true), Repositories::AccountLinkedElsewhere);
    EXPECT_FALSE(repo.load(kBoris).has_value());
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.mi_accounts"), 1);
}

TEST_F(MiAccountRepositoryTest, RelinkOfAnotherXiaomiAccountIsRefused) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    EXPECT_THROW(repo.link(kAnna, creds("2222222222"), true), Repositories::DifferentAccount);
    EXPECT_EQ(repo.load(kAnna)->user_id, "1111111111");
}

TEST_F(MiAccountRepositoryTest, RelinkOfTheSameAccountReplacesTheTokenAndClearsReauth) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    repo.mark_reauth_required(kAnna, "upstream_auth", fence(kAnna));
    EXPECT_EQ((*repo.status(kAnna))["status"], "reauth_required");
    EXPECT_EQ((*repo.status(kAnna))["last_error"], "upstream_auth");

    repo.link(kAnna, creds("1111111111", 'T'), false);
    EXPECT_EQ(repo.load(kAnna)->pass_token, std::string(347, 'T'));
    const auto status = *repo.status(kAnna);
    EXPECT_EQ(status["status"], "ok");
    EXPECT_TRUE(status["last_error"].is_null());
    EXPECT_EQ(status["region_detected"], false);
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.mi_accounts"), 1);
}

TEST_F(MiAccountRepositoryTest, StoreRotatedKeepsStatusAndOwner) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    repo.link(kBoris, creds("2222222222"), true);
    repo.mark_reauth_required(kAnna, "upstream_auth", fence(kAnna));

    std::string held = fence(kAnna);
    EXPECT_TRUE(repo.store_rotated(kAnna, creds("1111111111", 'R'), held));
    EXPECT_EQ(held, fence(kAnna)) << "the holder's fence follows its own rotation";
    EXPECT_EQ(repo.load(kAnna)->pass_token, std::string(347, 'R'));
    EXPECT_EQ((*repo.status(kAnna))["status"], "reauth_required");
    EXPECT_EQ(repo.load(kBoris)->pass_token, std::string(347, 'S'));

    // A rotation that arrives after the link was removed does not bring it back.
    ASSERT_TRUE(repo.unlink(kAnna, false));
    EXPECT_FALSE(repo.store_rotated(kAnna, creds("1111111111", 'Z'), held));
    EXPECT_FALSE(repo.load(kAnna).has_value());
}

TEST_F(MiAccountRepositoryTest, ALoginThatStartedBeforeARelinkCannotUndoIt) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111", 'S'), true);
    // A sync loads the token, then the user links the account again with a fresh token.
    const auto loaded = repo.load_fenced(kAnna);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->credentials.pass_token, std::string(347, 'S'));
    std::string stale = loaded->rotated_at;
    repo.link(kAnna, creds("1111111111", 'T'), true);
    ASSERT_NE(fence(kAnna), stale) << "a link moves the fence";

    // The late login's rotation and its refusal belong to the old token.
    EXPECT_FALSE(repo.store_rotated(kAnna, creds("1111111111", 'R'), stale));
    EXPECT_FALSE(repo.mark_reauth_required(kAnna, "upstream_auth", stale));
    EXPECT_EQ(repo.load(kAnna)->pass_token, std::string(347, 'T')) << "the fresh link keeps its token";
    EXPECT_EQ((*repo.status(kAnna))["status"], "ok");
    EXPECT_EQ(stale, loaded->rotated_at) << "a refused write leaves the fence as it was";

    // A holder of the current fence still records a refusal.
    EXPECT_TRUE(repo.mark_reauth_required(kAnna, "upstream_auth", fence(kAnna)));
    EXPECT_EQ((*repo.status(kAnna))["status"], "reauth_required");
    EXPECT_FALSE(repo.mark_reauth_required(kAnna, "upstream_auth", "")) << "no fence, no write";
}

TEST_F(MiAccountRepositoryTest, MarkOkClearsTheError) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    repo.mark_reauth_required(kAnna, "upstream_auth", fence(kAnna));
    repo.mark_ok(kAnna);
    EXPECT_EQ((*repo.status(kAnna))["status"], "ok");
    EXPECT_TRUE((*repo.status(kAnna))["last_error"].is_null());
}

TEST_F(MiAccountRepositoryTest, RegionIsSetOnlyToAKnownCandidate) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), false);
    EXPECT_TRUE(repo.set_region(kAnna, "sg", true));
    EXPECT_EQ(repo.region_of(kAnna).value_or(""), "sg");
    EXPECT_EQ((*repo.status(kAnna))["region_detected"], true);
    EXPECT_THROW(repo.set_region(kAnna, "evil.example", true), Xiaomi::MiFitnessAuthError);
    EXPECT_FALSE(repo.set_region(kBoris, "sg", true));
}

TEST_F(MiAccountRepositoryTest, StatusShowsTheLastFinishedSyncOfTheAccount) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    exec(
        "INSERT INTO health.sync_runs (status, finished_at, xiaomi_user_id) VALUES "
        "('succeeded', now() - interval '2 hours', '1111111111'), "
        "('failed', now() - interval '1 hour', '1111111111'), "
        "('running', NULL, '1111111111'), "
        "('succeeded', now(), '2222222222')");
    const auto status = *repo.status(kAnna);
    ASSERT_FALSE(status["last_sync"].is_null());
    EXPECT_EQ(status["last_sync"]["status"], "failed");
}

TEST_F(MiAccountRepositoryTest, UnlinkKeepsDataByDefault) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    exec(
        "INSERT INTO health.heart_rate_samples (user_id, timestamp, bpm, sample_type) VALUES ('1111111111', now(), 60, "
        "'passive')");

    EXPECT_TRUE(repo.unlink(kAnna, false));
    EXPECT_FALSE(repo.load(kAnna).has_value());
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.heart_rate_samples"), 1);
}

TEST_F(MiAccountRepositoryTest, UnlinkWithDataRemovesOnlyThisAccountsRows) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    repo.link(kBoris, creds("2222222222"), true);
    exec(
        "INSERT INTO health.heart_rate_samples (user_id, timestamp, bpm, sample_type) VALUES "
        "('1111111111', now(), 60, 'passive'), ('2222222222', now(), 70, 'passive')");
    exec("INSERT INTO health.body_measurements (user_id, timestamp, weight_kg) VALUES ('1111111111', now(), 80)");
    exec(
        "INSERT INTO health.sync_runs (status, finished_at, xiaomi_user_id) VALUES "
        "('succeeded', now(), '1111111111'), ('succeeded', now(), '2222222222')");
    exec(std::string("INSERT INTO health.workout_sessions (owner_id, started_at, finished_at, health_status, hr_avg, "
                     "hr_samples) VALUES ('") +
         kAnna + "', now() - interval '1 hour', now(), 'matched', 120, 6), ('" + kBoris +
         "', now() - interval '1 hour', now(), 'matched', 130, 6)");

    EXPECT_TRUE(repo.unlink(kAnna, true));

    EXPECT_EQ(count("SELECT COUNT(*) FROM health.heart_rate_samples WHERE user_id = '1111111111'"), 0);
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.heart_rate_samples WHERE user_id = '2222222222'"), 1);
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.body_measurements"), 0);
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.sync_runs"), 1);
    EXPECT_EQ(count(std::string("SELECT COUNT(*) FROM health.workout_sessions WHERE owner_id = '") + kAnna +
                    "' AND health_status = 'pending' AND hr_avg IS NULL AND hr_samples = 0"),
              1);
    EXPECT_EQ(count(std::string("SELECT COUNT(*) FROM health.workout_sessions WHERE owner_id = '") + kBoris +
                    "' AND health_status = 'matched' AND hr_avg = 130"),
              1);
    EXPECT_TRUE(repo.load(kBoris).has_value());
}

TEST_F(MiAccountRepositoryTest, RejectsHeaderInjectionAndUnknownRegion) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    EXPECT_THROW(repo.link(kAnna, {"123\r\nX-Evil: 1", std::string(347, 'S'), "cn"}, true), Xiaomi::MiFitnessAuthError);
    EXPECT_THROW(repo.link(kAnna, {"1111111111", std::string(347, 'S'), "evil.example"}, true),
                 Xiaomi::MiFitnessAuthError);
    EXPECT_THROW(repo.link(kAnna, {"1111111111", "bad token;", "cn"}, true), Xiaomi::MiFitnessAuthError);
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.mi_accounts"), 0);
}

TEST_F(MiAccountRepositoryTest, XiaomiIdIsReadWithoutTheKey) {
    Repositories::MiAccountRepository(kTestKeyB64).link(kAnna, creds("1111111111"), true);
    // Reads filter by the id on every request; they must not need the sealing key.
    Repositories::MiAccountRepository keyless("");
    EXPECT_EQ(keyless.xiaomi_id_of(kAnna).value_or(""), "1111111111");
    EXPECT_FALSE(keyless.xiaomi_id_of(kBoris).has_value());
}

TEST_F(MiAccountRepositoryTest, OnlyAccountsWithAnAcceptedTokenAreSynced) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    repo.link(kBoris, creds("2222222222"), true);
    repo.set_region(kBoris, "sg", true);
    ASSERT_EQ(repo.list_syncable().size(), 2u);

    repo.mark_reauth_required(kAnna, "upstream_auth", fence(kAnna));
    const auto syncable = repo.list_syncable();
    ASSERT_EQ(syncable.size(), 1u);
    EXPECT_EQ(syncable[0].owner_id, kBoris);
    EXPECT_EQ(syncable[0].xiaomi_user_id, "2222222222");
    EXPECT_EQ(syncable[0].region, "sg");
}

// The history of an earlier account stays in one piece with the new one, and
// goes with it when the user deletes their data.
TEST_F(MiAccountRepositoryTest, RelinkToAnotherAccountKeepsTheHistory) {
    Repositories::MiAccountRepository repo(kTestKeyB64);
    repo.link(kAnna, creds("1111111111"), true);
    exec(
        "INSERT INTO health.heart_rate_samples (user_id, timestamp, bpm, sample_type) VALUES "
        "('1111111111', now(), 60, 'passive')");
    EXPECT_TRUE(repo.unlink(kAnna, false));
    repo.link(kAnna, creds("3333333333"), true);
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.heart_rate_samples WHERE user_id = '3333333333'"), 1);

    EXPECT_TRUE(repo.unlink(kAnna, true));
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.sample"), 0);
    EXPECT_EQ(count("SELECT COUNT(*) FROM health.source"), 0);
}
