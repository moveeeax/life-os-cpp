/**
 * @file ParseController.cpp
 * @brief Bodies for src/modules/parse/api/ParseController.hpp.
 */

#include "modules/parse/api/ParseController.hpp"

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <drogon/drogon.h>
#include <spdlog/spdlog.h>

#include <nlohmann/json.hpp>

#include "http/FieldChecks.hpp"
#include "http/Guards.hpp"
#include "http/HandlerSupport.hpp"
#include "http/ParseJobStart.hpp"
#include "http/RequestUtils.hpp"
#include "http/Validation.hpp"
#include "modules/parse/data/ParseJobRepository.hpp"
#include "modules/parse/domain/Unified.hpp"
#include "platform/database/JobRows.hpp"
#include "platform/database/Zones.hpp"
#include "platform/jobs/Jobs.hpp"
#include "platform/jobs/Outbox.hpp"
#include "platform/utils/ErrorResponse.hpp"
#include "platform/utils/Modules.hpp"

namespace Api {

namespace {

using json = nlohmann::json;
using Api::Fields::date_field;
using Api::Fields::idempotency_key;
using Api::Fields::text_length;
using Api::Fields::today_utc;
using Repo = Repositories::UnifiedParse::ParseJobRepository;

const std::vector<std::string> kMeals = {"breakfast", "lunch", "dinner", "snack"};

bool any_module_on() {
    return Core::food_enabled() || Core::money_enabled() || Core::tasks_enabled();
}

}  // namespace

void ParseController::start(const HttpRequestPtr& req, Callback&& callback) {
    API_MODULE_USER_GUARD(any_module_on(), "parse", req, callback, owner);
    json body;
    if (!parse_object(req, body, callback)) {
        return;
    }
    Validation::Errors errs;
    Validation::require_string(errs, body, "text");
    text_length(errs, body, "text", 1, UnifiedParse::kTextMax);
    if (body.contains("meal") && !body["meal"].is_null()) {
        Validation::one_of(errs, body, "meal", kMeals);
    }
    date_field(errs, body, "date");
    if (body.contains("tz") && !body["tz"].is_null() && !body["tz"].is_string()) {
        errs.add("tz", "invalid", "must be an IANA zone name");
    }
    Validation::boolean(errs, body, "apply");
    if (body.contains("account_id") && !body["account_id"].is_null()) {
        Validation::uuid(errs, body, "account_id");
    }
    const auto key = idempotency_key(req, errs);
    if (!errs.any() && body["text"].get<std::string>().find('\0') != std::string::npos) {
        errs.add("text", "invalid", "must not contain a NUL character");
    }
    if (errs.any()) {
        callback(Validation::response_400(errs));
        return;
    }
    // The zone of the body, else ?tz=, as the module routes read it.
    std::string tz = Validation::opt_string(body, "tz").value_or(req->getParameter("tz"));
    std::optional<std::string> today;
    std::optional<int> hour;
    if (!tz.empty()) {
        try {
            today = Repositories::Zones::today_in(tz);
            hour = Repositories::Zones::hour_in(tz);
        } catch (const std::exception&) {
            // The zone list could not be read: the day falls back to UTC, as local_today does.
            tz.clear();
        }
        if (!tz.empty() && !today) {
            errs.add("tz", "invalid", "must be an IANA zone name");
            callback(Validation::response_400(errs));
            return;
        }
    }
    const auto setup = UnifiedParse::setup();
    if (!setup.has_value()) {
        callback(ErrorResponse::service_unavailable("not_configured", "no parse is set up on this server"));
        return;
    }
    const std::string text = body["text"].get<std::string>();
    const std::string date = Validation::opt_string(body, "date").value_or(today.value_or(today_utc()));
    // A phrase without a meal is filed by the hour on the person's clock when it reaches the server;
    // a client that queues phrases offline sends the meal of the moment it was typed.
    const std::string meal =
        Validation::opt_string(body, "meal").value_or(hour ? UnifiedParse::meal_at(*hour) : "snack");
    Repo::Apply apply;
    apply.apply = body.contains("apply") && body["apply"].is_boolean() && body["apply"].get<bool>();
    apply.account_id = Validation::opt_string(body, "account_id");
    apply.idempotency_key = key;
    // One phrase is one job and one place among the kOpenMax open unified parses; it takes
    // no place in the module parses' own caps (its child rows are filed already done).
    start_parse_job<Repo>(
        owner,
        callback,
        key,
        ParseJobSpec{Repo::kTable, UnifiedParse::kJobType, "unified parse", "parse.keyed"},
        [&](Repo& repo, bool& replayed, auto&& in_txn) {
            return repo.create(owner, text, meal, date, apply, replayed, in_txn);
        },
        no_create_errors);
}

void ParseController::status(const HttpRequestPtr& req, Callback&& callback, const std::string& id) {
    API_MODULE_USER_GUARD(any_module_on(), "parse", req, callback, owner);
    if (!require_valid_uuid(id, callback)) {
        return;
    }
    with_repo_errors(callback, "parse.status", [&] {
        const auto row = Repo().get(owner, id);
        if (!row) {
            callback(ErrorResponse::not_found("parse_job"));
            return;
        }
        callback(Response::ok(json{{"data", *row}}));
    });
}

}  // namespace Api
