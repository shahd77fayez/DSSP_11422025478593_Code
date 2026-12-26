"""One command: compile, test, benchmark (5 repetitions, random order) and plot."""
import csv, os, platform, random, statistics, subprocess, sys
from pathlib import Path
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parent.parent
os.chdir(ROOT)
CXX = os.environ.get("CXX", "g++")
FLAGS = ["-std=c++17", "-O2"]
EXE = ".exe" if os.name == "nt" else ""
STORES = ["full", "delta", "delta32", "tree"]
LABEL = {"full": "Full copy", "delta": "Delta", "delta32": "Delta + checkpoint 32", "tree": "Persistent tree"}
BASE = dict(keys=5000, versions=200, changes=5, hot=0, branch=0)
# Change one factor at a time.
EXPERIMENTS = {"keys": [1000, 5000, 20000], "versions": [50, 200, 1000],
               "changes": [1, 5, 50, 1500], "hot": [0, 1], "branch": [0, 20, 80]}
FIELDS = ("store keys versions changes hot branch seed build_ms update_us read_old_ns old_reads_per_s "
          "read_new_ns new_reads_per_s memory_mb peak_rss_mb tree_height").split()

def build(source, name):
    exe = ROOT / (name + EXE)
    extra = ["-static"] if os.name == "nt" else []
    subprocess.run([CXX, *FLAGS, *extra, source, "-o", str(exe)], check=True)
    return str(exe)

Path("results").mkdir(exist_ok=True)
tests = subprocess.run([build("tests/tests.cpp", "run_tests")], capture_output=True, text=True)
print(tests.stdout)
Path("results/test_output.txt").write_text(tests.stdout)
if tests.returncode:
    sys.exit("tests failed")
bench = build("bench/benchmark.cpp", "benchmark")

configs = {tuple({**BASE, factor: x}.values()) for factor, xs in EXPERIMENTS.items() for x in xs}
jobs = [(s, *c, seed) for s in STORES for c in sorted(configs) for seed in range(1, 6)]
random.Random(2026).shuffle(jobs)
rows, failed = [], []
for i, job in enumerate(jobs, 1):
    try:
        r = subprocess.run([bench, *map(str, job)], capture_output=True, text=True, timeout=120)
        if r.returncode:
            failed.append(f"{job}: exit {r.returncode} {r.stderr.strip()}")
        else:
            rows.append(r.stdout.strip().split(","))
    except subprocess.TimeoutExpired:
        failed.append(f"{job}: timeout 120 s")
    if i % 50 == 0:
        print(f"{i}/{len(jobs)} runs", flush=True)

with open("results/raw_results.csv", "w", newline="") as f:
    csv.writer(f).writerows([FIELDS, *rows])
Path("results/failed_runs.txt").write_text("\n".join(failed) or "no failed runs\n")

def ram():
    try:
        return f"{os.sysconf('SC_PAGE_SIZE') * os.sysconf('SC_PHYS_PAGES') / 1e9:.1f} GB"
    except (AttributeError, ValueError):
        try:
            import ctypes
            kb = ctypes.c_ulonglong()
            ctypes.windll.kernel32.GetPhysicallyInstalledSystemMemory(ctypes.byref(kb))
            return f"{kb.value / 1e6:.1f} GB"
        except Exception:
            return "unknown"

def cpu():
    try:
        for line in open("/proc/cpuinfo"):
            if line.startswith("model name"):
                return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return platform.processor()

compiler = subprocess.run([CXX, "--version"], capture_output=True, text=True).stdout.splitlines()[0]
Path("results/machine.txt").write_text(
    f"CPU: {cpu()} ({os.cpu_count()} logical)\nRAM: {ram()}\nOS: {platform.platform()}\n"
    f"Compiler: {compiler}\nFlags: {' '.join(FLAGS)}\n")

# Median, min and max for every configuration.
groups = {}
for row in rows:
    d = dict(zip(FIELDS, row))
    groups.setdefault((d["store"], *(int(d[k]) for k in BASE)), []).append(d)
metrics = ["build_ms", "update_us", "read_old_ns", "read_new_ns", "memory_mb", "peak_rss_mb", "tree_height"]
with open("results/summary.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["store", *BASE, "runs", *[m + s for m in metrics for s in ("_median", "_min", "_max")]])
    for key, g in sorted(groups.items()):
        values = [[float(d[m]) for d in g] for m in metrics]
        w.writerow([*key, len(g), *[fn(v) for v in values for fn in (statistics.median, min, max)]])

titles = {"memory_mb": "Structure memory (MB)", "read_old_ns": "Read any version (ns)",
          "update_us": "Time per new version (us)"}
for factor, xs in EXPERIMENTS.items():
    fig, axes = plt.subplots(1, 3, figsize=(12, 3.6))
    for ax, (metric, title) in zip(axes, titles.items()):
        for s in STORES:
            med, low, high = [], [], []
            for x in xs:
                g = groups.get((s, *{**BASE, factor: x}.values()), [])
                v = [float(d[metric]) for d in g] or [float("nan")]
                m = statistics.median(v)
                med.append(m); low.append(m - min(v)); high.append(max(v) - m)
            ax.errorbar(range(len(xs)), med, yerr=[low, high], marker="o", capsize=3, label=LABEL[s])
        ax.set_xticks(range(len(xs)), xs); ax.set_xlabel(factor); ax.set_title(title); ax.set_yscale("log")
    axes[0].legend(fontsize=8)
    fig.suptitle(f"Effect of '{factor}' (median of 5 runs, bars = min to max, log scale)")
    fig.tight_layout()
    fig.savefig(f"results/plot_{factor}.png", dpi=140)
    plt.close(fig)
print(f"done: {len(rows)} successful runs, {len(failed)} failed. See results/")
subprocess.run([sys.executable, "scripts/make_report.py"], check=True)
