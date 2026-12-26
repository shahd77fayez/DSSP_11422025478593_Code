# VersionStore (Track A)
Versioned key-value store in C++17: full copy, delta chain (with optional checkpoints), persistent tree.

## Reproduce everything (compile, test, benchmark, plots, report)
    pip install matplotlib reportlab
    python scripts/run_all.py
Needs g++ on the PATH (on Windows: MinGW-w64 g++, for example from MSYS2).

## Run by hand
    g++ -std=c++17 -O2 src/main.cpp -o versionstore     # interactive demo
    g++ -std=c++17 -O2 tests/tests.cpp -o run_tests     # tests

## Files
| File | Content |
|---|---|
| src/store.hpp | common interface and rules |
| src/full_copy_store.hpp | approach 1 |
| src/delta_store.hpp | approach 2 |
| src/tree_store.hpp | approach 3 (path copying) |
| src/main.cpp | command line demo |
| tests/tests.cpp | automated tests with an oracle |
| bench/workload.hpp | deterministic workload generator (seeded) |
| bench/benchmark.cpp | measures one store on one configuration |
| scripts/run_all.py | seeds 1-5, random order, CSV and plots |
| scripts/make_report.py | PDF report from the CSV |
| HYPOTHESES.md | written before benchmarking |
| results/ | raw_results.csv, summary.csv, plots, machine.txt, report |
