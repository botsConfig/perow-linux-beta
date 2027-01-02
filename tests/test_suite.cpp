// The test program (make test): how it starts and the order in which the test files run. The tests are in the
// test_*.inc files. Each test_unit_N.cpp includes some of them and names their functions with TEST_FILE, so that the
// units compile side by side and a change to one test file rebuilds one unit.
//
// A new test file: include it in one test_unit_N.cpp with a TEST_FILE line under it, and add the name of its function
// to kRunOrder below. The program fails when the two do not agree. A test file relies on no other test file: helpers
// that more than one of them uses are in test_shared.hpp.
#include "test_common.hpp"

int test_emit_html(const fs::path& output);  // test_core_emit.inc

// Code under test saves to the default profile path, so point that at a throwaway folder: a test run must never
// touch the settings of the person who runs it.
static fs::path use_throwaway_profile() {
    const fs::path dir = test_tmp_path("horeyeus-test-profile");
    fs::remove_all(dir);
    fs::create_directories(dir);
#if defined(_WIN32)
    _putenv_s("LOCALAPPDATA", dir.string().c_str());
#elif defined(__APPLE__)
    setenv("HOME", dir.string().c_str(), 1);
#else
    setenv("XDG_DATA_HOME", dir.string().c_str(), 1);
#endif
    return dir;
}

static const char* const kRunOrder[] = {
    "run_core_config_tests",
    "run_core_toolbar_tests",
    "run_core_address_tests",
    "run_core_site_tests",
    "run_vault_tests",
    "run_data_import_tests",
    "run_ai_tests",
    "run_ai_net_tests",
    "run_debug_log_tests",
    "run_ai_service_tests",
    "run_ai_page_tests",
    "run_ai_bridge_tests",
    "run_ai_browse_notes_tests",
    "run_ai_notes_plan_tests",
    "run_ai_local_setup_tests",
    "run_passkey_tests",
    "run_pkg1_tests",
    "run_pkg2_tests",
    "run_pkg3_tests",
    "run_pkg4_tests",
    "run_tools_tests",
    "run_scripts_tests",
    "run_notes_tests",
    "run_logic_a_tests",
    "run_logic_b_tests",
    "run_logic_c_tests",
    "run_logic_d_tests",
    "run_logic_e_tests",
    "run_r2_pages_tests",
    "r2_import_tests",
    "r2_vault_tests",
    "run_b1_01_tests",
    "run_b1_02_tests",
    "run_b1_03_tests",
    "run_b1_04_tests",
    "run_b1_05_tests",
    "run_b1_06_tests",
    "run_b1_07_tests",
    "run_b1_08_tests",
    "run_b1_09_tests",
    "run_b1_10_tests",
    "run_b1_11_tests",
    "run_b1_12_tests",
    "run_b1_13_tests",
    "run_b2_01_tests",
    "run_b2_02_tests",
    "run_b2_03_tests",
    "run_b2_04_tests",
    "run_b2_05_tests",
    "run_b2_06_tests",
    "run_b2_07_tests",
    "run_b2_08_tests",
    "run_b2_09_tests",
    "run_b2_10_tests",
    "run_b2_11_tests",
    "run_b2_12_tests",
    "run_b2_13_tests",
    "run_b3_01_tests",
    "run_b3_02_tests",
    "run_b3_03_tests",
    "run_b3_04_tests",
    "run_b3_05_tests",
    "run_b3_06_tests",
    "run_b3_07_tests",
    "run_b3_08_tests",
    "run_b3_09_tests",
    "run_b3_10_tests",
    "run_b3_11_tests",
    "run_b3_12_tests",
    "run_b3_13_tests",
    "run_f01_tests",
    "run_f02_tests",
    "run_f03_tests",
    "run_f04_tests",
    "run_f05_tests",
    "run_text_util_tests",
    "run_n1_01a_tests",
    "run_n1_01b_tests",
    "run_n1_02a_tests",
    "run_n1_02b_tests",
    "run_n1_03a_tests",
    "run_n1_03b_tests",
    "run_n1_03c_tests",
    "run_n1_04_tests",
    "run_n1_05a_tests",
    "run_n1_05b_tests",
    "run_n1_06_tests",
    "run_n1_07a_tests",
    "run_n1_07b_tests",
    "run_n1_08_tests",
    "run_n1_09a_tests",
    "run_n1_09b_tests",
    "run_n1_09c_tests",
    "run_n1_10a_tests",
    "run_n1_10b_tests",
    "run_n1_10c_tests",
    "run_fix_01_tests",
    "run_fix_02_tests",
    "run_fix_03_tests",
    "run_fix_04_tests",
    "run_fix_05_tests",
    "run_fix_06_tests",
    "run_fix_07_tests",
    "run_fix_10_tests",
    "run_fix_13_tests",
    "run_fix_16_tests",
    "run_fix_17_tests",
    "run_fix_09_tests",
    "run_fix_21_tests",
    "run_fix_14_tests",
    "run_fix_12_tests",
    "run_fix_15_tests",
    "run_fix_18_tests",
    "run_n2_01a_tests",
    "run_n2_01b_tests",
    "run_n2_02a_tests",
    "run_n2_02b_tests",
    "run_n2_03a_tests",
    "run_n2_03b_tests",
    "run_n2_03c_tests",
    "run_n2_04a_tests",
    "run_n2_04b_tests",
    "run_n2_05a_tests",
    "run_n2_05b_tests",
    "run_n2_06_tests",
    "run_n2_07a_tests",
    "run_n2_07b_tests",
    "run_n2_08a_tests",
    "run_n2_08b_tests",
    "run_fix2_01_tests",
    "run_fix2_02_tests",
    "run_fix2_03_tests",
    "run_fix2_04_tests",
    "run_fix2_05_tests",
    "run_fix2_06_tests",
    "run_fix2_07_tests",
    "run_fix2_08_tests",
    "run_fix2_09_tests",
    "run_fix2_10_tests",
    "run_fix2_11_tests",
    "run_fix2_12_tests",
    "run_fix2_13_tests",
    "run_fix2_25_tests",
    "run_fix2_14_tests",
    "run_fix2_15_tests",
    "run_fix2_16_tests",
    "run_fix2_17_tests",
    "run_fix2_18_tests",
    "run_fix2_19_tests",
    "run_fix2_20_tests",
    "run_fix2_24_tests",
    "run_page_settings_tests",
    "run_fix_22_tests",
    "run_fix_23_tests",
    "run_n3_00b_tests",
    "run_fix11_01_tests",
    "run_r211_01a_tests",
    "run_r211_01b_tests",
    "run_r211_02a_tests",
    "run_r211_02b_tests",
    "run_r211_03a_tests",
    "run_r211_03b_tests",
    "run_r211_04a_tests",
    "run_r211_04b_tests",
    "run_r211_05a_tests",
    "run_r211_05b_tests",
    "run_r211_06a_tests",
    "run_r211_06b_tests",
    "run_r211_07a_tests",
    "run_r211_07b_tests",
    "run_r211_08a_tests",
    "run_r211_08b_tests",
    "run_r211_09a_tests",
    "run_r211_09b_tests",
    "run_r211_10a_tests",
    "run_r211_10b_tests",
    "run_r211_ff_tests",
    "run_w05_tests",
    "run_w04_sign_in_tests",
    "run_m03_mac_sign_in_tests",
    "run_w_03_tests",
    "run_w06_tests",
    "run_w08_tests",
    "run_w10_tests",
    "run_w11_tests",
    "run_w12_tests",
    "run_m00b_tests",
    "run_w13_tests",
    "run_m01_tests",
    "run_m02_tests",
    "run_m07_tests",
    "run_m05_tests",
    "run_m04_tests",
    "run_m06_tests",
    "run_m10_tests",
    "run_m09_tests",
    "run_w14_tests",
    "run_w15_tests",
    "run_m13_tests",
    "run_m14_tests",
    "run_m16_tests",
    "run_m17_tests",
    "run_w16_tests",
    "run_r12_13b_tests",
    "run_r12_13a_tests",
    "run_r12_13d_tests",
    "run_r12_13c_tests",
    "run_r12_13e_tests",
    "run_r12_13h_tests",
    "run_r12_13m_tests",
    "run_r12_13t_tests",
    "run_r12_13u_tests",
    "run_r12_13w_tests",
    "run_r12_13f_tests",
    "run_r12_08a_tests",
    "run_r12_08b_tests",
    "run_r12_08c_tests",
    "run_r12_09a_tests",
    "run_r12_09b_tests",
    "run_r12_10_tests",
    "run_r12_11a_tests",
    "run_r12_11b_tests",
    "run_r12_07_tests",
    "run_r12_06c_tests",
    "run_r12_12_tests",
    "run_r12_settings_lost_tests",
    "run_r12_03a_tests",
    "run_r12_03b_tests",
    "run_r12_03c_tests",
    "run_r12_03d_tests",
    "run_r12_good_config_tests",
    "run_r12_04a_tests",
    "run_r12_04b_tests",
    "run_r12_04c_tests",
    "run_r12_06b_tests",
    "run_r12_06d_tests",
    "run_r12_06f_tests",
    "run_r12_02c_tests",
    "run_r12_02b_tests",
    "run_r12_02a_tests",
    "run_r12_02d_tests",
};

int main(int argc, char** argv) {
    const fs::path test_profile = use_throwaway_profile();
    if (argc == 3 && std::string(argv[1]) == "--emit-html") return test_emit_html(argv[2]);
    std::error_code ec;

    CHECK(horeyeus::UserConfig().config_path().rfind(test_profile.string(), 0) == 0, "tests never write to the real profile");

    // ==================== CONFIG, URL ENCODING AND SEARCH ROUTING ====================
    // 1. Config persistence, URL encoding & search engine routing
    CHECK(horeyeus::url_encode("hello world&a=1") == "hello%20world%26a%3D1",
          "url_encode should percent-encode spaces and reserved characters");

    // One private scratch folder per test process; the fixed file names below live inside it.
    const fs::path tmp_root = test_tmp_path("perow-test-root");
    fs::create_directories(tmp_root, ec);

    g_tmp_root = tmp_root;
    // The developer beta tests change this variable; run_core_toolbar_tests puts this value back.
    const char* prev_dev = std::getenv("HOREYEUS_DEV");
    g_saved_horeyeus_dev = prev_dev ? prev_dev : "";

    // Each test function runs once: it is taken off the list the units filled, and nothing may be left there.
    auto& left = test_files();
    for (const char* name : kRunOrder) {
        const auto found = left.find(name);
        if (found == left.end()) {
            std::cerr << "[FAIL] no test unit has " << name << ", or it is listed twice\n";
            return 1;
        }
        const auto run = found->second;
        left.erase(found);
        if (run() != 0 && !test_keep_going()) return 1;
    }
    for (const auto& file : left) std::cerr << "[FAIL] " << file.first << " is in a test unit but not in kRunOrder\n";
    if (!left.empty()) return 1;
    if (g_failed) {
        std::cerr << "[FAIL] " << g_failed << " checks failed, " << g_passed << " passed\n";
        return 1;
    }

    std::cout << "[PASS] All " << g_passed << " PEROW tests passed!\n";
    return 0;
}
