// Deterministic workload generator: the same seed gives the same trace for every store.
#pragma once
#include <random>
#include "../src/store.hpp"

struct Config {
    int keys = 5000;        // number of keys N
    int versions = 200;     // versions after the initial load
    int changes = 5;        // changed keys per version (c)
    int hot = 0;            // 1 = 90% of updates go to 1% of the keys (locality)
    int branch = 0;         // % of commits that start from a random older version
    unsigned seed = 1;
};

struct Step { Version parent; Changes changes; };

inline Key key_name(int i) { return "key" + std::to_string(i); }

// Step 0 loads all keys (creates version 1). Step i creates version i+1.
inline std::vector<Step> make_trace(const Config& c) {
    std::mt19937 rng(c.seed);
    std::vector<Step> trace;
    Changes load;
    for (int i = 0; i < c.keys; ++i) load.push_back({key_name(i), i});
    trace.push_back({0, load});
    for (int s = 1; s <= c.versions; ++s) {
        Version parent = s;                                          // newest version
        if ((int)(rng() % 100) < c.branch) parent = 1 + rng() % s;   // branch
        Changes changes;
        for (int i = 0; i < c.changes; ++i) {
            int k = rng() % c.keys;
            if (c.hot && rng() % 100 < 90) k %= (c.keys / 100 + 1);
            changes.push_back({key_name(k), (Value)(rng() % 1000000)});
        }
        trace.push_back({parent, changes});
    }
    return trace;
}
