/**
 * @file test_ani_inbox_more.cpp
 * @brief Ani's inbox beyond lines: a reminder waits until it is due, a hold
 *        keeps everything back, a question is answered once and its
 *        callback goes out once (also when it expires unanswered), and a
 *        callback to a private address is refused at intake.
 */

#include <optional>
#include <string>
#include <variant>

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "ani/data/InboxRepository.hpp"
#include "ani/data/PrefsRepository.hpp"
#include "ani/hook/Hook.hpp"
#include "ani/hook/Intake.hpp"
#include "platform/database/Database.hpp"
#include "platform/jobs/Jobs.hpp"
#include "platform/webhooks/Webhooks.hpp"
#include "test_helpers.hpp"

namespace {

using nlohmann::json;
using Repositories::Agent::InboxRepository;
using Repositories::Agent::PrefsRepository;
namespace Intake = Agent::Intake;

constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaacc";

class AniInboxMore : public TestHelpers::CoreBackedTest {
protected:
    InboxRepository inbox;

    std::string config_file_name() const override { return "ani_inbox_more_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override { cfg["jobs"]["enabled"] = true; }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Database::get().execute_write([](auto& txn) {
            txn.exec("DELETE FROM ani_inbox");
            txn.exec("DELETE FROM ani_prefs");
            return true;
        });
    }

    static Agent::Hook::Item item(const json& body) {
        auto parsed = Agent::Hook::parse(body.dump(), "application/json");
        EXPECT_TRUE(std::holds_alternative<Agent::Hook::Item>(parsed)) << body.dump();
        return std::get<Agent::Hook::Item>(parsed);
    }

    std::string accepted(const json& body) {
        const auto got = Intake::accept(kAnna, item(body), "webhook");
        EXPECT_TRUE(std::holds_alternative<Intake::Accepted>(got))
            << (std::holds_alternative<Intake::Refused>(got) ? std::get<Intake::Refused>(got).code : "");
        return std::holds_alternative<Intake::Accepted>(got) ? std::get<Intake::Accepted>(got).id : "";
    }

    static void sql(const std::string& q, const std::string& id) {
        Database::get().execute_write([&](auto& txn) {
            txn.exec_params(q, id);
            return true;
        });
    }

    static long deliveries() {
        const auto depth = Jobs::get().queue_depth_by_type();
        const auto it = depth.find(Webhooks::kJobType);
        return it == depth.end() ? 0 : it->second;
    }
};

}  // namespace

TEST_F(AniInboxMore, RemindWaitsUntilDue) {
    const std::string id = accepted({{"type", "remind"}, {"text", "Встань"}, {"in_seconds", 120}});
    EXPECT_TRUE(inbox.claim(kAnna, 5).empty()) << "not before its time";
    EXPECT_EQ(inbox.waiting(kAnna), 0) << "the dot waits too";
    sql("UPDATE ani_inbox SET not_before = now() - interval '1 second' WHERE id::text = $1", id);
    const json got = inbox.claim(kAnna, 5);
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0]["kind"], "remind");
    EXPECT_EQ(got[0]["say"], "Встань");
    const bool lives_past_due = Database::get().execute_read([&](auto& txn) {
        return txn
            .exec_params("SELECT expires_at > not_before + interval '23 hours' FROM ani_inbox WHERE id::text = $1",
                         id)[0][0]
            .template as<bool>();
    });
    EXPECT_TRUE(lives_past_due) << "its time to wait counts from when it is due";
}

TEST_F(AniInboxMore, RemindInThePastIsRefused) {
    const auto got =
        Intake::accept(kAnna, item({{"type", "remind"}, {"text", "x"}, {"at", "2001-01-01T00:00:00Z"}}), "webhook");
    ASSERT_TRUE(std::holds_alternative<Intake::Refused>(got));
    EXPECT_EQ(std::get<Intake::Refused>(got).code, "invalid_when");
}

TEST_F(AniInboxMore, HoldStopsClaims) {
    accepted({{"type", "say"}, {"text", "Привет"}});
    accepted({{"type", "hold"}, {"minutes", 30}});
    EXPECT_TRUE(inbox.claim(kAnna, 5).empty()) << "held";
    EXPECT_EQ(inbox.waiting(kAnna), 1) << "still counted";
    EXPECT_TRUE(PrefsRepository().held_until(kAnna).has_value());
    accepted({{"type", "hold"}, {"minutes", 0}});
    EXPECT_FALSE(PrefsRepository().held_until(kAnna).has_value());
    EXPECT_EQ(inbox.claim(kAnna, 5).size(), 1u);
}

TEST_F(AniInboxMore, AnswerOnce) {
    const std::string id = accepted({{"type", "ask"}, {"text", "Списать?"}, {"callback", "https://example.com/cb"}});
    EXPECT_EQ(inbox.answer(kAnna, id, "Может"), InboxRepository::Answer::BadOption);
    const long before = deliveries();
    EXPECT_EQ(Intake::answer(kAnna, id, "Да"), InboxRepository::Answer::Ok);
    EXPECT_EQ(Intake::answer(kAnna, id, "Нет"), InboxRepository::Answer::Answered);
    EXPECT_EQ(deliveries() - before, 1) << "one callback";
    EXPECT_EQ(inbox.item(kAnna, id)->value("answer", ""), "Да");
    EXPECT_EQ(Intake::send_callbacks(), 0) << "not again";
}

TEST_F(AniInboxMore, ExpiredAskCallsBackOnce) {
    const std::string id = accepted({{"type", "ask"}, {"text", "?"}, {"callback", "https://example.com/cb"}});
    sql("UPDATE ani_inbox SET expires_at = now() - interval '1 second' WHERE id::text = $1", id);
    const long before = deliveries();
    EXPECT_EQ(Intake::send_callbacks(), 1);
    EXPECT_EQ(Intake::send_callbacks(), 0);
    EXPECT_EQ(deliveries() - before, 1);
}

TEST_F(AniInboxMore, PrivateCallbackRefused) {
    const auto got =
        Intake::accept(kAnna, item({{"type", "ask"}, {"text", "?"}, {"callback", "https://10.0.0.1/x"}}), "webhook");
    ASSERT_TRUE(std::holds_alternative<Intake::Refused>(got));
    EXPECT_EQ(std::get<Intake::Refused>(got).status, 400);
    EXPECT_EQ(std::get<Intake::Refused>(got).code, "bad_callback");
}

TEST_F(AniInboxMore, LateAnswerIsRefused) {
    const std::string id = accepted({{"type", "ask"}, {"text", "?"}, {"callback", "https://example.com/cb"}});
    sql("UPDATE ani_inbox SET expires_at = now() - interval '1 second' WHERE id::text = $1", id);
    EXPECT_EQ(Intake::send_callbacks(), 1) << "the sender heard it ran out";
    EXPECT_EQ(Intake::answer(kAnna, id, "Да"), InboxRepository::Answer::Expired) << "too late now";
}

TEST_F(AniInboxMore, ClaimedAskStaysOpenAWhile) {
    const std::string id = accepted({{"type", "ask"}, {"text", "?"}, {"ttl", 60}});
    ASSERT_EQ(inbox.claim(kAnna, 5).size(), 1u);
    const bool open_long_enough = Database::get().execute_read([&](auto& txn) {
        return txn
            .exec_params("SELECT expires_at >= now() + interval '14 minutes' FROM ani_inbox WHERE id::text = $1",
                         id)[0][0]
            .template as<bool>();
    });
    EXPECT_TRUE(open_long_enough) << "shown on the page, it waits for the click";
}

TEST_F(AniInboxMore, ClaimOnlyFocus) {
    accepted({{"type", "say"}, {"text", "Привет"}});
    accepted({{"type", "focus"}, {"action", "stop"}});
    const json got = inbox.claim(kAnna, 5, {"focus"});
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0]["kind"], "focus");
    EXPECT_EQ(inbox.claim(kAnna, 5).size(), 1u) << "the line still waits";
}

TEST_F(AniInboxMore, FutureRemindersOutsideCap) {
    for (int i = 0; i < Agent::Hook::kPendingMax; ++i)
        accepted({{"type", "remind"}, {"text", "r" + std::to_string(i)}, {"in_seconds", 3600}});
    EXPECT_EQ(inbox.pending_count(kAnna), 0) << "not due yet, not pending";
    accepted({{"type", "say"}, {"text", "Привет"}});
}

TEST_F(AniInboxMore, RecentShowsWayAndAnswer) {
    const std::string id = accepted({{"type", "ask"}, {"text", "Чай?"}});
    ASSERT_EQ(Intake::answer(kAnna, id, "Да"), InboxRepository::Answer::Ok);
    const json r = inbox.recent(kAnna, 20);
    ASSERT_EQ(r.size(), 1u);
    EXPECT_EQ(r[0]["via"], "webhook");
    EXPECT_EQ(r[0]["say"], "Чай?");
    EXPECT_EQ(r[0]["answer"], "Да");
    EXPECT_FALSE(r[0].contains("payload"));
}

TEST_F(AniInboxMore, AuditTrail) {
    Database::get().execute_write([](auto& txn) {
        txn.exec("DELETE FROM audit_log WHERE action LIKE 'ani.%'");
        return true;
    });
    const std::string id = accepted({{"type", "ask"}, {"text", "Секретный вопрос?"}});
    ASSERT_EQ(Intake::answer(kAnna, id, "Да"), InboxRepository::Answer::Ok);
    const json rows = Database::get().execute_read([](auto& txn) {
        auto r = txn.exec(
            "SELECT COALESCE(json_agg(json_build_object('a', action, 'actor', actor_id, 't', target_id, 'd', details) "
            "ORDER BY id), '[]'::json) FROM audit_log WHERE action LIKE 'ani.%'");
        return json::parse(r[0][0].template as<std::string>());
    });
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0]["a"], "ani.inbox.ask");
    EXPECT_EQ(rows[0]["actor"], kAnna);
    EXPECT_EQ(rows[0]["t"], id);
    EXPECT_EQ(rows[0]["d"]["via"], "webhook");
    EXPECT_EQ(rows[1]["a"], "ani.ask.answer");
    EXPECT_EQ(rows.dump().find("Секретный"), std::string::npos) << "no texts in the trail";
}
