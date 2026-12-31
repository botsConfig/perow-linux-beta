// Tests of item n2_01b. Included by tests/test_suite.cpp after the CHECK macro.
// Only the pure parts of profiles_gtk.hpp: the profile calls themselves belong to profiles.hpp.
#include "../src/profiles_gtk.hpp"

static int run_n2_01b_tests() {
    namespace pg = horeyeus::profiles_gtk;
    const std::string title = "Start \xE2\x80\x94 PEROW";
    CHECK(pg::titled(title, "main", "Main") == title, "n2_01b Main keeps its title");
    CHECK(pg::titled(title, "", "") == title, "n2_01b no profile, no suffix");
    CHECK(pg::titled(title, "work", "Work") == title + " (Work)", "n2_01b title ends with the profile name");
    CHECK(pg::titled(title, "p2", "Pr\xC3\xA1" "ce 2") == title + " (Pr\xC3\xA1" "ce 2)", "n2_01b name with accents and a space");
    CHECK(pg::titled(title, "work", "") == title, "n2_01b an unreadable name adds no empty brackets");

    CHECK(pg::menu_label_for("main", "Main") == "Profiles", "n2_01b menu entry in Main");
    CHECK(pg::menu_label_for("work", "Work") == "Profiles (Work)", "n2_01b menu entry names the profile");

    const std::vector<std::string> fresh = pg::child_args("/opt/perow/perow", "work", false);
    CHECK((fresh == std::vector<std::string>{"/opt/perow/perow", "--profile=work"}), "n2_01b a closed profile starts as its settings say");
    const std::vector<std::string> open = pg::child_args("/opt/perow/perow", "work", true);
    CHECK((open == std::vector<std::string>{"/opt/perow/perow", "--profile=work", "perow://home/"}), "n2_01b an open profile gets the start page");
    // Main is asked for by name too: the child inherits the environment of this profile.
    CHECK(pg::child_args("/opt/perow/perow", "main", false)[1] == "--profile=main", "n2_01b Main is named on the command line");
    return 0;
}
