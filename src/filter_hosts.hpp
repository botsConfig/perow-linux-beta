#pragma once
// The hosts a filter list stops outright: its plain rules "||host^", less what an "@@" exception allows. WebKit does not
// say which requests its content rules stopped, so this index decides it for an element that failed to load. Rules with
// a path, "domain=" or any other limit do not count: the number made from it is a lower bound. Pure, unit-tested.

#include "filter_list.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace horeyeus {

class HostIndex {
public:
    static constexpr size_t kMaxHosts = 200000;

    static HostIndex from_list(const std::string& abp) {
        namespace d = filter_list_detail;
        HostIndex index;
        for (size_t start = 0; start < abp.size();) {
            size_t end = abp.find('\n', start);
            if (end == std::string::npos) end = abp.size();
            const std::string line = d::lower_ascii(d::trim(abp.substr(start, end - start)));
            start = end + 1;
            if (d::starts_with(line, "@@")) {
                std::string host = exception_host(line.substr(2));
                if (!host.empty()) index.excepted_.push_back(std::move(host));
            } else if (line.size() > 3 && d::starts_with(line, "||") && line.back() == '^' && index.blocked_.size() < kMaxHosts) {
                std::string host = line.substr(2, line.size() - 3);
                if (d::valid_domain(host)) index.blocked_.push_back(std::move(host));
            }
        }
        std::sort(index.blocked_.begin(), index.blocked_.end());
        std::sort(index.excepted_.begin(), index.excepted_.end());
        return index;
    }

    // True when a rule names the host or a parent domain of it and no exception does.
    bool covers(const std::string& raw_host) const {
        if (raw_host.size() > 253) return false;
        const std::string host = filter_list_detail::lower_ascii(raw_host);
        bool stopped = false;
        for (size_t at = 0; at < host.size();) {
            const std::string tail = host.substr(at);
            if (std::binary_search(excepted_.begin(), excepted_.end(), tail)) return false;
            if (std::binary_search(blocked_.begin(), blocked_.end(), tail)) stopped = true;
            const size_t dot = host.find('.', at);
            if (dot == std::string::npos) break;
            at = dot + 1;
        }
        return stopped;
    }

private:
    // The host an exception rule (without its "@@") is about, whatever else limits it; empty when it names none.
    static std::string exception_host(const std::string& rule) {
        size_t at = 2;
        if (!filter_list_detail::starts_with(rule, "||")) {
            at = rule.find("://");
            if (at == std::string::npos) return std::string();
            at += 3;
        }
        size_t end = at;
        while (end < rule.size() && ((rule[end] >= 'a' && rule[end] <= 'z') || (rule[end] >= '0' && rule[end] <= '9') ||
                                     rule[end] == '.' || rule[end] == '-' || rule[end] == '_'))
            ++end;
        while (end > at && rule[end - 1] == '.') --end;
        return rule.substr(at, end - at);
    }

    std::vector<std::string> blocked_, excepted_;  // sorted
};

}  // namespace horeyeus
