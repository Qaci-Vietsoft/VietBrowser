#!/usr/bin/env python3
"""Security scorecard of a VietBrowser release candidate
(add-scam-and-login-protection, task 1.1, design D7; spec security-scorecard).

Reads the recorded results of each measure from a release candidate's
verification folder, one JSON file per measure (<measure id>.json), and writes
scorecard.json and scorecard.md into the same folder, compared with the
previous release candidate's scorecard.

  scorecard.py --results DIR --candidate NAME [--previous OLD/scorecard.json]
               [--thresholds fork/security-thresholds.json]

Every measure in the spec appears in the scorecard. Each one has a value, or
"not measured" with the reason, and its method, data, date and duration.

A measure counts towards a public release only when it was measured against
the real services, on every platform it needs, with independent test sets
(spec "Unmeasured is never passed"):
  - a missing or incomplete result is "not measured";
  - a result against a local test server is "measured against a test
    server", and does not count;
  - a stored-login platform with no result is "not measured: no Windows
    machine" (or Mac), and does not count;
  - a phishing set built only from the list server's feeds is "not
    independent", and does not count.
Whether the release may go ahead is decided by the public-release check
(verify.py, task 8.1), which reads this scorecard and the thresholds.

A result file holds (or {"status": "not measured", "reason": "..."}):
  {"method": "...", "data": "...", "date": "2026-12-10T05:00:00Z",
   "seconds": 12.5, "against": "real" | "test server", "platform": "...",
   ...the measure's own fields, described in MEASURES below}

Exit status: 0 when the scorecard was written, 2 when it could not be.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import statistics
import sys
from pathlib import Path

FORK = Path(__file__).resolve().parents[1]
DEFAULT_THRESHOLDS = FORK / "security-thresholds.json"
COMMON_FIELDS = ("method", "data", "date", "seconds")
PHISHING_SETS = ("vietnamese", "global")
# The release platforms of spec platform-support, "Release platforms".
RELEASE_PLATFORMS = {
    "windows-x64": "Windows", "windows-arm64": "Windows",
    "macos-arm64": "Mac", "macos-x64": "Mac",
}
TIME_TO_BLOCK_LIMIT_HOURS = 48

# id, title, what the result file holds besides the common fields.
MEASURES = [
    ("patch_gap", "Engine patch gap",
     '"result": "pass" | "fail", "missing": [versions], "days": days the oldest '
     "missing security release has been out (spec engine-security-currency)"),
    ("phishing", "Phishing detection and false positives",
     '"sets": {"vietnamese" | "global": {"independent": bool, "sources": [...], '
     '"gathered": date, "size": n}}, "browsers": [{"name", "version", "sets": '
     '{set: {"dangerous_live", "detected", "dead_left_out", "clean", "clean_warned"}}}]'),
    ("time_to_block", "Time to block new Vietnamese scam sites",
     '"addresses": [{"reported": time, "first_warned": time | null}]'),
    ("lookalike", "Lookalike detection for listed Vietnamese sites",
     '"generated", "warned", "genuine", "genuine_warned"'),
    ("breach_check_privacy", "Breach-check privacy",
     '"result": "pass" | "fail", "detail"'),
    ("stored_login", "Stored-login tests on each release platform",
     '"platforms": {platform: {"result": "pass" | "fail", "detail"}}'),
    ("feature_parity", "Feature-parity differences", '"differences": n'),
    ("ct_data_age", "Age of the built-in certificate-transparency data",
     '"days": n, "update_source": bool'),
    ("connection_list", "Every connection on the connection list",
     '"result": "pass" | "fail", "unlisted": [hosts], "pending": [hosts]'),
]


class ScorecardError(Exception):
    pass


def now() -> str:
    return dt.datetime.now(dt.timezone.utc).replace(microsecond=0).isoformat()


def parse_time(text: str) -> dt.datetime:
    value = dt.datetime.fromisoformat(text.replace("Z", "+00:00"))
    return value if value.tzinfo else value.replace(tzinfo=dt.timezone.utc)


def load_thresholds(path: Path) -> dict:
    data = json.loads(path.read_text())
    for key in ("status", "phishing_detection_min_percent", "clean_address_warnings_max",
                "feature_parity_differences_max",
                "ct_data_max_age_days_without_update_source"):
        if key not in data:
            raise ScorecardError(f"{path}: no {key!r}")
    return data


# --- Measures -------------------------------------------------------------------

def not_measured(reason: str) -> dict:
    return {"status": "not measured", "reason": reason, "counts_for_release": False,
            "not_counted_because": [f"not measured: {reason}"]}


def evaluate(measure: str, result: dict, thresholds: dict) -> dict:
    """The scorecard entry of one measure from its recorded result."""
    entry = {k: result[k] for k in COMMON_FIELDS}
    entry["platform"] = result.get("platform")
    against = result.get("against", "real")
    entry["status"] = "measured" if against == "real" else "measured against a test server"
    reasons = [] if against == "real" else [
        f"measured against {against}, not the real services"]
    entry.update(globals()[f"_{measure}"](result, thresholds, reasons))
    entry["counts_for_release"] = not reasons
    entry["not_counted_because"] = reasons
    return entry


def _pass_fail(result: dict, reasons: list[str], what: str) -> dict:
    value = result.get("result")
    if value not in ("pass", "fail"):
        raise ScorecardError(f'{what}: "result" must be "pass" or "fail"')
    return {"value": value, "summary": value + (f" ({result['detail']})"
                                                 if result.get("detail") else ""),
            "threshold": "pass", "meets_threshold": value == "pass"}


def _patch_gap(result, thresholds, reasons) -> dict:
    entry = _pass_fail(result, reasons, "patch_gap")
    missing = result.get("missing", [])
    entry["value"] = {"result": result["result"], "missing": missing,
                      "days": result.get("days", 0)}
    entry["summary"] = ("no security release missing for more than 7 days"
                        if result["result"] == "pass" else
                        f"missing {', '.join(missing)} ({result.get('days')} days)")
    entry["threshold"] = "no security release of the branch missing for more than 7 days"
    return entry


def _phishing(result, thresholds, reasons) -> dict:
    minimum = thresholds["phishing_detection_min_percent"]
    max_clean = thresholds["clean_address_warnings_max"]
    sets = result.get("sets", {})
    browsers = result.get("browsers", [])
    ours = next((b for b in browsers if b.get("name") == "VietBrowser"), None)
    if ours is None:
        raise ScorecardError('phishing: no "VietBrowser" entry in "browsers"')
    per_set, meets, parts = {}, True, []
    for name in PHISHING_SETS:
        info, counts = sets.get(name), ours.get("sets", {}).get(name)
        if not info or not counts:
            per_set[name] = {"status": "not measured", "reason": "no result for this set"}
            reasons.append(f"{name} set not measured")
            meets = None if meets is not False else False
            parts.append(f"{name}: not measured")
            continue
        live = counts["dangerous_live"]
        rate = round(100.0 * counts["detected"] / live, 1) if live else None
        per_set[name] = {"detection_percent": rate, "detected": counts["detected"],
                         "dangerous_live": live,
                         "dead_left_out": counts.get("dead_left_out", 0),
                         "clean": counts["clean"], "clean_warned": counts["clean_warned"],
                         "independent": bool(info.get("independent")),
                         "sources": info.get("sources", []),
                         "gathered": info.get("gathered"), "size": info.get("size")}
        if not info.get("independent"):
            reasons.append(f"{name} set is not independent: built only from the "
                           "list server's feeds")
        if live == 0:
            reasons.append(f"{name} set has no live dangerous address")
        set_meets = rate is not None and rate >= minimum and counts["clean_warned"] <= max_clean
        if meets is not None:
            meets = meets and set_meets
        parts.append(f"{name}: {rate}% of {live} live ({counts.get('dead_left_out', 0)} "
                     f"dead left out), {counts['clean_warned']}/{counts['clean']} "
                     "clean warned")
    comparison = []
    for browser in browsers:
        row = {"name": browser.get("name"), "version": browser.get("version"),
               "tested": browser.get("tested", result["date"])}
        for name in PHISHING_SETS:
            counts = browser.get("sets", {}).get(name)
            if counts and counts.get("dangerous_live"):
                row[name] = {"detection_percent": round(
                    100.0 * counts["detected"] / counts["dangerous_live"], 1),
                    "clean_warned": counts["clean_warned"], "clean": counts["clean"]}
            else:
                row[name] = "not measured"
        comparison.append(row)
    return {"value": per_set, "summary": "; ".join(parts),
            "threshold": f"at least {minimum}% on each set, at most {max_clean} clean "
                         "addresses warned",
            "meets_threshold": meets, "comparison": comparison}


def _time_to_block(result, thresholds, reasons) -> dict:
    addresses = result.get("addresses", [])
    if not addresses:
        raise ScorecardError("time_to_block: no addresses")
    minutes, rows = [], []
    for item in addresses:
        reported = parse_time(item["reported"])
        warned = item.get("first_warned")
        if warned:
            value = round((parse_time(warned) - reported).total_seconds() / 60, 1)
        else:
            value = None   # not warned within the limit
        minutes.append(value if value is not None
                       else float(TIME_TO_BLOCK_LIMIT_HOURS * 60 + 1))
        rows.append({"reported": item["reported"], "first_warned": warned,
                     "minutes": value})
    median = statistics.median(minutes)
    slowest = max(minutes)
    over = TIME_TO_BLOCK_LIMIT_HOURS * 60

    def text(value: float) -> str:
        return f"over {TIME_TO_BLOCK_LIMIT_HOURS} h" if value > over else f"{value:g} min"
    return {"value": {"addresses": rows, "median_minutes": None if median > over else median,
                      "slowest_minutes": None if slowest > over else slowest,
                      "not_warned": sum(1 for r in rows if r["minutes"] is None)},
            "summary": f"median {text(median)}, slowest {text(slowest)}, "
                       f"{len(rows)} addresses",
            "threshold": None, "meets_threshold": None}


def _lookalike(result, thresholds, reasons) -> dict:
    generated, warned = result["generated"], result["warned"]
    rate = round(100.0 * warned / generated, 1) if generated else None
    if result.get("warnings_shown_by_the_browser") is False:
        reasons.append("the lookalike matcher was measured, but the browser shows no "
                       "lookalike warning yet: "
                       + result.get("why_not_shown", "no reason recorded"))
    return {"value": {"generated": generated, "warned": warned, "detection_percent": rate,
                      "genuine": result["genuine"],
                      "genuine_warned": result["genuine_warned"]},
            "summary": f"{rate}% of {generated} generated lookalikes warned; "
                       f"{result['genuine_warned']}/{result['genuine']} genuine sites warned",
            "threshold": None, "meets_threshold": None}


def _breach_check_privacy(result, thresholds, reasons) -> dict:
    return _pass_fail(result, reasons, "breach_check_privacy")


def _stored_login(result, thresholds, reasons) -> dict:
    platforms = result.get("platforms", {})
    value, meets, parts = {}, True, []
    for platform, machine in RELEASE_PLATFORMS.items():
        outcome = platforms.get(platform)
        if not outcome:
            value[platform] = {"status": "not measured", "reason": f"no {machine} machine"}
            reasons.append(f"{platform}: not measured: no {machine} machine")
            meets = False   # the release check treats it as failing
            parts.append(f"{platform}: not measured: no {machine} machine")
            continue
        value[platform] = {"status": "measured", "result": outcome["result"],
                           "detail": outcome.get("detail")}
        meets = meets and outcome["result"] == "pass"
        parts.append(f"{platform}: {outcome['result']}")
    others = sorted(set(platforms) - set(RELEASE_PLATFORMS))
    for platform in others:   # e.g. Linux runs: recorded, not a release platform
        value[platform] = {"status": "measured", "result": platforms[platform]["result"],
                           "detail": platforms[platform].get("detail"),
                           "note": "not a release platform"}
    return {"value": value, "summary": "; ".join(parts),
            "threshold": "pass on every release platform", "meets_threshold": meets}


def _feature_parity(result, thresholds, reasons) -> dict:
    count = int(result["differences"])
    maximum = thresholds["feature_parity_differences_max"]
    return {"value": count, "summary": f"{count} differences",
            "threshold": f"at most {maximum}", "meets_threshold": count <= maximum}


def _ct_data_age(result, thresholds, reasons) -> dict:
    days = int(result["days"])
    update_source = bool(result.get("update_source"))
    limit = thresholds["ct_data_max_age_days_without_update_source"]
    return {"value": {"days": days, "update_source": update_source},
            "summary": f"{days} days old, " + ("an update source is configured"
                                               if update_source else "no update source"),
            "threshold": f"at most {limit} days old when no update source is configured",
            "meets_threshold": update_source or days <= limit}


def _connection_list(result, thresholds, reasons) -> dict:
    entry = _pass_fail(result, reasons, "connection_list")
    unlisted = result.get("unlisted", [])
    pending = result.get("pending", [])
    entry["value"] = {"result": result["result"], "unlisted": unlisted, "pending": pending}
    if result["result"] == "pass":
        entry["summary"] = "every connection is listed"
    else:
        parts = ([f"not on the list: {', '.join(unlisted)}"] if unlisted else []) + (
            [f"waiting on an owner decision: {', '.join(pending)}"] if pending else [])
        entry["summary"] = "; ".join(parts) or "see the run"
    return entry


# --- Scorecard ------------------------------------------------------------------

def read_result(folder: Path, measure: str) -> dict | str:
    """The recorded result, or the reason why there is none."""
    path = folder / f"{measure}.json"
    if not path.is_file():
        return "no result recorded"
    try:
        result = json.loads(path.read_text())
    except json.JSONDecodeError as error:
        return f"result file is not valid JSON ({error.msg})"
    if result.get("status") == "skipped":
        return f"skipped: {result.get('reason', 'no reason given')}"
    if result.get("status") == "not measured":
        return result.get("reason", "no reason given")
    missing = [k for k in COMMON_FIELDS if k not in result]
    if missing:
        return f"result file incomplete (no {', '.join(missing)})"
    return result


def compare(entry: dict, old: dict | None) -> dict:
    if old is None:
        return {"previous": None, "changed": None}
    return {"previous": {"status": old.get("status"), "summary": old.get("summary"),
                         "reason": old.get("reason")},
            "changed": (old.get("status"), old.get("value")) !=
                       (entry.get("status"), entry.get("value"))}


def build(results: Path, candidate: str, thresholds: dict,
          previous: dict | None = None, today: str | None = None) -> dict:
    measures = []
    old_by_id = {m["id"]: m for m in (previous or {}).get("measures", [])}
    for measure, title, _ in MEASURES:
        result = read_result(results, measure)
        if isinstance(result, str):
            entry = not_measured(result)
        else:
            try:
                entry = evaluate(measure, result, thresholds)
            except (ScorecardError, KeyError, TypeError, ValueError) as error:
                entry = not_measured(f"result file not usable ({error})")
        entry = {"id": measure, "title": title, **entry}
        entry.update(compare(entry, old_by_id.get(measure)))
        measures.append(entry)
    return {
        "candidate": candidate,
        "produced": today or now(),
        "results_folder": str(results),
        "thresholds": {"status": thresholds["status"],
                       "agreed_by": thresholds.get("agreed_by"),
                       "agreed_on": thresholds.get("agreed_on")},
        "previous_candidate": (previous or {}).get("candidate"),
        "measures": measures,
        "counted_for_release": sum(1 for m in measures if m["counts_for_release"]),
        "not_measured": [m["id"] for m in measures if m["status"] == "not measured"],
    }


def markdown(card: dict) -> str:
    lines = [
        f"# Security scorecard: {card['candidate']}",
        "",
        f"Produced {card['produced']}. Thresholds: {card['thresholds']['status']}"
        + (f", agreed by {card['thresholds']['agreed_by']} on "
           f"{card['thresholds']['agreed_on']}" if card["thresholds"].get("agreed_by") else "")
        + ". Previous scorecard: "
        + (card["previous_candidate"] or "none") + ".",
        "",
        "A measure counts towards a public release only when it was measured against "
        "the real services, on every platform it needs, with independent test sets.",
        "",
        "| Measure | Status | Result | Threshold | Meets | Valid for the release check | Previous "
        "| Method | Data | Date | Duration |",
        "|---|---|---|---|---|---|---|---|---|---|---|",
    ]
    for m in card["measures"]:
        result = m.get("summary") or m.get("reason", "")
        meets = {True: "yes", False: "no", None: "n/a"}[m.get("meets_threshold")]
        counts = "yes" if m["counts_for_release"] else "no: " + "; ".join(
            m["not_counted_because"])
        previous = ("none" if m["previous"] is None else
                    (m["previous"].get("summary") or m["previous"].get("reason") or
                     m["previous"]["status"]) + (" (changed)" if m["changed"] else ""))
        duration = f"{m['seconds']} s" if "seconds" in m else ""
        cells = [m["title"], m["status"], result, m.get("threshold") or "none", meets,
                 counts, previous, m.get("method", ""), m.get("data", ""),
                 m.get("date", ""), duration]
        lines.append("| " + " | ".join(str(c).replace("|", "\\|") for c in cells) + " |")
    phishing = next(m for m in card["measures"] if m["id"] == "phishing")
    if phishing.get("comparison"):
        lines += ["", "## Phishing: comparison with other browsers", "",
                  "| Browser | Version | Tested | Vietnamese set | Global set |",
                  "|---|---|---|---|---|"]
        for row in phishing["comparison"]:
            def cell(value) -> str:
                if isinstance(value, dict):
                    return (f"{value['detection_percent']}%, {value['clean_warned']}/"
                            f"{value['clean']} clean warned")
                return str(value)
            lines.append(f"| {row['name']} | {row['version']} | {row['tested']} | "
                         f"{cell(row['vietnamese'])} | {cell(row['global'])} |")
    return "\n".join(lines) + "\n"


def write(card: dict, folder: Path) -> tuple[Path, Path]:
    json_path, md_path = folder / "scorecard.json", folder / "scorecard.md"
    json_path.write_text(json.dumps(card, indent=2, ensure_ascii=False) + "\n")
    md_path.write_text(markdown(card))
    return json_path, md_path


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--results", type=Path, required=True,
                        help="the release candidate's verification folder")
    parser.add_argument("--candidate", required=True)
    parser.add_argument("--previous", type=Path,
                        help="the previous release candidate's scorecard.json")
    parser.add_argument("--thresholds", type=Path, default=DEFAULT_THRESHOLDS)
    args = parser.parse_args(argv)
    try:
        if not args.results.is_dir():
            raise ScorecardError(f"no folder {args.results}")
        thresholds = load_thresholds(args.thresholds)
        previous = json.loads(args.previous.read_text()) if args.previous else None
        card = build(args.results, args.candidate, thresholds, previous)
        json_path, md_path = write(card, args.results)
    except (ScorecardError, OSError, json.JSONDecodeError) as error:
        print(f"scorecard.py: {error}", file=sys.stderr)
        return 2
    print(f"wrote {json_path} and {md_path}: {card['counted_for_release']} of "
          f"{len(card['measures'])} measures count for release; not measured: "
          f"{', '.join(card['not_measured']) or 'none'}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
