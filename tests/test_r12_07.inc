// The PDF tools of a tab (pdf_tools.hpp): file names, what the viewer may report, what counts as saved and the script's
// guard. Included by tests/test_unit_4.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/pdf_tools.hpp"
#include "../src/help_page.hpp"
#include "../src/page_messages.hpp"

static int run_r12_07_tests() {
    namespace pdf = horeyeus::pdf_tools;
    using pdf::Word;

    // ---- names ----
    {
        auto from = [](const std::string& address) { return pdf::file_name(address, "", false); };
        CHECK(from("https://a.test/docs/contract.pdf?x=1/2#page=3") == "contract.pdf", "r12-07: the name of the address, without query");
        CHECK(from("https://a.test/") == "document.pdf" && from("https://a.test") == "document.pdf" &&
                  pdf::file_name("", "..", false) == "document.pdf" && from("data:application/pdf;base64,AAAA") == "document.pdf",
              "r12-07: no name gives document.pdf");
        CHECK(from("https://a.test/%C5%BEiadost.PDF") == "\xC5\xBEiadost.PDF", "r12-07: Unicode is decoded and .PDF stays");
        CHECK(from("https://a.test/a%2F..%2Fb.pdf") == "b.pdf" && pdf::file_name("", "../../etc\\x", false) == "x.pdf",
              "r12-07: no directories");
        CHECK(from("https://a.test/%FF.pdf") == "%FF.pdf", "r12-07: bytes that are not UTF-8 stay encoded");
        CHECK(pdf::file_name("https://a.test/z.pdf", "a\n\xE2\x80\xAE:b", false) == "a_b.pdf",
              "r12-07: the server's name wins; control and direction characters go");
        CHECK(pdf::file_name("", "a.pdf", true) == "a (edited).pdf", "r12-07: edited");
        CHECK(pdf::file_name("", "a (edited).pdf", true) == "a (edited).pdf" &&
                  pdf::file_name("", "a (edited)-1.pdf", true) == "a (edited)-1.pdf" &&
                  pdf::file_name("", "a (edited) (1).pdf", true) == "a (edited) (1).pdf",
              "r12-07: edited only once");
        std::string accents;
        for (int i = 0; i < 150; ++i) accents += "\xC3\xA9";  // 300 bytes
        const std::string cut = pdf::file_name("", accents + ".pdf", true);
        CHECK(cut.size() <= 200 && cut.size() >= 199 && cut.substr(cut.size() - 13) == " (edited).pdf" &&
                  pdf::detail::valid_utf8(cut),
              "r12-07: 200 bytes, cut between characters, the ending stays");
        const std::string brief = pdf::short_file_name(cut);
        std::size_t characters = 0;
        for (const char c : brief) characters += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
        CHECK(characters == 48 && brief.substr(brief.size() - 4) == ".pdf" && brief.find("\xE2\x80\xA6") != std::string::npos &&
                  pdf::detail::valid_utf8(brief) && pdf::short_file_name("a.pdf") == "a.pdf",
              "r12-07: short name");
        CHECK(pdf::is_viewer_blob("blob:webkit-pdfjs-viewer://pdfjs/1") && !pdf::is_viewer_blob("blob:https://a.test/1"),
              "r12-07: the viewer's blob");
    }

    // ---- messages ----
    {
        const std::string token = "0a1f";
        auto word = [&](const std::string& text) { return pdf::read_message(text, token).word; };
        CHECK(word("pdf-state:0a1f:changed") == Word::Changed && word("pdf-state:0a1f:saved") == Word::Saved &&
                  word("pdf-state:0a1f:clean") == Word::Clean && word("pdf-state:0a1f:failed") == Word::Failed,
              "r12-07: the words");
        CHECK(word("pdf-state:0a1e:changed") == Word::None && word("pdf-state:0a1:changed") == Word::None &&
                  word("pdf-state:0a1f:deleted") == Word::None && word("pdf-state:0a1f:changed ") == Word::None &&
                  word("pdf-state:0a1f:tools:" + std::string(200, ',')) == Word::None &&
                  pdf::read_message("pdf-state::changed", "").word == Word::None,
              "r12-07: wrong token, unknown, too long, no token");
        const pdf::Message tools = pdf::read_message("pdf-state:0a1f:tools:mark,rm,sign,mark,save", token);
        CHECK(tools.word == Word::Tools && tools.tools == (std::vector<std::string>{"mark", "sign", "save"}),
              "r12-07: known tools, each once");
    }

    // ---- what counts as saved ----
    {
        pdf::State s;
        CHECK(!s.unsaved() && !s.has_entries(), "r12-07: a new tab");
        s.on_word(Word::Changed);
        CHECK(s.unsaved() && s.has_entries(), "r12-07: changed");
        s.save_started();
        s.on_word(Word::Saved);
        CHECK(s.unsaved(), "r12-07: handed over is not yet saved");
        CHECK(s.save_finished(true) && !s.unsaved() && s.has_entries(), "r12-07: saved when the download finished");
        s.on_word(Word::Changed);
        s.save_started();
        s.on_word(Word::Saved);
        s.on_word(Word::Changed);
        CHECK(s.save_finished(true) && s.unsaved(), "r12-07: changed while saving");
        s.save_started();
        s.on_word(Word::Saved);
        CHECK(!s.save_finished(false) && s.unsaved(), "r12-07: the download failed");
        s.on_word(Word::Changed);
        s.on_word(Word::Failed);
        s.on_word(Word::Changed);
        s.save_started();
        CHECK(!s.save_finished(true) && s.unsaved(), "r12-07: the viewer failed and handed over the file without the entries");
        s.save_started();
        s.on_word(Word::Failed);
        CHECK(!s.save_finished(true) && s.unsaved(), "r12-07: a failure during a save");
        s.save_started();
        CHECK(s.save_finished(true) && s.unsaved(), "r12-07: finished before the viewer said saved");
        s.on_word(Word::Saved);
        CHECK(!s.unsaved(), "r12-07: saved, said late");
        s.on_word(Word::Changed);
        s.on_word(Word::Saved);
        CHECK(s.unsaved(), "r12-07: an old download does not count for a new change");
        s.on_word(Word::Clean);
        CHECK(!s.unsaved() && !s.has_entries(), "r12-07: clean");
        s.tools = {"mark"};
        s.on_word(Word::Changed);
        s.reset();
        CHECK(!s.unsaved() && !s.has_entries() && s.tools.empty(), "r12-07: reset");
    }

    // ---- script, command, texts ----
    {
        const std::string js = pdf::script("0a1f", false);
        CHECK(js.rfind("(function(){if(location.protocol!=='webkit-pdfjs-viewer:')return;", 0) == 0,
              "r12-07: the guard is the script's first statement");
        CHECK(pdf::script("", false).empty() && pdf::script("ab'", true).empty() && pdf::script("AB", false).empty(),
              "r12-07: no script without a token");
        CHECK(pdf::script("0a1f", true).find("priv=true") != std::string::npos && js.find("priv=false") != std::string::npos,
              "r12-07: private tabs");
        CHECK(pdf::command_js("0a1f", "sign").find("perowPdf:'0a1f',tool:'sign'") != std::string::npos &&
                  pdf::command_js("0a1f", "print").empty() && pdf::command_js("", "sign").empty(),
              "r12-07: the command");
        bool rows = pdf::menu_rows().size() == 5;
        for (const auto& row : pdf::menu_rows()) rows = rows && pdf::known_tool(row.tool);
        CHECK(rows, "r12-07: menu rows name tools of the script");
        CHECK(horeyeus::page_messages::find("pdf-state:") != nullptr, "r12-07: the message is listed");
#if defined(__linux__)
        bool help = false;
        for (const auto& e : horeyeus::help_page::entries())
            help = help || horeyeus::help_page::find_text(e).find("acrobat") != std::string::npos;
        CHECK(help, "r12-07: Help finds the PDF tools");
#endif
    }
    return 0;
}
