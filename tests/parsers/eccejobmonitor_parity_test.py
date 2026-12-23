#!/usr/bin/env python3
"""Parity tests comparing scripts/eccejobmonitor (Python) against
scripts/eccejobmonitor.pl (Perl) (#868).

Runs both implementations over recorded chemistry-code outputs across codes
(stdio/post mode, with and without -progress 1), plus synthetic edge cases
(CLI flags, errors, config files, CRLF descriptors, regExp=0, all Frequency
modes, multi-packet framing, propbuf/bookmark restarts, incomplete EOF blocks,
fileSizeLimit, socket comms, and deterministic File= ordering).

    tests/parsers/eccejobmonitor_parity_test.py
"""

import ast
import glob
import importlib.machinery
import importlib.util
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PARSERS = os.path.join(REPO, "scripts", "parsers")
FIXTURES = os.path.join(HERE, "fixtures")
PY_MON = os.path.join(REPO, "scripts", "eccejobmonitor")
PL_MON = os.path.join(REPO, "scripts", "eccejobmonitor.pl")

SENT_RE = re.compile(rb"(# seq=(?:\d+|last) sent=)\d+\.\d+( idle=\d+)")
failures = []


def check(ok, label, detail=""):
    print("%s %s" % ("ok   " if ok else "FAIL ", label))
    if not ok:
        if detail:
            print("      " + detail)
        failures.append(label)
    return ok


def split_messages(raw):
    """Split a framed stream into a list of (raw_msg_bytes, payload_bytes)."""
    msgs = []
    cur_raw = []
    cur_pay = []
    i = 0
    n = len(raw)
    while i < n:
        if raw[i:i + 1] != b"\x01":
            raise ValueError("missing prefix byte at offset %d: %r" % (i, raw[i:i + 16]))
        seq = raw[i + 1:i + 2]
        length = int(raw[i + 2:i + 6])
        pkt = raw[i:i + 6 + length]
        pay = raw[i + 6:i + 6 + length]
        if len(pay) != length:
            raise ValueError("truncated packet at offset %d" % i)
        cur_raw.append(pkt)
        cur_pay.append(pay)
        i += 6 + length
        if seq in (b"0", b"3"):
            msgs.append((b"".join(cur_raw), b"".join(cur_pay)))
            cur_raw = []
            cur_pay = []
    if cur_raw:
        raise ValueError("unterminated multi-packet message at EOF")
    return msgs


def normalize_progress_msg(raw_msg, payload):
    """Normalize only the wall-clock sent=<epoch> field inside jmPROG."""
    if not payload.startswith(b"jmPROG\x00"):
        return raw_msg
    # Rebuild packet framing after normalizing sent= so lengths stay exact.
    norm_pay = SENT_RE.sub(rb"\g<1>0.000\g<2>", payload)
    return b"NORM_PROG:" + norm_pay


def drop_clocked_snapshots(msgs):
    """Keep the first and the last jmPROG and every other message.

    The monitor sends a snapshot at most once a second, so a host that needs
    longer than that for the file sends extra ones in between.  Each snapshot
    is the whole state and the last is forced, so nothing is in them only.
    """
    prog = [i for i, (_, p) in enumerate(msgs) if p.startswith(b"jmPROG\x00")]
    seqs = [int(re.search(rb"# seq=(\d+)", msgs[i][1]).group(1)) for i in prog]
    if seqs != list(range(1, len(prog) + 1)):
        raise ValueError("jmPROG sequence has a gap: %r" % seqs)
    out = []
    for i, (r, p) in enumerate(msgs):
        if i in prog[1:-1]:
            continue
        if i in prog[1:]:
            p = re.sub(rb"# seq=\d+", b"# seq=last", p)
        out.append((r, p))
    return out


def is_desc_file_msg(payload):
    """True for a File= message (or its missing-file info) emitted in JobFilesGet."""
    if payload.startswith(b"jmFILE\x00prop\x00"):
        return True
    if payload.startswith(b"jmERROR\x00info\x00MsgSendFile: file "):
        return True
    return False


def compare_streams(label, pl_raw, py_raw, progress=False, multi_file=False):
    if not progress and not multi_file:
        if pl_raw == py_raw:
            return check(True, "%s (byte-identical, %d bytes)" % (label, len(py_raw)))
        return check(False, label,
                     "raw streams differ: perl=%d bytes, py=%d bytes" % (len(pl_raw), len(py_raw)))

    pl_msgs = split_messages(pl_raw)
    py_msgs = split_messages(py_raw)
    if progress:
        pl_msgs = drop_clocked_snapshots(pl_msgs)
        py_msgs = drop_clocked_snapshots(py_msgs)
    if len(pl_msgs) != len(py_msgs):
        return check(False, label,
                     "message count differs: perl=%d, py=%d" % (len(pl_msgs), len(py_msgs)))

    # Perl iterates %gPdTableFiles in randomized hash order; Python iterates in
    # descriptor file order.  Partition the JobFilesGet File= section and verify
    # every other message matches in exact order and exact framed bytes.
    if multi_file:
        pl_pre, pl_files, pl_post = [], [], []
        py_pre, py_files, py_post = [], [], []
        for src, pre, mid, post in ((pl_msgs, pl_pre, pl_files, pl_post),
                                    (py_msgs, py_pre, py_files, py_post)):
            seen_file_phase = False
            left_file_phase = False
            for r, p in src:
                item = normalize_progress_msg(r, p) if progress else r
                if not left_file_phase and is_desc_file_msg(p):
                    seen_file_phase = True
                    mid.append(item)
                else:
                    if seen_file_phase:
                        left_file_phase = True
                    (post if left_file_phase else pre).append(item)
        ok = (pl_pre == py_pre and pl_post == py_post and
              sorted(pl_files) == sorted(py_files))
        detail = ""
        if not ok:
            detail = "pre=%s files=%s post=%s" % (
                pl_pre == py_pre, sorted(pl_files) == sorted(py_files),
                pl_post == py_post)
        return check(ok, "%s (%d msgs, %d bytes)" % (label, len(py_msgs), len(py_raw)), detail)

    pl_norm = [normalize_progress_msg(r, p) for r, p in pl_msgs]
    py_norm = [normalize_progress_msg(r, p) for r, p in py_msgs]
    if pl_norm == py_norm:
        return check(True, "%s (%d msgs, %d bytes)" % (label, len(py_msgs), len(py_raw)))
    for idx, (a, b) in enumerate(zip(pl_norm, py_norm)):
        if a != b:
            return check(False, label,
                         "first diff at msg %d:\n  perl: %r\n  py  : %r"
                         % (idx, a[:160], b[:160]))
    return check(False, label)


def run_mon(which, args, cwd, stdin_data=b"", timeout=120):
    interp = "perl" if which == "perl" else sys.executable
    script = PL_MON if which == "perl" else PY_MON
    p = subprocess.run(
        [interp, script] + list(args),
        cwd=cwd,
        input=stdin_data,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=timeout,
    )
    return p.returncode, p.stdout, p.stderr


def run_fixture_case(label, desc_rel, out_rel, progress=0, parse_types="ALL",
                     out2_rel=None, import_dir=None, multi_file=False):
    desc = os.path.join(PARSERS, desc_rel)
    out = out_rel if os.path.isabs(out_rel) else os.path.join(FIXTURES, out_rel)
    out2 = None
    if out2_rel:
        out2 = out2_rel if os.path.isabs(out2_rel) else os.path.join(FIXTURES, out2_rel)

    work = tempfile.mkdtemp(prefix="ecce-mon-parity-")
    try:
        idir = import_dir if import_dir else (work + os.sep)
        raws = {}
        rcs = {}
        for which in ("perl", "python"):
            sub = os.path.join(work, which)
            os.makedirs(sub)
            res = os.path.join(sub, "results.out")
            log = os.path.join(sub, "monitor.log")
            args = [
                "-commType", "stdio",
                "-monitoringMode", "post",
                "-jobOutputFile", out,
                "-parseDescriptorFile", desc,
                "-parseTypes", parse_types,
                "-outputFile", res,
                "-calcName", "parity",
                "-logFile", log,
                "-filesToTransfer", "",
                "-importDir", idir,
                "-progress", str(progress),
            ]
            if out2:
                args += ["-jobOutputFile2", out2]
            rc, stdout, stderr = run_mon(which, args, sub)
            rcs[which] = rc
            if rc != 0:
                check(False, label,
                      "%s exited %d stderr=%r" % (which, rc, stderr[:300]))
                return
            raws[which] = open(res, "rb").read()
        compare_streams(label, raws["perl"], raws["python"],
                        progress=bool(progress), multi_file=multi_file)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def check_cli_and_errors():
    work = tempfile.mkdtemp(prefix="ecce-mon-cli-")
    try:
        for flag in ("-v", "-h"):
            rc1, out1, err1 = run_mon("perl", [flag], work)
            rc2, out2, err2 = run_mon("python", [flag], work)
            check(rc1 == rc2 == 0 and out1 == out2 and err1 == err2,
                  "CLI %s byte-identical" % flag)

        error_cases = [
            ("CLI missing arg", ["-jobOutputFile"]),
            ("CLI unknown option", ["bogus"]),
            ("CLI invalid logLevel", ["-logLevel", "9", "-jobOutputFile", "x", "-logMode", "no"]),
            ("CLI missing jobOutputFile", ["-logMode", "no"]),
            ("CLI missing configFile", ["-configFile", "no_such.conf"]),
        ]
        for label, args in error_cases:
            rc1, out1, _ = run_mon("perl", args, work)
            rc2, out2, _ = run_mon("python", args, work)
            check(rc1 == rc2 == 1 and out1 == out2,
                  "%s (rc=%d, %d bytes)" % (label, rc2, len(out2)),
                  "perl=%r\npy  =%r" % (out1, out2))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def check_synthetic_features():
    work = tempfile.mkdtemp(prefix="ecce-mon-syn-")
    try:
        # 1. All Frequency modes + CRLF .desc + small msgLength (multi-packet)
        #    + incomplete block at EOF + configFile + CLI override.
        desc_text = (
            "# CRLF descriptor exercising every Frequency mode\r\n"
            "[ALLP]\r\nScript=s.all\r\nBegin=^ALL \r\nLines=1\r\nFrequency=all\r\n[END]\r\n"
            "[FIRSTP]\r\nScript=s.first\r\nBegin=^FIRST \r\nLines=1\r\nFrequency=first\r\n[END]\r\n"
            "[LASTP]\r\nScript=s.last\r\nBegin=^LAST \r\nSkip=1\r\nEnd=^ENDLAST\r\nFrequency=last\r\n[END]\r\n"
            "[FLASTP]\r\nScript=s.flast\r\nBegin=^FLAST \r\nLines=2\r\nFrequency=firstlast\r\n[END]\r\n"
            "[EVERY2]\r\nScript=s.e2\r\nBegin=^E2 \r\nLines=1\r\nFrequency=2\r\n[END]\r\n"
            "[NONEP]\r\nScript=s.none\r\nBegin=^NONE \r\nLines=1\r\nFrequency=none\r\n[END]\r\n"
            "[BLANKEND]\r\nScript=s.be\r\nBegin=^BLANKSTART\r\nEnd=\r\n[END]\r\n"
        )
        out_text = (
            "ALL one " + ("X" * 90) + "\n"
            "ALL two\n"
            "FIRST 1\nFIRST 2\n"
            "LAST 1\nbody one\nENDLAST\n"
            "LAST 2\nbody two\nENDLAST\n"
            "FLAST 1\nline 1b\n"
            "FLAST 2\nline 2b\n"
            "FLAST 3\nline 3b\n"
            "E2 1\nE2 2\nE2 3\nE2 4\n"
            "NONE ignored\n"
            "BLANKSTART\ninside blank-ended block\n\n"
            "LAST 3\nunfinished block at EOF\n"
        )
        desc_path = os.path.join(work, "syn.desc")
        out_path = os.path.join(work, "syn.out")
        conf_path = os.path.join(work, "syn.conf")
        with open(desc_path, "wb") as f:
            f.write(desc_text.encode("latin-1"))
        with open(out_path, "wb") as f:
            f.write(out_text.encode("latin-1"))
        with open(conf_path, "w") as f:
            f.write(
                "# comment\n"
                "commType stdio\n"
                "monitoringMode post\n"
                "jobOutputFile %s\n"
                "parseDescriptorFile %s\n"
                "parseTypes ALL\n"
                "msgLength 40\n"
                "calcName overridden_by_cli\n"
                "filesToTransfer\n"
                "EndOfText\n"
                "garbage after endOfParams\n"
                % (out_path, desc_path)
            )

        raws = {}
        propbufs = {}
        for which in ("perl", "python"):
            sub = os.path.join(work, "syn_" + which)
            os.makedirs(sub)
            res = os.path.join(sub, "res.out")
            rc, _, err = run_mon(which, [
                "-configFile", conf_path,
                "-calcName", "syn",
                "-outputFile", res,
                "-logFile", os.path.join(sub, "m.log"),
                "-importDir", work + os.sep,
            ], sub)
            check(rc == 0, "synthetic freq/CRLF/multipacket/EOF %s rc=0" % which, err.decode("latin-1"))
            raws[which] = open(res, "rb").read()
            pbuf = os.path.join(sub, "eccejobmonitor.propbuf")
            propbufs[which] = open(pbuf, "rb").read() if os.path.exists(pbuf) else b""

        compare_streams("synthetic freq/CRLF/multipacket/EOF", raws["perl"], raws["python"])
        check(len(propbufs["python"]) > 0, "eccejobmonitor.propbuf written")

        # 2. Bookmark + propbuf restart parity: restart from mid-file using propbuf.
        bm_off = out_text.index("E2 3\n")
        bm_raws = {}
        for which in ("perl", "python"):
            sub = os.path.join(work, "bm_" + which)
            os.makedirs(sub)
            # Feed the exact propbuf produced by Perl to both to test reading parity.
            with open(os.path.join(sub, "eccejobmonitor.propbuf"), "wb") as f:
                f.write(propbufs["perl"])
            res = os.path.join(sub, "res.out")
            rc, _, err = run_mon(which, [
                "-commType", "stdio", "-monitoringMode", "post",
                "-jobOutputFile", out_path, "-parseDescriptorFile", desc_path,
                "-parseTypes", "ALL", "-bookmark", str(bm_off),
                "-outputFile", res, "-calcName", "bm",
                "-logFile", os.path.join(sub, "m.log"),
                "-filesToTransfer", "", "-importDir", work + os.sep,
            ], sub)
            check(rc == 0, "bookmark+propbuf restart %s rc=0" % which, err.decode("latin-1"))
            bm_raws[which] = open(res, "rb").read()
        compare_streams("bookmark+propbuf restart", bm_raws["perl"], bm_raws["python"])

        # 3. regExp=0 (literal metacharacters in Begin/End)
        lit_desc = os.path.join(work, "lit.desc")
        lit_out = os.path.join(work, "lit.out")
        with open(lit_desc, "w") as f:
            f.write("[LIT]\nScript=s.lit\nBegin=E[1+2]=(*)\nEnd=DONE.$^\n[END]\n")
        with open(lit_out, "w") as f:
            f.write("E1=(a)\nE[1+2]=(*)\nval=42\nDONE.x\nDONE.$^\n")
        lit_raws = {}
        for which in ("perl", "python"):
            sub = os.path.join(work, "lit_" + which)
            os.makedirs(sub)
            res = os.path.join(sub, "res.out")
            rc, _, _ = run_mon(which, [
                "-commType", "stdio", "-monitoringMode", "post",
                "-regExp", "0",
                "-jobOutputFile", lit_out, "-parseDescriptorFile", lit_desc,
                "-parseTypes", "ALL", "-outputFile", res, "-calcName", "lit",
                "-logFile", os.path.join(sub, "m.log"),
                "-filesToTransfer", "", "-importDir", work + os.sep,
            ], sub)
            check(rc == 0, "regExp=0 %s rc=0" % which)
            lit_raws[which] = open(res, "rb").read()
        compare_streams("regExp=0 literal match", lit_raws["perl"], lit_raws["python"])

        # 4. fileSizeLimit skipping large traj.xtc while keeping small files.
        #    Perl's JobFilesGet opens bareword OUT when appending the note to
        #    jobOutputFile2, which closes stdio's OUT handle; test Perl vs
        #    Python parity over socket mode (where OUT is unused) and also
        #    verify Python succeeds in stdio mode.
        lim_dir = os.path.join(work, "lim_files")
        os.makedirs(lim_dir)
        open(os.path.join(lim_dir, "traj.xtc"), "wb").write(b"0" * (2 * 1024 * 1024))
        open(os.path.join(lim_dir, "small.dat"), "wb").write(b"hi\n")
        # A code names its trajectory in sizeLimitedFiles (#1484); an orbital
        # file of that size is sent.
        for big in ("run.lammpstrj", "guess.gbw"):
            open(os.path.join(lim_dir, big), "wb").write(b"0" * (2 * 1024 * 1024))
        lim_raws = {}
        lim_notes = {}
        j2 = os.path.join(work, "lim_out2_sock.log")
        for which in ("perl", "python"):
            sub = os.path.join(work, "lim_" + which)
            os.makedirs(sub)
            open(j2, "wb").write(b"stdout\n")
            interp = "perl" if which == "perl" else sys.executable
            script = PL_MON if which == "perl" else PY_MON
            proc = subprocess.Popen(
                [interp, script,
                 "-commType", "socket", "-monitoringMode", "post",
                 "-regExp", "0",
                 "-portStart", "19500", "-portRange", "200",
                 "-jobOutputFile", lit_out, "-jobOutputFile2", j2,
                 "-parseDescriptorFile", lit_desc, "-parseTypes", "NONE",
                 "-calcName", "lim",
                 "-logFile", os.path.join(sub, "m.log"),
                 "-fileSizeLimit", "1",
                 "-sizeLimitedFiles", "traj.xtc run.lammpstrj",
                 "-filesToTransfer", "traj.xtc small.dat run.lammpstrj guess.gbw",
                 "-importDir", lim_dir + os.sep],
                cwd=sub, stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            )
            hdr = proc.stdout.read(6)
            pay = proc.stdout.read(int(hdr[2:6]))
            port = int(pay.split(b"\x00")[1])
            s = socket.create_connection(("127.0.0.1", port), timeout=10)
            chunks = []
            while True:
                data = s.recv(4096)
                if not data:
                    break
                chunks.append(data)
            s.close()
            proc.wait(timeout=30)
            check(proc.returncode == 0, "fileSizeLimit (socket) %s rc=0" % which)
            lim_raws[which] = b"".join(chunks)
            lim_notes[which] = open(j2, "rb").read()
        check(lim_raws["perl"] == lim_raws["python"],
              "fileSizeLimit stream byte-identical (%d bytes)" % len(lim_raws["python"]))
        check(lim_notes["perl"] == lim_notes["python"]
              and b"traj.xtc was left in the run directory" in lim_notes["python"],
              "fileSizeLimit note appended to jobOutputFile2 matches")
        check(b"traj.xtc" not in lim_raws["python"] and b"small.dat" in lim_raws["python"],
              "fileSizeLimit skips oversized traj.xtc and keeps small.dat")
        check(b"run.lammpstrj was left" in lim_notes["python"]
              and b"run.lammpstrj" not in lim_raws["python"]
              and b"guess.gbw" in lim_raws["python"],
              "sizeLimitedFiles: the named trajectory stays, an orbital file is sent")

        j2_stdio = os.path.join(work, "lim_out2.log")
        open(j2_stdio, "wb").write(b"stdout\n")
        res_note = os.path.join(work, "lim_note.res")
        rc_note, _, _ = run_mon("python", [
            "-commType", "stdio", "-monitoringMode", "post",
            "-regExp", "0",
            "-jobOutputFile", lit_out, "-jobOutputFile2", j2_stdio,
            "-parseDescriptorFile", lit_desc, "-parseTypes", "NONE",
            "-outputFile", res_note, "-calcName", "lim",
            "-logFile", os.path.join(work, "lim_note.log"),
            "-fileSizeLimit", "1",
            "-filesToTransfer", "traj.xtc small.dat",
            "-importDir", lim_dir + os.sep,
        ], work)
        check(rc_note == 0 and b"traj.xtc was left in the run directory" in open(j2_stdio, "rb").read(),
              "fileSizeLimit stdio mode appends fetch note without closing stream")

        # 5. Socket mode parity (jmPORT on stdout -> TCP stream)
        sock_raws = {}
        for which in ("perl", "python"):
            sub = os.path.join(work, "sock_" + which)
            os.makedirs(sub)
            interp = "perl" if which == "perl" else sys.executable
            script = PL_MON if which == "perl" else PY_MON
            proc = subprocess.Popen(
                [interp, script,
                 "-commType", "socket", "-monitoringMode", "post",
                 "-regExp", "0",
                 "-portStart", "19400", "-portRange", "200",
                 "-jobOutputFile", lit_out, "-parseDescriptorFile", lit_desc,
                 "-parseTypes", "ALL", "-calcName", "sock",
                 "-logFile", os.path.join(sub, "m.log"),
                 "-filesToTransfer", "", "-importDir", work + os.sep],
                cwd=sub, stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            )
            hdr = proc.stdout.read(6)
            length = int(hdr[2:6])
            pay = proc.stdout.read(length)
            parts = pay.split(b"\x00")
            assert parts[0] == b"jmPORT", "expected jmPORT, got %r" % (parts,)
            port = int(parts[1])
            s = socket.create_connection(("127.0.0.1", port), timeout=10)
            chunks = []
            while True:
                data = s.recv(4096)
                if not data:
                    break
                chunks.append(data)
            s.close()
            proc.wait(timeout=30)
            check(proc.returncode == 0, "socket mode %s rc=0" % which)
            sock_raws[which] = b"".join(chunks)
        compare_streams("socket mode stream", sock_raws["perl"], sock_raws["python"])
    finally:
        shutil.rmtree(work, ignore_errors=True)


def check_deterministic_file_order():
    """Python sends File= entries by type (first use in the descriptor), then name."""
    work = tempfile.mkdtemp(prefix="ecce-mon-det-")
    try:
        desc = os.path.join(PARSERS, "orca.desc")
        out = os.path.join(FIXTURES, "orca", "h2o_optfreq.out")
        runs = []
        for idx in range(3):
            sub = os.path.join(work, "r%d" % idx)
            os.makedirs(sub)
            res = os.path.join(sub, "res.out")
            rc, _, _ = run_mon("python", [
                "-commType", "stdio", "-monitoringMode", "post",
                "-jobOutputFile", out, "-parseDescriptorFile", desc,
                "-parseTypes", "ALL", "-outputFile", res, "-calcName", "det",
                "-logFile", os.path.join(sub, "m.log"),
                "-filesToTransfer", "", "-importDir", work + os.sep,
            ], sub)
            check(rc == 0, "deterministic run %d rc=0" % idx)
            runs.append(open(res, "rb").read())
        check(runs[0] == runs[1] == runs[2],
              "Python output identical across 3 runs on multi-File= orca.desc")
        # Verify the missing File= info messages appear in that order.
        msgs = [p for _, p in split_messages(runs[0])
                if b"MsgSendFile: file " in p and b"h2o_optfreq" not in p]
        # The monitor sorts by (parse type's place in the descriptor, file name):
        # IRCGEOM first (two files, by name), then SCANGEOM, the Hessian, then the whole output.
        expected_order = [
            b"orca.orcain_IRC_Full_trj.xyz",
            b"orca.orcain_MEP_trj.xyz",
            b"orca.orcain.allxyz",
            b"orca.orcain.hess",
            b"orca.orcaout",
        ]
        found = [next((e for e in expected_order if e in m), None) for m in msgs]
        check(found == expected_order,
              "File= entries emitted in orca.desc order (%r)" % (found,))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def check_python36_compatibility():
    """Verify scripts/eccejobmonitor uses only Python 3.6 syntax and stdlib."""
    src = open(PY_MON, "r", encoding="utf-8").read()
    tree = ast.parse(src, filename=PY_MON)
    bad = []
    for node in ast.walk(tree):
        if type(node).__name__ == "NamedExpr":
            bad.append("walrus operator at line %d" % node.lineno)
        if isinstance(node, ast.JoinedStr):
            bad.append("f-string at line %d" % node.lineno)
        if isinstance(node, ast.Call):
            for kw in node.keywords:
                if kw.arg in ("capture_output", "text"):
                    bad.append("Python 3.7+ subprocess kwarg %s at line %d"
                               % (kw.arg, node.lineno))
        if isinstance(node, (ast.Import, ast.ImportFrom)):
            names = [a.name for a in node.names] if isinstance(node, ast.Import) else [node.module]
            for mod in names:
                if mod in ("dataclasses", "zoneinfo", "tomllib"):
                    bad.append("non-3.6 module %s at line %d" % (mod, node.lineno))
    check(not bad, "Python 3.6 stdlib/syntax audit", "; ".join(bad))


def _load_monitor_module():
    """Load scripts/eccejobmonitor as an isolated Python module."""
    loader = importlib.machinery.SourceFileLoader("eccejobmonitor_under_test", PY_MON)
    spec = importlib.util.spec_from_loader(loader.name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def _has_py311_regex_syntax(pattern, flags=0):
    """Return a description if pattern uses Python 3.11+ regex syntax."""
    try:
        parser_mod = re._parser
    except AttributeError:
        import sre_parse as parser_mod
    parsed = parser_mod.parse(pattern, flags)
    found = []

    def walk(seq):
        for op, av in seq:
            name = str(op)
            if name in ("ATOMIC_GROUP", "POSSESSIVE_REPEAT"):
                found.append(name)
            if isinstance(av, parser_mod.SubPattern):
                walk(av)
            elif isinstance(av, tuple):
                for item in av:
                    if isinstance(item, parser_mod.SubPattern):
                        walk(item)
                    elif isinstance(item, list):
                        for sub in item:
                            if isinstance(sub, parser_mod.SubPattern):
                                walk(sub)

    walk(parsed)
    return ", ".join(sorted(set(found)))


def check_py36_regex_compatibility():
    """Verify descriptor loading never sends Python 3.11+ regex syntax to re.compile."""
    mod = _load_monitor_module()
    real_compile = re.compile

    def py36_checked_compile(pattern, flags=0):
        if isinstance(pattern, str):
            bad_ops = _has_py311_regex_syntax(pattern, flags)
            if bad_ops:
                raise re.error("Python 3.11-only regex syntax (%s): %s" % (bad_ops, pattern))
        return real_compile(pattern, flags)

    desc_files = sorted(glob.glob(os.path.join(PARSERS, "*.desc")))
    check(len(desc_files) >= 15, "found %d shipped .desc files" % len(desc_files))

    mod.re.compile = py36_checked_compile
    try:
        bad_descs = []
        for desc_path in desc_files:
            mod.gPdTable.clear()
            mod.gPdTableFiles.clear()
            mod.gPdTableFollow.clear()
            mod.gPdTableFreq.clear()
            mod.gPdTableRelease.clear()
            mod.gPdTypeOrder.clear()
            mod.gPdEndRe.clear()
            mod.gPdMatchList.clear()
            mod.gPdCount.clear()
            mod.gProgList.clear()
            mod.gProgStream = None
            mod.gPdOrderNext = 0
            mod.gConfig['regExp'] = 1
            mod.gConfig['systemName'] = 'sys'
            mod.gConfig['calcName'] = 'calc'
            try:
                err = mod.PDFileRead(desc_path)
                if err is None:
                    mod.PDTypesEnable('ALL')
            except Exception as exc:
                err = "%s: %s" % (type(exc).__name__, exc)
            if err is not None:
                bad_descs.append("%s: %s" % (os.path.basename(desc_path), err))
        check(not bad_descs,
              "all %d .desc files load with Python 3.6 regex checker" % len(desc_files),
              "; ".join(bad_descs))

        # Synthetic descriptor exercising atomic groups and possessive quantifiers
        # in both [PROGRESS] and normal Begin/End rules, with captures before/after.
        work = tempfile.mkdtemp(prefix="ecce-mon-re36-")
        try:
            syn_desc = os.path.join(work, "re36.desc")
            syn_out = os.path.join(work, "re36.out")
            with open(syn_desc, "w") as f:
                f.write(
                    "[ATOMPROP]\n"
                    "Script=s.ap\n"
                    "Begin=^ATOM(?>\\s+)(?!2\\s*$)\\d+\n"
                    "End=^END\\s++(?!NO\\s*$)OK\n"
                    "[END]\n"
                    "[ARCH]\n"
                    "Script=s.arch\n"
                    "Begin= 1\\\\1\\\\GINC\n"
                    "Lines=1\n"
                    "[END]\n"
                    "[PROGRESS]\n"
                    "Begin=^ Step number\\s+(\\d+) out of a maximum of(?>\\s+)(?!2\\s*$)\n"
                    "Progress=opt step=$1\n"
                    "[END]\n"
                    "[PROGRESS]\n"
                    "Begin=^(?>\\s+)(?!2\\s*$)(\\d+)\\s+after\n"
                    "Progress=after val=$1\n"
                    "[END]\n"
                    "[PROGRESS]\n"
                    "Begin=^POSS\\s++(?!2\\s*$)(\\d+)\\s*+(?!x\\s*$)(\\w+)\\s{1,3}+(?!z\\s*$)(\\w+)\n"
                    "Progress=poss a=$1 b=$2 c=$3\n"
                    "[END]\n"
                )
            with open(syn_out, "w") as f:
                f.write(
                    "ATOM   2\n"
                    "ATOM   20\n"
                    "END   NO\n"
                    "END   OK\n"
                    " 1\\1\\GINC-FOO\n"
                    " Step number   1 out of a maximum of   2\n"
                    " Step number   3 out of a maximum of  20\n"
                    "   2 after\n"
                    "  42 after\n"
                    "POSS   2 foo bar\n"
                    "POSS  17 x bar\n"
                    "POSS  17 foo z\n"
                    "POSS  17 foo bar\n"
                )

            # Verify loading syn_desc passes the 3.6 regex checker too.
            mod.gPdTable.clear()
            mod.gPdTableFiles.clear()
            mod.gPdTableFollow.clear()
            mod.gPdTableFreq.clear()
            mod.gPdTableRelease.clear()
            mod.gPdTypeOrder.clear()
            mod.gPdEndRe.clear()
            mod.gPdMatchList.clear()
            mod.gPdCount.clear()
            mod.gProgList.clear()
            mod.gProgStream = None
            mod.gPdOrderNext = 0
            mod.gConfig['regExp'] = 1
            syn_err = None
            try:
                syn_err = mod.PDFileRead(syn_desc)
                if syn_err is None:
                    mod.PDTypesEnable('ALL')
            except Exception as exc:
                syn_err = "%s: %s" % (type(exc).__name__, exc)
            check(syn_err is None,
                  "synthetic atomic/possessive .desc loads with 3.6 regex checker",
                  str(syn_err or ""))

            # Run Perl vs Python parity on syn_desc.
            raws = {}
            for which in ("perl", "python"):
                sub = os.path.join(work, which)
                os.makedirs(sub)
                res = os.path.join(sub, "res.out")
                rc, _, err = run_mon(which, [
                    "-commType", "stdio", "-monitoringMode", "post",
                    "-jobOutputFile", syn_out, "-parseDescriptorFile", syn_desc,
                    "-parseTypes", "ALL", "-outputFile", res, "-calcName", "re36",
                    "-logFile", os.path.join(sub, "m.log"),
                    "-filesToTransfer", "", "-importDir", work + os.sep,
                    "-progress", "1",
                ], sub)
                check(rc == 0, "atomic/possessive parity %s rc=0" % which,
                      err.decode("latin-1", "replace"))
                raws[which] = open(res, "rb").read() if os.path.exists(res) else b""
            if raws["perl"] and raws["python"]:
                compare_streams("atomic/possessive regex parity",
                                raws["perl"], raws["python"], progress=True)
                check(b"opt step=3" in raws["python"] and b"opt step=1" not in raws["python"],
                      "atomic group blocks backtracking on max=2 and matches max=20")
                check(b"after val=42" in raws["python"] and b"after val=2" not in raws["python"],
                      "atomic group before capture preserves $1 numbering")
                check(b"poss a=17 b=foo c=bar" in raws["python"],
                      "possessive quantifiers match with exact captures")
        finally:
            shutil.rmtree(work, ignore_errors=True)
    finally:
        mod.re.compile = real_compile


def check_non_ascii_paths_and_metadata():
    """Verify UTF-8 config paths, CLI paths, listdir names, and raw output bytes."""
    work = tempfile.mkdtemp(prefix="ecce-mon-utf8-")
    try:
        # Case A: config file containing UTF-8 directory/file paths (Åsa Öberg & Łódź)
        for label, dname, cname in (
            ("config UTF-8 path (Åsa Öberg)", "Åsa Öberg", "Åsa_calc"),
            ("config UTF-8 path (Łódź)", "Łódź", "Łódź_calc"),
        ):
            job_dir = os.path.join(work, dname)
            os.makedirs(job_dir)
            desc_path = os.path.join(job_dir, "utf8.desc")
            out_path = os.path.join(job_dir, "%s.out" % cname)
            sib_path = os.path.join(job_dir, "%s.xyz" % cname)
            extra_name = "%s_extra.dat" % cname
            extra_path = os.path.join(job_dir, extra_name)
            conf_path = os.path.join(job_dir, "mon.conf")

            with open(desc_path, "wb") as f:
                f.write(
                    b"[VAL]\nScript=s.val\nBegin=^VAL \nLines=1\n[END]\n"
                    b"[SIB]\nScript=s.sib\nBegin=NEVER\nFile=##CalcName##.xyz\n[END]\n"
                )
            # Include stray non-UTF-8 bytes in the scientific output to ensure
            # output text stays byte-preserving while paths use filesystem encoding.
            with open(out_path, "wb") as f:
                f.write(b"VAL raw \xff\xfe\xc5 ok\n")
            with open(sib_path, "wb") as f:
                f.write(b"1\nH 0 0 0\n")
            with open(extra_path, "wb") as f:
                f.write(b"extra\n")

            conf_bytes = (
                "commType stdio\n"
                "monitoringMode post\n"
                "jobOutputFile %s\n"
                "parseDescriptorFile %s\n"
                "parseTypes ALL\n"
                "calcName %s\n"
                "importDir %s\n"
                "filesToTransfer %s\n"
                "EndOfText\n"
                % (out_path, desc_path, cname, job_dir + os.sep, extra_name)
            ).encode("utf-8")
            with open(conf_path, "wb") as f:
                f.write(conf_bytes)

            raws = {}
            for which in ("perl", "python"):
                sub = os.path.join(work, "run_%s_%s" % (dname, which))
                os.makedirs(sub)
                res = os.path.join(sub, "res.out")
                rc, _, err = run_mon(which, [
                    "-configFile", conf_path,
                    "-outputFile", res,
                    "-logFile", os.path.join(sub, "m.log"),
                ], sub)
                check(rc == 0, "%s %s rc=0" % (label, which),
                      err.decode("utf-8", "replace"))
                raws[which] = open(res, "rb").read() if os.path.exists(res) else b""
            if raws["perl"] and raws["python"]:
                compare_streams(label, raws["perl"], raws["python"])
                check(b"VAL raw \xff\xfe\xc5 ok" in raws["python"],
                      "%s preserves raw non-UTF8 output bytes" % label)
                check(("%s.out" % cname).encode("utf-8") in raws["python"]
                      and ("%s.xyz" % cname).encode("utf-8") in raws["python"]
                      and extra_name.encode("utf-8") in raws["python"],
                      "%s emits UTF-8 path bytes in jmFILE" % label)
                # Ensure every framed packet parses cleanly with exact byte length.
                try:
                    msgs = split_messages(raws["python"])
                    check(any(p == b"jmDONE" for _, p in msgs),
                          "%s reaches jmDONE with valid byte framing" % label)
                except ValueError as exc:
                    check(False, "%s reaches jmDONE with valid byte framing" % label, str(exc))

        # Case B: CLI non-ASCII filename + os.listdir() .rst/.itp with Ł/Å +
        # missing non-ASCII File= error message + small msgLength multi-packet framing.
        run_dir = os.path.join(work, "run_listdir")
        os.makedirs(run_dir)
        desc_b = os.path.join(run_dir, "b.desc")
        out_b = os.path.join(run_dir, "Åsa_out.log")
        rst_b = os.path.join(run_dir, "Łódź.rst")
        itp_b = os.path.join(run_dir, "Łódź.itp")
        with open(desc_b, "wb") as f:
            f.write(
                b"[VAL]\nScript=s.val\nBegin=^VAL \nLines=1\n[END]\n"
                b"[MISS]\nScript=s.miss\nBegin=NEVER\nFile=missing_##CalcName##.dat\n[END]\n"
            )
        with open(out_b, "wb") as f:
            f.write(b"VAL byte\xffdata\n")
        with open(rst_b, "wb") as f:
            f.write(b"restart\n")
        with open(itp_b, "wb") as f:
            f.write(b"itp\n")

        raws_b = {}
        for which in ("perl", "python"):
            res = os.path.join(work, "listdir_%s.res" % which)
            rc, _, err = run_mon(which, [
                "-commType", "stdio", "-monitoringMode", "post",
                "-mdPrepareTask", "yes",
                "-msgLength", "40",
                "-jobOutputFile", out_b,
                "-parseDescriptorFile", desc_b,
                "-parseTypes", "ALL",
                "-calcName", "Łódź",
                "-outputFile", res,
                "-logFile", os.path.join(work, "listdir_%s.log" % which),
                "-filesToTransfer", "",
                "-importDir", run_dir + os.sep,
            ], run_dir)
            check(rc == 0, "CLI + listdir non-ASCII (Łódź/Åsa) %s rc=0" % which,
                  err.decode("utf-8", "replace"))
            raws_b[which] = open(res, "rb").read() if os.path.exists(res) else b""
        if raws_b["perl"] and raws_b["python"]:
            compare_streams("CLI + listdir non-ASCII (Łódź/Åsa)",
                            raws_b["perl"], raws_b["python"])
            try:
                msgs_b = split_messages(raws_b["python"])
                check(any(b"\xc5\x81\xc3\xb3d\xc5\xba.rst" in p for _, p in msgs_b)
                      and any(b"\xc5\x81\xc3\xb3d\xc5\xba.itp" in p for _, p in msgs_b)
                      and any(b"\xc3\x85sa_out.log" in p for _, p in msgs_b)
                      and any(b"jmDONE" == p for _, p in msgs_b),
                      "listdir Łódź.rst/Łódź.itp and Åsa_out.log framed with exact UTF-8 byte lengths")
            except ValueError as exc:
                check(False,
                      "listdir Łódź.rst/Łódź.itp and Åsa_out.log framed with exact UTF-8 byte lengths",
                      str(exc))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def check_large_block_linear_accumulation():
    """Verify large buffered and unbuffered property blocks accumulate in linear time."""
    work = tempfile.mkdtemp(prefix="ecce-mon-bigblk-")
    try:
        desc_path = os.path.join(work, "big.desc")
        out_path = os.path.join(work, "big.out")
        with open(desc_path, "w") as f:
            f.write(
                "[BIGALL]\nScript=s.ba\nBegin=^BEGIN_ALL\nEnd=^END_ALL\nFrequency=all\n[END]\n"
                "[BIGLAST]\nScript=s.bl\nBegin=^BEGIN_LAST\nEnd=^END_LAST\nFrequency=last\n[END]\n"
            )
        # Two ~1.5 MB blocks (20,000 lines x ~78 bytes each).
        body_line = (" 1234567890" * 7) + "\n"
        with open(out_path, "wb") as f:
            f.write(b"BEGIN_ALL\n")
            for _ in range(20000):
                f.write(body_line.encode("ascii"))
            f.write(b"END_ALL\n")
            f.write(b"BEGIN_LAST\n")
            for _ in range(20000):
                f.write(body_line.encode("ascii"))
            f.write(b"END_LAST\n")

        raws = {}
        elapsed = {}
        for which in ("perl", "python"):
            sub = os.path.join(work, which)
            os.makedirs(sub)
            res = os.path.join(sub, "res.out")
            t0 = time.monotonic()
            rc, _, err = run_mon(which, [
                "-commType", "stdio", "-monitoringMode", "post",
                "-jobOutputFile", out_path, "-parseDescriptorFile", desc_path,
                "-parseTypes", "ALL", "-outputFile", res, "-calcName", "big",
                "-logFile", os.path.join(sub, "m.log"),
                "-filesToTransfer", "", "-importDir", work + os.sep,
            ], sub)
            elapsed[which] = time.monotonic() - t0
            check(rc == 0, "large block %s rc=0 (%.2fs)" % (which, elapsed[which]),
                  err.decode("latin-1", "replace"))
            raws[which] = open(res, "rb").read() if os.path.exists(res) else b""
        if raws["perl"] and raws["python"]:
            compare_streams("large 3MB blocks parity", raws["perl"], raws["python"])
        check(elapsed.get("python", 999.0) < 2.0,
              "large 3MB blocks complete in linear time (py=%.2fs, perl=%.2fs)"
              % (elapsed.get("python", -1.0), elapsed.get("perl", -1.0)))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def check_progress_tail_mid_table():
    """A live tail read that ends inside a GROMACS energies table must not
    end the table: Perl's split drops the empty field after the last newline."""
    if os.name == "nt":
        print("SKIP progress tail mid-table (POSIX PIDs only)")
        return
    lines = open(os.path.join(FIXTURES, "gromacs", "water_npt.log"), "rb").read().splitlines(True)
    # Cut after the first Energies header line: a read here ends inside a table.
    cut = next(i for i, l in enumerate(lines) if b"Energies (kJ/mol)" in l) + 2
    work = tempfile.mkdtemp(prefix="ecce-mon-tailtable-")
    try:
        raws = {}
        for which in ("perl", "python"):
            sub = os.path.join(work, which)
            os.makedirs(sub)
            main = os.path.join(sub, "job.out")
            stream = os.path.join(sub, "ecce.submit.log")
            st_file = os.path.join(sub, ".ecce.status")
            res = os.path.join(sub, "res.out")
            with open(main, "wb") as f:
                f.write(b"-----ECCE Log Information-----\n")
            with open(stream, "wb") as f:
                f.writelines(lines[:cut])
            sleeper = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"])
            try:
                interp = "perl" if which == "perl" else sys.executable
                script = PL_MON if which == "perl" else PY_MON
                proc = subprocess.Popen(
                    [interp, script, "-commType", "stdio", "-monitoringMode", "live",
                     "-jobQ", "shell", "-jobId", str(sleeper.pid),
                     "-jobOutputFile", main, "-jobStatusFile", ".ecce.status",
                     "-parseDescriptorFile", os.path.join(PARSERS, "gromacs.desc"),
                     "-parseTypes", "ALL", "-outputFile", res, "-calcName", "tail",
                     "-logFile", os.path.join(sub, "m.log"), "-filesToTransfer", "",
                     "-progress", "1",
                     "-timeLimitJobExist", "10", "-timeLimitFileExist", "10",
                     "-timeLimitFileExistStat", "10", "-timePauseJobExist", "1",
                     "-timePauseFileExist", "1", "-timePauseFileExistStat", "1",
                     "-timePauseReadLine", "1", "-timePauseReadLinePartial", "1",
                     "-timePauseJobDone", "0", "-triesFileReopenJobDone", "0"],
                    cwd=sub, stdin=subprocess.DEVNULL,
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                time.sleep(3)   # the tail read that ends inside the table
                with open(stream, "ab") as f:
                    f.writelines(lines[cut:])
                time.sleep(3)
                with open(st_file, "wb") as f:
                    f.write(b"0\n")
                sleeper.terminate()
                sleeper.wait(timeout=5)
                _, err = proc.communicate(timeout=30)
                check(proc.returncode == 0, "progress tail mid-table %s rc=0" % which,
                      err.decode("latin-1", "replace"))
            finally:
                if sleeper.poll() is None:
                    sleeper.kill()
                    sleeper.wait()
            raws[which] = open(res, "rb").read() if os.path.exists(res) else b""
        # Snapshots come at wall-clock moments, so compare the last one: it
        # holds every sample the table produced.
        last = {}
        for which in raws:
            progs = [SENT_RE.sub(rb"\g<1>0.000\g<2>", p) for _, p in split_messages(raws[which])
                     if p.startswith(b"jmPROG\x00")]
            last[which] = progs[-1] if progs else b""
        check(last["perl"] != b"" and last["perl"] == last["python"],
              "progress tail read inside a GROMACS energies table",
              "perl=%r py=%r" % (last["perl"][-300:], last["python"][-300:]))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def check_md_rollover_after_reopen():
    """Verify live MD batch rollover drains cleanly after FileReadLine reopens the file."""
    if os.name == "nt":
        # JobCheck asks MSYS `ps -p`, which does not know a native Windows PID.
        print("SKIP MD live rollover (POSIX PIDs only)")
        return
    work = tempfile.mkdtemp(prefix="ecce-mon-mdreopen-")
    try:
        desc_path = os.path.join(work, "md.desc")
        with open(desc_path, "w") as f:
            f.write("[VAL]\nScript=s.val\nBegin=^VAL \nLines=1\n[END]\n")

        for which in ("perl", "python"):
            sub = os.path.join(work, which)
            os.makedirs(sub)
            md1 = os.path.join(sub, "md001.out")
            md2 = os.path.join(sub, "md002.out")
            st_file = os.path.join(sub, ".ecce.status")
            res = os.path.join(sub, "res.out")
            log = os.path.join(sub, "m.log")

            # Start with a partial line (no trailing newline) so FileReadLine
            # sleeps and calls FileReopen internally.
            with open(md1, "wb") as f:
                f.write(b"VAL one")

            sleeper = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(30)"])
            try:
                interp = "perl" if which == "perl" else sys.executable
                script = PL_MON if which == "perl" else PY_MON
                proc = subprocess.Popen(
                    [interp, script,
                     "-commType", "stdio",
                     "-monitoringMode", "live",
                     "-mdBatchOutput", "yes",
                     "-jobQ", "shell",
                     "-jobId", str(sleeper.pid),
                     "-jobOutputFile", "md.out",
                     "-jobStatusFile", ".ecce.status",
                     "-parseDescriptorFile", desc_path,
                     "-parseTypes", "ALL",
                     "-outputFile", res,
                     "-calcName", "md",
                     "-logFile", log,
                     "-filesToTransfer", "",
                     "-timeLimitJobExist", "10",
                     "-timeLimitFileExist", "10",
                     "-timeLimitFileExistStat", "10",
                     "-timePauseJobExist", "1",
                     "-timePauseFileExist", "1",
                     "-timePauseFileExistStat", "1",
                     "-timePauseReadLine", "1",
                     "-timePauseReadLinePartial", "1",
                     "-freqFileReopen", "1",
                     "-timePauseJobDone", "0",
                     "-triesFileReopenJobDone", "0"],
                    cwd=sub, stdin=subprocess.DEVNULL,
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                )

                # Wait until FileReadLine has performed an internal FileReopen.
                reopened = False
                deadline = time.monotonic() + 10.0
                while time.monotonic() < deadline:
                    if os.path.exists(log):
                        if b"FileReopen: current file position:" in open(log, "rb").read():
                            reopened = True
                            break
                    if proc.poll() is not None:
                        break
                    time.sleep(0.1)
                check(reopened, "MD live rollover %s triggered internal FileReopen" % which)

                # Create md002.out BEFORE completing the partial line in md001.out
                # so the very next JobOutputGet iteration after FileReadLine
                # returns immediately enters the waitForOutput=0 drain branch
                # (calling readline() without an intervening outer FileReopen).
                with open(md2, "wb") as f:
                    f.write(b"VAL two\n")
                with open(md1, "ab") as f:
                    f.write(b" complete\n")

                # Wait until md002.out has been read (or monitor crashes early).
                read_md2 = False
                deadline = time.monotonic() + 10.0
                while time.monotonic() < deadline:
                    if os.path.exists(res) and b"VAL two" in open(res, "rb").read():
                        read_md2 = True
                        break
                    if proc.poll() is not None:
                        break
                    time.sleep(0.1)

                with open(st_file, "wb") as f:
                    f.write(b"0\n")
                sleeper.terminate()
                sleeper.wait(timeout=5)

                _, stderr = proc.communicate(timeout=20)
                check(proc.returncode == 0,
                      "MD live rollover after reopen %s rc=0" % which,
                      stderr.decode("latin-1", "replace"))
                raw = open(res, "rb").read() if os.path.exists(res) else b""
                msgs = split_messages(raw) if raw else []
                payloads = [p for _, p in msgs]
                has_all = (
                    read_md2
                    and any(b"VAL one complete" in p for p in payloads)
                    and any(b"VAL two" in p for p in payloads)
                    and any(b"jmFILE\x00output\x00\x00" in p and b"md001.out" in p for p in payloads)
                    and any(b"jmFILE\x00output\x00\x00" in p and b"md002.out" in p for p in payloads)
                    and any(p == b"jmEOFS" for p in payloads)
                    and any(p == b"jmSTATUS\x000" for p in payloads)
                    and any(p == b"jmDONE" for p in payloads)
                )
                check(has_all,
                      "MD live rollover after reopen %s delivers all props and completion" % which,
                      "payloads=%r" % (payloads,))
            finally:
                if sleeper.poll() is None:
                    sleeper.kill()
                    sleeper.wait()
    finally:
        shutil.rmtree(work, ignore_errors=True)


def check_regexp0_freq_none_init():
    """Verify -regExp 0 with Frequency=none before an unescaped literal Begin (e.g. E[1)."""
    work = tempfile.mkdtemp(prefix="ecce-mon-re0-")
    try:
        desc_path = os.path.join(work, "re0.desc")
        out_path = os.path.join(work, "re0.out")
        with open(desc_path, "w") as f:
            f.write(
                "[DISABLED]\nScript=s.dis\nBegin=SKIP[0\nLines=1\nFrequency=none\n[END]\n"
                "[LIT]\nScript=s.lit\nBegin=E[1\nEnd=DONE[2\n[END]\n"
            )
        with open(out_path, "w") as f:
            f.write("SKIP[0\nE[1\nbody\nDONE[2\n")

        raws = {}
        for which in ("perl", "python"):
            sub = os.path.join(work, which)
            os.makedirs(sub)
            res = os.path.join(sub, "res.out")
            rc, _, err = run_mon(which, [
                "-commType", "stdio", "-monitoringMode", "post",
                "-regExp", "0",
                "-jobOutputFile", out_path, "-parseDescriptorFile", desc_path,
                "-parseTypes", "ALL", "-outputFile", res, "-calcName", "re0",
                "-logFile", os.path.join(sub, "m.log"),
                "-filesToTransfer", "", "-importDir", work + os.sep,
            ], sub)
            check(rc == 0, "regExp=0 Frequency=none before E[1 %s rc=0" % which,
                  err.decode("latin-1", "replace"))
            raws[which] = open(res, "rb").read() if os.path.exists(res) else b""
        if raws["perl"] and raws["python"]:
            compare_streams("regExp=0 Frequency=none before E[1",
                            raws["perl"], raws["python"])
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    if not shutil.which("perl"):
        print("SKIPPED: perl not found -- the shipped Perl monitor scripts/eccejobmonitor.pl is NOT checked against scripts/eccejobmonitor")
        return 77

    check_python36_compatibility()
    check_py36_regex_compatibility()
    check_cli_and_errors()
    check_synthetic_features()
    check_regexp0_freq_none_init()
    check_non_ascii_paths_and_metadata()
    check_large_block_linear_accumulation()
    check_md_rollover_after_reopen()
    check_progress_tail_mid_table()
    check_deterministic_file_order()

    # Recorded real chemistry outputs across codes (stdio, post mode).
    run_fixture_case("NWChem opt (progress=0)",
                     "nwchem.desc", "nwchem/h2o_opt.eprint",
                     progress=0, multi_file=True)
    run_fixture_case("NWChem sym opt+freq (progress=0)",
                     "nwchem.desc", "nwchem/h2o_sym_optfreq.eprint",
                     progress=0, multi_file=True)
    run_fixture_case("NWChem opt + stdout (progress=1)",
                     "nwchem.desc", "nwchem/h2o_opt.eprint",
                     progress=1, out2_rel="nwchem/h2o_opt_stdout.out",
                     multi_file=True)
    run_fixture_case("Gaussian 16 opt+freq (progress=0)",
                     "gaussian-16.desc", "gaussian-16/h2o_optfreq.log",
                     progress=0, multi_file=True)
    run_fixture_case("Gaussian 16 stray non-UTF8 bytes (progress=0)",
                     "gaussian-16.desc", "gaussian-16/h2o_optfreq_stray_byte.log",
                     progress=0, multi_file=True)
    run_fixture_case("Gaussian 16 freq \\G progress (progress=1)",
                     "gaussian-16.desc", "gaussian-16/h2o_freq_thermo.log",
                     progress=1, multi_file=True)
    run_fixture_case("ORCA opt+freq (progress=0)",
                     "orca.desc", "orca/h2o_optfreq.out",
                     progress=0, multi_file=True)
    run_fixture_case("ORCA opt+freq (progress=1)",
                     "orca.desc", "orca/h2o_optfreq.out",
                     progress=1, multi_file=True)
    run_fixture_case("ORCA IRC sibling trajectory (progress=0)",
                     "orca.desc", "orca/hcn_irc4.out",
                     progress=0,
                     import_dir=os.path.join(FIXTURES, "orca") + os.sep,
                     multi_file=True)
    run_fixture_case("MOPAC CH4 opt (progress=0)",
                     "mopac.desc", "mopac/ch4_opt.out",
                     progress=0, multi_file=False)
    run_fixture_case("MOPAC CH4 geovib \\G+Times progress (progress=1)",
                     "mopac.desc", "mopac/ch4_geovib.out",
                     progress=1, multi_file=False)
    ammonia_dir = os.path.join(REPO, "data", "client", "examples",
                               "getting-started", "mopac-ammonia")
    run_fixture_case("MOPAC ammonia import sibling .mgf (progress=0)",
                     "mopac.desc", os.path.join(ammonia_dir, "ammonia.out"),
                     progress=0, import_dir=ammonia_dir + os.sep,
                     multi_file=False)
    run_fixture_case("Quantum ESPRESSO relax (progress=0)",
                     "qe.desc", "qe/h2o_relax.pwout",
                     progress=0, multi_file=False)
    run_fixture_case("Quantum ESPRESSO MD (progress=1)",
                     "qe.desc", "qe/si_md.pwout",
                     progress=1, multi_file=False)
    run_fixture_case("CP2K opt (progress=0)",
                     "cp2k.desc", "cp2k/nio_u_opt.cp2kout",
                     progress=0, multi_file=False)
    run_fixture_case("GROMACS NPT Table+Average (progress=1)",
                     "gromacs.desc", "gromacs/water_npt.log",
                     progress=1, multi_file=True)
    run_fixture_case("GROMACS prepare (progress=1)",
                     "gromacs.desc", "gromacs/prepare.gmxlog",
                     progress=1, multi_file=True)
    run_fixture_case("ECCE-QM opt+freq (progress=1)",
                     "ecceqm.desc", "ecceqm/h2o_optfreq.qmout",
                     progress=1, multi_file=False)
    run_fixture_case("xTB ohess (progress=0)",
                     "xtb.desc", "xtb/h2o_ohess.out",
                     progress=0, multi_file=False)
    run_fixture_case("CREST conformer search (progress=1)",
                     "crest.desc", "crest_mlp/crest.out",
                     progress=1, multi_file=False)
    run_fixture_case("MLP MD (progress=0)",
                     "mlp.desc", "crest_mlp/mlp_md.out",
                     progress=0, multi_file=False)

    print("FAILED (%d): %s" % (len(failures), "; ".join(failures))
          if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
