#!/usr/bin/env python3
"""Measures for the security scorecard that can run today
(add-scam-and-login-protection, task 1.4).

Writes result files for fork/scripts/scorecard.py into a release candidate's
verification folder:

  patch_gap.json        the engine patch gap, from the release record of the
                        build and Chrome's published releases
                        (fork/scripts/currency.py, spec engine-security-currency)
  ct_data_age.json      the age of the built-in certificate-transparency log
                        list (components/certificate_transparency/data/
                        log_list.json, log_list_timestamp), and whether an
                        update source for it is configured
  connection_list.json  the connection-list result of a traffic test run
                        (fork/scripts/traffic_test.py's report.json)
  lookalike.json        lookalikes generated from every protected Vietnamese
                        site, and the genuine sites, checked by the build's own
                        lookalike matcher (vietbrowser_unittests,
                        ProtectedDomainsTest.LookalikeMeasure; task 3.2)

and, for every other measure, a "not measured" file with the reason, unless a
result file is already there.

  scorecard_measures.py --out DIR [--target linux-dev] [--traffic REPORT]
                        [--releases FILE] [--today YYYY-MM-DD]

Then: scorecard.py --results DIR --candidate NAME.

The certificate-transparency list is updated in Chrome through Google's
component updater, whose use is owner decision 0.4(d); until it is decided,
no update source counts as configured.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import currency  # noqa: E402
import scorecard  # noqa: E402

CT_LOG_LIST = Path("components/certificate_transparency/data/log_list.json")
NOT_YET = {
    "phishing": "no phishing test sets yet (task 1.2) and no harness run (task 1.3)",
    "time_to_block": "no Vietnamese source to monitor yet (owner decision 0.2, row s3)",
    "lookalike": "vietbrowser_unittests is not built for this target",
    "breach_check_privacy": "no real breach-check server yet (tasks 6.5, 0.2 row s7); "
                            "the browser tests against a test server are recorded in "
                            "fork-gates.md",
    "stored_login": "no Windows or Mac machine (EC 7.1, 7.2)",
    "feature_parity": "no reviewed feature list yet (task 2.2)",
}


def now() -> str:
    return dt.datetime.now(dt.timezone.utc).replace(microsecond=0).isoformat()


def root() -> Path:
    return Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser()


def patch_gap(target: str, src: Path, releases_file: Path | None,
              today: dt.date) -> dict:
    start = time.monotonic()
    record = currency.load_record(target, src)
    if releases_file:
        data = json.loads(releases_file.read_text())
        data_ref = releases_file.name
    else:
        data = currency.fetch_releases(record["chromium_channel"])
        data_ref = f"Chrome {record['chromium_channel']} releases (chromiumdash), {today}"
    results = {r.check: r for r in currency.check(record, currency.parse_releases(data), today)}
    fixes = results["security-fixes"]
    missing = [d["missing"] for d in fixes.findings]
    return {
        "method": "currency.py check: security releases of the branch missing for more "
                  "than 7 days",
        "data": f"release record of {target} (Chromium {record['chromium_version']}); "
                f"{data_ref}",
        "date": now(), "seconds": round(time.monotonic() - start, 1), "against": "real",
        "platform": target,
        "result": "pass" if fixes.passed else "fail", "missing": missing,
        "days": max((d["days_ago"] for d in fixes.findings), default=0),
        "detail": fixes.summary,
    }


def ct_data_age(src: Path, today: dt.date) -> dict:
    start = time.monotonic()
    data = json.loads((src / CT_LOG_LIST).read_text())
    stamp = currency_parse(data["log_list_timestamp"])
    return {
        "method": "log_list_timestamp of the built-in log list",
        "data": f"{CT_LOG_LIST} ({data['log_list_timestamp']})",
        "date": now(), "seconds": round(time.monotonic() - start, 1), "against": "real",
        "platform": "all",
        "days": (today - stamp.date()).days,
        "update_source": False,
        "detail": "no update source: Chrome updates the list through Google's component "
                  "updater, owner decision 0.4(d)",
    }


def currency_parse(text: str) -> dt.datetime:
    return dt.datetime.fromisoformat(text.replace("Z", "+00:00"))


def connection_list(report_path: Path) -> dict:
    start = time.monotonic()
    report = json.loads(report_path.read_text())
    unlisted = sorted({h for s in report["scenarios"].values() for h in s.get("unlisted", [])})
    pending = sorted({h for s in report["scenarios"].values() for h in s.get("pending", [])})
    try:
        data_ref = str(report_path.relative_to(root()))
    except ValueError:
        data_ref = report_path.name
    return {
        "method": "traffic_test.py: every host contacted in the scenarios "
                  f"({', '.join(report['scenarios'])}) against fork/connection-list.json",
        "data": data_ref,
        "date": dt.datetime.fromtimestamp(report_path.stat().st_mtime,
                                          dt.timezone.utc).replace(microsecond=0).isoformat(),
        "seconds": round(sum(s.get("details", {}).get("ran_seconds", 0)
                             for s in report["scenarios"].values()), 1),
        "against": "real", "platform": report.get("target", "linux-dev"),
        "result": "pass" if report.get("passed") else "fail",
        "unlisted": unlisted, "pending": pending,
        "collected_in_seconds": round(time.monotonic() - start, 1),
    }


def lookalike(src: Path, target: str) -> dict | None:
    """Runs the build's lookalike measure; None if the test binary is missing."""
    binary = src / "out" / target / "vietbrowser_unittests"
    if not binary.exists():
        return None
    start = time.monotonic()
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "lookalike.json"
        run = subprocess.run(
            [str(binary), "--gtest_filter=ProtectedDomainsTest.LookalikeMeasure"],
            env=dict(os.environ, VIETBROWSER_LOOKALIKE_MEASURE_OUT=str(out)),
            capture_output=True, text=True, check=False)
        if not out.exists():
            raise OSError(f"{binary.name} wrote no lookalike result "
                          f"(exit {run.returncode}): {run.stdout[-500:]}")
        data = json.loads(out.read_text())
    return {
        "method": data["method"],
        "data": f"{data['protected_sites']} protected sites "
                "(fork/lookalike/vn-domains.json, the categories in the build), "
                f"{target} build",
        "date": now(), "seconds": round(time.monotonic() - start, 1), "against": "real",
        "platform": target,
        "generated": data["generated"], "warned": data["warned"],
        "missed": data["missed"],
        "sites_without_generated_lookalikes": data["sites_without_generated_lookalikes"],
        "genuine": data["genuine"], "genuine_warned": data["genuine_warned"],
        "test_passed": run.returncode == 0,
        # The test calls Chromium's matcher directly. The browser itself warns
        # only with a Safety Tips configuration (design D3, 2026-12-11).
        "warnings_shown_by_the_browser": False,
        "why_not_shown": "Chromium shows lookalike warnings only once it has a "
                         "Safety Tips configuration, downloaded through Google's "
                         "component updater (owner decisions 0.4(d) and s11); "
                         "before that, in a fresh profile or offline, it shows "
                         "none",
    }


def latest_traffic_report() -> Path | None:
    reports = sorted(root().glob("logs/traffic-*/report.json"))
    return reports[-1] if reports else None


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--target", default="linux-dev")
    parser.add_argument("--traffic", type=Path, help="default: the latest traffic test run")
    parser.add_argument("--releases", type=Path)
    parser.add_argument("--today", type=dt.date.fromisoformat, default=dt.date.today())
    args = parser.parse_args(argv)
    src = root() / "src"
    args.out.mkdir(parents=True, exist_ok=True)
    written = {}
    try:
        written["patch_gap"] = patch_gap(args.target, src, args.releases, args.today)
        written["ct_data_age"] = ct_data_age(src, args.today)
        traffic = args.traffic or latest_traffic_report()
        written["connection_list"] = (
            connection_list(traffic) if traffic else
            {"status": "not measured", "reason": "no traffic test run found"})
        measured = lookalike(src, args.target)
        if measured is not None:
            written["lookalike"] = measured
    except (currency.CurrencyError, OSError, KeyError, json.JSONDecodeError) as error:
        print(f"scorecard_measures.py: {error}", file=sys.stderr)
        return 2
    for measure, _, _ in scorecard.MEASURES:
        path = args.out / f"{measure}.json"
        if measure in written:
            path.write_text(json.dumps(written[measure], indent=2) + "\n")
        elif not path.exists():
            path.write_text(json.dumps({"status": "not measured",
                                        "reason": NOT_YET[measure]}, indent=2) + "\n")
    for measure, result in written.items():
        if measure == "lookalike":
            summary = (f"{result['warned']}/{result['generated']} generated lookalikes "
                       f"warned, {result['genuine_warned']}/{result['genuine']} genuine "
                       "sites warned")
        else:
            summary = result.get("result", result.get("days", result.get("status")))
        print(f"{measure}: {summary}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
