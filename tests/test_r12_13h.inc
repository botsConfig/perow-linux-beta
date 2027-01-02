// The classic start page on the calm base and the card of the new look; the reskins keep their page. Included by
// tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
static int run_r12_13h_tests() {
    using horeyeus::UserConfig;
    const horeyeus::BookmarkManager none;
    auto has = [](const std::string& page, const char* part) { return page.find(part) != std::string::npos; };
    auto home = [&](const UserConfig& cfg, bool offer) {
        return horeyeus::build_home_page_html(none, cfg, nullptr, horeyeus::AccountSession(), nullptr, nullptr, nullptr, nullptr, offer);
    };

    UserConfig cfg;
    cfg.set_theme_by_name("ink");
    const std::string page = home(cfg, false);
    CHECK(has(page, "<body><div class=\"home\">") && !has(page, "class=\"home-top\""), "r12-13h: no navigation at the top");
    CHECK(page.find("href=\"perow://bookmarks/\">Bookmarks</a>") > page.find("</main>") && has(page, "href=\"perow://account/\">Sign in</a>"),
          "r12-13h: the five links stand at the bottom");
    CHECK(has(page, "<div class=\"home-art\" aria-hidden=\"true\">") && has(page, "class=\"pill-ico\""), "r12-13h: circle and search icon");
    CHECK(page.find("id=\"q\"") < page.find("id=\"eng-badge\""), "r12-13h: the engine stands behind the field");
    CHECK(has(page, ".hl .tile-icon{border-radius:var(--r-card)}") && !has(horeyeus::home_day::style(), ".home #home-date") &&
              has(horeyeus::home_day::style(), "body:not(.hl) #home-date{order:-1"),
          "r12-13h: a reskin keeps its tiles and the place of its date");
    CHECK(!has(page, "id=\"home-look\""), "r12-13h: no card unless asked for");

    UserConfig quiet = cfg;
    quiet.home_show_greeting = false;
    CHECK(!has(home(quiet, false), "<div class=\"home-art\""), "r12-13h: no circle with the greeting off");
    UserConfig coloured = cfg;
    coloured.home_background = "#102030";
    CHECK(!has(home(coloured, false), "<div class=\"home-art\""), "r12-13h: no circle on an own colour");

    const std::string asked = home(cfg, true);
    const size_t look = asked.find("id=\"home-look\""), news = asked.find("id=\"home-news\"");
    CHECK(look != std::string::npos && (news == std::string::npos || look < news), "r12-13h: the card stands first");
    CHECK(has(asked, "post('look-new')") && has(asked, "post('look-dismiss')"), "r12-13h: both buttons post");
    for (const auto& name : horeyeus::page_messages::posted_by(asked))
        CHECK(horeyeus::page_messages::find(name) != nullptr, "r12-13h: a listed name: " + name);
    return 0;
}
