"""Summarize a completed playback from EspHub logs_read JSON or plain text."""
import argparse
import json
import sys


def summaries(text):
    try:
        doc = json.loads(text)
    except ValueError:
        doc = None
    if isinstance(doc, dict) and "records" in doc:
        lines = [row.get("text", "") for row in doc["records"]]
    else:
        lines = text.splitlines()
    current = None
    for line in lines:
        if "motion.progress " in line:
            current = json.loads(line.split("motion.progress ", 1)[1])
        elif "motion.error" in line or "motion.source" in line:
            current = None
        elif "motion.complete" in line and current:
            frames, skip, scans, ms = (current[k] for k in ("frames", "skipped", "scans", "ms"))
            if not (0 <= skip < frames and scans >= frames - skip and ms > 0):
                raise ValueError("invalid playback counters")
            yield {"frames": frames, "skipped": skip, "ms": ms, "scans": scans,
                   "video_fps": round((frames - skip) * 1000 / ms, 3),
                   "scan_hz": round(scans * 1000 / ms, 3),
                   "drop_pct": round(100 * skip / frames, 3)}
            current = None


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", nargs="?", type=argparse.FileType("r"), default=sys.stdin)
    args = parser.parse_args()
    runs = list(summaries(args.log.read()))
    if not runs:
        parser.error("include the last motion.progress line and motion.complete")
    for run in runs:
        print(json.dumps(run))
