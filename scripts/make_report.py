"""Builds the PDF report. All numbers come from results/summary.csv."""
import csv
from pathlib import Path
from xml.sax.saxutils import escape
from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import getSampleStyleSheet
from reportlab.lib.units import cm
from reportlab.lib.utils import ImageReader
from reportlab.platypus import (Image, PageBreak, Paragraph, Preformatted, SimpleDocTemplate,
                                Spacer, Table, TableStyle)

ROOT = Path(__file__).resolve().parent.parent
R = ROOT / "results"
STUDENT, SID = "Shahd Fayez Kassem", "11422025478593"
NAMES = {"full": "Full copy", "delta": "Delta", "delta32": "Delta+ckpt32", "tree": "Tree"}
rows = list(csv.DictReader(open(R / "summary.csv")))

def get(store, metric, keys=5000, versions=200, changes=5, hot=0, branch=0, stat="median"):
    want = dict(keys=keys, versions=versions, changes=changes, hot=hot, branch=branch)
    for r in rows:
        if r["store"] == store and all(int(r[k]) == v for k, v in want.items()):
            return float(r[f"{metric}_{stat}"])
    return float("nan")

st = getSampleStyleSheet()
story = []
def H(text): story.append(Paragraph(text, st["Heading2"]))
def P(text): story.append(Paragraph(text, st["BodyText"]))
def B(items):
    for i in items: story.append(Paragraph(i, st["Bullet"], bulletText="•"))
def code(text): story.append(Preformatted(text, st["Code"]))
def table(data, widths=None):
    if widths:                                   # wrap long text inside the cells
        small = st["BodyText"].clone("small", fontSize=8, leading=10)
        data = [[Paragraph(c, small) if isinstance(c, str) else c for c in row] for row in data]
    t = Table(data, colWidths=widths, repeatRows=1)
    t.setStyle(TableStyle([("GRID", (0, 0), (-1, -1), 0.5, colors.grey), ("FONTSIZE", (0, 0), (-1, -1), 8),
                           ("BACKGROUND", (0, 0), (-1, 0), colors.lightgrey), ("VALIGN", (0, 0), (-1, -1), "TOP")]))
    story.extend([Spacer(1, 4), t, Spacer(1, 6)])

story.append(Paragraph("VersionStore: a versioned key-value store", st["Title"]))
P(f"{STUDENT} &nbsp; | &nbsp; ID {SID} &nbsp; | &nbsp; Data Structures as Software Products, Fall 2026 &nbsp; | &nbsp; Track A")

H("1. Product and requirements")
P("The product keeps application settings (for example feature flags and limits). Every change creates a new "
  "version. A user can read any retained version, branch from an old version (a trial rollout) and roll back "
  "(continue from an old version). Research question: <b>when is structural sharing worth its cost compared "
  "with full copies and deltas?</b>")
B(["Correctness: a version never changes; a missing key returns <i>nothing</i>; an unknown or released version gives an error.",
   "Latency targets (base workload: 5,000 keys, 200 versions, 5 changes each): read under 2 µs, new version under 50 µs.",
   "Memory target (base workload): history under 5 MB."])
table([["Design", "Time per version (µs)", "Read any version (µs)", "Memory (MB)", "Meets all targets"]] +
      [[NAMES[s], f"{get(s,'update_us'):.2f}", f"{get(s,'read_old_ns')/1000:.2f}", f"{get(s,'memory_mb'):.2f}",
        "yes" if get(s,'update_us') < 50 and get(s,'read_old_ns') < 2000 and get(s,'memory_mb') < 5 else "no"]
       for s in NAMES])

H("2. API and data model")
P("Keys are strings, values are integers. Version 0 is empty. All stores implement the same C++ interface:")
code("Version commit(Version parent, Changes changes);   // new version, parent unchanged\n"
     "Version put(Version parent, Key k, Value v);       // commit with one change\n"
     "optional<Value> get(Version v, Key k);             // nothing if the key is missing\n"
     "vector<Version> versions();                        // retained versions\n"
     "void release(Version v);                           // stop retaining v")
P("<b>Version graph.</b> Each version has one parent, so the versions form a tree. Committing on an older version "
  "creates a branch. Merging is out of scope. <b>Retention:</b> versions are kept until released.")

H("3. Algorithms")
P("<b>Full copy.</b> A hash map per version.")
code("commit(p, changes): m = copy of map[p]; apply changes to m; store m\nget(v, k):          look up k in map[v]")
P("<b>Delta.</b> A version stores its changed keys and its parent. Optionally every k-th depth also stores a full map (checkpoint).")
code("commit(p, changes): store node(parent=p, delta=changes); if depth % k == 0: add full map\n"
     "get(v, key):        cur = v\n"
     "                    while cur exists:\n"
     "                        if cur knows key: return it\n"
     "                        if cur is a checkpoint: return nothing\n"
     "                        cur = parent(cur)\n"
     "                    return nothing")
P("<b>Persistent tree.</b> A treap: a binary search tree on keys and a max-heap on priority = hash(key).")
code("insert(node, key, value):               # returns a NEW subtree root\n"
     "    if node is null: return new Node(key, value)\n"
     "    c = copy(node)                       # the old node is never modified\n"
     "    if key == c.key: c.value = value\n"
     "    elif key < c.key: c.left = insert(node.left, ...);  rotate right if child priority is higher\n"
     "    else:             c.right = insert(node.right, ...); rotate left if child priority is higher\n"
     "    return c\n"
     "commit(p, changes): root = root[p]; for each change: root = insert(root, ...); store root")

H("4. Invariants and correctness")
B(["<b>Immutability / snapshot consistency:</b> get(v, k) returns the same answer until v is released.",
   "<b>Full copy:</b> a commit writes only into its own new map, so no earlier map can change.",
   "<b>Delta:</b> a stored delta is never edited. get follows the path from v to the root and takes the first hit, "
   "which is the most recent write on that path. A checkpoint equals the result of replaying that path (induction on depth).",
   "<b>Tree:</b> insert writes only to nodes it has just created. Before rotating, the child on the insertion path "
   "is itself a new copy; rotation copies it again before editing. So every node reachable from an older root is unchanged.",
   "<b>Tree order:</b> rotations preserve the in-order sequence of keys and restore the heap property one level at a time.",
   "<b>Memory ownership:</b> tree nodes are held by shared_ptr to const Node. Releasing a root frees exactly the "
   "nodes that no other version references. There are no cycles, so reference counting is sufficient."])
P("<b>Reclamation.</b> Full copy frees the released map. The tree frees unshared nodes. The delta store only hides "
  "the version, because descendants may need its delta; compacting delta chains is out of scope.")
P("<b>A real trap.</b> Updating the newest tree in place and reusing its root (a tempting speed-up, present in the "
  "lecture 9 exercise) breaks immutability: the previous version shares those nodes and silently changes. The "
  "random-history test against an oracle is designed to catch this.")

H("5. Complexity")
P("N = keys, c = changes per version, d = chain length from v to the root or checkpoint, k = checkpoint interval. "
  "Hash map costs are expected values (worst case O(N) per lookup). Key comparison and hashing are treated as O(1).")
table([["", "Full copy", "Delta", "Delta + checkpoint", "Tree (treap)"],
       ["New version", "O(N + c) expected", "O(c) expected", "O(c), plus O(N + chain) every k-th; amortized O(c + N/k) on a chain", "O(c log N) expected, O(cN) worst"],
       ["Read", "O(1) expected", "O(d) expected", "O(k) expected", "O(log N) expected, O(N) worst"],
       ["Space per version", "O(N)", "O(c)", "O(c + N/k) amortized on a chain", "O(c log N) expected new nodes"]],
      [2.6*cm, 3*cm, 2.8*cm, 4*cm, 4*cm])
P("The treap bounds are expected because they assume hash priorities behave like independent random values. "
  "Checkpoint bounds assume a linear chain; with branches, each branch crossing a multiple of k pays for its own checkpoint.")

H("6. Hypotheses (written before benchmarking)")
r1, r2 = get("full","memory_mb")/get("delta","memory_mb"), get("full","memory_mb")/get("tree","memory_mb")
dg = get("delta","read_old_ns",versions=1000)/get("delta","read_old_ns",versions=50)
tg = get("tree","read_old_ns",versions=1000)/get("tree","read_old_ns",versions=50)
ratio = get("tree","memory_mb",changes=1500)/get("full","memory_mb",changes=1500)
table([["Hypothesis (refutation rule)", "Measured", "Verdict"],
       [Paragraph("H1: small updates: delta and tree use at least 10x less memory than full copy.", st["BodyText"]),
        f"delta {r1:.0f}x, tree {r2:.0f}x", "supported" if min(r1, r2) >= 10 else "refuted"],
       [Paragraph("H2: from 50 to 1000 versions, delta read time grows at least 5x and tree read time less than 2x.", st["BodyText"]),
        f"delta {dg:.1f}x, tree {tg:.1f}x", "supported" if dg >= 5 and tg < 2 else "refuted"],
       [Paragraph("H3: at 30% changed keys per version the tree uses at least 0.8x the memory of full copy.", st["BodyText"]),
        f"{ratio:.2f}x", "supported" if ratio >= 0.8 else "refuted"]], [10*cm, 3.6*cm, 2.4*cm])

H("7. Method")
P("Base workload: 5,000 keys loaded in version 1, then 200 versions of 5 uniform changes, no branching. One factor "
  "is varied at a time: keys, versions, changes (1,500 = 30%), locality (hot: 90% of updates go to about 1% of keys) "
  "and branching (probability of committing on a random older version). Seeds 1 to 5 give five independent traces "
  "per configuration and all stores receive the identical trace. Each run is a separate process; run order is "
  "shuffled (seed 2026). Timed regions: initial load (build); all later commits (update); 20,000 random reads over "
  "all versions and over the newest one, after 2,000 warm-up reads (building the query list is not timed). "
  "Structure memory counts live bytes requested with new; it excludes allocator headers. Peak RSS is for the whole "
  "process, including the trace and program. After timing, 10 sampled versions per run are compared with exact "
  "snapshots rebuilt from the trace. Timeout: 120 s per run.")
code((R / "machine.txt").read_text())
P("Failed runs: " + escape((R / "failed_runs.txt").read_text()))

H("8. Results")
P("Base workload, median [min to max] of five runs:")
def cell(s, m, f="{:.2f}"):
    return f"{f.format(get(s,m))} [{f.format(get(s,m,stat='min'))}-{f.format(get(s,m,stat='max'))}]"
table([["Metric"] + list(NAMES.values())] +
      [[label] + [cell(s, m) for s in NAMES] for label, m in
       [("Build (ms)", "build_ms"), ("Update (µs/version)", "update_us"), ("Read any (ns)", "read_old_ns"),
        ("Read newest (ns)", "read_new_ns"), ("Structure (MB)", "memory_mb"), ("Peak RSS (MB)", "peak_rss_mb")]])
table([["Throughput (base)"] + list(NAMES.values()),
       ["New versions/s"] + [f"{1e6/get(s,'update_us'):,.0f}" for s in NAMES],
       ["Reads/s (any version)"] + [f"{1e9/get(s,'read_old_ns'):,.0f}" for s in NAMES]])
P(f"Tree height in the base workload: {get('tree','tree_height'):.0f} (log2 of 5,000 is about 12.3). "
  "The plots below show update cost, lookup latency and memory for each varied factor.")
for factor in ["keys", "versions", "changes", "hot", "branch"]:
    path = R / f"plot_{factor}.png"
    w, h = ImageReader(str(path)).getSize()
    story.append(Image(str(path), width=17*cm, height=17*cm*h/w))

H("9. Interpretation")
B([f"Full copy gives fast reads, but its memory grows with N times the number of versions: {get('full','memory_mb',versions=1000):.0f} MB at 1,000 versions "
   f"against {get('tree','memory_mb',versions=1000):.1f} MB for the tree.",
   f"Delta uses the least memory with small updates, but reads walk the chain: {get('delta','read_old_ns',versions=1000):.0f} ns at 1,000 versions. "
   f"Checkpoints reduce this to {get('delta32','read_old_ns',versions=1000):.0f} ns at {get('delta32','memory_mb',versions=1000):.1f} MB.",
   f"With 1,500 changes per version the tree takes {get('tree','update_us',changes=1500):.0f} µs per version against "
   f"{get('full','update_us',changes=1500):.0f} µs for full copy: so many paths are copied that little is shared.",
   "More branching gives shorter paths to the root, so delta reads get faster. With branches few versions may reach depth 32, so checkpoints matter less.",
   "H2 expected the tree to be almost unaffected by the number of versions. Its algorithmic path length does not depend on it; "
   "a likely (not measured) cause of any slowdown is poorer cache locality when random reads touch nodes of many versions.",
   "Choice: the persistent tree is a good default for a settings service with many small changes and reads of old versions. "
   "Full copy is reasonable for few versions or large changes; delta for write-heavy audit logs that are rarely read."])

H("10. Applications, limitations and changed assumption")
P("Applications: configuration history, undo/redo, staged rollouts, audit of what was live at a given time.")
B(["In memory only: no persistence to disk or crash recovery. No thread safety for concurrent writers.",
   "No key deletion and no merging of branches. Released delta versions keep their memory.",
   "One machine, synthetic data, keys up to 20,000 and versions up to 1,000. Single-factor variation does not show interactions.",
   "shared_ptr adds memory per node; a custom allocator could reduce it.",
   "Changed assumption: if nearly all reads are of the newest version, a delta store could keep one up-to-date map for the head "
   "and use deltas only for history."])

H("11. AI use, libraries and sources")
P("AI: Claude (Anthropic) wrote the initial code, tests, benchmark and plotting scripts and this report draft from the "
  "project brief and lecture files. Verification: automated tests against an exact oracle and per-run validation of sampled versions.")
P("Sources: SE618 Lecture 9 slides and exercise (three-store comparison, path copying, counting allocator idea). "
  "Libraries: C++17 standard library; Python with matplotlib and reportlab.")

SimpleDocTemplate(str(R / f"DSSP_{SID}_Report.pdf"), pagesize=A4, leftMargin=1.8*cm, rightMargin=1.8*cm,
                  topMargin=1.5*cm, bottomMargin=1.5*cm).build(story)
print("report written")
