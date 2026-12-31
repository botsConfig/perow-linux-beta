// Tests of item n1_10c. Included by tests/test_suite.cpp after the CHECK macro.
#if defined(__linux__)
#include <fcntl.h>
#include <signal.h>
#endif
static int run_n1_10c_tests() {
#if defined(__linux__)
    namespace up = horeyeus::updater;
    const fs::path base = test_tmp_path("n1-10c");
    fs::create_directories(base / "share" / "perow" / "app");
    fs::create_directories(base / "tree" / "perow-linux");
    const fs::path data = fs::canonical(base / "share" / "perow");
    const fs::path app = data / "app";

    // The running browser is a real program inside app/, so the kernel itself says where it is after an update.
    fs::copy_file("/bin/sleep", app / "perow");
    std::ofstream(app / "perow-launcher") << "old";
    fs::create_directories(base / "tree" / "perow-linux" / "assets");
    for (const char* f : {"perow", "perow-launcher", "horeyeus-udp", "chatd", "goruntime.wasm", "app.wasm",
                          "assets/perow-mark.svg"})
        std::ofstream(base / "tree" / "perow-linux" / f) << "updated";
    const fs::path package = base / "update.tar.gz";
    CHECK(up::detail::run_argv({"tar", "-czf", package.string(), "-C", (base / "tree").string(), "perow-linux"},
                               nullptr, nullptr), "n1_10c: build a stand-in package");

    struct Running {
        pid_t pid = -1;
        ~Running() {
            if (pid > 0) { ::kill(pid, SIGKILL); ::waitpid(pid, nullptr, 0); }
        }
    } browser;
    int started[2]{-1, -1};
    CHECK(::pipe2(started, O_CLOEXEC) == 0, "n1_10c: pipe");
    const std::string program = (app / "perow").string();
    browser.pid = ::fork();
    if (browser.pid == 0) {
        ::execl(program.c_str(), "sleep", "60", static_cast<char*>(nullptr));
        ::_exit(127);
    }
    ::close(started[1]);
    char byte = 0;
    CHECK(::read(started[0], &byte, 1) == 0, "n1_10c: the stand-in browser runs");  // closed by exec
    ::close(started[0]);
    // What /proc/self/exe names inside that process, and what platform::executable_dir() returns there.
    const auto running_link = [&browser] {
        std::error_code link_ec;
        return fs::read_symlink("/proc/" + std::to_string(browser.pid) + "/exe", link_ec).string();
    };
    const auto running_dir = [&running_link] { return fs::path(running_link()).parent_path(); };
    CHECK(running_dir() == app, "n1_10c: it runs from app/");

    const up::ReleaseManifest man{up::kHorEyeUsVersion, "https://horeyeus.com/p", up::sha256_file(package), "p.tar.gz"};
    std::string err;
    CHECK(up::apply_update_package(package, man, app, data.string(), err), "n1_10c: first update applies: " + err);
    CHECK(running_dir() == data / "app.backup" && !fs::exists(data / "app.backup"),
          "n1_10c: after an update the running browser is in a folder that is gone: " + running_dir().string());
    CHECK(horeyeus::find_program(horeyeus::live_app_dir(running_dir()), horeyeus::kLauncherNames) == app / "perow-launcher",
          "n1_10c: a second check before the restart finds the launcher");
    // Ctrl+N and a torn-off tab start this program again, and the default browser entry is matched against it.
    const fs::path window = horeyeus::live_program(running_link());
    CHECK(window == app / "perow" && ::access(window.c_str(), X_OK) == 0,
          "n1_10c: after an update a new window starts the program in app/: " + window.string());
    // The Go runtime and helpers, and the logo and window icon.
    for (const char* f : {"horeyeus-udp", "chatd", "goruntime.wasm", "app.wasm"})
        CHECK(horeyeus::find_go_file_from(running_dir(), f) == (app / f).string(),
              std::string("n1_10c: after an update the browser finds ") + f);
    CHECK(fs::is_regular_file(horeyeus::live_app_dir(running_dir()) / "assets" / "perow-mark.svg"),
          "n1_10c: after an update the browser finds its logo");

    // Without an update every lookup is as before.
    CHECK(horeyeus::live_program((app / "perow").string()) == app / "perow", "n1_10c: the running program is itself");
    CHECK(horeyeus::live_program((base / "usr" / "perow").string() + " (deleted)") == base / "usr" / "perow",
          "n1_10c: a program replaced in place is started from its place");
    CHECK(horeyeus::find_go_file_from(app, "chatd") == (app / "chatd").string() &&
          horeyeus::find_go_file_from(base / "elsewhere", "chatd").empty(), "n1_10c: helpers are looked for as before");
    // The earlier program name, gone from the update: the browser of the new app/ is started.
    CHECK(horeyeus::live_program((data / "app.backup" / "horeyeus-base").string() + " (deleted)") == app / "perow",
          "n1_10c: a browser started under the earlier name opens windows after an update");
    // Nothing is started from anywhere else: no program in app/, or no app/ of this installation, changes nothing.
    fs::create_directories(base / "half" / "app");
    std::ofstream(base / "half" / "app" / "perow-launcher") << "x";
    const fs::path gone = base / "half" / "app.backup" / "perow";
    CHECK(horeyeus::live_program(gone.string() + " (deleted)") == gone, "n1_10c: no browser in app/, no window");
    const fs::path lost = base / "none" / "app.backup" / "perow";
    CHECK(horeyeus::live_program(lost.string() + " (deleted)") == lost &&
          horeyeus::find_go_file_from(lost.parent_path(), "chatd").empty(), "n1_10c: no app/ beside it, nothing found");

    // That launcher runs from the new app/: it stages in the same data folder and has nothing left to apply.
    const std::vector<fs::path> legacy = {base / "share" / "horeyeus-base", base / "share" / "prowseir-base"};
    const std::string root = up::staging_root(horeyeus::live_app_dir(running_dir()), data.string(), legacy);
    CHECK(root == data.string(), "n1_10c: the current folder is the data folder: " + root);
    CHECK(!up::should_apply_update(man, up::read_installed_version(root), up::read_installed_sha256(root)),
          "n1_10c: the second check finds PEROW up to date");
    // The package applied again while the same process still runs.
    CHECK(up::apply_update_package(package, man, app, data.string(), err), "n1_10c: second update applies: " + err);
    CHECK(!fs::exists(data / "app.backup") &&
          horeyeus::find_program(horeyeus::live_app_dir(running_dir()), horeyeus::kLauncherNames) == app / "perow-launcher",
          "n1_10c: after a second update the launcher is still found");

    // An app.backup that is still there is used as it is, and so is every other folder.
    fs::create_directories(data / "app.backup");
    CHECK(horeyeus::live_app_dir(data / "app.backup") == data / "app.backup", "n1_10c: an app.backup that exists is kept");
    fs::remove(data / "app.backup");
    CHECK(horeyeus::live_app_dir(app) == app && horeyeus::live_app_dir(base / "elsewhere") == base / "elsewhere",
          "n1_10c: other folders are unchanged");
    CHECK(horeyeus::live_app_dir(base / "app.backup") == base / "app.backup", "n1_10c: no launcher beside it, unchanged");

    // The launcher's staging folder: the folder it runs from, among the current and the earlier ones.
    for (const fs::path& r : legacy) {
        fs::create_directories(r / "app");
        CHECK(up::staging_root(r / "app", data.string(), legacy) == r.string(),
              "n1_10c: an install under an earlier folder is updated there: " + r.filename().string());
    }
    CHECK(up::staging_root(app, data.string(), legacy) == data.string(), "n1_10c: beside earlier folders, the current one");
    fs::create_directory_symlink(legacy[1] / "app", base / "link");
    CHECK(up::staging_root(base / "link", data.string(), legacy) == legacy[1].string(), "n1_10c: a link to the folder");
    CHECK(up::staging_root(base / "elsewhere", data.string(), legacy) == data.string(),
          "n1_10c: an unknown folder stages in the data folder");

    // Without a launcher beside this program. (A full build may have one: it is never run from a test.)
    CHECK(!horeyeus::find_program(horeyeus::platform::executable_dir(), horeyeus::kLauncherNames).empty() ||
          horeyeus::port::run_update_check("https://horeyeus.com/p") ==
              "The updater is missing. Download PEROW again from horeyeus.com.",
          "n1_10c: the message without a launcher");
#endif
    return 0;
}
