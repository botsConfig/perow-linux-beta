// Tests of item n2_02a. Included by tests/test_suite.cpp after the CHECK macro.
// Pause and continue of downloads: the pure decisions, the joining of the two parts, the rows of the downloads page and the
// question before a window closes.
#include "../src/builtin_extra_pages.hpp"
#include "../src/close_guard.hpp"
#include "../src/download_resume.hpp"
#include "../src/page_actions.hpp"
#include "../src/page_messages.hpp"
#include "../src/port_common.hpp"

static int run_n2_02a_tests() {
    namespace hy = horeyeus;
    namespace dr = horeyeus::download_rows;
    namespace res = horeyeus::download_resume;
    namespace cg = horeyeus::close_guard;
    using Headers = std::map<std::string, std::string>;
    auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };
    const std::string date = "Tue, 01 Dec 2026 10:00:00 GMT";

    // ---- what the headers allow ----
    {
        const Headers good = {{"accept-ranges", "bytes"}, {"etag", "\"v1\""}, {"last-modified", date}};
        const res::Facts f = res::facts_of(good, 1000);
        CHECK(f.ok && f.total == 1000 && f.validator == "\"v1\"", "n2-02a: a strong ETag is the validator");
        CHECK(!res::facts_of(good, 0).ok, "n2-02a: without a length there is no Pause");
        const res::Facts weak = res::facts_of({{"accept-ranges", "bytes"}, {"etag", "W/\"v1\""}}, 1000);
        CHECK(!weak.ok && weak.validator.empty(), "n2-02a: a weak ETag alone is not enough");
        const res::Facts dated = res::facts_of({{"accept-ranges", " Bytes "}, {"etag", "W/\"v1\""}, {"last-modified", date}}, 1000);
        CHECK(dated.ok && dated.validator == date, "n2-02a: Last-Modified stands in for a weak ETag");
        const res::Facts none = res::facts_of({{"accept-ranges", "none"}, {"etag", "\"v1\""}}, 1000);
        CHECK(!none.ok && none.validator == "\"v1\"", "n2-02a: Accept-Ranges none; the validator is still told");
        CHECK(!res::facts_of({{"etag", "\"v1\""}}, 1000).ok, "n2-02a: no Accept-Ranges");
        CHECK(!res::facts_of({{"accept-ranges", "bytes"}, {"etag", "\"v1\""}, {"content-encoding", "gzip"}}, 1000).ok,
              "n2-02a: an encoded body cannot be continued");
        CHECK(res::facts_of({{"accept-ranges", "bytes"}, {"etag", "\"v1\""}, {"content-encoding", "identity"}}, 1000).ok,
              "n2-02a: identity is no encoding");
        CHECK(!res::facts_of({{"accept-ranges", "bytes"}}, 1000).ok, "n2-02a: no validator");
        CHECK(!res::facts_of({{"accept-ranges", "bytes"}, {"etag", "\"a\r\nCookie: x\""}}, 1000).ok &&
                  !res::facts_of({{"accept-ranges", "bytes"}, {"etag", std::string(1000, 'e')}}, 1000).ok,
              "n2-02a: a validator with a line break or far too long is not sent back");
    }

    // ---- the second request and its answer ----
    {
        CHECK(res::range_header(2097152) == "bytes=2097152-", "n2-02a: the Range value");
        CHECK(res::accept_answer(206, "bytes 100-999/1000", 100, 1000) && res::accept_answer(206, " Bytes 100-999/1000 ", 100, 1000),
              "n2-02a: the missing part");
        CHECK(!res::accept_answer(200, "bytes 100-999/1000", 100, 1000), "n2-02a: the whole file again is refused");
        CHECK(!res::accept_answer(206, "bytes 0-999/1000", 100, 1000), "n2-02a: a wrong start");
        CHECK(!res::accept_answer(206, "bytes 100-998/1000", 100, 1000), "n2-02a: a wrong end");
        CHECK(!res::accept_answer(206, "bytes 100-999/1001", 100, 1000) && !res::accept_answer(206, "bytes 100-999/*", 100, 1000),
              "n2-02a: a wrong or unknown total");
        CHECK(!res::accept_answer(206, "", 100, 1000) && !res::accept_answer(206, "bytes 1000-999/1000", 1000, 1000),
              "n2-02a: no Content-Range, or nothing missing");
    }

    // ---- joining the parts ----
    {
        const fs::path dir = test_tmp_path("perow-n2-02a");
        fs::create_directories(dir);
        const std::string dest = (dir / "big.bin").string(), part = res::part_path(dest), rest = res::rest_path(dest);
        CHECK(part == dest + ".perow-part" && rest == dest + ".perow-rest", "n2-02a: the part file names");
        auto put = [](const std::string& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; };
        auto read = [](const std::string& path) {
            std::ifstream in(path, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        };
        const std::string failed = "The parts could not be put together.";
        put(part, "hello ");
        put(rest, "world");
        CHECK(res::join_parts(part, rest, dest, 12) == failed && res::join_parts(part, rest, dest, 10) == failed &&
                  read(part) == "hello " && read(rest) == "world" && !fs::exists(dest),
              "n2-02a: a wrong size leaves both files untouched");
        put(dest, "mine");
        CHECK(res::join_parts(part, rest, dest, 11) == failed && read(dest) == "mine" && read(part) == "hello " && read(rest) == "world",
              "n2-02a: an existing file is never overwritten");
        fs::remove(dest);
        CHECK(res::join_parts(part, part, dest, 12) == failed && read(part) == "hello ", "n2-02a: a part is not joined with itself");
        CHECK(res::join_parts(part, rest, dest, 11).empty() && read(dest) == "hello world" && !fs::exists(part) && !fs::exists(rest),
              "n2-02a: joined under the final name, both parts gone");
        CHECK(res::join_parts(part, rest, dest + "2", 11) == failed && !fs::exists(dest + "2"), "n2-02a: missing parts");
    }

    // ---- row texts and buttons per state ----
    auto item = [](const std::string& status, uint64_t bytes) {
        return hy::DownloadItemInfo{7, "big.bin", "https://files.example.org/big.bin", "/d/big.bin", status, 0.25, bytes};
    };
    hy::DownloadLive live;
    live.total = 18874368;
    live.speed = 1205000;
    hy::DownloadLive can_pause = live, can_resume = live;
    can_pause.pausable = true;
    can_resume.resumable = true;
    {
        const auto run = item("downloading", 4404020);
        const std::string yes = hy::build_download_row_html(run, &can_pause), no = hy::build_download_row_html(run, &live);
        CHECK(has(yes, "class=\"btn btn-sm\" data-act=\"pause\" data-id=\"7\" aria-label=\"Pause big.bin\">Pause</button>") &&
                  yes.find("data-act=\"pause\"") < yes.find("data-act=\"cancel\"") && has(yes, "data-can=\"pause\""),
              "n2-02a: a running download that can be continued shows Pause before Cancel");
        CHECK(!has(no, "data-act=\"pause\"") && has(no, "data-act=\"cancel\"") && !has(no, "data-can="), "n2-02a: without that only Cancel");

        const auto paused = item("paused", 4404020);
        CHECK(dr::state_text(hy::download_state("paused")) == "Paused" && dr::second_line(paused, &can_resume) == "4.2 MB of 18 MB",
              "n2-02a: the words of a paused row, without speed");
        const std::string p = hy::build_download_row_html(paused, &can_resume);
        CHECK(has(p, "<div class=\"muted dl-line\"><span>Paused, 4.2 MB of 18 MB</span></div>"), "n2-02a: the paused line");
        CHECK(has(p, "data-act=\"resume\" data-id=\"7\" aria-label=\"Continue big.bin\">Continue</button>") &&
                  p.find("data-act=\"resume\"") < p.find("data-act=\"cancel\"") && !has(p, "<details"),
              "n2-02a: Continue and Cancel");
        CHECK(has(p, "class=\"pbar dl-still\"") && has(p, "aria-valuenow=\"25\"") && has(p, "aria-valuetext=\"Paused\""),
              "n2-02a: the bar stands still");

        const std::string s = hy::build_download_row_html(item("stopped", 4404020), &can_resume);
        CHECK(has(s, "<span class=\"dl-bad\">Stopped, 4.2 MB of 18 MB</span>") && has(s, ">Continue</button>") &&
                  has(s, "class=\"pbar dl-still\"") && !has(s, "aria-valuetext"),
              "n2-02a: a stopped row that can be continued");

        const std::string lost = hy::build_download_row_html(item("stopped", 0));
        CHECK(has(lost, "<span class=\"dl-bad\">Stopped</span>") && !has(lost, "pbar") && !has(lost, ">Continue</button>") &&
                  has(lost, "data-act=\"again\" data-id=\"7\" aria-label=\"Start big.bin again\">Start again</button>") &&
                  has(lost, "data-act=\"cancel\" data-id=\"7\">Remove</button>"),
              "n2-02a: the part is gone: Start again and Remove, no amount");

        const std::string joining = hy::build_download_row_html(item("finishing", 18874368), &live);
        CHECK(has(joining, "<span>Finishing\xE2\x80\xA6</span></div>") && has(joining, "width:100%") &&
                  has(joining, "data-act=\"cancel\" data-id=\"7\" disabled>Cancel</button>") && !has(joining, ">Pause</button>"),
              "n2-02a: joining the parts");

        for (const char* why : {"The file on the server changed.", "The parts could not be put together.", "The part that was loaded is gone.",
                                "The website did not send the file. Sign in there and start again."}) {
            const std::string row = hy::build_download_row_html(item(std::string("failed: ") + why, 0));
            CHECK(has(row, std::string("<span class=\"dl-bad\">") + why + "</span></div>") && has(row, ">Start again</button>") &&
                      has(row, ">Remove</button>") && !has(row, "Try again") && !has(row, "pbar"),
                  std::string("n2-02a: must start again: ") + why);
        }
        const std::string other = hy::build_download_row_html(item("failed: network down", 0));
        CHECK(has(other, "Try again") && !has(other, "Start again"), "n2-02a: any other failure stays as it was");
    }

    // ---- groups, Clear list, the data and the script of the page ----
    {
        hy::UserConfig cfg;
        cfg.bridge_token = "tok02a";
        const std::vector<hy::DownloadItemInfo> list = {item("paused", 100), item("stopped", 100), item("finishing", 100)};
        const std::string page = hy::build_downloads_page_html(list, cfg);
        CHECK(has(page, "data-dl-group=\"running\"><h3") && has(page, "data-dl-group=\"finished\" hidden>") &&
                  has(page, "onclick=\"dlClear()\" disabled>Clear list"),
              "n2-02a: paused and stopped rows stay under Downloading and are nothing to clear");
        std::vector<hy::DownloadItemInfo> cleared = list;
        cleared.push_back(item("completed", 100));
        hy::port::drop_finished_downloads(cleared);
        CHECK(cleared.size() == 3, "n2-02a: Clear list keeps them");

        hy::DownloadLiveMap now;
        now[7] = can_resume;
        const std::string json = hy::build_downloads_rows_json({item("paused", 4404020)}, &now);
        CHECK(has(json, "\"status\":\"paused\"") && has(json, "\"lead\":\"Paused, 4.2 MB of 18 MB\",\"line2\":\"\"") &&
                  has(json, "\"can\":\"resume\""),
              "n2-02a: the script gets the same texts and buttons");
        for (const char* t : {"download-pause:", "download-resume:", "id=\"dl-say\" role=\"status\"", "'Continued'", "aria-disabled",
                              "@media(max-width:640px){.dl-row{flex-wrap:wrap}"})
            CHECK(has(page, t), std::string("n2-02a: in the page: ") + t);
        for (const char* name : {"download-pause:", "download-resume:"}) {
            CHECK(hy::page_messages::find(name) != nullptr, std::string("n2-02a: on the whitelist: ") + name);
            const auto& direct = hy::page_actions::live_page_messages();
            CHECK(std::find(direct.begin(), direct.end(), name) != direct.end(), std::string("n2-02a: no reload for ") + name);
        }
    }

    // ---- the question before a window closes ----
    {
        const std::vector<hy::DownloadItemInfo> kept = {item("paused", 100)};
        CHECK(!cg::must_ask(cg::running(kept, {})), "n2-02a: a paused download of a normal tab is saved: no question");
        CHECK(cg::running({item("finishing", 100)}, {}).count == 1, "n2-02a: a download being put together is not over yet");
        const cg::Running one = cg::running(kept, {7});
        CHECK(cg::must_ask(one) && one.count == 0 && cg::heading(one) == "1 paused download will be lost." && cg::detail(one).empty(),
              "n2-02a: a paused download of a private tab is lost");
        auto other = item("paused", 100), third = item("paused", 100), going = item("downloading", 100);
        other.id = 8;
        third.id = 9;
        going.id = 10;
        CHECK(cg::heading(cg::running({kept[0], other, third}, {7, 8, 9})) == "3 paused downloads will be lost.", "n2-02a: three of them");
        const cg::Running both = cg::running({kept[0], going}, {7});
        CHECK(cg::heading(both) == "1 file is still downloading\n1 paused download will be lost.", "n2-02a: a sentence of its own");
    }
    return 0;
}
