#!/usr/bin/env python3
import re, subprocess
from pathlib import Path

SCRATCH = Path("/home/kris/.gemini/antigravity/brain/846151c6-c6eb-4bfc-bd6e-b34277df6d7e/scratch")
OUT = Path("slabflux-bench/results/b02_cross_core.csv")
OUT.parent.mkdir(parents=True, exist_ok=True)

rows = ["suite,impl,run,p50_ns,p95_ns,p99_ns,p999_ns,p9999_ns,max_ns,mean_ns"]
for r in range(10):
    # Seastar smp::submit_to (200K RTT)
    p = subprocess.run(
        ["taskset", "-c", "0,1", str(SCRATCH / "seastar_vs_slabflux"),
         "--smp", "2", "--cpuset", "0,1", "--memory", "512M", "--poll-mode", "--overprovisioned"],
        capture_output=True, text=True
    )
    m = re.search(r"mean=([\d.]+) ns\s+p50=(\d+) ns\s+p99=(\d+) ns\s+p99\.9=(\d+) ns\s+max=(\d+) ns", p.stdout + p.stderr)
    if m:
        mean, p50, p99, p999, mx = m.groups()
        rows.append(f"B02,seastar_smp_submit_to,{r},{p50},0,{p99},{p999},0,{mx},{mean}")

    # SlabFlux spsc_ring_conduit (200K RTT)
    p2 = subprocess.run(
        ["taskset", "-c", "0,1", str(SCRATCH / "spsc_vs_rigtorp")],
        capture_output=True, text=True
    )
    m2 = re.search(r"SLABFLUX spsc_ring_conduit RTT:\s+mean=\s*([\d.]+) ns\s+p50=\s*(\d+) ns\s+p99=\s*(\d+) ns\s+p99\.9=\s*(\d+) ns\s+max=\s*(\d+) ns", p2.stdout + p2.stderr)
    if m2:
        mean, p50, p99, p999, mx = m2.groups()
        rows.append(f"B02,slabflux_spsc,{r},{p50},0,{p99},{p999},0,{mx},{mean}")

OUT.write_text("\n".join(rows) + "\n")
print(f"Wrote {len(rows)-1} rows to {OUT}")
