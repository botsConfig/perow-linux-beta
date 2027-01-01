// Saved passwords in web pages on macOS, the parts that run without Apple's classes (mac_sign_in_logic.hpp). Included by
// a test unit after CHECK.
#include "../src/mac_sign_in_logic.hpp"

static int run_m03_mac_sign_in_tests() {
    namespace hy = horeyeus;
    namespace ms = horeyeus::mac_sign_in;

    // The save listener: the shared one of the DevTools port, its way out is the handler of the vault's world.
    const std::string offer = ms::offer_script();
    CHECK(offer.rfind("window.perowVaultOut=function(j){", 0) == 0 && offer.find(hy::sign_in_port::offer_script()) != std::string::npos &&
              offer.find("window.webkit.messageHandlers.perowVault.postMessage(j)") != std::string::npos,
          "mac sign-in: the scan of a submit goes to the vault world's handler");

    CHECK(ms::private_tab(true, false, false, false) && ms::private_tab(false, true, false, false) &&
              ms::private_tab(false, false, true, false) && ms::private_tab(false, false, false, true) &&
              !ms::private_tab(false, false, false, false),
          "mac sign-in: isolated, Tor and app tabs are left alone");

    // Who sent a message, against the address the tab shows.
    CHECK(ms::origin_matches("https", "shop.example", 0, "https://shop.example/login?x=1") &&
              ms::origin_matches("https", "shop.example", 443, "https://shop.example/") &&
              ms::origin_matches("https", "shop.example", 8443, "https://shop.example:8443/a") &&
              ms::origin_matches("https", "::1", 8443, "https://[::1]:8443/a") &&
              ms::origin_matches("https", "[::1]", 0, "https://[::1]/a"),
          "mac sign-in: the page the tab shows is heard");
    CHECK(!ms::origin_matches("https", "shop.example", 0, "https://shop.example:8443/") &&
              !ms::origin_matches("https", "shop.example", 8443, "https://shop.example/") &&
              !ms::origin_matches("http", "shop.example", 0, "https://shop.example/") &&
              !ms::origin_matches("https", "evil.example", 0, "https://shop.example/") &&
              !ms::origin_matches("https", "", 0, "https://shop.example/") && !ms::origin_matches("file", "a", 0, "file:///a") &&
              !ms::origin_matches("https", "shop.example", 0, ""),
          "mac sign-in: another scheme, host or port is not");

    // What the list holds.
    hy::sign_in::State state;
    auto items = ms::items(state, "shop.example", {}, true);
    CHECK(items.size() == 2 && items[0].text == "No passwords are saved yet." && items[1].act == ms::Act::SetUp && items[1].action(),
          "mac sign-in: without a vault it offers to set one up");
    state.vault = true;
    items = ms::items(state, "shop.example", {}, false);
    CHECK(items.size() == 4 && items[1].kind == ms::Kind::Entry && items[2].act == ms::Act::Unlock && !items[2].action() &&
              items[3].kind == ms::Kind::Error,
          "mac sign-in: a locked vault asks for the master password, Unlock only once it is typed");
    CHECK(ms::stops(items, false) == std::vector<int>{1} && ms::stops(items, true).empty(),
          "mac sign-in: a busy field takes no keyboard");
    items = ms::items(state, "shop.example", {}, true);
    CHECK(items.back().act == ms::Act::Lock && !items.back().action(), "mac sign-in: nothing to lock while locked");
    state.unlocked = true;
    items = ms::items(state, "shop.example:8443", {{"i1", "anna"}, {"i2", ""}}, false);
    CHECK(items.size() == 3 && items[0].text == "Sign in on shop.example:8443" && items[1].id == "i1" && items[1].name &&
              items[2].muted && !items[2].name && items[2].text == "(no username)",
          "mac sign-in: the logins, the port in the heading");
    CHECK(ms::stops(items, false) == (std::vector<int>{1, 2}), "mac sign-in: Up and Down go through the logins");
    items = ms::items(state, "shop.example", {}, true);
    CHECK(items.size() == 4 && items[0].muted && items[2].act == ms::Act::Manage && items[3].act == ms::Act::Lock && items[3].action(),
          "mac sign-in: opened by hand it leads to the passwords page and locks");

    // Keys.
    CHECK(ms::key_of(53) == ms::Key::Escape && ms::key_of(126) == ms::Key::Up && ms::key_of(125) == ms::Key::Down &&
              ms::key_of(36) == ms::Key::Enter && ms::key_of(76) == ms::Key::Enter && ms::key_of(48) == ms::Key::Tab &&
              ms::key_of(49) == ms::Key::Space && ms::key_of(0) == ms::Key::Other,
          "mac sign-in: the keys of the list");
    ms::PressArm arm;
    arm.down(ms::Key::Enter, 1, true, true);
    CHECK(arm.up(ms::Key::Enter, 1) == -1, "mac sign-in: a held Enter chooses nothing");
    arm.down(ms::Key::Enter, 1, true, false);
    arm.down(ms::Key::Enter, 1, true, true);
    CHECK(arm.up(ms::Key::Space, 1) == -1 && arm.up(ms::Key::Enter, 1) == 1 && arm.up(ms::Key::Enter, 1) == -1,
          "mac sign-in: chosen once, when the key that went down comes up");
    arm.down(ms::Key::Space, 1, true, false);
    CHECK(arm.up(ms::Key::Space, 2) == -1 && arm.up(ms::Key::Space, 1) == -1, "mac sign-in: not when the focus moved on");
    return 0;
}
