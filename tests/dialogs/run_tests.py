#!/usr/bin/env python3
"""
ECCE code-registration dialog suite.

Runs the real dialogs and generators. A dialog choice is UNMAPPED when
its deck and stderr are byte-identical to those for a nonsense sentinel,
in every panel context tried. This catches silently ignored settings in
both Perl and Python generators without interpreting their source.

    ./run_tests.py                  everything
    ./run_tests.py -v               also list keys that matched cleanly
    ./run_tests.py --code NWChem    one code
    ./run_tests.py --list           list codes
    ./run_tests.py --dump NWChem    print what the dialogs offer, and exit

Needs Python 3, wxPython, Perl for unported generators, a headless display
and the built ecce-docksplit helper for Vina. No ECCE services or chemistry
codes. Exit status is 0 only when every check passed.
"""

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import cases as CASEDEFS                                       # noqa: E402
import codes as CODES                                          # noqa: E402
import harness                                                 # noqa: E402
import inventory                                               # noqa: E402
import resources                                               # noqa: E402
import siteconfig                                              # noqa: E402
import shellcmd                                                # noqa: E402
import restore                                                 # noqa: E402
import lint                                                    # noqa: E402
import probe                                                   # noqa: E402


class Results(object):
    def __init__(self):
        self.failures = []
        self.review = []
        self.notes = []
        self.xfails = []
        self.xpasses = []
        self.checks = 0
        self.seenXfail = set()
        self.usedUnmapped = set()
        self.usedSummaryKey = set()

    def fail(self, where, message):
        self.failures.append("%s: %s" % (where, message))

    def check(self):
        self.checks += 1


def checkCode(display, code, results, verbose=False):
    offers, failures, allNames, blanks = inventory.collect(display, code)

    for blank in blanks:
        results.check()
        if code.name in CASEDEFS.RETIRED:
            results.review.append("retired dialog opens blank: " + blank)
        else:
            results.fail(code.name, "combo opens blank:\n    " + blank)

    for failure in failures:
        # A dialog that will not construct is a finding in its own right.
        script = failure.split()[1] if len(failure.split()) > 1 else ""
        key = _xfailKey(code.name, _dialogOf(code, failure), "")
        if key in CASEDEFS.XFAIL:
            results.seenXfail.add(key)
            results.xfails.append((key, failure))
        else:
            results.fail(code.name, "dialog failed to construct:\n    " + failure)
        results.check()

    # The .edml's <TheorySummary><item key=...> list is a THIRD hand-maintained
    # copy of the same key set (after the dialog and the generator).  It drives
    # the theory summary shown in CalcEd and the Organizer, so a key here that
    # no dialog ever builds is a summary row that can never display a value.
    # Checked one way only: a dialog key absent from the summary is simply a
    # setting nobody chose to summarise, which is a decision, not a bug.
    for key in code.itemKeys:
        results.check()
        if key in allNames:
            continue
        if key in CASEDEFS.KNOWN_UNBUILT_SUMMARY_KEYS.get(code.name, {}):
            results.usedSummaryKey.add((code.name, key))
            continue
        results.review.append(
            "%s %s: LISTED IN %s's <TheorySummary> BUT NO DIALOG BUILDS IT\n"
            "      so that summary row can never show a value"
            % (code.name, key, os.path.basename(code.edml)))

    try:
        observations = probe.check(code, offers)
    except (RuntimeError, OSError, ValueError) as exc:
        results.check()
        results.fail(code.name, "generator probe failed: %s" % exc)
        return
    for row in observations:
        key, value = row['key'], row['value']
        results.check()
        allowUnmapped = CASEDEFS.KNOWN_UNMAPPED.get((code.name, key), {})
        if row['unmapped']:
            if value in allowUnmapped:
                results.usedUnmapped.add((code.name, key, value))
            else:
                results.fail('%s %s' % (code.name, key),
                             '%r: deck and stderr identical to %r; contexts: %s' %
                             (value, probe.SENTINEL, row['contexts']))
        if verbose:
            results.notes.append('%s %s %r: %s; %s' %
                                 (code.name, key, value,
                                  'UNMAPPED' if row['unmapped'] else 'mapped',
                                  row['contexts']))


def _dialogOf(code, failure):
    return (os.path.basename(code.theoryDialogPath)
            if " theory " in failure else
            os.path.basename(code.runtypeDialogPath or ""))


def _xfailKey(codeName, key, value):
    return (codeName, key, value)


def checkStaleAllowlists(results, skipCodes=()):
    """Every allowlist entry must still apply.  A documented exception that
    no longer holds is a failure, exactly as in tests/parsers.

    ``skipCodes`` are codes outside a narrowed ``--code`` selection. Their entries were
    never given the chance to apply, so silence there is not staleness.
    """
    for (codeName, key), values in CASEDEFS.KNOWN_UNMAPPED.items():
        if codeName in skipCodes:
            continue
        # The QE dialog offers only the pseudopotential types found in the
        # host's library, so without one the types are never probed.
        if (key == "ES.Theory.PW.PseudoType"
                and not os.path.isdir("/usr/share/espresso/pseudo")):
            continue
        for value in values:
            if (codeName, key, value) not in results.usedUnmapped:
                results.fail("cases.py",
                             "stale KNOWN_UNMAPPED entry %s / %s / %r -- it no "
                             "longer applies; remove it"
                             % (codeName, key, value))
    for key in CASEDEFS.XFAIL:
        if key[0] in skipCodes:
            continue
        if key not in results.seenXfail:
            results.xpasses.append(
                "%s / %s / %r no longer reproduces -- remove it from XFAIL"
                % key)


def checkResources(results, verbose=False):
    """Resource-graph consistency: which codes are reachable, and from where.

    Needs no display and no dialog run, so it goes first -- a code that is not
    registered cannot be reached however well its dialogs behave.
    """
    def report(where, message):
        results.check()
        results.fail(where, message)

    loaded = resources.check(report)
    results.check()

    #  siteconfig/: the machine list, the queue registry and the import
    #  verifypatterns.  Same shape of failure as the resource graph -- silent,
    #  or fatal at startup -- and equally checkable without a display.
    siteconfig.check(report)
    results.check()

    #  Shell commands built in C++ whose redirect depends on an inherited
    #  working directory. Costs nothing to run and caught a real
    #  all-codes launch failure the day it was written.
    shellcmd.check(report)
    results.check()

    unreachable = resources.wiredButUnreachable(loaded)
    for name in unreachable:
        if name not in CASEDEFS.NOT_IN_MENU:
            results.fail(
                "resource graph",
                "%s is fully wired (dialog, generator and template) but is "
                "not offered in the New Calculation menu by either descriptor."
                "\n      Either it was disconnected without being recorded, or "
                "a <ContainsResource> entry is missing.  If the disconnection "
                "is intended, add it to cases.NOT_IN_MENU with the reason."
                % name)
    for name, why in sorted(CASEDEFS.NOT_IN_MENU.items()):
        if name not in unreachable:
            results.fail(
                "cases.py",
                "NOT_IN_MENU lists %s, but it is reachable (or no longer "
                "fully wired).  Remove the entry, or find out who re-added "
                "it.\n      Recorded reason was: %s" % (name, " ".join(why.split())))
    if verbose:
        results.notes.append("not in the New Calculation menu: %s"
                             % ", ".join(unreachable))


def checkRestore(display, results, verbose=False):
    """Run every GUIValues restore round-trip case."""
    for case in CASEDEFS.RESTORE_CASES:
        results.check()
        where = "restore/%s" % case["name"]
        overrides = {k: v for k, v in case.items()
                     if k in harness.ARGV_FIELDS}
        try:
            got, _before, after = restore.roundTrip(
                display, case["script"], case["changes"], **overrides)
        except harness.DialogError as exc:
            results.fail(where, "%s\n      %s" % (exc, _why(case)))
            continue
        if "resent" in case:
            emitted = after.get("emitted", [])
            if "#INITIALIZED" not in emitted:
                results.fail(where, "the dialog never sent #INITIALIZED")
            else:
                late = emitted[emitted.index("#INITIALIZED") + 1:]
                late = sorted(set(l.split("|")[0] for l in late
                                  if l.count("|") == 5))
                if late != sorted(case["resent"]):
                    results.fail(
                        where, "sent after #INITIALIZED: %s, expected %s\n"
                        "      %s" % (late, sorted(case["resent"]),
                                      _why(case)))
        for word in case.get("forbid", ()):
            if word in repr(after["widgets"]):
                results.fail(where, "%r still appears in the dialog\n      %s"
                             % (word, _why(case)))
        for name, expected in case["expect"].items():
            if name not in got:
                results.fail(where, "the dialog built no widget named %s"
                             % name)
                continue
            live = got[name]
            for attribute, want in expected.items():
                if attribute not in live:
                    results.fail(
                        where,
                        "%s exposes no %r; this widget reports: %s"
                        % (name, attribute, ", ".join(sorted(live))))
                    continue
                have = live.get(attribute)
                if have != want:
                    results.fail(
                        where,
                        "%s.%s is %r after restore, expected %r\n      %s"
                        % (name, attribute, have, want, _why(case)))
        if verbose:
            results.notes.append("%-28s restored as expected" % case["name"])


def _why(case):
    return " ".join(case.get("why", "").split())


def checkLint(results):
    """Static lint over every codereg script, before any dialog runs."""
    seen = set()
    for path, line, message in lint.lintDialogs(CODES.CODEREG,
                                                CASEDEFS.KNOWN_CONCATENATION):
        results.check()
        key = (os.path.basename(path), line)
        seen.add(key)
        where = "%s:%s" % (os.path.basename(path), line)
        if key in CASEDEFS.CONCATENATION_XFAIL:
            results.xfails.append((("lint", key), "%s: %s" % (where, message)))
            CASEDEFS.XFAIL[("lint", key)] = CASEDEFS.CONCATENATION_XFAIL[key]
            results.seenXfail.add(("lint", key))
        else:
            results.fail(where, message)
    generatorPath = os.path.join(os.path.dirname(CODES.CODEREG),
                                 "parsers", "ai.nwchem")
    if os.path.exists(generatorPath):
        for number, value in lint.camOnXcLine(generatorPath):
            results.check()
            results.fail("ai.nwchem:%s" % number,
                         "\"cam\" run onto the xc line -- nwchem rejects this "
                         "with \"xc_input: invalid format\" and the job dies.\n"
                         "      %s\n"
                         "      cam is a dft directive of its own; put it on "
                         "its own line." % value)

    for key in CASEDEFS.CONCATENATION_XFAIL:
        if key not in seen:
            results.xpasses.append(
                "%s:%s no longer has a missing comma -- remove it from "
                "CONCATENATION_XFAIL" % key)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--code", action="append",
                        help="only this code (repeatable)")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--dump", metavar="CODE",
                        help="print what a code's dialogs offer, then exit")
    parser.add_argument("-v", "--verbose", action="store_true")
    parser.add_argument("--debug", action="store_true",
                        help="launch every dialog with DebugOn and print its "
                             "[ecce-dialog] troubleshooting output")
    args = parser.parse_args()

    allCodes = CODES.checkableCodes()
    if args.list:
        for code in CODES.allCodes():
            state = "checked" if code.checkable else "skipped (no dialog or "\
                                                    "no generator)"
            print("%-20s %-18s %-16s %s"
                  % (code.name, code.theoryDialog or "-",
                     code.generator or "-", state))
        return 0

    selected = [c for c in allCodes
                if not args.code or c.name in args.code
                or (args.dump and c.name == args.dump)]
    if args.dump:
        selected = [c for c in allCodes if c.name == args.dump]
        if not selected:
            print("no such code: %s" % args.dump, file=sys.stderr)
            return 2
    if not selected:
        print('FAIL: no codes selected', file=sys.stderr)
        return 1
    if not args.code and not args.dump:
        import probe_test
        if not probe_test.check():
            print('FAIL: generator-probe integrity controls')
            return 1

    try:
        display = harness.Display(debug=args.debug).__enter__()
    except harness.HarnessUnavailable as exc:
        print("FAIL: %s" % exc)
        return 1

    results = Results()
    try:
        print("display: %s" % display.kind)
        if args.dump:
            code = selected[0]
            offers, failures, allNames, blanks = inventory.collect(display, code)
            for failure in failures:
                print("FAILED TO RUN: %s" % failure)
            for key, offer in sorted(offers.items()):
                print("\n%s   [%s]" % (key, ", ".join(sorted(offer.labels))))
                for choice in offer.choices:
                    print("    %-50s %s"
                          % (choice, ",".join(sorted(set(offer.contexts[choice])))))
            return 0

        if not args.code:
            checkResources(results, verbose=args.verbose)
            checkLint(results)
            checkRestore(display, results, verbose=args.verbose)
        # ai.vina runs the built ecce-docksplit; a tree without a build (the
        # no-build CI job) cannot probe it.
        noSplit = not (os.environ.get("ECCE_DOCKSPLIT") or os.path.exists(
            os.path.join(HERE, "../../build-cmake/ecce-docksplit")))
        notRun = set()
        for code in selected:
            if noSplit and code.generator == "ai.vina":
                print("  %-20s skipped: ecce-docksplit is not built" % code.name)
                notRun.add(code.name)
                continue
            if code.theoryDialog.endswith(".dlg") and not harness.nativeProgram():
                print("  %-20s skipped: its dialogs are read by ecce-dialog, "
                      "which is not built" % code.name)
                notRun.add(code.name)
                continue
            print("  %-20s %s" % (code.name, code.theoryDialog), flush=True)
            checkCode(display, code, results, verbose=args.verbose)
        ran = set(c.name for c in selected) - notRun
        checkStaleAllowlists(results, skipCodes=set(c.name for c in allCodes) - ran)
    finally:
        display.__exit__(None, None, None)

    return report(results, args.verbose)


def report(results, verbose):
    if verbose and results.notes:
        print("\n--- detail " + "-" * 58)
        for note in results.notes:
            print("  " + note)

    if results.review:
        print("\n--- FOR REVIEW (not failures) " + "-" * 39)
        print("  Dialog and registration findings:\n")
        for item in results.review:
            print("  * " + item + "\n")

    if results.xfails:
        print("\n--- KNOWN BUGS (reproduced, not failing the run) " + "-" * 21)
        for key, detail in results.xfails:
            print("  * %s" % detail)
            print(_wrap(CASEDEFS.XFAIL[key]))

    if results.xpasses:
        print("\n--- STALE XFAILS " + "-" * 52)
        for item in results.xpasses:
            print("  * " + item)

    if results.failures:
        print("\n--- FAILURES " + "-" * 56)
        for item in results.failures:
            print("  * " + item + "\n")

    ok = not results.failures and not results.xpasses
    print("\n%s  %d checks, %d failures, %d known bugs, %d for review"
          % ("PASS" if ok else "FAIL", results.checks, len(results.failures),
             len(results.xfails), len(results.review)))
    return 0 if ok else 1


def _wrap(text):
    lines = [line.strip() for line in text.strip().splitlines()]
    return "\n".join("        " + line for line in lines)


if __name__ == "__main__":
    sys.exit(main())
