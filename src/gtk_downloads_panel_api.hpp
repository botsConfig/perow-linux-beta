#pragma once
#include "downloads_panel_api.hpp"
#include "gtk_webkit_abi.hpp"

#include <functional>

namespace horeyeus::gtk_downloads_panel {
struct Host { std::function<void(const std::string& message)> act; std::function<void()> all_downloads; };
void toggle(GtkWidget* button, const Host& host, const std::vector<downloads_panel::Row>& rows);
void started(GtkWidget* button, const Host& host, const std::vector<downloads_panel::Row>& rows);
void update(const std::vector<downloads_panel::Row>& rows);
bool is_open();
void dismiss();
}

#if __has_include("gtk_downloads_panel.hpp")
#include "gtk_downloads_panel.hpp"
#endif
