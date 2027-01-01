// Tests of item n1_07b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/page_pictures.hpp"

static int run_n1_07b_tests() {
    namespace pp = horeyeus::page_pictures;
    using horeyeus::file_name_for;
    using horeyeus::parse_pick;

    // Wrong JSON and wrong shapes give nothing.
    for (const char* bad : {"", "nope", "[1,2]", "{\"a\":\"save\"}", "{\"a\":\"save\",\"items\":5}", "{\"a\":\"run\",\"items\":[{\"u\":\"https://a/b.png\"}]}",
                            "{\"a\":\"save\",\"items\":[{\"u\":\"https://a/b.png\"}]"})
        CHECK(parse_pick(bad).empty(), std::string("n1-07b: refused: ") + bad);
    const auto one = parse_pick("{\"a\":\"save\",\"items\":[{\"u\":\"https://a.example/p/cat.png?x=1\",\"i\":3}]}");
    CHECK(one.size() == 1 && one[0].url == "https://a.example/p/cat.png?x=1" && one[0].name == "cat.png", "n1-07b: one picture");
    CHECK(parse_pick("{\"a\":\"save\",\"items\":[{\"u\":\"https://a/b.png\",\"name\":\"../../x\"}]}")[0].name == "b.png",
          "n1-07b: a name sent by the page is not used");

    // Addresses that are not http or https: save also takes data pictures, copy does not.
    const std::string mixed = "\"items\":[{\"u\":\"blob:https://a/1\"},{\"u\":\"file:///etc/passwd\"},{\"u\":\"javascript:alert(1)\"},"
                              "{\"u\":\"data:text/html,x\"},{\"u\":\"data:\"},{\"u\":\"https://\"},{\"u\":\"https://a/b c.png\"},{\"u\":7},8,"
                              "{\"u\":\"data:image/png;base64,iVBOR\",\"i\":10},{\"u\":\"HTTP://a/q.gif\"}]}";
    const auto save = pp::parse_request("{\"a\":\"save\"," + mixed);
    CHECK(save.action == "save" && save.items.size() == 2 && save.left_out == 9, "n1-07b: save takes web and data pictures only");
    CHECK(save.items[0].name == "picture-10.png" && save.items[1].name == "q.gif", "n1-07b: a data picture is named by its place");
    const auto copy = pp::parse_request("{\"a\":\"copy\"," + mixed);
    CHECK(copy.items.size() == 1 && copy.items[0].url == "HTTP://a/q.gif" && copy.left_out == 10, "n1-07b: copy takes web addresses only");

    // Limits and double addresses.
    std::string many = "\"items\":[";
    for (int i = 0; i < 700; ++i) many += std::string(i ? "," : "") + "{\"u\":\"https://a/" + std::to_string(i) + ".png\"}";
    many += "]}";
    CHECK(parse_pick("{\"a\":\"save\"," + many).size() == 100, "n1-07b: 100 pictures saved at a time");
    CHECK(parse_pick("{\"a\":\"copy\"," + many).size() == 500, "n1-07b: 500 addresses copied");
    CHECK(parse_pick("{\"a\":\"save\",\"items\":[{\"u\":\"https://a/1.png\"},{\"u\":\"https://a/1.png\"},{\"u\":\"https://a/2.png\"}]}").size() == 2,
          "n1-07b: the same address once");
    CHECK(parse_pick("{\"a\":\"save\",\"items\":[{\"u\":\"https://a/" + std::string(pp::kMaxWebUrl, 'x') + "\"}]}").empty(),
          "n1-07b: an address longer than the limit is refused");
    CHECK(!pp::is_data_picture("data:image/png," + std::string(pp::kMaxDataUrl, 'A')), "n1-07b: a data picture over the limit");
    CHECK(parse_pick(std::string(pp::kMaxMessage + 1, ' ')).empty(), "n1-07b: a message over the limit");

    // Names.
    CHECK(file_name_for("https://a.example/", 7) == "picture-7" && file_name_for("https://a.example", 7) == "picture-7" &&
          file_name_for("https://a/dir/", 2) == "picture-2", "n1-07b: no last part");
    CHECK(file_name_for("https://a/image?id=3", 1) == "image" && file_name_for("https://a/x.jpg#top", 1) == "x.jpg", "n1-07b: without an ending, with a tail");
    CHECK(file_name_for("https://a/%2e%2e%2f%2e%2e%2fetc%2fpasswd", 1) == "passwd", "n1-07b: path signs in percent codes");
    CHECK(file_name_for("https://a/..%5c..%5cboot.png", 1) == "boot.png", "n1-07b: back slashes");
    CHECK(file_name_for("https://a/%2e%2e", 4) == "picture-4" && file_name_for("https://a/x%2F", 4) == "picture-4", "n1-07b: only dots or a slash");
    CHECK(file_name_for("https://a/.bashrc", 1) == "bashrc", "n1-07b: no hidden file");
    CHECK(file_name_for("https://a/a%00b%0a%1b%7f.png", 1) == "ab.png", "n1-07b: no control characters");
    CHECK(file_name_for("https://a/ab%e2%80%aegnp.png", 1) == "abgnp.png", "n1-07b: no direction override");
    CHECK(file_name_for("https://a/my%20cat%20%C3%A9.png", 1) == "my cat \xC3\xA9.png", "n1-07b: percent codes decoded");
    CHECK(file_name_for("https://a/%e9%zz.png", 1) == "_%zz.png", "n1-07b: broken bytes and broken codes");
    const std::string lon = file_name_for("https://a/" + std::string(400, 'n') + ".webp", 1);
    CHECK(lon.size() <= pp::kMaxName && lon.substr(lon.size() - 5) == ".webp", "n1-07b: a long name keeps its ending");
    CHECK(pp::final_name("image", "image/jpeg") == "image.jpg" && pp::final_name("cat.PNG", "image/jpeg") == "cat.PNG" &&
          pp::final_name("run.desktop", "image/png") == "run.desktop.png" && pp::final_name("a.sh", "text/html") == "a.sh.jpg",
          "n1-07b: the ending comes from what was sent");

    // Texts, the list address and the script.
    CHECK(pp::saving_text(3, 0) == "Saving 3 pictures." && pp::saving_text(1, 2) == "Saving 1 picture. 2 cannot be saved." &&
          pp::saving_text(0, 1) == "Nothing was saved. 1 cannot be saved.", "n1-07b: saving toast");
    CHECK(pp::copied_text(3) == "3 addresses copied." && pp::copied_text(1) == "1 address copied.", "n1-07b: copy toast");
    CHECK(pp::copy_lines({{"https://a/1", ""}, {"https://a/2", ""}}) == "https://a/1\nhttps://a/2", "n1-07b: one address a line");
    CHECK(pp::list_address("data:image/png;base64," + std::string(5000, 'A')) == "data:image/png;base64,\xE2\x80\xA6" &&
          pp::list_address("https://a/" + std::string(500, 'x')).size() == 510, "n1-07b: a data picture is not kept whole in the list");
    const horeyeus::ThemePalette pal = horeyeus::UserConfig{}.palette();
    const std::string css = pp::panel_css(pal), js = horeyeus::panel_script(pal);
    CHECK(css.find(":root{") == std::string::npos && css.find(":host{--bg:") != std::string::npos && css.find(".pp-grid{") != std::string::npos,
          "n1-07b: the variables stand on the host");
    CHECK(js.find("adoptedStyleSheets") != std::string::npos && js.find("innerHTML") == std::string::npos &&
          js.find("mode:'closed'") != std::string::npos && js.find("isTrusted") != std::string::npos, "n1-07b: how the panel is built");
    CHECK(pp::panel_words("en") == "{}" && horeyeus::panel_script(pal, "en") == js, "n1-07b: English needs no words");
    CHECK(pp::panel_words("de").find("\"Close\":\"" + horeyeus::ui_i18n::plain("de", "Close") + "\"") != std::string::npos &&
              horeyeus::ui_i18n::plain("de", "Close") != "Close" &&
              horeyeus::panel_script(pal, "de").find(pp::panel_words("de")) != std::string::npos,
          "n1-07b: the panel gets the words of the language");
    for (const std::string& text : pp::panel_texts())
        CHECK(js.find("t('" + text + "'") != std::string::npos, "n1-07b: the panel looks this text up: " + text);
#if defined(__linux__)  // only the Linux port has the picture panel
    const auto* action = horeyeus::keybinds::find_action("pictures");
    CHECK(action && std::string(action->label) == "Pictures on this page" &&
          std::string(horeyeus::shortcut_groups::group_of("pictures")) == "On the page", "n1-07b: the action");
#endif
    return 0;
}
