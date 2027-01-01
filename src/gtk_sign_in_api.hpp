#pragma once
#include "gtk_webkit_abi.hpp"
#include "sign_in_api.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::gtk_sign_in {
struct Host {
    std::function<bool(WebKitWebView*, sign_in::State&, std::string& host)> state;      // false: not the tab in front
    std::function<std::vector<std::pair<std::string, std::string>>()> logins;           // id, user name; never a password
    std::function<std::string(std::string& master)> unlock;                             // "" or the error; wipes `master`
    std::function<void(const std::string& id)> fill;
    std::function<void()> open_passwords, lock;
};
void watch(WebKitUserContentManager* manager);
void attach(WebKitWebView* view, GtkWidget* key_button, Host host);
void open(WebKitWebView* view);
void page_changed(WebKitWebView* view);
}

#if __has_include("gtk_sign_in.hpp")
#include "gtk_sign_in.hpp"
#endif
