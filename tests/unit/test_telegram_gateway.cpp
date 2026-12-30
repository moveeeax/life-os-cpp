/**
 * @file test_telegram_gateway.cpp
 * @brief Ids, message texts and query encoding of the Telegram gateway client
 *        (account/integrations/telegram/domain/Gateway.hpp).
 */

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "core/account/integrations/telegram/domain/Gateway.hpp"

namespace {

using nlohmann::json;

}  // namespace

TEST(TelegramGateway, IdsAndTexts) {
    EXPECT_TRUE(Telegram::valid_id("1389231240"));
    EXPECT_TRUE(Telegram::valid_id("-1001234567890"));
    EXPECT_FALSE(Telegram::valid_id(""));
    EXPECT_FALSE(Telegram::valid_id("-"));
    EXPECT_FALSE(Telegram::valid_id("12a"));
    EXPECT_FALSE(Telegram::valid_id("../me"));
    EXPECT_EQ(Telegram::text_of(json{{"content", {{"type", "photo"}, {"caption", "кот"}}}}), "кот");
    EXPECT_EQ(Telegram::text_of(json{{"content", {{"type", "voice"}}}}), "[voice]");
    EXPECT_EQ(Telegram::encode("a b&c"), "a%20b%26c");
}
