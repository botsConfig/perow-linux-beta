// Tests of item n1_09b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/blocked_report.hpp"
#include "../src/filter_hosts.hpp"
#include "../src/page_messages.hpp"
#include "../src/tools_pages.hpp"
#include "../src/ui_data.hpp"
#include "../src/ui_gaps.hpp"

static std::string n1_09b_file(const fs::path& p) {
    std::ifstream in(p);  // as the browser reads it: a text file, with the line ends of the system
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// The saved tracker log: not part of "since it was opened", kept by "save all", emptied by both ways of removing it.
static int n1_09b_saved_log() {
    const fs::path dir = test_tmp_path("n1-09b") / "saved";
    fs::create_directories(dir);
    const fs::path log = dir / "trackers.txt";
    { std::ofstream f(log); f << "doubleclick.net\nhotjar.com\n"; }
    {
        horeyeus::PrivacyManager pm;
        pm.init_directories(dir.string());
        CHECK(pm.stats().observed_trackers == 0 && pm.observed_trackers().empty(),
              "09b restored log: saved hosts are not counted as seen since the start");
        CHECK(pm.saved_trackers().size() == 2 && pm.saved_trackers().count("hotjar.com") == 1, "09b restored log: the saved hosts are listed apart");
        pm.observe_third_party_hosts({"criteo.com", "hotjar.com"});
        CHECK(pm.stats().observed_trackers == 2, "09b restored log: a saved host that is seen again counts");
        std::string said;
        pm.save_all_browsing_data({}, [&](const std::string& s) { said = s; });
        CHECK(n1_09b_file(log) == "criteo.com\ndoubleclick.net\nhotjar.com\n" && said.find("3 trackers") != std::string::npos,
              "09b restored log: saving writes the saved and the seen hosts, each once");
        pm.clear_trackers();  // Delete browsing data
        CHECK(pm.observed_trackers().empty() && pm.saved_trackers().empty() && pm.stats().observed_trackers == 0 && !fs::exists(log),
              "09b restored log: clearing empties both lists and deletes the log");
    }
    { std::ofstream f(log); f << "doubleclick.net\nhotjar.com\n"; }
    {
        horeyeus::PrivacyManager pm;
        pm.init_directories(dir.string());
        std::string said;
        pm.remove_trackers({}, [&](const std::string& s) { said = s; });
        CHECK(pm.saved_trackers().empty() && !fs::exists(log) && said.find("cleared 2 tracker hosts") != std::string::npos,
              "09b restored log: \"Remove trackers only\" empties the saved hosts too");
    }
    return 0;
}

static int n1_09b_counting() {
    horeyeus::PrivacyManager pm;
    pm.note_cookies_refused(".Ads.Example");
    pm.note_cookies_refused("ads.example");
    pm.note_cookies_refused("");
    const auto kept = pm.top_cookies_refused(5);
    CHECK(kept.size() == 1 && kept[0].first == "ads.example" && kept[0].second == 2, "09b: hosts kept from cookies are counted");
    CHECK(pm.top_blocked(5).empty(), "09b strict cookie blocking: it blocks no request, so the blocked number stays 0");
    pm.note_blocked("x.example");
    CHECK(pm.top_cookies_refused(5).size() == 1 && pm.top_blocked(5).size() == 1, "09b: the two numbers are apart");
    for (int i = 0; i < 10005; ++i) pm.note_blocked("h" + std::to_string(i) + ".example");
    pm.note_blocked("x.example");
    const auto top = pm.top_blocked(100000);
    CHECK(top.size() == 10000 && top[0].first == "x.example" && top[0].second == 2, "09b: a page cannot grow the counters without end");
    return 0;
}

static int n1_09b_list() {
    using horeyeus::HostIndex;
    const HostIndex list = HostIndex::from_list(
        "[Adblock Plus 2.0]\n! comment\n||ads.example^\r\n  ||Tracker.TEST^  \n||localhost^\n"
        "||path.example/banner^\n||dom.example^$domain=a.com\n||third.example^$third-party\n|https://start.example\nplain\n##.ad\n"
        "||allowed.example^\n@@||allowed.example^\n||cdn.example^\n@@||ok.cdn.example^$script\n"
        "||partly.example^\n@@||partly.example/js/\n||via.example^\n@@|https://via.example/x\n");
    CHECK(list.covers("ads.example") && list.covers("a.b.ads.example") && list.covers("tracker.test") && list.covers("localhost"),
          "09b list: a plain rule covers its host and the subdomains");
    CHECK(!list.covers("badads.example") && !list.covers("example") && !list.covers("127.0.0.1") && !list.covers(""),
          "09b list: a host the list does not name is not covered");
    CHECK(!list.covers("path.example") && !list.covers("dom.example") && !list.covers("third.example") && !list.covers("start.example"),
          "09b list: rules with a path, domain= or another limit do not count");
    CHECK(!list.covers("allowed.example") && !list.covers("sub.allowed.example"), "09b list: an exception takes the host out");
    CHECK(list.covers("cdn.example") && list.covers("other.cdn.example") && !list.covers("ok.cdn.example") && !list.covers("x.ok.cdn.example"),
          "09b list: a subdomain's exception leaves the parent");
    CHECK(!list.covers("partly.example") && !list.covers("via.example"), "09b list: a partial exception is not counted either");
    CHECK(!HostIndex().covers("ads.example") && !HostIndex::from_list("").covers("ads.example"), "09b list: without a list nothing is covered");

    std::string many;
    for (size_t i = 0; i <= HostIndex::kMaxHosts; ++i) many += "||h" + std::to_string(i) + ".test^\n";
    many += "@@||h7.test^\n";
    const HostIndex capped = HostIndex::from_list(many);
    CHECK(capped.covers("h0.test") && !capped.covers("h" + std::to_string(HostIndex::kMaxHosts) + ".test") && !capped.covers("h7.test"),
          "09b list: at most 200,000 hosts, and exceptions after them still count");
    return 0;
}

static int n1_09b_message() {
    namespace br = horeyeus::blocked_report;
    const auto hosts = br::parse("blocked-hosts:ads.example,<script>,a b,,\"q\",a/b,x_y.example," + std::string(254, 'a') + ",localhost");
    CHECK(hosts == (std::vector<std::string>{"ads.example", "x_y.example", "localhost"}), "09b hostile message: only host names are taken");
    std::string flood = br::kPrefix;
    for (int i = 0; i < 80; ++i) flood += "a.example,";
    CHECK(br::parse(flood).size() == 50, "09b hostile message: at most 50 hosts");
    CHECK(br::parse(std::string(br::kPrefix) + std::string(br::kMaxMessage, 'a')).empty() && br::parse("resources:a.example").empty() &&
              br::parse("blocked-hosts:").empty(),
          "09b hostile message: too long, another name or empty gives nothing");
    const std::string js = br::script();
    CHECK(js.find("addEventListener('error'") != std::string::npos && js.find("},true);") != std::string::npos &&
              js.find("'blocked-hosts:'") != std::string::npos && js.find("hosts.length<50") != std::string::npos &&
              js.find("sent>=20") != std::string::npos,
          "09b: the script listens in the capture phase and limits what it sends");
    const auto* m = horeyeus::page_messages::find(br::kPrefix);
    CHECK(m && m->ports == (horeyeus::page_messages::kLinux | horeyeus::page_messages::kMac), "09b: the message is listed for Linux and macOS");
    return 0;
}

static int n1_09b_report() {
    namespace ud = horeyeus::ui_data;
    const std::vector<std::pair<std::string, int>> blocked{{"localhost", 1}}, kept{{"a\"<b>.example", 2}}, none;
    const std::string json = ud::privacy_report_json(blocked, 0, 0, 0, false, &kept);
    CHECK(json.find("\"blocked_total\":1,") != std::string::npos && json.find("\"kept_total\":2,") != std::string::npos,
          "09b report: two totals");
    const std::string html = horeyeus::privacy_report_html(json);
    const size_t first = html.find("<h2>Trackers blocked this session</h2>");
    const size_t second = html.find("<h2>Trackers kept from storing cookies this session</h2>");
    CHECK(first != std::string::npos && second != std::string::npos && first < second, "09b report: each number under its own heading");
    CHECK(html.find("<p>At least <strong") != std::string::npos && html.find(">localhost</td><td>1</td>") > first &&
              html.find(">localhost</td><td>1</td>") < second,
          "09b report: the blocked number is a lower bound, with its hosts");
    CHECK(html.find("a&quot;&lt;b&gt;.example</td><td>2</td>") != std::string::npos && html.find("a\"<b>") == std::string::npos,
          "09b report: the second table is escaped");
    const std::string strict = horeyeus::privacy_report_html(ud::privacy_report_json(none, 0, 0, 0, false, &kept));
    CHECK(strict.find("Nothing has been blocked yet this session.") != std::string::npos && strict.find("At least") == std::string::npos &&
              strict.find("Times seen") != std::string::npos,
          "09b report: strict blocking alone shows 0 blocked");
    CHECK(horeyeus::privacy_report_html(ud::privacy_report_json(blocked, 0, 0)).find("kept from storing") == std::string::npos,
          "09b report: a port that gives one number keeps its page");
    const auto rows = horeyeus::ui_gaps::top_blocked_rows(kept, 3, " time", " times");
    CHECK(rows.size() == 1 && rows[0].size() > 7 && rows[0].compare(rows[0].size() - 7, 7, "2 times") == 0, "09b panel: rows of the second list");
    return 0;
}

// The parts of browser_ui.cpp that no test can call: what it counts and where the lists come from.
static int n1_09b_wiring() {
    const std::string src = n1_09b_file(fs::path(__FILE__).parent_path().parent_path() / "src" / "browser_ui.cpp");
    const size_t a = src.find("} else if (msg.rfind(\"resources:\", 0) == 0) {");
    const size_t b = src.find("} else if (msg.rfind(\"blocked-hosts:\", 0) == 0) {", a);
    CHECK(a != std::string::npos && b != std::string::npos, "09b: both message branches are found");
    CHECK(src.substr(a, b - a).find("note_blocked") == std::string::npos,
          "09b strict cookie blocking: hosts that did load are not counted as blocked");
    CHECK(src.find("if (g_filter_hosts.covers(h)) app->privacy_.note_blocked(h);", b) != std::string::npos,
          "09b list without the host: only what the loaded list names counts");
    const std::string loader = n1_09b_file(fs::path(__FILE__).parent_path().parent_path() / "src" / "gtk_ad_filter.hpp");
    CHECK(loader.find("loaded.hosts = HostIndex::from_serialized(std::move(data));") != std::string::npos &&
              loader.find("(trackers ? e.host.hosts->trackers : e.host.hosts->ads) = std::move(t->hosts);") != std::string::npos &&
              loader.find("*e.host.hosts = FilterHosts();") != std::string::npos,
          "09b: the host index changes with the loaded list");
    const std::string panel = n1_09b_file(fs::path(__FILE__).parent_path().parent_path() / "src" / "gtk_privacy_panel.hpp");
    CHECK(src.find("blocked_report::script()") != std::string::npos && src.find("app->privacy_.clear_trackers();") != std::string::npos &&
              src.find("v.from_saved.assign(privacy_.saved_trackers().begin(), privacy_.saved_trackers().end());") != std::string::npos &&
              panel.find("hosts(\"From saved data\", v.from_saved);") != std::string::npos,
          "09b: the report script, clearing and the saved list are wired");
    return 0;
}

static int run_n1_09b_tests() {
    return n1_09b_saved_log() || n1_09b_counting() || n1_09b_list() || n1_09b_message() || n1_09b_report() || n1_09b_wiring();
}
