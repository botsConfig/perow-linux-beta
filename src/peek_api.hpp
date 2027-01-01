#pragma once
#include <string>

namespace horeyeus::peek {
struct Place { bool goudp_tab = false, app_window = false, split_open = false; int width = 0, height = 0; };
enum class Next { Close, AsTab };
bool wants(bool link_clicked, bool user_gesture, unsigned button, unsigned modifiers);
bool offered(const std::string& url, const Place& place);
Next for_action(const std::string& action);
}

#if __has_include("peek.hpp")
#include "peek.hpp"
#endif
