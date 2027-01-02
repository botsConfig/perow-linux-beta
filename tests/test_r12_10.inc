// Tests of item r12_10, nothing typed is lost: which reason wins, the time limit, the texts of the box, the script that
// looks for typed text and the setting. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when
// it runs.
#include "../src/close_question.hpp"

static int run_r12_10_tests() {
    namespace cq = horeyeus::close_question;
    using horeyeus::UserConfig;
    std::error_code ec;
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };

    // ---- the order of reasons
    CHECK(cq::winner(true, true) == cq::Reason::Page && cq::winner(false, true) == cq::Reason::Typed &&
              cq::winner(true, false) == cq::Reason::Page && cq::winner(false, false) == cq::Reason::None,
          "r12-10: the page's own question before typed text");
    CHECK(std::string(cq::reason_words(cq::Reason::Page)) == "asks before leaving" &&
              std::string(cq::reason_words(cq::Reason::Typed)).empty(),
          "r12-10: the words of the reasons");

    CHECK(cq::winner(true, true, true) == cq::Reason::Pdf && cq::winner(false, false, true) == cq::Reason::Pdf &&
              std::string(cq::reason_words(cq::Reason::Pdf)) == horeyeus::pdf_tools::list_words(),
          "r12-10: entries in a PDF come first");

    // ---- one tab's answers and the time limit
    {
        const auto v = [](bool script, bool typed, bool closed, bool page, long long ms, bool on = true) {
            cq::Answers a;
            a.script_done = script;
            a.typed = typed;
            a.close_done = closed;
            a.page_asks = page;
            return cq::verdict(a, ms, on);
        };
        using V = cq::Verdict;
        CHECK(v(false, false, false, false, 0) == V::Wait && v(true, true, false, false, 100) == V::Wait &&
                  v(false, false, true, false, 100) == V::Wait,
              "r12-10: wait for both answers");
        CHECK(v(true, false, true, false, 100) == V::CloseNow && v(true, true, true, false, 100) == V::AskTyped,
              "r12-10: closed, or asked about the text");
        CHECK(v(true, true, false, true, 100) == V::PageAsks && v(true, true, false, true, 9000) == V::PageAsks,
              "r12-10: one box, the page's, and no time limit on it");
        CHECK(v(false, false, false, false, cq::kAnswerMs - 1) == V::Wait && v(false, false, false, false, cq::kAnswerMs) == V::CloseNow &&
                  v(true, false, false, false, cq::kAnswerMs) == V::CloseNow && v(true, true, false, false, cq::kAnswerMs) == V::AskTyped,
              "r12-10: a page that does not answer is closed");
        CHECK(v(true, true, true, false, 100, false) == V::CloseNow && v(false, false, true, false, 100, false) == V::CloseNow &&
                  v(true, true, false, false, cq::kAnswerMs, false) == V::CloseNow && v(true, true, false, true, 100, false) == V::PageAsks,
              "r12-10: switched off, only the page's own question");
        CHECK(cq::kAnswerMs == 1500 && cq::kDimAfterMs == 300, "r12-10: the times");
    }

    // ---- texts
    CHECK(cq::one_text(cq::name_of("Letter", "https://a.example/")) == "The text you typed on \"Letter\" is not sent or saved.",
          "r12-10: one tab");
    CHECK(cq::name_of(" \t ", "https://www.A.example/x") == "www.a.example" && cq::name_of("", "file:///tmp/a.html").empty() &&
              cq::one_text("") == "The text you typed on this page is not sent or saved." && cq::go_to("") == "Go to this page",
          "r12-10: no title, no site");
    CHECK(cq::name_of("<b>&\"x\"</b>\n\xE2\x80\xAE", "") == "<b>&\"x\"</b>", "r12-10: a title with markup stays plain text");
    CHECK(cq::name_of(std::string(40, 'a'), "") == std::string(40, 'a') &&
              cq::name_of(std::string(41, 'a'), "") == std::string(39, 'a') + "\xE2\x80\xA6",
          "r12-10: at most 40 signs");
    CHECK(cq::several_title(2, 9) == "2 of 9 tabs have text that is not saved" &&
              cq::several_title(1, 9) == "1 of 9 tabs has text that is not saved" &&
              cq::several_title(0, 9) == "0 of 9 tabs have text that is not saved",
          "r12-10: several tabs");

    // ---- the script, on a page made of plain objects
    const std::string js = cq::typed_text_js();
    CHECK(has(js, "var MIN=20;") && has(js, "hasBeenActive"), "r12-10: the script has the limit");
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] r12-10: no node here, the script is not run\n";
    } else {
        const fs::path dir = test_tmp_path("r12-10-script");
        fs::create_directories(dir);
        const fs::path file = dir / "run.js";
        {
            std::ofstream out(file, std::ios::binary);
            out << "function el(name,o){return Object.assign({nodeType:1,localName:name,value:'',defaultValue:'',disabled:false,"
                   "readOnly:false,attr:{},getAttribute:function(n){return this.attr[n]||null;}},o);}\n"
                   "function doc(list){return {querySelectorAll:function(){return list;}};}\n"
                   "function run(list,act){Object.defineProperty(globalThis,'navigator',{configurable:true,value:act===undefined?{}:"
                   "{userActivation:{hasBeenActive:act}}});globalThis.document=doc(list);return "
                << js
                << ";}\n"
                   "var t='x'.repeat(20),bad=[];function is(n,got,want){if(got!==want)bad.push(n);}\n"
                   "is('19',run([el('textarea',{value:'x'.repeat(19)})]),false);is('20',run([el('textarea',{value:t})]),true);\n"
                   "is('points',run([el('textarea',{value:'\\u{1F600}'.repeat(19)})]),false);\n"
                   "is('default',run([el('textarea',{value:t+'abc',defaultValue:t})]),false);\n"
                   "['text','email','url','tel','number'].forEach(function(k){is(k,run([el('input',{type:k,value:t})]),true);});\n"
                   "['search','password','hidden','checkbox'].forEach(function(k){is(k,run([el('input',{type:k,value:t})]),false);});\n"
                   "is('disabled',run([el('textarea',{value:t,disabled:true})]),false);\n"
                   "is('readonly',run([el('textarea',{value:t,readOnly:true})]),false);\n"
                   "is('searchbox',run([el('input',{type:'text',value:t,attr:{role:'searchbox'}})]),false);\n"
                   "is('searchform',run([el('input',{type:'text',value:t,parentNode:el('form',{attr:{action:'/search'}})})]),false);\n"
                   "is('shadow',run([el('div',{shadowRoot:doc([el('textarea',{value:t})])})]),true);\n"
                   "is('frame',run([el('iframe',{contentDocument:doc([el('textarea',{value:t})])})]),true);\n"
                   "is('untouched',run([el('textarea',{value:t})],false),false);is('touched',run([el('textarea',{value:t})],true),true);\n"
                   "is('error',run(null),false);\n"
                   "if(bad.length){console.log(bad.join(' '));process.exit(1);}\n";
        }
        const std::string command = "node '" + file.string() + "'";
        CHECK(std::system(command.c_str()) == 0, "r12-10: which fields count");
        fs::remove_all(dir, ec);
    }

    // ---- the setting
    {
        const fs::path dir = test_tmp_path("r12-10-settings");
        fs::create_directories(dir);
        const fs::path ini = UserConfig().config_path();
        const fs::path keep = dir / "config.before";
        const bool had = fs::copy_file(ini, keep, fs::copy_options::overwrite_existing, ec);
        UserConfig s;
        CHECK(s.ask_typed_text, "r12-10: on by default");
        s.ask_typed_text = false;
        s.save();
        UserConfig off;
        off.load();
        CHECK(!off.ask_typed_text, "r12-10: off is kept");
        if (had) fs::copy_file(keep, ini, fs::copy_options::overwrite_existing, ec);
        else fs::remove(ini, ec);
        fs::remove_all(dir, ec);
    }
    CHECK(horeyeus::page_messages::find("cfg_ask_typed:"), "r12-10: the message is on the list");
    CHECK(horeyeus::settings_follow::table().count("ask_typed_text") == 1, "r12-10: other windows know the setting");
#if defined(__linux__)
    {
        bool listed = false;
        for (const auto& k : horeyeus::changed_settings::all_known())
            listed = listed || (k.key == "ask_typed_text" && k.linux_only);
        CHECK(listed, "r12-10: listed under settings you changed");
        horeyeus::ExtensionsManager exts;
        const std::string page = horeyeus::build_settings_page_html(UserConfig(), exts, "browsing");
        const size_t window = page.find("data-post=\"cfg_confirm_close\""), typed = page.find("data-post=\"cfg_ask_typed\" checked"),
                     links = page.find("id=\"links-open\"");
        CHECK(window != std::string::npos && typed != std::string::npos && window < typed && typed < links,
              "r12-10: the switch stands after the question about the window, on");
    }
#endif
    return 0;
}
