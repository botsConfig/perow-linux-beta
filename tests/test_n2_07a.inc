// Tests of item n2_07a. Included by tests/test_suite.cpp after the CHECK macro.
// User scripts and bookmarklets: header, website patterns, the store and perow://scripts.
static std::string n2_07a_script(const std::string& lines) {
    return "// ==UserScript==\n" + lines + "// ==/UserScript==\nreturn 1;\n";
}

static int run_n2_07a_tests() {
    namespace us = horeyeus::user_scripts;
    using Patterns = std::vector<std::string>;

    // ==================== HEADER ====================
    {
        us::Header h;
        CHECK(us::parse_header("\xEF\xBB\xBF// ==UserScript==\r\n// @name  Red \r\n// @name:de Rot\r\n// @version 1.2\r\n// @match https://a.example/*\r\n"
                               "// @run-at document-start\r\n// ==/UserScript==\r\nx();\r\n", h) &&
                  h.name == "Red" && h.version == "1.2" && h.matches == Patterns{"https://a.example/*"} && h.run_at == "document-start",
              "n2-07a: a header with CRLF and a byte order mark");
        CHECK(!us::parse_header("// ==UserScript==\n// @match https://a.example/*\nx();\n", h), "n2-07a: a header without end is none");
        CHECK(us::parse_header(n2_07a_script("// @match https://one.example/*\n") + n2_07a_script("// @match https://two.example/*\n"), h) &&
                  h.matches == Patterns{"https://one.example/*"}, "n2-07a: of two headers only the first counts");
        CHECK(!us::parse_header("var a = `\n" + n2_07a_script("// @match <all_urls>\n") + "`;\n", h) &&
                  !us::parse_header("var a = '// ==UserScript==';\n// @match <all_urls>\nvar b = '// ==/UserScript==';\n", h),
              "n2-07a: a header inside a string is none");
        CHECK(us::parse_header("/* licence\n * text */\n// a comment\n\n" + n2_07a_script("// @name A\n"), h) && h.name == "A",
              "n2-07a: comments may stand before the header");
    }

    // ==================== PATTERNS ====================
    {
        const auto match = [](const char* p) { return us::patterns_of(p, false); };
        const auto include = [](const char* p) { return us::patterns_of(p, true); };
        CHECK((match("*://*.example.org/*") == Patterns{"http://*.example.org/*", "https://*.example.org/*"}), "n2-07a: any scheme is http and https");
        CHECK((match("https://Example.org/a*") == Patterns{"https://example.org/a*"}), "n2-07a: a path pattern stays");
        CHECK((match("<all_urls>") == Patterns{"http://*/*", "https://*/*"} && match("*://*/*") == match("<all_urls>")), "n2-07a: all websites");
        CHECK(match("file:///*").empty() && match("perow://*/*").empty() && match("goudp://x/*").empty() && include("file:///*").empty() &&
                  include("perow://*").empty(), "n2-07a: no other scheme comes out");
        CHECK((match("*").empty() && include("*") == match("<all_urls>")), "n2-07a: a lone star is an @include only");
        CHECK((match("http*://x/*").empty() && include("http*://x/*") == Patterns{"http://x/*", "https://x/*"}), "n2-07a: http* in @include");
        CHECK(include("/^https?:\\/\\/a\\.example\\//").empty(), "n2-07a: a regular expression is not taken");
        CHECK(include("https://example.com*").empty() && include("*example.com*").empty() && include("https://example.*/x").empty() &&
                  include("https://*example.com/*").empty() && include("https://www.google.tld/*").empty(),
              "n2-07a: a glob that would reach other hosts is not taken");
        CHECK(match("https:///x").empty() && match("https://*./x").empty() && match("https://*../x").empty() &&
                  match("https://a.example").empty() && match("https://a.example:0/*").empty() && match("https://u@a.example/*").empty() &&
                  match("https://a example/*").empty(), "n2-07a: broken hosts give nothing");
        CHECK((include("https://a.example") == Patterns{"https://a.example/"} && include("http://*") == Patterns{"http://*/*"} &&
               match("http://127.0.0.1/*") == Patterns{"http://127.0.0.1/*"}), "n2-07a: short forms and addresses");
        CHECK(match("https://a.example/x?print=1") == Patterns{"https://a.example/x?print=1"}, "n2-07a: a query stays in the pattern");
    }

    // ==================== ONE SCRIPT ====================
    {
        us::Info i;
        CHECK((us::read_info(n2_07a_script("// @match *://*.example.org/*\n// @include https://b.example/*\n// @exclude-match https://b.example/no\n"
                                          "// @exclude https://b.example/never*\n// @grant none\n// @grant GM_setValue\n"
                                          "// @require https://cdn.example/x.js\n// @resource i https://cdn.example/i.png\n"), i) &&
                  i.script.allow.size() == 3 && i.script.block.size() == 1 && i.hosts == Patterns{"example.org", "b.example"} && !i.all_sites &&
                  i.needs == Patterns{"GM_setValue", "@require", "@resource"} && !i.script.at_start && !i.script.by_hand),
              "n2-07a: websites, exclusions and what is missing");
        CHECK(i.script.code.rfind("(function(){\n", 0) == 0 && i.script.code.find("return 1;") != std::string::npos,
              "n2-07a: a script runs as a function of its own");
        CHECK((us::needs_text({"GM_setValue"}) == "Needs GM_setValue, which PEROW does not have." &&
               us::needs_text(i.needs) == "Needs GM_setValue and 2 more things PEROW does not have."), "n2-07a: what is missing, in words");
        CHECK((us::runs_on_text({"a", "b"}) == "Runs on a, b" && us::runs_on_text({"a", "b", "c", "d", "e", "f"}) == "Runs on a, b and 4 more"),
              "n2-07a: many websites are counted");

        std::string name, code;
        CHECK(us::parse_bookmarklet("// @name My %20 mark\n JavaScript:document.title=%27A%20B%27;x='%zz%4'", name, code) &&
                  name == "My %20 mark" && code == "document.title='A B';x='%zz%4'", "n2-07a: a bookmarklet is percent-decoded, its name is not");
        CHECK(us::parse_bookmarklet("javascript:a(%FF%00)", name, code) && name.empty() && code == "a(\xEF\xBF\xBD)",
              "n2-07a: what is not text does not reach the engine");
        CHECK(!us::parse_bookmarklet(n2_07a_script("// @name A\n"), name, code) && !us::parse_bookmarklet("alert(1)", name, code),
              "n2-07a: other texts are no bookmarklet");
    }

    // ==================== STORE ====================
    {
        const fs::path dir = test_tmp_path("n2-07a-store");
        const std::string root = dir.string();
        std::string id, other, mark;
        CHECK(us::all(root).empty(), "n2-07a: nothing stored yet");
        const std::string red = n2_07a_script("// @name Red\n// @match http://127.0.0.1/*\n");
        CHECK(us::add(root, red, id).empty() && us::valid_id(id), "n2-07a: a script is stored");
        auto got = us::all(root);
        CHECK(got.size() == 1 && got[0].id == id && got[0].name == "Red" && !got[0].on, "n2-07a: a new script is off");
        CHECK(us::add(root, n2_07a_script("// @name Nowhere\n// @match file:///*\n"), other).empty() &&
                  us::set_on(root, other, true) == us::kNoSites, "n2-07a: without a website it cannot be turned on");
        CHECK(us::all(root)[0].id == other && !us::all(root)[0].on, "n2-07a: newest first");
        CHECK(us::add(root, "javascript:1", mark) == us::kNoName && mark.empty() && us::add(root, "alert(1)", mark) == us::kNoHeader &&
                  us::add(root, "// @name x\njavascript:%20", mark) == us::kNoHeader &&
                  us::add(root, red + std::string(us::kMaxBytes, ' '), mark) == us::kTooLarge && us::all(root).size() == 2,
              "n2-07a: refused texts store nothing");
        CHECK(us::add(root, "// @name Mark\njavascript:document.title='MARK'", mark).empty() && us::all(root)[0].by_hand &&
                  us::all(root)[0].code == "document.title='MARK'" && us::set_on(root, mark, true) == us::kNotSaved,
              "n2-07a: a bookmarklet runs only by hand");
        CHECK(us::set_on(root, id, true).empty() && us::all(root)[2].on, "n2-07a: turned on");
        CHECK(us::set_on(root, id, false).empty() && !us::all(root)[2].on && us::set_on(root, id, true).empty(), "n2-07a: and off again");

        std::ofstream(dir / "userscripts" / "state.tsv", std::ios::trunc).close();
        CHECK(us::all(root).size() == 3 && !us::all(root)[2].on, "n2-07a: an empty state file removes nothing, all are off");

        // An id from a message never leaves the folder.
        std::ofstream(dir / "keep.js") << "x";
        for (const char* bad : {"../keep", "s../../keep", "..", "", "s", "sABC", "state.tsv", "s1/2"}) {
            CHECK(!us::valid_id(bad) && us::remove(root, bad) == us::kNotSaved && us::set_on(root, bad, true) == us::kNotSaved,
                  std::string("n2-07a: refused id ") + bad);
        }
        CHECK(fs::exists(dir / "keep.js") && fs::exists(dir / "userscripts" / "state.tsv"), "n2-07a: nothing outside was touched");
        CHECK(us::remove(root, other).empty() && us::all(root).size() == 2 && us::remove(root, other).empty(), "n2-07a: removed once, then gone");

#if !defined(_WIN32)
        {
            const horeyeus::platform::FolderLock held(dir / "userscripts");
            std::string none;
            CHECK(us::add(root, red, none) == us::kNotSaved && us::set_on(root, id, true) == us::kNotSaved &&
                      us::remove(root, id) == us::kNotSaved && us::all(root).size() == 2,
                  "n2-07a: while another window writes, nothing is changed");
        }
#endif
        // Two writers: every script both of them add is there.
        const auto writer = [&root, &red]() {
            for (int i = 0; i < 15; ++i) {
                std::string made, error = us::kNotSaved;
                for (int tries = 0; tries < 200 && error == us::kNotSaved; ++tries) error = us::add(root, red, made);
            }
        };
        std::thread a(writer), b(writer);
        a.join();
        b.join();
        CHECK(us::all(root).size() == 32, "n2-07a: two writers lose nothing");
        std::string last;
        for (size_t n = us::all(root).size(); n < us::kMaxScripts; ++n) CHECK(us::add(root, red, last).empty(), "n2-07a: up to the limit");
        CHECK(us::add(root, red, last) == us::kFull && us::all(root).size() == us::kMaxScripts, "n2-07a: 100 scripts at most");
    }

    // ==================== THE QUERY ====================
    {
        const auto has = [](const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; };
        us::Info i;
        CHECK(us::read_info(n2_07a_script("// @match *://a.example/watch?v=*\n// @match https://a.example/feed\n"), i) &&
                  (i.script.allow == Patterns{"http://a.example/watch", "https://a.example/watch", "https://a.example/feed"}),
              "n2-07a: WebKit gets the line cut at the query");
        CHECK(i.script.code.rfind("(function(){\nif(!(function(){\n", 0) == 0 && has(i.script.code, "[\"https:\",\"a.example\",\"/watch?v=*\",\"\"]") &&
                  has(i.script.code, "[\"https:\",\"a.example\",\"/feed\",\"\"]") && has(i.script.code, "var l=location") &&
                  has(i.script.code, "return false;\n})())return;\n(function(){\n") &&
                  i.script.code.find("})())return;") < i.script.code.find("return 1;"),
              "n2-07a: every allowed line is tested before the first line of the script");
        CHECK(us::read_info(n2_07a_script("// @match https://a.example/*\n// @exclude https://a.example/x?print=1\n"
                                          "// @exclude-match https://a.example/y\n"), i) && !i.bad_exclude &&
                  i.script.block.empty() && has(i.script.code, "var A=null,B=[") &&
                  has(i.script.code, "\"/x?print=1\",\"\"]") && has(i.script.code, "\"/y\",\"\"]"),
              "n2-07a: an exclusion with a query is left to the script, not widened to the whole path");
        CHECK(us::read_info(n2_07a_script("// @match https://a.example/*\n"), i) && !has(i.script.code, "location"),
              "n2-07a: without a query or an exclusion nothing is added");
        CHECK(us::read_info(n2_07a_script("// @match https://a.example/?q=\"');alert(1)//\\</script>*\n"), i) &&
                  has(i.script.code, "\"/?q=\\\"');alert(1)//\\\\\\u003c/script\\u003e*\",\"\"]") && !has(i.script.code.substr(0, i.script.code.find("})())return;")), "</script>"),
              "n2-07a: quotes, backslashes and </script> stay inside their string");
        CHECK(us::detail::rule_js("https://a.example/?x=\n\r\"") == "[\"https:\",\"a.example\",\"/?x=\\n\\r\\\"\",\"\"]" &&
                  us::patterns_of("https://a.example/?x=a\rb", false).empty() && us::patterns_of("https://a.example/?x=a b", false).empty(),
              "n2-07a: a line break never reaches the code as itself");
    }

    // ==================== UNREADABLE EXCLUSIONS ====================
    {
        const std::string match = "// @match https://a.example/*\n";
        us::Info i;
        for (const char* line : {"// @exclude /^https:\\/\\/a\\.example\\/private/\n", "// @exclude https://a.example*\n",
                                 "// @exclude *private*\n", "// @exclude-match https://a.example:70000/*\n",
                                 "// @exclude-match *\n", "// @exclude localhost:8000/*\n"}) {
            CHECK(us::read_info(n2_07a_script(match + line), i) && i.bad_exclude && i.script.allow.empty(),
                  std::string("n2-07a: an exclusion that cannot be read leaves no list: ") + line);
        }
        CHECK(us::read_info(n2_07a_script(match + "// @exclude file://*\n// @exclude about:blank\n// @exclude https://a.example/x\n"), i) &&
                  !i.bad_exclude && i.script.allow.size() == 1, "n2-07a: exclusions of places where nothing runs do no harm");
        CHECK(us::read_info(n2_07a_script(match + "// @include /regex/\n// @match nonsense\n"), i) && !i.bad_exclude &&
                  i.script.allow.size() == 1, "n2-07a: an unreadable @include beside a readable @match is skipped");

        const fs::path dir = test_tmp_path("n2-07a-exclude");
        const std::string root = dir.string();
        std::string id;
        CHECK(us::add(root, n2_07a_script(match + "// @exclude /private/\n"), id).empty() && us::list(root).size() == 1,
              "n2-07a: such a script is stored and listed");
        CHECK(us::set_on(root, id, true) == us::kBadExclude, "n2-07a: and cannot be turned on");
        std::ofstream(dir / "userscripts" / "state.tsv", std::ios::trunc) << id << "\t1\n";
        CHECK(us::all(root).empty() && !us::list(root)[0].script.on, "n2-07a: switched on by hand in the file, it still never comes out");
        const std::string page = us::page_html(horeyeus::UserConfig(), root, "Ctrl+K");
        CHECK(page.find(us::kBadExclude) != std::string::npos && page.find(" disabled aria-describedby=\"why-") != std::string::npos &&
                  page.find("Runs on a.example") != std::string::npos && page.find(us::kNoSites) == std::string::npos,
              "n2-07a: the row says why the switch is disabled");
        CHECK(us::set_on(root, id, false).empty() && us::remove(root, id).empty() && us::list(root).empty(), "n2-07a: it can be removed");
    }

    // ==================== PAGE ====================
    {
        const fs::path dir = test_tmp_path("n2-07a-page");
        const std::string root = dir.string();
        horeyeus::UserConfig cfg;
        std::string page = us::page_html(cfg, root, "Ctrl+K");
        CHECK(page.find("No scripts yet") != std::string::npos && page.find("id=\"sc-add\" disabled") != std::string::npos,
              "n2-07a: the empty page");
        std::string id;
        us::add(root, n2_07a_script("// @name <script>alert(1)</script>\n// @description <img src=x>\n// @match <all_urls>\n"), id);
        us::add(root, n2_07a_script("// @name Nowhere\n"), id);
        us::add(root, "// @name \"><b>\njavascript:'</pre><script>bad()</script>'", id);
        page = us::page_html(cfg, root, "Ctrl+K");
        CHECK(page.find("<script>alert(1)") == std::string::npos && page.find("<img src=x>") == std::string::npos &&
                  page.find("<script>bad()") == std::string::npos && page.find("\"><b>") == std::string::npos &&
                  page.find("&lt;script&gt;alert(1)") != std::string::npos, "n2-07a: names and code are escaped");
        CHECK(page.find("Runs on all websites") != std::string::npos && page.find(us::kNoSites) != std::string::npos &&
                  page.find(" disabled aria-describedby=\"why-") != std::string::npos &&
                  page.find("Runs when you start it") != std::string::npos && page.find("press Ctrl+K and type the script&#39;s name.") != std::string::npos,
              "n2-07a: the three kinds of rows");
        const auto posted = horeyeus::page_messages::posted_by(page);
        for (const char* m : {"script-add:", "script-on:", "script-off:", "script-remove:"})
            CHECK(horeyeus::page_messages::find(m) != nullptr, std::string("n2-07a: listed message ") + m);
        for (const auto& name : posted) CHECK(horeyeus::page_messages::find(name) != nullptr, "n2-07a: the page posts only listed messages: " + name);
    }

    CHECK(us::is_request("perow://scripts") == us::is_request("PEROW://Scripts/?x") && !us::is_request("perow://scriptsx") &&
              !us::is_request("https://scripts/"), "n2-07a: the address of the page");
#if defined(__linux__)
    {
        const std::string page = horeyeus::build_load_error_page_html(horeyeus::UserConfig(), "perow://scripts", "unknown");
        CHECK(us::is_request("perow://scripts/") && page.find("id=\"sc-list\"") != std::string::npos, "n2-07a: perow://scripts is this page");
        bool listed = false;
        for (const auto& p : horeyeus::internal_pages()) listed = listed || std::string(p.host) == "scripts";
        CHECK(listed, "n2-07a: perow://pages/ lists it");
    }
#endif
    return 0;
}
