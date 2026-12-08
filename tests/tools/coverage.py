#!/usr/bin/env python3
"""Aggregates gcov data for the waffle test suite.

Usage: tools/coverage.py <coverage-build-dir> [--min-overall 75] [--min-function 90]

Requires a build configured with -DWAFFLE_COVERAGE=ON whose tests have already
run. Prints overall line coverage, per-function coverage for the functions
named in the Test Plan, and the uncovered lines; exits non-zero if a threshold
is missed.

ImageViewer lives in a header, so its inline functions are instrumented in
every translation unit that includes it. Data is therefore collected from every
object with a .gcda and merged per source line (a line counts once, executed if
any object executed it), which is also how per-function numbers are computed.
"""

import argparse
import gzip
import json
import os
import subprocess
import sys
import tempfile

# Production sources that count toward the overall number. The Windows branch of
# platform.cpp is not compiled on Linux, so it is excluded automatically.
PRODUCTION_SOURCES = {
    "main.cpp", "appconfig.cpp", "startup.cpp", "imagelist.cpp", "imageformats.cpp",
    "imageloader.cpp", "casualhistory.cpp", "zoommodel.cpp", "imagecanvas.cpp",
    "bottombar.cpp", "fileactions.cpp", "imageviewer.cpp", "platform.cpp",
}

# Functions with a >= 90% line-coverage requirement (Test Plan section 5).
REQUIRED_FUNCTIONS = [
    "listImageFiles",
    "resolveStartupImages",
    "computeStartupGeometry",
    "resolvePath",
    "value",
    "pathList",
    "closeEvent",
    "showImages",
    "startCasualBrowsing",
    "loadImage",
    "zoomAt",
    "updateImage",
    "effectiveZoom",
    "nextLevel",
    "download",
    "copyImage",
    "deleteImage",
    "editImage",
    "openFileLocation",
    "reloadImage",
]


def short_name(demangled):
    return demangled.split("(")[0].rsplit("::", 1)[-1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("build_dir")
    parser.add_argument("--min-overall", type=float, default=75.0)
    parser.add_argument("--min-function", type=float, default=90.0)
    args = parser.parse_args()

    build_dir = os.path.abspath(args.build_dir)
    objects = []
    for root, _dirs, files in os.walk(build_dir):
        for name in files:
            if not name.endswith(".gcda"):
                continue
            prefix = os.path.join(root, name[:-len(".gcda")])
            objects.append(prefix + ".o" if os.path.exists(prefix + ".o") else prefix)
    objects.sort()
    if not objects:
        print("no .gcda files - build with -DWAFFLE_COVERAGE=ON and run the tests first")
        return 2

    # (source, line) -> {"count": max over objects, "function": demangled name}
    merged = {}
    for object_path in objects:
        scratch = tempfile.mkdtemp(prefix="waffle-gcov-")
        subprocess.run(["gcov", "-j", object_path], capture_output=True, text=True, cwd=scratch)
        for name in os.listdir(scratch):
            if not name.endswith(".gcov.json.gz"):
                continue
            with gzip.open(os.path.join(scratch, name)) as handle:
                data = json.load(handle)
            for entry in data.get("files", []):
                source = os.path.basename(entry["file"])
                if source not in PRODUCTION_SOURCES:
                    continue
                functions = {f["name"]: f["demangled_name"] for f in entry.get("functions", [])}
                for line in entry.get("lines", []):
                    key = (source, line["line_number"])
                    record = merged.setdefault(key, {"count": 0, "function": "", "text": ""})
                    record["count"] = max(record["count"], line["count"])
                    demangled = functions.get(line.get("function_name", ""), "")
                    if demangled:
                        record["function"] = demangled

    executed = sum(1 for record in merged.values() if record["count"] > 0)
    total = len(merged)
    overall = 100.0 * executed / total if total else 0.0
    print(f"Overall line coverage: {overall:.2f}% ({executed}/{total} lines)")
    print()

    by_function = {}
    for record in merged.values():
        if not record["function"]:
            continue
        stats = by_function.setdefault(short_name(record["function"]), {"covered": 0, "total": 0,
                                                                        "signature": record["function"]})
        stats["total"] += 1
        if record["count"] > 0:
            stats["covered"] += 1

    print(f"Required functions (>= {args.min_function:.0f}% lines):")
    failed = overall < args.min_overall
    for name in REQUIRED_FUNCTIONS:
        stats = by_function.get(name)
        if not stats:
            print(f"  {name:24s} NOT FOUND")
            failed = True
            continue
        percent = 100.0 * stats["covered"] / stats["total"]
        status = "ok" if percent >= args.min_function else "FAIL"
        if percent < args.min_function:
            failed = True
        print(f"  {name:24s} {percent:6.2f}% of {stats['total']:3d} lines  [{status}]  {stats['signature']}")

    print()
    print("All functions in the production sources:")
    for name in sorted(by_function):
        stats = by_function[name]
        percent = 100.0 * stats["covered"] / stats["total"]
        print(f"  {percent:6.2f}% of {stats['total']:3d} lines  {stats['signature']}")

    print()
    print("Uncovered lines:")
    for (source, line), record in sorted(merged.items()):
        if record["count"] == 0:
            print(f"  {source}:{line}  ({record['function'] or 'unknown function'})")

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
