// Tests of the fix round F-F. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// The keys of the sign-in list and the room of a title are pure; the rest is read from the source and seen in the browser.
#include "../src/sign_in.hpp"
#include "../src/suggest_look.hpp"
#include "test_shared.hpp"

static int run_r211_ff_tests() {
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };
    const auto part = [](const std::string& text, const std::string& from, const std::string& to) {
        const size_t a = text.find(from);
        if (a == std::string::npos) return std::string();
        const size_t b = text.find(to, a + from.size());
        return b == std::string::npos ? std::string() : text.substr(a, b - a);
    };

    // ---- the keys that press a row of the sign-in list ----
    using Keys = horeyeus::sign_in::PressKeys;
    CHECK(Keys::one_of(0xff0d) && Keys::one_of(0xff8d) && Keys::one_of(0xfe34) && Keys::one_of(0x20) && Keys::one_of(0xff80),
          "r211-ff: Enter, keypad Enter and Space press a row");
    CHECK(!Keys::one_of(0xff09) && !Keys::one_of('a') && !Keys::one_of(0xff1b), "r211-ff: other keys do not");
    Keys keys;
    keys.press(0xff0d, 100);
    CHECK(keys.fresh(0xff0d, 100) && !keys.fresh(0x20, 100), "r211-ff: a key that goes down is a new press");
    keys.press(0xff0d, 700);
    keys.press(0xff0d, 740);
    CHECK(!keys.fresh(0xff0d, 700) && !keys.fresh(0xff0d, 740),
          "r211-ff: the repeats of a key held since before are none");
    keys.release(0xff0d);
    keys.press(0xff0d, 900);
    CHECK(keys.fresh(0xff0d, 900), "r211-ff: after its release the key presses again");
    keys.release(0xff0d);
    keys.press(0xff0d, 900);
    CHECK(!keys.fresh(0xff0d, 900), "r211-ff: a press that comes a second time, after its release, is not taken again");
    keys.press(0x20, 1000);
    keys.press(0x20, 1000);
    CHECK(keys.fresh(0x20, 1000), "r211-ff: the same event seen twice stays one press");
    keys.press(0x20, 1000 + horeyeus::sign_in::kLostReleaseMs + 1);
    CHECK(keys.fresh(0x20, 1000 + horeyeus::sign_in::kLostReleaseMs + 1),
          "r211-ff: a release that went to another window does not block the key");

    // ---- the sign-in list itself ----
    const std::string widget = fix_01_source("gtk_sign_in.hpp");
    const std::string pressed = part(widget, "inline gboolean on_list_key(", "inline gboolean on_list_key_release(");
    CHECK(has(pressed, "if (press_keys().fresh(keyval, gdk_event_get_time(event))) {"),
          "r211-ff: only a new press arms a row");
    const std::string released = part(widget, "inline gboolean on_list_key_release(", "inline void on_shadowed(");
    CHECK(has(released, "list->armed = nullptr;") && has(released, "gtk_button_clicked("),
          "r211-ff: the release does what a click does, once");
    CHECK(has(widget, "detail::watch_press_keys();"), "r211-ff: the keys are watched before a list opens");

    // ---- a long title in a narrow row ----
    using horeyeus::suggest_look::title_chars;
    CHECK(title_chars(170, 68, 7.0) == 9, "r211-ff: a long title beside a long host is cut, not dropped");
    CHECK(title_chars(55, 68, 7.0) == 8, "r211-ff: a short title stands whole");
    CHECK(title_chars(170, 41, 7.0) == 0 && title_chars(170, -20, 7.0) == 0,
          "r211-ff: with no room for its start the address stands alone");
    const std::string title = "The <b>Rust</b> Book & more";
    const auto look = horeyeus::suggest_look::text(
        {horeyeus::SuggestKind::Page, "http://127.0.0.1:8765/rust-book.html", "http://127.0.0.1:8765/rust-book.html"}, title);
    CHECK(look.title == title, "r211-ff: markup in a title is kept as text");
    CHECK(horeyeus::suggest_look::markup(look.title, "rust") == "The &lt;b&gt;<b>Rust</b>&lt;/b&gt; Book &amp; more",
          "r211-ff: and is shown as text");

    // ---- the question how a site should open ----
    const std::string browser = fix_01_source("browser_ui.cpp");
    const std::string keyed = part(browser, "// The question how a site should open: its keys", "GDK_KEY_semicolon");
    CHECK(has(keyed, "if (focused && gtk_widget_is_ancestor(focused, app->site_bar_)) {"),
          "r211-ff: 1, 2 and Escape answer only with the keyboard in the bar");
    CHECK(!keyed.empty() && !has(keyed, "GDK_KEY_Return"), "r211-ff: Enter belongs to the control that has the keyboard");
    const std::string shown = part(browser, "void BrowserApp::show_site_mode_bar(", "void BrowserApp::answer_site_mode_bar(");
    CHECK(has(shown, "\"std-btn\"") && has(shown, "gtk_widget_grab_focus(std_btn);"),
          "r211-ff: the bar takes the keyboard when it appears");
    const std::string answered = part(browser, "void BrowserApp::answer_site_mode_bar(", "FIND IN PAGE BAR");
    CHECK(has(answered, "if (mode == \"cancel\" && g_site_bar_from_address) gtk_widget_grab_focus(url_entry_);"),
          "r211-ff: Escape gives the keyboard back to the address bar");

    // ---- the split screen's message ----
    const std::string unsplit = part(browser, "void BrowserApp::close_split_screen() {", "void BrowserApp::set_theme(");
    CHECK(has(unsplit, "ui_i18n::say(kSplitOnNote) == gtk_label_get_text(") && has(unsplit, "gtk_widget_hide(toast_bar_);"),
          "r211-ff: after unsplit its message goes, another one stays");
    return 0;
}
