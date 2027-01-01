#pragma once
#include "held_view.hpp"
#include "playing_api.hpp"

#include <functional>
#include <string>
#include <vector>

namespace horeyeus::gtk_playing {
struct Row { WebKitWebView* view = nullptr; std::string title, site, note; bool paused = false, muted = false, can_pause = true, video = false, in_corner = false; };
struct Host { std::function<void(WebKitWebView*)> select, play_pause, mute, corner; std::function<std::vector<Row>()> rows; std::function<void()> opened; };
void toggle_list(GtkWidget* button, const Host& host);
void refresh();
bool list_open();
void build_corner(GtkWidget* page_overlay, GtkWidget* notebook, Host host);
bool corner_open(WebKitWebView* view, const std::string& title, playing::Size size);
WebKitWebView* corner_view();  // nullptr: nothing in the corner
}

#if __has_include("gtk_playing.hpp")
#include "gtk_playing.hpp"
#endif
