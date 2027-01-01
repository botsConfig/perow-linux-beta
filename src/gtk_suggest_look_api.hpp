// src/gtk_suggest_look_api.hpp
#pragma once
#include "gtk_webkit_abi.hpp"

#include <string>

namespace horeyeus::gtk_suggest_look {
// An image widget: the globe now, the website's icon when `icons` has it. `icons` may be nullptr.
GtkWidget* icon(WebKitFaviconDatabase* icons, const std::string& url, int px);
}

#if __has_include("gtk_suggest_look.hpp")
#include "gtk_suggest_look.hpp"
#endif
