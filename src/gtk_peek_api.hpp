#pragma once
#include "held_view.hpp"
#include "peek_api.hpp"

#include <functional>
#include <string>

namespace horeyeus::gtk_peek {
struct Host { std::function<void(WebKitWebView*)> close, as_tab; };
void build(GtkWidget* page_overlay, GtkWidget* notebook, Host host);
bool open(WebKitWebView* view);
WebKitWebView* view();  // nullptr: no card
bool has_shown();  // a page was on the card: closing it would lose what was read and typed there
void update(WebKitWebView* view, const std::string& title, const std::string& address, bool loading);
}

#if __has_include("gtk_peek.hpp")
#include "gtk_peek.hpp"
#endif
