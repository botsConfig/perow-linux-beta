// Tests of M-04, the start page, feeds, profiles, apps and user scripts on macOS. Included by tests/test_unit_6.cpp;
// kRunOrder in tests/test_suite.cpp says when it runs. The parts that need no Apple class: the small app a website gets
// in ~/Applications, and the platform parts of the shared headers that only the Linux tests can run.
#include "../src/mac_app_bundle.hpp"
#include "../src/profiles_gtk.hpp"
#include "test_shared.hpp"

static int run_m04_tests() {
    namespace ma = horeyeus::mac_app;
    namespace fs = std::filesystem;

    // ---- a name as the name of a bundle ----
    CHECK(ma::bundle_stem("Example Mail") == "Example Mail", "m-04: an ordinary name stays");
    CHECK(ma::bundle_stem("a/b:c\td") == "a b c d", "m-04: a name is never a path");
    CHECK(ma::bundle_stem("..hidden") == "hidden" && ma::bundle_stem(" . ") == "App" && ma::bundle_stem("") == "App",
          "m-04: never a hidden file, never nothing");
    CHECK(ma::bundle_stem(std::string(99, 'a') + "\xC3\xA9" + std::string(20, 'b')) == std::string(99, 'a'),
          "m-04: a long name is cut between two letters");

    // ---- the script that starts the app ----
    CHECK(ma::shell_quote("a'b $(x)") == "'a'\\''b $(x)'", "m-04: nothing in an argument is read by the shell");
    const std::string script = ma::launch_script("/Applications/PEROW.app/Contents/MacOS/perow", "https://example.com/mail?a=1&b='2'", "main");
    CHECK(script == "#!/bin/sh\nexec '/Applications/PEROW.app/Contents/MacOS/perow' '--app=https://example.com/mail?a=1&b='\\''2'\\'''\n",
          "m-04: the program and the address, quoted");
    CHECK(ma::launch_script("/p", "https://example.com/", "0123456789ab").find(" --profile=0123456789ab ") != std::string::npos,
          "m-04: another profile is named");
    CHECK(ma::launch_script("/p", "file:///etc/passwd", "main").empty() && ma::launch_script("/p", "https://example.com/\nrm", "main").empty() &&
              ma::launch_script("", "https://example.com/", "main").empty() && ma::launch_script("/p", "https://example.com/", "../x").empty(),
          "m-04: nothing but a website in a known profile is started");

    // ---- Info.plist and icon ----
    const std::string plist = ma::info_plist("A <b> & c", "app_1", false);
    CHECK(plist.find("<string>A &lt;b&gt; &amp; c</string>") != std::string::npos && plist.find("CFBundleIconFile") == std::string::npos &&
              plist.find("com.horeyeus.perow.app.app-1") != std::string::npos,
          "m-04: the name is text, the identifier has no underscore, no icon is named when there is none");
    std::string png("\x89PNG\r\n\x1a\n", 8);
    png += std::string("\0\0\0\x0dIHDR\0\0\0\x80\0\0\0\x80\x08\x06\0\0\0\0\0\0\0", 25);
    const std::string icns = ma::icns_from_png(png);
    CHECK(icns.size() == 16 + png.size() && icns.compare(0, 4, "icns") == 0 && icns.compare(8, 4, "ic07") == 0 &&
              icns.compare(16, std::string::npos, png) == 0,
          "m-04: a picture of 128 pixels goes into the icon file as it is");
    std::string odd = png;
    odd[19] = 100;
    odd[23] = 100;
    CHECK(ma::icns_from_png(odd).empty() && ma::icns_from_png("GIF89a").empty(), "m-04: a size without a place, or no PNG, gives no icon");

#if !defined(_WIN32)  // folders, paths and rights of a Mac; the program never makes a bundle on Windows
    // ---- the folder ----
    CHECK(ma::apps_folder("/Users/x") == fs::path("/Users/x/Applications") && ma::apps_folder("rel").empty() && ma::apps_folder(nullptr).empty(),
          "m-04: only below an absolute home folder");
    const fs::path dir = test_tmp_path("horeyeus_test_m04_apps");
    std::error_code ec;
    fs::remove_all(dir, ec);
    horeyeus::site_apps::App app;
    app.id = "abc123";
    app.name = "Mail";
    app.url = "https://example.com/";
    app.profile = "main";
    CHECK(ma::write_bundle(dir, app, "/p", png), "m-04: the app is written");
    CHECK(fs::exists(dir / "Mail.app" / "Contents" / "MacOS" / "app", ec) && fs::exists(dir / "Mail.app" / "Contents" / "Info.plist", ec) &&
              fs::exists(dir / "Mail.app" / "Contents" / "Resources" / "app.icns", ec),
          "m-04: script, description and icon are there");
    CHECK((fs::status(dir / "Mail.app" / "Contents" / "MacOS" / "app", ec).permissions() & fs::perms::owner_exec) != fs::perms::none,
          "m-04: the script can be run");
    app.name = "Post";
    CHECK(ma::write_bundle(dir, app, "/p", "") && fs::exists(dir / "Post.app" / "Contents" / "Resources" / "app.icns", ec) &&
              !fs::exists(dir / "Mail.app", ec),
          "m-04: a new name renames the app and keeps its icon");
    // Somebody else's folder of the same name is never touched.
    fs::create_directories(dir / "Other.app" / "Contents", ec);
    app.id = "def456";
    app.name = "Other";
    CHECK(ma::write_bundle(dir, app, "/p", "") && fs::exists(dir / "Other (2).app" / "Contents" / "Info.plist", ec) &&
              !fs::exists(dir / "Other.app" / "Contents" / "Info.plist", ec),
          "m-04: a name that is taken gets a number");
    CHECK(ma::remove_bundle(dir, "def456", "0123456789ab") && fs::exists(dir / "Other (2).app", ec),
          "m-04: another profile's app is not removed");
    CHECK(ma::remove_bundle(dir, "def456", "main") && !fs::exists(dir / "Other (2).app", ec) && fs::exists(dir / "Other.app", ec),
          "m-04: remove takes only the app's own folder");
    fs::remove_all(dir, ec);
#endif

    CHECK(horeyeus::profiles_gtk::menu_label_for("main", "") == "Profiles", "m-04: Main has the plain menu entry");
    return 0;
}
