// Tests of the page tools the Windows port shares with the others. Included by tests/test_unit_6.cpp; kRunOrder in
// tests/test_suite.cpp says when it runs.
#include "../src/page_messages.hpp"
#include "../src/page_scroll.hpp"
#include "../src/peek_api.hpp"
#include "../src/reading_aids.hpp"

static int run_w05_tests() {
    namespace pm = horeyeus::page_messages;
    const std::string down = horeyeus::page_scroll::go_js(true, false), top = horeyeus::page_scroll::go_js(false, true);
    CHECK(down.find("top:p.scrollHeight,behavior:'instant'") != std::string::npos, "w05: to the end, without a glide");
    CHECK(top.find("top:0,behavior:'smooth'") != std::string::npos, "w05: to the top, gliding");

    const std::string sheet = horeyeus::reading_aids::sheet_script("p{color:red}\"", {"a.example"});
    CHECK(sheet.find("css=\"p{color:red}\\\"\"") != std::string::npos, "w05: the sheet is a quoted string");
    CHECK(sheet.find("skip=[\"a.example\"]") != std::string::npos, "w05: the sites left alone are named");
    CHECK(sheet.find("p!=='http:'&&p!=='https:'") != std::string::npos, "w05: websites only");
    CHECK(horeyeus::reading_aids::sheet_script("", {}).find("css=\"\",skip=[]") != std::string::npos,
          "w05: an empty sheet takes the old one away");

    CHECK(std::string(horeyeus::peek::field_js()).find("isContentEditable") != std::string::npos,
          "w05: Escape asks the page whether a field has the keyboard");
    for (const char* name : {"highlight-note:", "highlight-color:", "highlight-delete:", "highlight-delete-all", "highlight-export",
                             "highlight-show:", "highlight-undo:", "cfg_aid:", "cfg_aid_skip:", "cfg_aid_skip_remove:",
                             "cfg_selection_bar:", "cfg_selection_bar_again:"}) {
        const auto* m = pm::find(name);
        CHECK(m && (m->ports & pm::kWindows), std::string("w05: handled on Windows: ") + name);
    }
    return 0;
}
