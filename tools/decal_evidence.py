"""Offline v0.5.2 evidence report; reads a supplied CAF log only."""
import argparse
import json
import re
from datetime import datetime
from pathlib import Path

LINE = re.compile(r"^\[CAF\] utc=(\S+) pid=(\d+) tid=(\d+) (decal_\w+) (.*)$")
FIELD = re.compile(r"(\w+)=([^\s]+)")
COUNTERS = ("calls", "completed", "bypass", "zero", "nonzero", "native",
            "heap", "skip", "large", "large_heap", "peak_vertices",
            "peak_bytes", "cleanup_fail")


def report(lines):
    sessions, active = [], {}
    ignored = 0
    for line in lines:
        match = LINE.match(line.strip())
        if not match:
            ignored += 1
            continue
        utc, pid, tid, kind, payload = match.groups()
        try:
            datetime.fromisoformat(utc.replace("Z", "+00:00"))
        except ValueError:
            ignored += 1
            continue
        fields = dict(FIELD.findall(payload))
        event = fields.get("event")
        if pid not in active or (kind == "decal_preflight" and event == "game_launch"
                                 and active[pid]["launch_seen"]):
            s = {"pid": int(pid), "start_utc": utc, "last_utc": utc,
                 "launch_seen": False, "scope": None, "install": None,
                 "summary_max": {}, "large_heap_samples": [],
                 "large_heap_sample_count": 0, "cleanup_fail_samples": 0,
                 "malformed_events": 0}
            sessions.append(s)
            active[pid] = s
        s = active[pid]
        s["last_utc"] = utc
        if kind == "decal_preflight" and event == "game_launch":
            s["launch_seen"] = True
        elif kind == "decal_scope":
            s["scope"] = fields.get("status")
        elif kind == "decal_fix" and "status" in fields:
            s["install"] = fields["status"]
        elif kind == "decal_fix" and event == "summary":
            for key in COUNTERS:
                if key not in fields:
                    continue
                try:
                    n = int(fields[key])
                    if n < 0:
                        raise ValueError
                except ValueError:
                    s["malformed_events"] += 1
                    continue
                s["summary_max"][key] = max(n, s["summary_max"].get(key, 0))
        elif kind == "decal_fix" and event == "allocation":
            try:
                size = int(fields["bytes"])
                count = int(fields["vertices"])
                if size < 0:
                    raise ValueError
            except (ValueError, KeyError):
                s["malformed_events"] += 1
                continue
            cleanup = fields.get("cleanup")
            if cleanup == "failed":
                s["cleanup_fail_samples"] += 1
            if fields.get("route") == "heap" and size > 128 * 1024:
                s["large_heap_sample_count"] += 1
                s["large_heap_samples"].append({"utc": utc, "tid": int(tid),
                                                "bytes": size, "vertices": count,
                                                "cleanup": cleanup})
                s["large_heap_samples"] = s["large_heap_samples"][-32:]
    for s in sessions:
        s["large_heap_observed"] = bool(s["large_heap_sample_count"] or
                                        s["summary_max"].get("large_heap", 0))
        s["cleanup_failure_observed"] = bool(s["cleanup_fail_samples"] or
                                             s["summary_max"].get("cleanup_fail", 0))
    return {"sessions": sessions, "ignored_lines": ignored,
            "limitations": [
                "Summary maxima are independent observations, not a consistent snapshot.",
                "Log silence does not prove that no allocations or crashes occurred.",
                "Cache initialization, cache occupancy, render reentry, and persistent decal data are not measured.",
                "Timestamp proximity alone does not establish causation.",
                "A missing launch marker can make PID reuse ambiguous."
            ]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    with args.log.open(encoding="utf-8-sig", errors="replace") as source:
        print(json.dumps(report(source), indent=2))


if __name__ == "__main__":
    main()
