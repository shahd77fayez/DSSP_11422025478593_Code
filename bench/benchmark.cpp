// Runs ONE store on ONE configuration and prints one CSV line.
// usage: benchmark <full|delta|delta32|tree> keys versions changes hot branch seed
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif
#include "workload.hpp"
#include "../src/delta_store.hpp"
#include "../src/full_copy_store.hpp"
#include "../src/tree_store.hpp"

// Count the bytes currently allocated with new (idea from the Lecture 9 benchmark).
static std::size_t live_bytes = 0;
void* operator new(std::size_t n) {
    auto* p = static_cast<char*>(std::malloc(n + 16));
    if (!p) throw std::bad_alloc();
    std::memcpy(p, &n, sizeof n);
    live_bytes += n;
    return p + 16;
}
void operator delete(void* q) noexcept {
    if (!q) return;
    char* p = static_cast<char*>(q) - 16;
    std::size_t n;
    std::memcpy(&n, p, sizeof n);
    live_bytes -= n;
    std::free(p);
}
void operator delete(void* q, std::size_t) noexcept { operator delete(q); }

static double peak_rss_mb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS c{};
    K32GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof c);
    return c.PeakWorkingSetSize / 1e6;
#elif defined(__linux__)
    // VmHWM = peak memory of this program only (getrusage would include the parent script).
    double kb = 0;
    if (FILE* f = std::fopen("/proc/self/status", "r")) {
        char line[256];
        while (std::fgets(line, sizeof line, f))
            if (std::sscanf(line, "VmHWM: %lf", &kb) == 1) break;
        std::fclose(f);
    }
    return kb * 1024 / 1e6;
#else
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    return u.ru_maxrss / 1e6;                       // macOS reports bytes
#endif
}

using Clock = std::chrono::steady_clock;
static double ms_since(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

// Average nanoseconds per get() for random versions in [first, last].
static double read_ns(const VersionStore& s, const Config& c, Version first, Version last) {
    std::mt19937 rng(c.seed + 100);
    std::vector<std::pair<Version, Key>> queries;
    for (int i = 0; i < 20000; ++i)
        queries.push_back({first + rng() % (last - first + 1), key_name(rng() % c.keys)});
    long long sink = 0;
    for (int i = 0; i < 2000; ++i) sink += s.get(queries[i].first, queries[i].second).value_or(0); // warm-up
    auto start = Clock::now();
    for (auto& [v, key] : queries) sink += s.get(v, key).value_or(0);
    double ns = ms_since(start) * 1e6 / queries.size();
    if (sink == -1) std::puts("");              // stops the compiler removing the reads
    return ns;
}

// Exact snapshot of version v, built directly from the trace (independent of the stores).
static std::map<Key, Value> oracle(const std::vector<Step>& trace, Version v) {
    std::vector<int> path;
    for (; v != 0; v = trace[v - 1].parent) path.push_back(v - 1);
    std::map<Key, Value> m;
    for (auto it = path.rbegin(); it != path.rend(); ++it)
        for (auto& [k, x] : trace[*it].changes) m[k] = x;
    return m;
}

int main(int argc, char** argv) {
    if (argc != 8) { std::puts("usage: benchmark store keys versions changes hot branch seed"); return 1; }
    std::string name = argv[1];
    Config c{std::atoi(argv[2]), std::atoi(argv[3]), std::atoi(argv[4]),
             std::atoi(argv[5]), std::atoi(argv[6]), (unsigned)std::atoi(argv[7])};
    auto trace = make_trace(c);

    std::size_t before = live_bytes;
    std::unique_ptr<VersionStore> s;
    if (name == "full") s = std::make_unique<FullCopyStore>();
    else if (name == "delta") s = std::make_unique<DeltaStore>(0);
    else if (name == "delta32") s = std::make_unique<DeltaStore>(32);
    else if (name == "tree") s = std::make_unique<TreeStore>();
    else return 1;

    auto start = Clock::now();
    s->commit(trace[0].parent, trace[0].changes);                     // build
    double build_ms = ms_since(start);

    start = Clock::now();
    for (std::size_t i = 1; i < trace.size(); ++i) s->commit(trace[i].parent, trace[i].changes);
    double update_us = ms_since(start) * 1000 / c.versions;

    double memory_mb = (live_bytes - before) / 1e6;                   // structure only
    Version last = (Version)trace.size();
    double old_ns = read_ns(*s, c, 1, last);
    double new_ns = read_ns(*s, c, last, last);
    double rss = peak_rss_mb();                                       // whole process

    int height = 0;
    if (auto* t = dynamic_cast<TreeStore*>(s.get())) height = t->height(last);

    std::mt19937 rng(c.seed + 7);                                     // validate 10 sampled versions
    for (int i = 0; i < 10; ++i) {
        Version v = 1 + rng() % last;
        auto expected = oracle(trace, v);
        for (auto& [k, x] : expected)
            if (s->get(v, k) != x) { std::fprintf(stderr, "WRONG ANSWER version %d\n", v); return 2; }
    }
    std::printf("%s,%d,%d,%d,%d,%d,%u,%.3f,%.3f,%.1f,%.0f,%.1f,%.0f,%.3f,%.1f,%d\n",
                name.c_str(), c.keys, c.versions, c.changes, c.hot, c.branch, c.seed,
                build_ms, update_us, old_ns, 1e9 / old_ns, new_ns, 1e9 / new_ns, memory_mb, rss, height);
}
