// The page watcher and the toolbar's words that Windows and macOS share. Included by tests/test_unit_6.cpp; kRunOrder in
// tests/test_suite.cpp says when it runs.
#include "../src/page_watch.hpp"
#include "../src/toolbar_tips.hpp"

static int run_m00b_tests() {
    const std::string js = horeyeus::page_watch::watch_js();
    auto has = [&js](const char* needle) { return js.find(needle) != std::string::npos; };
    CHECK(has("new Promise") && has("return W.__sbnext();"), "page watch: answers with a promise");
    CHECK(has("isTrusted") && has("e:'up'") && has("e:'link'") && has("\\\"off\\\""), "page watch: only the user's events, three answers");

    namespace tt = horeyeus::toolbar_tips;
    size_t count = 0;
    for (const auto& tip : tt::kTips) {
        CHECK(static_cast<size_t>(tip.button) == count++, "toolbar tips: every button once, in order");
        CHECK((tip.button == tt::Button::Privacy) == !*tip.name, std::string("toolbar tips: a name: ") + tip.action);
    }
    CHECK(count == static_cast<size_t>(tt::Button::NewTab) + 1, "toolbar tips: no button is left out");
    CHECK(tt::privacy_name(2, 5) == "Privacy shield: trackers 2, cookies 5", "toolbar tips: the shield's counts");
    return 0;
}
