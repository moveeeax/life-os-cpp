/**
 * @file test_legacy_table_views.cpp
 * @brief The views the module migrations leave under the old table names. The
 *        previous release writes through them while the new one rolls out, so
 *        the forms its SQL uses must work: defaults, RETURNING, ON CONFLICT,
 *        UPDATE and DELETE (needs real Postgres).
 */

#include <string>

#include <gtest/gtest.h>

#include "platform/database/Database.hpp"
#include "platform/database/Migrations.hpp"
#include "test_helpers.hpp"

namespace {

class LegacyTableViewsTest : public ::testing::Test {
protected:
    static constexpr const char* kOwner = "00000000-0000-0000-0000-0000000000f5";

    void SetUp() override {
        if (!TestHelpers::is_postgres_available())
            return TestHelpers::skip_or_fail_without_infra("PostgreSQL");
        TestHelpers::reset_all_globals();
        Database::initialize(TestHelpers::pg_conn_string(), {}, 2);
        Migrations::MigrationRunner().initialize("migrations");
        clean();
        Database::get().execute_write([](auto& txn) {
            txn.exec(
                "INSERT INTO roles (name, permissions, is_default) SELECT 'User', 1, true "
                "WHERE NOT EXISTS (SELECT 1 FROM roles)");
            return 0;
        });
        Database::get().execute_write([](auto& txn) {
            txn.exec_params(
                // Any role does: the suites before this one may have reset the role table.
                "INSERT INTO users (id, email, role_id) SELECT $1::uuid, 'views@example.com', min(id) FROM roles",
                kOwner);
            return 0;
        });
    }

    void TearDown() override {
        if (Database::is_initialized()) {
            try {
                clean();
            } catch (...) {}
        }
        TestHelpers::reset_all_globals();
    }

    static void clean() {
        Database::get().execute_write([](auto& txn) {
            txn.exec_params("DELETE FROM users WHERE id = $1::uuid", kOwner);
            return 0;
        });
    }
};

TEST_F(LegacyTableViewsTest, EveryMovedTableHasAViewThatAcceptsWrites) {
    const auto read_only = Database::get().execute_read([](auto& txn) {
        return txn
            .exec(
                "SELECT COALESCE(string_agg(table_name, ' '), '') FROM information_schema.views "
                "WHERE table_schema IN ('public', 'mi') AND is_insertable_into <> 'YES'")[0][0]
            .template as<std::string>();
    });
    EXPECT_EQ(read_only, "");
}

TEST_F(LegacyTableViewsTest, UpsertsThroughTheOldNameReachTheNewTable) {
    const auto ml = Database::get().execute_write([](auto& txn) {
        const char* upsert =
            "INSERT INTO food_water (owner_id, day, ml) VALUES ($1::uuid, '2026-10-01', 250) "
            "ON CONFLICT (owner_id, day) DO UPDATE SET ml = food_water.ml + EXCLUDED.ml RETURNING ml";
        txn.exec_params(upsert, kOwner);
        const auto row = txn.exec_params(upsert, kOwner);
        return row[0][0].template as<int>();
    });
    EXPECT_EQ(ml, 500);
    const auto stored = Database::get().execute_read([](auto& txn) {
        return txn.exec_params("SELECT ml FROM health.food_water WHERE owner_id = $1::uuid", kOwner)[0][0]
            .template as<int>();
    });
    EXPECT_EQ(stored, 500);
}

TEST_F(LegacyTableViewsTest, DefaultsAndDeletesWorkThroughTheOldName) {
    Database::get().execute_write([](auto& txn) {
        const auto made = txn.exec_params(
            "INSERT INTO notes (owner_id, slug, title) VALUES ($1::uuid, 'old-name', 'Old name') RETURNING id", kOwner);
        const auto id = made[0][0].template as<std::string>();
        EXPECT_FALSE(id.empty());
        txn.exec_params("UPDATE notes SET title = 'Renamed' WHERE id = $1::uuid", id);
        EXPECT_EQ(txn.exec_params("DELETE FROM notes WHERE id = $1::uuid RETURNING id", id).size(), 1u);
        return 0;
    });
}

}  // namespace
