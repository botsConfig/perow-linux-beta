#pragma once
#include <string>

namespace horeyeus::sign_in {
struct State {
    std::string word;  // "field", "seen" or "" (button or key)
    bool may_ask = false, https = false, full_screen = false, vault = false, unlocked = false;
    bool shown_here = false, unlock_offered = false;
    int logins = 0;
};
enum class Show { Nothing, Dot, List, Unlock, SetUp };
std::string watch_script();
Show decide(const State& state);
}

#if __has_include("sign_in.hpp")
#include "sign_in.hpp"
#endif
