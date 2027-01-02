#pragma once
// The hosts a filter list stops outright: its plain rules "||host^", less what an "@@" exception allows. WebKit does not
// say which requests its content rules stopped, so this index decides it for an element that failed to load. Rules with
// a path, "domain=" or any other limit do not count: the number made from it is a lower bound. Only the block rules
// WebKit got count: the converter caps them (abp_to_content_rules_json reports how many it took). Pure, unit-tested.

#include "filter_list.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace horeyeus {

class HostIndex {
public:
    static constexpr size_t kMaxHosts = 200000;

    // block_limit: how many block rules of the list WebKit has, counted in file order as the converter does.
    static HostIndex from_list(const std::string& abp, size_t block_limit = SIZE_MAX) {
        namespace d = filter_list_detail;
        std::vector<std::string> blocked, excepted;
        size_t blocks = 0;
        for (size_t start = 0; start < abp.size();) {
            size_t end = abp.find('\n', start);
            if (end == std::string::npos) end = abp.size();
            const std::string raw = d::trim(abp.substr(start, end - start));
            const std::string line = d::lower_ascii(raw);
            start = end + 1;
            if (d::starts_with(line, "@@")) {
                std::string host = exception_host(line.substr(2));
                if (!host.empty()) excepted.push_back(std::move(host));
            } else if (blocks < block_limit && block_rule(raw) && ++blocks && line.size() > 3 && d::starts_with(line, "||") &&
                       line.back() == '^' && blocked.size() < kMaxHosts) {
                std::string host = line.substr(2, line.size() - 3);
                if (d::valid_domain(host)) blocked.push_back(std::move(host));
            }
        }
        HostIndex index;
        index.blocked_ = joined(blocked);
        index.excepted_ = joined(excepted);
        return index;
    }

    // One header line (sizes and hash of what follows), then both sets.
    std::string serialized() const {
        const std::string body = blocked_ + excepted_;
        return std::string(kHead) + std::to_string(blocked_.size()) + " " + std::to_string(excepted_.size()) + " " +
               filter_list_detail::fnv1a_hex(body) + "\n" + body;
    }

    // What serialized() wrote; anything else gives an empty index.
    static HostIndex from_serialized(std::string data) {
        const size_t nl = data.find('\n');
        if (nl == std::string::npos || nl > 100 || data.compare(0, sizeof(kHead) - 1, kHead) != 0) return {};
        const std::string head = data.substr(0, nl + 1);
        data.erase(0, nl + 1);
        const size_t first = std::strtoull(head.c_str() + sizeof(kHead) - 1, nullptr, 10);
        if (first > data.size()) return {};
        HostIndex index;
        index.blocked_ = data.substr(0, first);
        index.excepted_ = data.substr(first);
        for (const std::string* set : {&index.blocked_, &index.excepted_})
            if (!set->empty() && set->back() != '\n') return {};
        const std::string written = index.serialized();
        if (written.compare(0, head.size(), head) != 0) return {};
        return index;
    }

    // True when a rule names the host or a parent domain of it and no exception does.
    bool covers(const std::string& raw_host) const {
        if (raw_host.size() > 253) return false;
        const std::string host = filter_list_detail::lower_ascii(raw_host);
        bool stopped = false;
        for (size_t at = 0; at < host.size();) {
            const std::string tail = host.substr(at);
            if (has_line(excepted_, tail)) return false;
            if (has_line(blocked_, tail)) stopped = true;
            const size_t dot = host.find('.', at);
            if (dot == std::string::npos) break;
            at = dot + 1;
        }
        return stopped;
    }

private:
    static constexpr char kHead[] = "hosts1 ";

    static std::string joined(std::vector<std::string>& hosts) {
        std::sort(hosts.begin(), hosts.end());
        std::string out;
        for (const auto& h : hosts)
            if (!h.empty()) out += h, out.push_back('\n');
        out.shrink_to_fit();
        return out;
    }

    // Binary search in sorted lines, each ended by '\n'.
    static bool has_line(const std::string& lines, const std::string& want) {
        size_t lo = 0, hi = lines.size();  // both always at the start of a line
        while (lo < hi) {
            size_t start = lo + (hi - lo) / 2;
            while (start > lo && lines[start - 1] != '\n') --start;
            const size_t end = lines.find('\n', start);
            const int order = lines.compare(start, end - start, want);
            if (order == 0) return true;
            if (order < 0) lo = end + 1;
            else hi = start;
        }
        return false;
    }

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

    std::string blocked_, excepted_;  // sorted hosts, each ended by a newline
};

// The hosts of the two filters ("ads" and "trackers"). An exception counts only inside its own list, as in WebKit.
struct FilterHosts {
    HostIndex ads, trackers;
    bool covers(const std::string& host) const { return ads.covers(host) || trackers.covers(host); }
};

}  // namespace horeyeus
