#pragma once
#include "gtk_webkit_abi.hpp"
#include "selection_bar_api.hpp"

#include <functional>
#include <string>

namespace horeyeus::gtk_selection_bar {
struct Host {
    const UserConfig* config = nullptr;
    std::function<bool(WebKitWebView*, selection_bar::Place&)> place;  // false: no tab of this window
    std::function<void(WebKitWebView*, const selection_bar::Button&, const std::string& text)> act;
};
void attach(WebKitWebView* view, const Host& host);
void open_for_keyboard(WebKitWebView* view);
void close();
void close(WebKitWebView* view);  // only when the bar, or the question still waiting, is of this view
}

#if __has_include("gtk_selection_bar.hpp")
#include "gtk_selection_bar.hpp"
#endif
