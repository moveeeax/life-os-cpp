/**
 * @file CueTools.cpp
 * @brief Body for src/ani/tools/CueTools.hpp.
 */

#include "ani/tools/CueTools.hpp"

#include <algorithm>
#include <exception>
#include <utility>

#include <spdlog/spdlog.h>

#include "ani/data/CueRepository.hpp"
#include "ani/tools/Cues.hpp"
#include "ani/tools/ToolArgs.hpp"
#include "platform/security/Audit.hpp"
#include "platform/utils/Utf8.hpp"

namespace Agent::CueTools {

namespace {

using json = nlohmann::json;

using ToolArgs::tool;

const json kScreen = {{"type", "string"},
                      {"enum", {"today", "food", "body", "money"}},
                      {"description", "The screen of the app the line shows on"}};

bool known_screen(const std::string& s) {
    return std::find(Cues::kScreens.begin(), Cues::kScreens.end(), s) != Cues::kScreens.end();
}

}  // namespace

json definitions() {
    return json::array({
        tool(
            "set_cue",
            "Put one short line of yours on a screen of the person's phone app for the rest of today, with an "
            "optional button (what it opens: food, spend, task, water or measure to write one, set for a set of a "
            "workout). One per screen: a new one replaces yours there. They can send it away for the day.",
            json{
                {"type", "object"},
                {"properties",
                 {{"screen", kScreen},
                  {"text", {{"type", "string"}, {"description", "The line, in their language, up to 200 characters"}}},
                  {"action",
                   {{"type", "object"},
                    {"properties",
                     {{"label", {{"type", "string"}, {"description", "The button, 1 to 30 characters"}}},
                      {"kind", {{"type", "string"}, {"enum", {"food", "spend", "task", "water", "measure", "set"}}}},
                      {"payload",
                       {{"type", "object"}, {"description", "What the button fills in, e.g. {\"meal\": \"lunch\"}"}}}}},
                    {"required", {"label", "kind"}},
                    {"additionalProperties", false}}}}},
                {"required", {"screen", "text"}},
                {"additionalProperties", false}}),
        tool("clear_cue",
             "Take your line off a screen of the app for today.",
             json{{"type", "object"},
                  {"properties", {{"screen", kScreen}}},
                  {"required", {"screen"}},
                  {"additionalProperties", false}}),
    });
}

bool is_cue(const std::string& name) {
    return name == "set_cue" || name == "clear_cue";
}

Gateway::ToolRunner runner(const std::string& owner, const std::string& tz, Gateway::ToolRunner rest) {
    return [owner, tz, rest = std::move(rest)](const std::string& name, const json& raw) -> std::string {
        if (!is_cue(name)) {
            return rest(name, raw);
        }
        const json args = raw.is_object() ? raw : json::object();
        const auto str = [&](const char* k) { return ToolArgs::text_arg(args, k); };
        const std::string screen = str("screen");
        if (!known_screen(screen)) {
            return ToolArgs::refusal("invalid", "screen is today, food, body or money");
        }
        try {
            Repositories::Agent::CueRepository cues;
            if (name == "clear_cue") {
                if (!cues.clear(owner, tz, screen)) {
                    return ToolArgs::refusal("not_found", "no line of yours is on that screen today");
                }
                return json{{"cleared", true}}.dump();
            }
            const std::string text = str("text");
            const std::size_t n = Utils::Utf8::length(text);
            if (n < 1 || n > 200) {
                return ToolArgs::refusal("invalid", "the line is 1 to 200 characters");
            }
            const json action = args.contains("action") ? args["action"] : json();
            if (const auto problem = Cues::action_problem(action)) {
                return ToolArgs::refusal("invalid", *problem);
            }
            const std::string id = cues.put(owner, tz, screen, text, action);
            Security::Audit::record(owner, "ani.cue.set", "ani_cue", id);
            return json{{"set", "agent-" + id}}.dump();
        } catch (const std::exception& e) {
            spdlog::warn("ani agent: the cue tool {} failed: {}", name, e.what());
            return ToolArgs::refusal("failed", "the line was not put");
        }
    };
}

}  // namespace Agent::CueTools
