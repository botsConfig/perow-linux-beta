// The scripts a content manager should hold (script_set.hpp): when two sets count as the same. Included by
// tests/test_unit_4.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/script_set.hpp"

static int run_r12_06c_tests() {
    namespace ss = horeyeus::script_set;
    const ss::Script a{"one()", true, false, "", {}, {}};
    const ss::Script b{"two()", false, true, "vault", {"https://a.test/*"}, {}};
    const auto print = [](std::vector<ss::Script> scripts, const std::string& filters) {
        ss::Set set;
        for (ss::Script& s : scripts) set.scripts.push_back(ss::make(std::move(s)));
        set.filters = filters;
        return ss::fingerprint(set);
    };
    const auto kept = print({a, b}, "f");

    CHECK(print({a, b}, "f") == kept, "r12-06c: the same set is no change");
    CHECK(print({b, a}, "f") != kept, "r12-06c: order counts");
    ss::Script other = a;
    other.source = "one( )";
    CHECK(print({other, b}, "f") != kept, "r12-06c: one source");
    other = b;
    other.allow = {"https://b.test/*"};
    CHECK(print({a, other}, "f") != kept, "r12-06c: one pattern");
    other = b;
    other.block = b.allow;
    other.allow.clear();
    CHECK(print({a, other}, "f") != kept, "r12-06c: an allowed pattern is not a blocked one");
    other = b;
    other.world = "signin";
    CHECK(print({a, other}, "f") != kept, "r12-06c: one world");
    other = a;
    other.at_end = true;
    CHECK(print({other, b}, "f") != kept, "r12-06c: start or end");
    CHECK(print({a, b}, "g") != kept, "r12-06c: the filters key");
    CHECK(print({a}, "f") != kept && print({}, "udp") != print({}, ""), "r12-06c: a script less, and the goudp set");

    // A helper's script goes to the set only while one is being put together.
    ss::Set set;
    CHECK(!ss::collect(a), "r12-06c: nothing is collected");
    ss::collecting() = &set;
    const bool taken = ss::collect(a);
    ss::collecting() = nullptr;
    CHECK(taken && set.scripts.size() == 1 && set.scripts[0]->hash == ss::hash_of(a), "r12-06c: a collected script");
    return 0;
}
