// Tests of fix 15 of 2.9.0 (findings of tester D, two leftovers of fix 07). Included by tests/test_suite.cpp after the CHECK macro.

static bool f15_has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

// D-D1: a button of the privacy check-up, and a control further down that a line reads, both show the new state at once.
static int f15_checkup() {
    namespace pc = horeyeus::privacy_checkup;
    horeyeus::UserConfig cfg;
    for (const char* msg : {"cfg_strict_trk:1", "cfg_cleantrack:1"}) {
        pc::CheckItem it;
        it.message = msg;
        const std::string js = pc::detail::button_action(it);
        CHECK(f15_has(js, "chkKeep();post('" + it.message + "');setTimeout(()=>location.reload(),150)"),
              std::string("fix15-1: the card button loads Settings again after ") + msg);
    }
    for (const auto& it : pc::items(cfg))
        if (!it.message.empty())
            CHECK(f15_has(pc::detail::button_action(it), "location.reload()"), "fix15-1: every card button loads the page again: " + it.id);
#if defined(__linux__)
    const std::string card = pc::card_html(cfg);
    for (const char* sel : {"[data-post=cfg_https_only]", "[data-post=cfg_strict_trk]", "[data-post=cfg_cleantrack]", "[data-post=cfg_adblock]",
                            "[data-post=cfg_clear_cookies_exit]", "[data-post=cfg_websug]", "[data-post=cfg_restore_tabs]",
                            "[data-post=cfg_debuglogs]", "#cfg-block-popups"})
        CHECK(f15_has(card, sel), std::string("fix15-1: a change of this control rebuilds the card: ") + sel);
    CHECK(f15_has(card, "b.previousElementSibling.id==='cfg-filter-list'"), "fix15-1: saving the list file rebuilds the card");
#endif
    return 0;
}

static int run_fix_15_tests() {
    if (f15_checkup() != 0) return 1;
    return 0;
}
