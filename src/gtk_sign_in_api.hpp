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
    // id, user name; never a password. `by_hand`: the list was opened by the person.
    std::function<std::vector<std::pair<std::string, std::string>>(bool by_hand)> logins;
    std::function<std::string(std::string& master)> unlock;                             // "" or the error; wipes `master`
    std::function<void(const std::string& id)> fill;
    std::function<void()> open_passwords, lock;
};
void watch(WebKitUserContentManager* manager);
// The same watcher in a tab where no saved password is offered: only field_hook() hears it.
void watch_for_hook(WebKitUserContentManager* manager);
// Told of every view whose page showed or focused a sign-in field (gtk_copycat.hpp).
inline void (*&field_hook())(WebKitWebView*) {
    static void (*hook)(WebKitWebView*) = nullptr;
    return hook;
}
void attach(WebKitWebView* view, GtkWidget* key_button, Host host);
void open(WebKitWebView* view);
void page_changed(WebKitWebView* view);
}

#if __has_include("gtk_sign_in.hpp")
#include "gtk_sign_in.hpp"
#endif
