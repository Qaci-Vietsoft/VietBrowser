#!/usr/bin/env python3
"""Runs the L4-linux suite (tests/e2e-linux/test_*.py, Python unittest) and writes its report.

Usage: runner.py --report PATH [--blocked REASON] [-k SUBSTRING] [--repeat N]

The report is `{"tests": {"tests/e2e-linux/<file>.py::<test>": "passed"|"failed"|"skipped"},
"blocked": REASON|null}`; `cargo xtask test --level l4-linux` turns it into
`.vb-results/l4-linux.json`. Test ids are `<file>::<method name>`, which is how the traceability
tool (tools/trace/trace.py) matches a `# covers:` tag above `def test_...` to its outcome, so method
names are unique within a file.

Every discovered test gets an outcome: a test that does not run (the build failed, `--blocked`,
filtered out, the run stopped) is recorded as skipped, never as passed. A module that cannot be
imported is recorded as failed. With `--repeat N`, a test passes only if it passed every run.
"""
import argparse
import json
import os
import sys
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
REL = 'tests/e2e-linux'


def key(test):
    module = type(test).__module__
    if isinstance(test, unittest.loader._FailedTest):  # noqa: SLF001 - unittest's import-failure marker
        return f'{REL}/{test._testMethodName}.py::import'  # noqa: SLF001
    return f'{REL}/{module}.py::{test._testMethodName}'  # noqa: SLF001


def flatten(suite):
    for item in suite:
        if isinstance(item, unittest.TestSuite):
            yield from flatten(item)
        else:
            yield item


class Recorder(unittest.TextTestResult):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.outcomes = {}

    def addSuccess(self, test):  # noqa: N802 - unittest API
        super().addSuccess(test)
        self.outcomes.setdefault(key(test), 'passed')

    def addFailure(self, test, err):  # noqa: N802
        super().addFailure(test, err)
        self.outcomes[key(test)] = 'failed'

    def addError(self, test, err):  # noqa: N802
        super().addError(test, err)
        self.outcomes[key(test)] = 'failed'

    def addSkip(self, test, reason):  # noqa: N802
        super().addSkip(test, reason)
        self.outcomes.setdefault(key(test), 'skipped')

    def addUnexpectedSuccess(self, test):  # noqa: N802
        super().addUnexpectedSuccess(test)
        self.outcomes[key(test)] = 'failed'

    def addExpectedFailure(self, test, err):  # noqa: N802
        super().addExpectedFailure(test, err)
        self.outcomes.setdefault(key(test), 'skipped')


def merge(total, outcome):
    rank = {'failed': 2, 'skipped': 1, 'passed': 0}
    return outcome if total is None or rank[outcome] > rank[total] else total


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--report', required=True)
    ap.add_argument('--blocked', default=None)
    ap.add_argument('-k', dest='filter', default=None)
    ap.add_argument('--repeat', type=int, default=1)
    args = ap.parse_args()

    sys.path.insert(0, HERE)
    suite = unittest.TestLoader().discover(HERE, pattern='test_*.py', top_level_dir=HERE)
    tests = list(flatten(suite))
    outcomes = {key(t): None for t in tests}
    selected = [t for t in tests if not args.filter or args.filter in key(t)]

    if args.blocked:
        print(f'runner: not running the suite: {args.blocked}', file=sys.stderr)
    else:
        for run in range(1, args.repeat + 1):
            if args.repeat > 1:
                print(f'runner: run {run}/{args.repeat}', file=sys.stderr)
            t0 = time.time()
            result = unittest.TextTestRunner(verbosity=2, resultclass=Recorder, stream=sys.stderr).run(
                unittest.TestSuite(selected))
            for k, o in result.outcomes.items():
                outcomes[k] = merge(outcomes.get(k), o)
            print(f'runner: run {run} took {time.time() - t0:.1f}s', file=sys.stderr)
            # Fresh instances for the next run.
            if run < args.repeat:
                suite = unittest.TestLoader().discover(HERE, pattern='test_*.py', top_level_dir=HERE)
                selected = [t for t in flatten(suite) if not args.filter or args.filter in key(t)]

    report = {k: (o or 'skipped') for k, o in sorted(outcomes.items())}
    os.makedirs(os.path.dirname(os.path.abspath(args.report)), exist_ok=True)
    with open(args.report, 'w') as f:
        json.dump({'tests': report, 'blocked': args.blocked, 'repeat': args.repeat}, f, indent=2)
    counts = {o: sum(1 for v in report.values() if v == o) for o in ('passed', 'failed', 'skipped')}
    print(f"runner: {len(report)} tests: {counts['passed']} passed, {counts['failed']} failed, "
          f"{counts['skipped']} skipped", file=sys.stderr)
    return 1 if counts['failed'] or args.blocked else 0


if __name__ == '__main__':
    sys.exit(main())
