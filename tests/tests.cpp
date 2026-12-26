// Automated tests. Every test runs on all the stores.
#include <functional>
#include <iostream>
#include <map>
#include <random>
#include "../src/delta_store.hpp"
#include "../src/full_copy_store.hpp"
#include "../src/tree_store.hpp"

static int failures = 0;
#define CHECK(condition) do { if (!(condition)) { ++failures; \
    std::cout << "  FAIL line " << __LINE__ << ": " #condition "\n"; } } while (0)

static bool throws_error(const std::function<void()>& action) {
    try { action(); } catch (const std::out_of_range&) { return true; }
    return false;
}

void test_empty_and_missing(VersionStore& s) {
    CHECK(!s.get(0, "a"));
    Version v = s.put(0, "a", 1);
    CHECK(!s.get(v, "zzz"));
    CHECK(throws_error([&] { s.get(99, "a"); }));
    CHECK(throws_error([&] { s.put(-1, "a", 1); }));
}

void test_updates_and_old_reads(VersionStore& s) {
    Version v1 = s.put(0, "a", 1);
    Version v2 = s.put(v1, "a", 2);
    Version v3 = s.commit(v2, {{"a", 3}, {"a", 4}, {"b", 7}});   // repeated key: last wins
    CHECK(!s.get(0, "a"));
    CHECK(s.get(v1, "a") == 1);
    CHECK(s.get(v2, "a") == 2);
    CHECK(s.get(v3, "a") == 4);
    CHECK(!s.get(v2, "b"));                                      // old version unchanged
}

void test_branching(VersionStore& s) {
    Version base = s.put(0, "limit", 10);
    Version left = s.put(base, "limit", 20);
    Version right = s.put(base, "limit", 30);                    // branch from an OLDER version
    CHECK(s.get(base, "limit") == 10);
    CHECK(s.get(left, "limit") == 20);
    CHECK(s.get(right, "limit") == 30);
}

void test_release(VersionStore& s) {
    Version a = s.put(0, "x", 1);
    Version b = s.put(a, "y", 2);
    s.release(a);
    CHECK(throws_error([&] { s.get(a, "x"); }));
    CHECK(throws_error([&] { s.put(a, "x", 5); }));
    CHECK(s.get(b, "x") == 1);                                   // child still works
    CHECK((s.versions() == std::vector<Version>{0, b}));
}

// Stress test: random branching history compared with exact snapshots (the "oracle").
// All versions are checked AFTER the whole history was built.
void test_random_history(VersionStore& s) {
    std::mt19937 rng(9);
    std::vector<std::map<Key, Value>> oracle{{}};
    for (int step = 1; step <= 600; ++step) {
        Version parent = (rng() % 4 == 0) ? rng() % step : step - 1;
        auto expected = oracle[parent];
        Changes changes;
        int count = 1 + rng() % 5;
        for (int i = 0; i < count; ++i) {
            Key key = "k" + std::to_string(rng() % 200);
            Value value = rng() % 1000;
            changes.push_back({key, value});
            expected[key] = value;
        }
        CHECK(s.commit(parent, changes) == step);
        oracle.push_back(expected);
    }
    int wrong = 0;
    for (Version v = 0; v <= 600; ++v)
        for (int k = 0; k < 200; ++k) {
            Key key = "k" + std::to_string(k);
            auto it = oracle[v].find(key);
            std::optional<Value> expected;
            if (it != oracle[v].end()) expected = it->second;
            if (s.get(v, key) != expected) ++wrong;
        }
    CHECK(wrong == 0);
}

int main() {
    using Factory = std::function<std::unique_ptr<VersionStore>()>;
    std::vector<std::pair<std::string, Factory>> stores = {
        {"full copy", [] { return std::make_unique<FullCopyStore>(); }},
        {"delta", [] { return std::make_unique<DeltaStore>(0); }},
        {"delta + checkpoint 16", [] { return std::make_unique<DeltaStore>(16); }},
        {"persistent tree", [] { return std::make_unique<TreeStore>(); }},
    };
    std::vector<std::pair<std::string, void (*)(VersionStore&)>> tests = {
        {"empty and missing keys", test_empty_and_missing},
        {"updates and old reads", test_updates_and_old_reads},
        {"branching", test_branching},
        {"release", test_release},
        {"random history vs oracle", test_random_history},
    };
    for (auto& [store_name, make] : stores) {
        std::cout << store_name << "\n";
        for (auto& [test_name, test] : tests) {
            int before = failures;
            auto store = make();
            test(*store);
            std::cout << "  " << (failures == before ? "PASS " : "FAIL ") << test_name << "\n";
        }
    }
    // Tree only: sharing and balance.
    TreeStore t;
    Version v = 0;
    for (int i = 0; i < 10000; ++i) v = t.put(v, "key" + std::to_string(i), i);  // sorted-like input
    Version same = t.commit(v, {});
    CHECK(t.root_address(same) == t.root_address(v));            // empty commit shares everything
    CHECK(t.height(v) < 60);                                     // balanced, not 10000
    std::cout << "tree height with 10000 keys: " << t.height(v) << "\n";

    std::cout << (failures ? "TESTS FAILED\n" : "ALL TESTS PASSED\n");
    return failures != 0;
}
