#!/usr/bin/env python3
"""Check the recorded evidence or assemble a portable QNX target tree."""
import argparse
import csv
import hashlib
import json
import shutil
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROOF = ROOT / "docs/validation"
BIN = ROOT / "prebuilt/qnx8-aarch64"


def check(ok, message):
    if not ok:
        raise SystemExit("FAIL " + message)


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1048576), b""):
            h.update(block)
    return h.hexdigest()


def review():
    for row in (PROOF / "sha256.txt").read_text().splitlines():
        expected, name = row.split("  ", 1)
        check(digest(ROOT / name) == expected, name)
    for name in ("corex-service", "corex-cockpit", "visiondrive", "classify"):
        with (BIN / name).open("rb") as fh:
            header = fh.read(20)
        check(header[:6] == bytes.fromhex("7f454c460201") and header[18:] == bytes([183, 0]), name)
    print("PASS manifest and four little-endian AArch64 ELF headers")
    pi = (PROOF / "pi-check.txt").read_text().splitlines()
    check(sum(s.startswith("PASS ") for s in pi) == 8, "Pi checks")
    rows = [json.loads(s) for s in (PROOF / "bench.txt").read_text().splitlines()[:12]]
    check([r["package"] for r in rows[:5]] == [0,1,1,3,5], "update")
    check([r["outputs"] for r in rows[5:8]] == [1,3,7], "outputs")
    check([(r["isolated"],r["rejected"]) for r in rows[8:10]] == [(1,1),(0,1)], "V2X")
    check([rows[i]["speed_tenths"] for i in (0,2,4,11)] == [660,740,740,400], "drive limits")
    print("PASS recorded supervisor checks and bench transitions")
    road = PROOF / "wonju"
    stats = json.loads((road / "run_summary.json").read_text())
    check(stats["frames"] == 1824 and abs(stats["frames"]/stats["elapsed_sec"] - stats["fps"]) < .001, "FPS")
    with (road / "run.csv").open(newline="") as stream:
        events = list(csv.DictReader(stream))
    raw = [json.loads(s) for s in (road / "run.jsonl").read_text().splitlines()]
    check(len(events) == len(raw) == 1363, "row count")
    for i,(a,b) in enumerate(zip(events,raw)):
        check(float(a["video_seconds"]) == b["seconds"] and int(a["id"]) == b["id"]
              and all(a[k] == b[k] for k in ("event","class","severity")), "event %d" % i)
    print("PASS CSV / JSONL", dict(Counter(r["event"] for r in events)))


def stage(args):
    out = ROOT / "build/hanzo-pi"
    sources = {"cockpit/run-cockpit.sh": ROOT/"scripts/run-cockpit.sh",
               "cockpit/Barlow-OFL.txt": ROOT/"assets/Barlow-OFL.txt"}
    for name in ("corex-service","corex-cockpit"):
        sources["cockpit/"+name] = (ROOT/"build/cockpit" if args.rebuilt else BIN)/name
    for name in ("flank.rgb","tail.rgb","hanzo-hd.rgb","road-coupe.rgba"):
        sources[name] = ROOT/"assets/studio"/name
    sources["start.sh"] = ROOT/"scripts/start-pi.sh"
    if args.road:
        sources["visiondrive"] = (ROOT/"build/visiondrive" if args.rebuilt else BIN)/"visiondrive"
        sources["run-road.sh"] = ROOT/"visiondrive/run-road.sh"
        sources["road.mp4"] = args.road
        sources["detect.tflite"] = args.model
        check(digest(args.model) == (PROOF/"pi-check.txt").read_text().splitlines()[1].split()[0], "unexpected model")
    for src in sources.values():
        check(src.is_file(), str(src))
    for name,src in sources.items():
        dst = out/name
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src,dst)
        check(digest(src)==digest(dst),name)
    print("PASS",len(sources),"files staged in",out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", action="store_true")
    parser.add_argument("--rebuilt", action="store_true")
    parser.add_argument("--road", type=Path)
    parser.add_argument("--model", type=Path, default=ROOT/"build/visiondrive/model/detect.tflite")
    args = parser.parse_args()
    review()
    if args.stage or args.road:
        stage(args)
