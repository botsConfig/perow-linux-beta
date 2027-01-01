// Tests of W-03, pages and data on Windows. Included by tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says
// when it runs. The parts that Windows adds and that need no Windows: the Start menu shortcut's name, command line and
// icon, and the wrapping of a script that only a page of the browser may run.
#include "../src/app_window.hpp"
#include "../src/builtin_answers.hpp"
#include "../src/win_pages.hpp"
#include "../src/win_shortcuts.hpp"
#include "test_shared.hpp"

static int run_w_03_tests() {
    namespace ws = horeyeus::win_shortcuts;

    // ---- a name as the name of a file ----
    CHECK(ws::file_stem("Example Mail") == "Example Mail", "w-03: an ordinary name stays");
    CHECK(ws::file_stem("a/b\\c:d*e?f\"g<h>i|j\tk") == "a b c d e f g h i j k", "w-03: no character a file name cannot have");
    CHECK(ws::file_stem("  Notes.. ") == "Notes", "w-03: no blanks around and no dot at the end");
    CHECK(ws::file_stem("..\\..\\x").find('\\') == std::string::npos, "w-03: a name is never a path");
    CHECK(ws::file_stem("con") == "App con" && ws::file_stem("COM1.txt") == "App COM1.txt" && ws::file_stem("Console") == "Console",
          "w-03: a device name is no file name");
    CHECK(ws::file_stem("...") == "App" && ws::file_stem("") == "App", "w-03: nothing left is still a name");
    const std::string long_name = std::string(99, 'a') + "\xC3\xA9" + std::string(20, 'b');
    CHECK(ws::file_stem(long_name) == std::string(99, 'a'), "w-03: a long name is cut between two letters");

    // ---- the command line of a shortcut ----
    CHECK(ws::arguments("https://example.com/mail", "main") == "\"--app=https://example.com/mail\"", "w-03: Main needs no option");
    CHECK(ws::arguments("https://example.com/", "0123456789ab").rfind("--profile=", 0) == 0, "w-03: another profile is named");
    CHECK(ws::arguments("https://example.com/\" --x", "main").empty() && ws::arguments("https://example.com\\", "main").empty() &&
              ws::arguments("", "main").empty() && ws::arguments("https://example.com/", "../x").empty(),
          "w-03: nothing that would leave the quoted argument");

    // ---- the icon ----
    std::string png("\x89PNG\r\n\x1a\n", 8);
    png += std::string("\0\0\0\x0dIHDR\0\0\0\x10\0\0\0\x10\x08\x06\0\0\0\0\0\0\0", 25);
    const std::string ico = ws::ico_from_png(png);
    CHECK(ico.size() == 22 + png.size() && ico.compare(22, std::string::npos, png) == 0, "w-03: the picture is kept as it is");
    CHECK(ico.size() > 22 && ico[2] == 1 && ico[4] == 1 && ico[6] == 16 && ico[7] == 16 && ico[18] == 22, "w-03: one picture of 16 by 16");
    CHECK(ws::ico_from_png("GIF89a").empty() && ws::ico_from_png("").empty(), "w-03: only a PNG becomes an icon");

    // ---- a script for a page of the browser ----
    CHECK(horeyeus::builtin_answers::only_builtin("a()", horeyeus::builtin_answers::kOwnPageScheme) == "if(location.protocol==='perow:'){a()}",
          "an answer for a page of the browser's own scheme runs only there");
    CHECK(horeyeus::builtin_answers::only_builtin("a()", horeyeus::builtin_answers::kStringPageScheme) == "if(location.protocol==='about:'){a()}",
          "w-03: the script does nothing on a website that took the tab meanwhile");

    // ---- a user script as WebView2 gets it ----
    horeyeus::gtk_user_scripts::Ready ready;
    ready.source = "go();";
    ready.allow = {"https://example.com/*"};
    const std::string later = horeyeus::builtin_answers::injected_script(ready);
    CHECK(later.find("window!==window.top") != std::string::npos && later.find("go();") != std::string::npos,
          "w-03: only in the top frame");
    CHECK(later.find("location.protocol!=='https:'") != std::string::npos && later.find("DOMContentLoaded") != std::string::npos,
          "w-03: only on websites, and when the page is read");
    CHECK(later.find("})())return;") != std::string::npos, "w-03: the script runs only where its websites say so");
    ready.at_start = true;
    CHECK(horeyeus::builtin_answers::injected_script(ready).find("DOMContentLoaded") == std::string::npos, "w-03: at the start when asked");
    return 0;
}
