#pragma once
// The hosts a filter list stops outright: its plain rules "||host^", less what an "@@" exception allows. WebKit does not
// say which requests its content rules stopped, so this index decides it for an element that failed to load. Rules with
// a path, "domain=" or any other limit do not count: the number made from it is a lower bound. Only the block rules
// WebKit got count: the converter caps them (abp_to_content_rules_json reports how many it took). Pure, unit-tested.

#include "filter_list.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace horeyeus {

class HostIndex {
public:
    static constexpr size_t kMaxHosts = 200000;

    // block_limit: how many block rules of the list WebKit has, counted in file order as the converter does.
    static HostIndex from_list(const std::string& abp, size_t block_limit = SIZE_MAX) {
        namespace d = filter_list_detail;
        HostIndex index;
        size_t blocks = 0;
        for (size_t start = 0; start < abp.size();) {
            size_t end = abp.find('\n', start);
            if (end == std::string::npos) end = abp.size();
            const std::string raw = d::trim(abp.substr(start, end - start));
            const std::string line = d::lower_ascii(raw);
            start = end + 1;
            if (d::starts_with(line, "@@")) {
                std::string host = exception_host(line.substr(2));
                if (!host.empty()) index.excepted_.push_back(std::move(host));
            } else if (blocks < block_limit && block_rule(raw) && ++blocks && line.size() > 3 && d::starts_with(line, "||") &&
                       line.back() == '^' && index.blocked_.size() < kMaxHosts) {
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
    // True when the converter turns the line (not an "@@" one) into a block rule.
    static bool block_rule(const std::string& line) {
        namespace d = filter_list_detail;
        if (line.empty() || line[0] == '!' || line[0] == '[') return false;
        std::string domains, selector, rule;
        return d::classify_cosmetic(line, domains, selector) == d::CosmeticKind::None && d::network_rule(line, false, rule);
    }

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
