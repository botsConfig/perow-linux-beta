// Tests of "Stay signed in" beside the cookies (kept_storage.hpp): page storage of the chosen sites, the copies an
// earlier Windows version made of the whole engine profile, a saved session's cookies, and the "#card" of a link.
// Included by tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs. The values are made up.
#include "../src/kept_storage.hpp"
#include "../src/port_common.hpp"

static int run_w12_tests() {
    namespace ks = horeyeus::kept_storage;
    namespace kc = horeyeus::kept_cookies;
    std::error_code ec;
    const fs::path base = test_tmp_path("horeyeus_test_w12");
    fs::remove_all(base, ec);
    const auto put = [](const fs::path& file, const std::string& text) {
        std::error_code made;
        fs::create_directories(file.parent_path(), made);
        std::ofstream(file, std::ios::binary) << text;
    };
    const auto there = [](const fs::path& p) { std::error_code gone; return fs::exists(p, gone); };

    // ---- page storage of the chosen sites ----
    const std::string saved = (base / "saved_data").string();
    put(ks::storage_file(saved, "app.alpha.example"), "{}");
    put(ks::storage_file(saved, "bravo.example"), "{\"t\":\"1\"}");
    CHECK(ks::read_storage(saved, "app.alpha.example").empty() && ks::read_storage(saved, "bravo.example") == "{\"t\":\"1\"}",
          "w12: an empty copy is no copy");
    CHECK(ks::read_storage(saved, "..").empty() && !ks::plain_host("a/b") && !ks::plain_host(".x") && !ks::plain_host("a..b"),
          "w12: a host never leaves the folder");
    ks::update_storage(saved, "app.alpha.example", "{\"token\":\"made-up\"}");
    CHECK(ks::read_storage(saved, "app.alpha.example") == "{\"token\":\"made-up\"}", "w12: what the site holds now is kept");
    ks::update_storage(saved, "app.alpha.example", "");
    CHECK(!ks::read_storage(saved, "app.alpha.example").empty(), "w12: a page that was not read keeps the copy");
    ks::update_storage(saved, "new.example", "{\"a\":\"b\"}");
    CHECK(!there(ks::storage_file(saved, "new.example")), "w12: only a copy that was asked for is written");
    ks::update_storage(saved, "app.alpha.example", "{}");
    CHECK(!there(ks::storage_file(saved, "app.alpha.example")), "w12: signed out: the copy goes");
    put(ks::storage_file(saved, "app.alpha.example"), "{\"a\":\"b\"}");
    ks::remove_storage(saved, "alpha.example");
    CHECK(!there(ks::storage_file(saved, "app.alpha.example").parent_path()) && there(ks::storage_file(saved, "bravo.example")),
          "w12: forgetting a site takes its hosts' copies and no other");
    ks::remove_storage(saved, "");
    CHECK(!there(ks::storage_file(saved, "bravo.example")), "w12: all copies go");

    // ---- an older copy of the whole engine profile ----
    const fs::path copy = ks::copy_dir(saved), def = copy / "EBWebView" / "Default";
    CHECK(ks::copy_kind(saved) == ks::Copy::None && !ks::seed_cookies(saved, (base / "run0").string()), "w12: no copy");
    put(def / "History", "https://bravo.example/page");
    put(def / "Login Data", "x");
    put(def / "Cache" / "data_0", "x");
    put(def / "Local Storage" / "leveldb" / "000003.log", std::string("META:https://alpha.example\0token", 32));
    put(copy / "EBWebView" / "Local State", "key");
    CHECK(ks::copy_kind(saved) == ks::Copy::Old, "w12: without tabs.txt it is an older copy");
    const fs::path run = base / "run" / "data";
    CHECK(!ks::seed_cookies(saved, run.string()) && !there(run), "w12: a copy without cookies gives the run nothing");
    CHECK(ks::copy_holds_storage_of(saved, {"alpha.example"}) && !ks::copy_holds_storage_of(saved, {"charlie.example"}) &&
              !ks::copy_holds_storage_of(saved, {}),
          "w12: whether a chosen site's storage goes with the copy");
    put(def / "IndexedDB" / "https_delta.example_0.indexeddb.leveldb" / "LOG", "");
    CHECK(ks::copy_holds_storage_of(saved, {"delta.example"}), "w12: a site's own database folder counts");
    put(def / "Network" / "Cookies", "jar");
    CHECK(ks::seed_cookies(saved, run.string()) && there(run / "EBWebView" / "Default" / "Network" / "Cookies") &&
              there(run / "EBWebView" / "Local State") && !there(run / "EBWebView" / "Default" / "History") &&
              !there(run / "EBWebView" / "Default" / "Login Data") && !there(run / "EBWebView" / "Default" / "Local Storage") &&
              !there(run / "EBWebView" / "Default" / "Cache"),
          "w12: only the cookies and their key reach the run");
    CHECK(ks::remove_copy(saved) && !there(copy) && ks::remove_copy(saved), "w12: the copy is deleted");

    // ---- "Save all session data": its own promise, without caches ----
    const fs::path profile = base / "profile";
    put(profile / "EBWebView" / "Default" / "Local Storage" / "leveldb" / "1.log", "https://alpha.example");
    put(profile / "EBWebView" / "Default" / "Cache" / "data_0", "x");
    put(profile / "EBWebView" / "Default" / "Code Cache" / "js" / "a", "x");
    put(profile / "EBWebView" / "Default" / "Network" / "Cookies", "jar");
    put(saved + "/tabs.txt", "https://alpha.example/\n");
    ks::copy_profile(profile, copy, false);
    CHECK(ks::copy_kind(saved) == ks::Copy::Session && there(def / "Local Storage" / "leveldb" / "1.log") &&
              !there(def / "Cache") && !there(def / "Code Cache") && !there(def / "Network" / "Cookies"),
          "w12: a saved session holds no cache; its cookies are written apart");
    CHECK(!ks::seed_cookies(saved, run.string() + "2") && !ks::copy_holds_storage_of(saved, {"alpha.example"}),
          "w12: a saved session is not taken for an older copy");
    kc::Cookie a, b;
    a.name = "sid"; a.value = "made-up-a"; a.domain = ".alpha.example"; a.path = "/"; a.http_only = true; a.same_site = 2;
    b.name = "sid"; b.value = "made-up-b"; b.domain = "www.bravo.example"; b.path = "/"; b.expires = 4000000000LL; b.secure = true;
    CHECK(ks::write_session_cookies(saved, {a, b}), "w12: the session's cookies are written");
    auto read = ks::read_session_cookies(saved, 1000);
    CHECK(read.size() == 2 && kc::same_cookie(read[0], a) && read[0].http_only && read[0].same_site == 2 && read[0].expires == 0 &&
              kc::same_cookie(read[1], b) && read[1].secure && read[1].expires == 4000000000LL,
          "w12: and come back as they were, session cookies too");
    CHECK(kc::saved_session_has_cookies(saved), "w12: the check-up sees them");
    ks::forget_in_session(saved, "alpha.example");
    read = ks::read_session_cookies(saved, 1000);
    CHECK(read.size() == 1 && read[0].value == "made-up-b" && !there(def / "Local Storage"),
          "w12: forgetting a site takes it out of the saved session");
    ks::clear_session(saved, false);
    CHECK(ks::read_session_cookies(saved, 1000).empty(), "w12: clearing cookies reaches the saved session");
    ks::write_session_cookies(saved, {a});
    kc::remove_saved_cookie_files(saved);
    CHECK(!there(ks::session_cookie_file(saved)), "w12: so does the setting that deletes them at closing");

    // ---- what the user is told ----
    CHECK(kc::stays_message("alpha.example") == "You stay signed in on alpha.example, also after closing PEROW." &&
              kc::forgets_message("alpha.example") == "PEROW forgets your sign-in on alpha.example when this window closes.",
          "w12: the words are the same on every system");

    // ---- the "#card" of a link to a built-in page ----
    using horeyeus::port::page_fragment_script;
    CHECK(page_fragment_script("perow://settings/?tab=privacy#stay-signed-in") ==
              "<script>try{history.replaceState(null,'','#stay-signed-in')}catch(_){}</script>",
          "w12: the fragment is handed to the page");
    for (const char* none : {"perow://settings/?tab=privacy", "perow://settings/#", "perow://x/#a'b", "perow://x/#</script>",
                             "perow://x/#a b", "perow://x/#a%27"})
        CHECK(page_fragment_script(none).empty(), std::string("w12: no script for ") + none);

    fs::remove_all(base, ec);
    return 0;
}
