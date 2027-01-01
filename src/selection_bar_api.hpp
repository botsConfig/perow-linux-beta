#pragma once
#include "config.hpp"

#include <string>
#include <vector>

namespace horeyeus::selection_bar {
struct Place { std::string url; bool goudp_tab = false, app_window = false, full_screen = false, is_private = false; };
struct Read { bool ok = false, field = false; std::string text; bool cut = false; };  // cut: `text` is not all of it
enum class Do { Copy, Search, Highlight, Link, Result, Never, Off };
struct Button { Do what = Do::Copy; std::string label, value; };
std::string read_script();
Read parse(const std::string& json);
bool offered(const UserConfig& cfg, const Place& place);
std::vector<Button> buttons(const UserConfig& cfg, const Place& place, const Read& read);
}

#if __has_include("selection_bar.hpp")
#include "selection_bar.hpp"
#endif
