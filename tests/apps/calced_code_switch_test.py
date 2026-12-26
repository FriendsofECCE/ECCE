#!/usr/bin/env python3
"""Switch every Calculation Editor code button and keep using the editor (#785)."""

import glob
import os
import re
import shutil
import sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps
import fixture
import run_tests
import symmetry_find_test as sym

CODES = ("xTB", "CREST", "ORCA", "ECCE-QM", "Gaussian-16", "CP2K",
         "QuantumESPRESSO", "NWChem", "MOPAC", "MLP")


def packFolders():
    """The code packs the installation under test uses (none in a build
    without them, which has no stand-ins either)."""
    if not os.path.isdir(os.path.join(apps.INSTALL, "data", "client", "config",
                                      "missing-packs")):
        return []
    sys.path.insert(0, os.path.join(REPO, "scripts"))
    import ecce_codefiles
    return ecce_codefiles.pack_roots(apps.INSTALL)


def codeResources():
    """Include any additional registered code buttons in this installation."""
    data = os.path.join(apps.INSTALL, "data", "client")
    # A pack registers its code in a fragment of its own, not in the
    # installation's descriptor.
    sources = [(os.path.join(data, "config", "ResourceDescriptorRxn.xml"),
                os.path.join(data, "cap"))]
    for pack in packFolders():
        sources += [(fragment, os.path.join(pack, "cap"))
                    for fragment in sorted(glob.glob(os.path.join(pack, "config", "*.xml")))]
    resources = {}
    for config, caps in sources:
        for resource in ET.parse(config).iter("ResourceType"):
            if resource.findtext("FactoryCategory") != "EsCalculation":
                continue
            # A retired code (Gaussian 09, 03, 98) comes without a menu entry:
            # its calculations open, and no button offers it.
            if resource.find("MenuItem") is None:
                continue
            application = resource.get("applicationType")
            # CodeFactory discovers code names from EDML filenames; reaction
            # resources can reuse another code's descriptor without a code button.
            if not os.path.isfile(os.path.join(caps, application + ".edml")):
                continue
            descriptor = resource.findtext("DescriptorFile")
            if not descriptor:
                continue
            cap = ET.parse(os.path.join(caps, descriptor))
            if cap.findtext(".//InputGenerator") and cap.findtext(".//Template"):
                resources[application] = resource.get("name")
    return resources


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "codeswitch-localdata")
        project = os.path.join(folder, "users", "local", "qm")
        os.makedirs(project)
        shutil.copy(os.path.join(REPO, "tools", "screenshots", "data",
                                 "project.ecce-meta"), project + "/.ecce-meta")
        calc = os.path.join(project, "o2")
        shutil.copytree(os.path.join(REPO, "tests", "ecceqm", "fixtures", "o2-roks"),
                        calc, symlinks=True)
        meta = os.path.join(calc, ".ecce-meta")
        with open(meta) as handle:
            text = handle.read().replace("ecce:state\t\tComplete", "ecce:state\t\tReady")
        with open(meta, "w") as handle:
            handle.write(text)
        os.environ["ECCE_LOCAL_DATA"] = folder
        os.environ["ECCE_TEST_DIALOG_CLOSE"] = "1"
        os.environ["ECCE_TEST_DIALOG_ANSWER"] = "yes"
        restore = fixture.settleUpgradeNotices()
        chosen = saved = None
        try:
            resources = codeResources()
            codes = list(CODES) + sorted(set(resources) - set(CODES)) + ["xTB", "ECCE-QM"]
            # A pack's code has no button until its program is registered or it
            # is ticked in Preferences > Codes: tick them all.
            chosen = os.path.join(fixture.stateHome(), ".ECCE", "EcceGlobal")
            saved = open(chosen).read() if os.path.exists(chosen) else None
            with open(chosen, "w") as handle:
                handle.write("".join(l for l in (saved or "").splitlines(True)
                                     if not l.startswith("Codes.Shown")))
                handle.write("Codes.Shown:\t\\ chosen %s\n" % " ".join(dict.fromkeys(codes)))
            steps = ["wait 9000"]
            for code in codes:
                steps += ["code " + code, "wait 5000", "code-state",
                          "button save", "wait 2000", "code-state"]
            steps += ["quit"]
            script = os.path.join(fixture.stateDir(), "codeswitch.script")
            with open(script, "w") as handle:
                handle.write("\n".join(steps) + "\n")
            result = apps.run(display, "calced", args=("-context", "file://" + calc + "/"),
                              windowTimeout=60, settle=300,
                              env={"ECCE_CALCED_SCRIPT": script, "ECCE_FEEDBACK_STDERR": "1"})
            log = result.log or ""
            sym.check(result.returncode == 0, "editor exits without a signal", log)
            if verbose:
                print(log)
            for code in dict.fromkeys(codes):
                sym.check("ECCE_CALCED_SCRIPT: code %s: ok" % code in log,
                          code + ": code button completed", run_tests._tail(log, 30))
            states = re.findall(r"CALCED: code=(\S+) application=(\S+) resource=(\S+) builder=(-?\d+)", log)
            sym.check(len(states) == 2 * len(codes),
                      "editor responds before and after every save", run_tests._tail(log, 30))
            if len(states) == 2 * len(codes):
                for index, code in enumerate(codes):
                    before, after = states[2 * index:2 * index + 2]
                    sym.check(before[0] == code and after[:3] == (code, code, resources.get(code)),
                              code + ": selected code and saved descriptor agree",
                              str((before, after)))
            sym.check("FAIL:" not in log and "exception:" not in log,
                      "all scripted actions succeeded", run_tests._tail(log, 30))
            sym.check("ECCE_CALCED_SCRIPT: quit" in log,
                      "editor exits normally", run_tests._tail(log, 30))
        finally:
            if saved is not None:
                with open(chosen, "w") as handle:
                    handle.write(saved)
            elif chosen and os.path.exists(chosen):
                os.remove(chosen)
            restore()
            for key in ("ECCE_LOCAL_DATA", "ECCE_TEST_DIALOG_CLOSE", "ECCE_TEST_DIALOG_ANSWER"):
                os.environ.pop(key, None)
        if sym.failures:
            results.fail("calced-code-switch", "; ".join(sym.failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
