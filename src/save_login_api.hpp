#pragma once

#include "config.hpp"
#include "vault.hpp"

#include <string>
#include <utility>
#include <vector>

namespace horeyeus::save_login {
struct Login { std::string host, user, password; };
struct Offer { enum Kind { None, Save, Update } kind = None; std::string entry_id, text; };
using Fields = std::vector<std::pair<std::string, std::string>>;
bool may_ask(const UserConfig& cfg, const std::string& uri, bool isolated, bool tor, bool udp);
std::string scan_script();
bool pick(const std::string& uri, const Fields& fields, const std::string& scan_json, Login& out);
Offer offer_for(const Login& login, const std::vector<VaultEntry>& stored);  // stored = {} while locked
bool never_ask(UserConfig& cfg, const std::string& host);
bool ask_again(UserConfig& cfg, const std::string& host);
}

#if __has_include("save_login.hpp")
#include "save_login.hpp"
#endif
