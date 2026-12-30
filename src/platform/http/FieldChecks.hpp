/**
 * @file FieldChecks.hpp
 * @brief Field checks the data controllers share beyond Validation.hpp: a
 *        calendar day, a time of day, a currency code, a number in a range,
 *        text measured in characters, today's date, the "null means unset"
 *        readers, and the ?date= of a date-scoped route.
 */

#pragma once

#include <chrono>
#include <cstdio>
#include <functional>
#include <limits>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string>
#include <utility>

#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>

#include <nlohmann/json.hpp>

#include "platform/http/RequestUtils.hpp"
#include "platform/http/Validation.hpp"
#include "platform/utils/Date.hpp"
#include "platform/utils/ErrorResponse.hpp"
#include "platform/utils/Utf8.hpp"

namespace Api::Fields {

inline const std::regex kDateRe(R"(^\d{4}-\d{2}-\d{2}$)");

/// A real calendar day between 1900 and 2100: the regex alone lets "2026-02-30" through.
inline bool is_calendar_date(const std::string& text) {
    if (!std::regex_match(text, kDateRe)) {
        return false;
    }
    try {
        const auto ymd = Utils::Date::parse_ymd(text);
        const int year = static_cast<int>(ymd.year());
        return year >= 1900 && year <= 2100;
    } catch (const std::invalid_argument&) {
        return false;
    }
}

/// Optional date field; null is "unset".
inline void date_field(Validation::Errors& errs, const nlohmann::json& body, const std::string& field) {
    if (!body.contains(field) || body[field].is_null()) {
        return;
    }
    if (!body[field].is_string() || !is_calendar_date(body[field].get<std::string>())) {
        errs.add(field, "bad_format", "expected a calendar day as YYYY-MM-DD");
    }
}

/// A time of day as HH:MM, 00:00 to 23:59.
inline const std::regex kTimeRe(R"(^([01]\d|2[0-3]):[0-5]\d$)");
/// kTimeRe that also takes a one-digit hour ("8:30").
inline const std::regex kLooseTimeRe(R"(^([01]?\d|2[0-3]):[0-5]\d$)");

/// A time of day as HH:MM; @p allow_single_digit_hour takes "8:30" too.
inline bool is_hhmm(const std::string& text, bool allow_single_digit_hour = false) {
    return std::regex_match(text, allow_single_digit_hour ? kLooseTimeRe : kTimeRe);
}

/// A currency code: three upper-case letters (ISO 4217 shape).
inline const std::regex kCurrencyRe(R"(^[A-Z]{3}$)");

/// Optional currency code field; null is "unset". @p example is the code the
/// message shows ("KZT"), so each module keeps its own wording.
inline void currency_code(Validation::Errors& errs,
                          const nlohmann::json& body,
                          const std::string& field,
                          const std::string& example) {
    if (!body.contains(field) || body[field].is_null()) {
        return;
    }
    if (!body[field].is_string() || !std::regex_match(body[field].get<std::string>(), kCurrencyRe)) {
        errs.add(field, "bad_format", "expected an ISO code like " + example);
    }
}

/// Optional number within [lo, hi]; null is "unset".
inline void number_range(
    Validation::Errors& errs, const nlohmann::json& body, const std::string& field, double lo, double hi) {
    if (!body.contains(field) || body[field].is_null()) {
        return;
    }
    if (!body[field].is_number()) {
        errs.add(field, "not_number", "must be a number");
        return;
    }
    const double v = body[field].get<double>();
    if (!(v >= lo && v <= hi)) {
        errs.add(field, "out_of_range", "must be in " + nlohmann::json(lo).dump() + ".." + nlohmann::json(hi).dump());
    }
}

/// Significant digits of a JSON number as text: an integer as written, a double
/// in the shortest form that reads back to the same value (nlohmann's dump).
/// Leading and trailing zeros do not count; the exponent does not either.
inline int significant_digits(const std::string& number_text) {
    const std::string mantissa = number_text.substr(0, number_text.find_first_of("eE"));
    std::string digits;
    for (const char c : mantissa) {
        if (c >= '0' && c <= '9') {
            digits.push_back(c);
        }
    }
    const auto first = digits.find_first_not_of('0');
    if (first == std::string::npos) {
        return 0;
    }
    const auto last = digits.find_last_not_of('0');
    return static_cast<int>(last - first + 1);
}

/// A double holds 15 significant decimal digits exactly; past that the amount
/// stored is not the amount the client meant.
inline constexpr int kAmountDigitsMax = 15;

/// number_range for money: also refuses more than kAmountDigitsMax significant
/// digits (code `precision`), so the numeric column stores what was sent.
inline void amount_range(
    Validation::Errors& errs, const nlohmann::json& body, const std::string& field, double lo, double hi) {
    number_range(errs, body, field, lo, hi);
    if (!body.contains(field) || !body[field].is_number()) {
        return;
    }
    const double v = body[field].get<double>();
    if (v >= lo && v <= hi && significant_digits(body[field].dump()) > kAmountDigitsMax) {
        errs.add(field, "precision", "must have at most " + std::to_string(kAmountDigitsMax) + " significant digits");
    }
}

/// Like Validation::string_length, but in characters: the table CHECKs count
/// characters too, and a Cyrillic name must not get half the room.
inline void text_length(
    Validation::Errors& errs, const nlohmann::json& body, const std::string& field, std::size_t lo, std::size_t hi) {
    if (!body.contains(field) || body[field].is_null()) {
        return;
    }
    if (!body[field].is_string()) {
        errs.add(field, "invalid", "must be a string");
        return;
    }
    const std::size_t n = Utils::Utf8::length(body[field].get<std::string>());
    if (n < lo) {
        errs.add(field, "too_short", "min length " + std::to_string(lo));
    } else if (n > hi) {
        errs.add(field, "too_long", "max length " + std::to_string(hi));
    }
}

/// An optional text field: "" when absent or null, the text when a string, nullopt
/// when it holds another type (the caller answers 400; body.value() would throw a
/// type_error that ends as 500).
inline std::optional<std::string> text_or_empty(const nlohmann::json& body, const std::string& field) {
    const auto it = body.find(field);
    if (it == body.end() || it->is_null()) {
        return std::string();
    }
    if (!it->is_string()) {
        return std::nullopt;
    }
    return it->get<std::string>();
}

/// A nullable text field of a patch: the outer optional is empty when the field
/// is absent, the inner one when it is null (or not a string: the caller's
/// checks refuse that before the read), else the text.
inline std::optional<std::optional<std::string>> patch_text(const nlohmann::json& body, const std::string& field) {
    if (!body.contains(field)) {
        return std::nullopt;
    }
    return std::optional<std::optional<std::string>>(std::in_place, Validation::opt_string(body, field));
}

inline std::optional<double> opt_number(const nlohmann::json& body, const std::string& field) {
    if (body.contains(field) && body[field].is_number()) {
        return body[field].get<double>();
    }
    return std::nullopt;
}

/// An integer field that fits an int; nullopt when absent, not an integer, or out of the int range.
/// get<int>() alone narrows 4294967297 to 1, which would then pass a 1..N range check.
inline std::optional<int> opt_int(const nlohmann::json& body, const std::string& field) {
    if (!body.contains(field) || !body[field].is_number_integer()) {
        return std::nullopt;
    }
    const auto& v = body[field];
    if (v.is_number_unsigned()) {
        const auto u = v.get<unsigned long long>();
        if (u > static_cast<unsigned long long>(std::numeric_limits<int>::max())) {
            return std::nullopt;
        }
        return static_cast<int>(u);
    }
    const auto s = v.get<long long>();
    if (s < std::numeric_limits<int>::min() || s > std::numeric_limits<int>::max()) {
        return std::nullopt;
    }
    return static_cast<int>(s);
}

inline std::string today_utc() {
    const std::chrono::year_month_day ymd{std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now())};
    char out[16];
    std::snprintf(out,
                  sizeof(out),
                  "%04d-%02u-%02u",
                  static_cast<int>(ymd.year()),
                  static_cast<unsigned>(ymd.month()),
                  static_cast<unsigned>(ymd.day()));
    return out;
}

/**
 * @brief The day a date-scoped route is about: ?date= when given, else the
 *        caller's today (Api::request_day with @p zone_today); nullopt after
 *        answering 400 invalid_query when it is not a calendar day.
 */
inline std::optional<std::string> day_param(const drogon::HttpRequestPtr& req,
                                            const std::function<void(const drogon::HttpResponsePtr&)>& callback,
                                            const ZoneToday& zone_today) {
    const std::string date = request_day(req, zone_today, today_utc());
    if (!is_calendar_date(date)) {
        callback(ErrorResponse::bad_request("invalid_query", "date must be a calendar day"));
        return std::nullopt;
    }
    return date;
}

/// The longest Idempotency-Key a parse job keeps on its row.
inline constexpr std::size_t kIdempotencyKeyMax = 200;

/// The request's Idempotency-Key for a parse that keeps it on its job row (a
/// retried POST finds its job, with or without the Redis middleware); nullopt
/// when absent. A key longer than kIdempotencyKeyMax is refused through @p errs.
inline std::optional<std::string> idempotency_key(const drogon::HttpRequestPtr& req, Validation::Errors& errs) {
    const std::string& key = req->getHeader("Idempotency-Key");
    if (key.empty()) {
        return std::nullopt;
    }
    if (key.size() > kIdempotencyKeyMax) {
        errs.add("Idempotency-Key", "too_long", "max length " + std::to_string(kIdempotencyKeyMax));
        return std::nullopt;
    }
    return key;
}

}  // namespace Api::Fields
