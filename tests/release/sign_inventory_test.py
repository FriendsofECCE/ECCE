#!/usr/bin/env python3
"""tools/release/sign_inventory.py on tiny hand-made PE, Mach-O and ELF
images, so the classification is checked on Linux without a package."""

import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "tools", "release"))
import sign_inventory as si  # noqa: E402


def pe(wide=True, dll=False, cert=0):
    dos = bytearray(0x40)
    dos[0:2] = b"MZ"
    struct.pack_into("<I", dos, 0x3C, 0x40)
    coff = b"PE\0\0" + struct.pack("<HHIIIHH", 0x8664, 0, 0, 0, 0,
                                   240 if wide else 224,
                                   0x2022 if dll else 0x0022)
    opt = bytearray(240 if wide else 224)
    struct.pack_into("<H", opt, 0, 0x20B if wide else 0x10B)
    nrva, dirs = (108, 112) if wide else (92, 96)
    struct.pack_into("<I", opt, nrva, 16)
    struct.pack_into("<II", opt, dirs + 4 * 8, 0x400 if cert else 0, cert)
    return bytes(dos) + coff + bytes(opt)


def macho(filetype=2, sig=None):
    """64-bit little-endian Mach-O; sig None / 'adhoc' / 'cms'."""
    cmds = b""
    tail = b""
    hdr_len = 32
    if sig:
        slots = [(0, 0)]  # code directory, contents irrelevant here
        if sig == "cms":
            slots.append((si.CSSLOT_SIGNATURESLOT, 0))
        n = len(slots)
        blobs = b""
        index = b""
        off = 12 + 8 * n
        for slot, _ in slots:
            body = (struct.pack(">II", 0xFADE0C02, 16) + b"\0" * 8
                    if slot == 0 else
                    struct.pack(">II", 0xFADE0B01, 40) + b"\x30" * 32)
            index += struct.pack(">II", slot, off + len(blobs))
            blobs += body
        sb = struct.pack(">III", si.CSMAGIC_EMBEDDED_SIGNATURE,
                         12 + len(index) + len(blobs), n) + index + blobs
        dataoff = hdr_len + 16
        cmds = struct.pack("<IIII", si.LC_CODE_SIGNATURE, 16, dataoff, len(sb))
        tail = sb
    hdr = struct.pack("<IiiIIIII", 0xFEEDFACF, 0x01000007, 3, filetype,
                      1 if sig else 0, len(cmds), 0, 0)
    return hdr + cmds + tail


def fat(*slices):
    n = len(slices)
    out = bytearray(struct.pack(">II", 0xCAFEBABE, n))
    off = 4096
    body = bytearray()
    for s in slices:
        out += struct.pack(">iiIII", 0x01000007, 3, off + len(body), len(s), 12)
        body += s + b"\0" * (-len(s) % 4096)
    out += b"\0" * (off - len(out))
    return bytes(out + body)


def elf(etype=3):
    return b"\x7fELF\x02\x01\x01" + b"\0" * 9 + struct.pack("<H", etype) + b"\0" * 46


class Classify(unittest.TestCase):
    def test_pe(self):
        self.assertEqual(si.classify(pe()), ("PE", "exe", "unsigned"))
        self.assertEqual(si.classify(pe(dll=True)), ("PE", "dll", "unsigned"))
        self.assertEqual(si.classify(pe(cert=0x1800)), ("PE", "exe", "signed"))
        self.assertEqual(si.classify(pe(wide=False, cert=8)),
                         ("PE", "exe", "signed"))
        self.assertEqual(si.classify(pe(wide=False, dll=True)),
                         ("PE", "dll", "unsigned"))

    def test_dos_stub_alone_is_not_pe(self):
        self.assertIsNone(si.classify(b"MZ" + b"\0" * 100))

    def test_macho(self):
        self.assertEqual(si.classify(macho()), ("Mach-O", "exe", "unsigned"))
        self.assertEqual(si.classify(macho(6, "adhoc")),
                         ("Mach-O", "dylib", "adhoc"))
        self.assertEqual(si.classify(macho(2, "cms")),
                         ("Mach-O", "exe", "signed"))

    def test_fat_weakest_slice_decides(self):
        self.assertEqual(si.classify(fat(macho(2, "cms"), macho(2, "cms")))[2],
                         "signed")
        self.assertEqual(si.classify(fat(macho(2, "cms"), macho(2)))[2],
                         "unsigned")

    def test_java_class_is_not_fat(self):
        self.assertIsNone(si.classify(b"\xca\xfe\xba\xbe\0\0\0\x34" + b"\0" * 64))

    def test_elf_and_text(self):
        self.assertEqual(si.classify(elf(3)), ("ELF", "so", "n/a"))
        self.assertEqual(si.classify(elf(2)), ("ELF", "exe", "n/a"))
        self.assertIsNone(si.classify(b"#!/bin/sh\necho hi\n"))


class Owners(unittest.TestCase):
    def test_stem(self):
        self.assertEqual(si.stem("libecce-qm-lib.1.2.dylib"), "ecce-qm-lib")
        self.assertEqual(si.stem("organizer.exe"), "organizer")
        self.assertEqual(si.stem("libfoo.so.3"), "foo")

    def test_cmake_targets(self):
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "CMakeLists.txt"), "w") as f:
                f.write("add_executable(organizer a.C)\n"
                        "ecce_app(builder src WX)\n"
                        "set_target_properties(x PROPERTIES OUTPUT_NAME ecce-qm-lib)\n"
                        "foreach(_mv ecce-move ecce-copy)\n"
                        "  add_executable(${_mv} m.C)\nendforeach()\n"
                        "foreach(_md mddynamics:MDDynamicsApp)\n"
                        "  ecce_app(${_md_dir} src)\nendforeach()\n"
                        "foreach(_f a.txt b.txt)\n  message(${_f})\nendforeach()\n")
            t = si.cmake_targets(d)
            for n in ("organizer", "builder", "ecce-qm-lib", "ecce-move",
                      "ecce-copy", "mddynamics"):
                self.assertIn(n, t)
            self.assertNotIn("a.txt", t)

    def test_tree(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "bin"))
            os.makedirs(os.path.join(d, "python"))
            files = {"bin/organizer.exe": pe(),
                     "bin/wxbase32u_gcc_custom.dll": pe(dll=True),
                     "python/python3.exe": pe(cert=64),
                     "bin/ecce.cmd": b"@echo off\r\n",
                     "bin/builder": macho(2, "adhoc")}
            for rel, data in files.items():
                with open(os.path.join(d, rel), "wb") as f:
                    f.write(data)
            man = os.path.join(d, "install_manifest.txt")
            with open(man, "w") as f:
                f.write("C:/x/stage/ecce/bin/organizer.exe\n/x/builder\n")
            rows = {r["path"]: r for r in
                    si.inventory(d, ours_by_name=si.manifest_names(man))}
            self.assertEqual(set(rows), {"bin/organizer.exe", "bin/builder",
                                         "bin/wxbase32u_gcc_custom.dll",
                                         "python/python3.exe"})
            self.assertEqual(rows["bin/organizer.exe"]["owner"], "ours")
            self.assertEqual(rows["bin/builder"]["sig"], "adhoc")
            w = rows["bin/wxbase32u_gcc_custom.dll"]
            self.assertEqual((w["owner"], w["origin"], w["sig"]),
                             ("third-party", "wxWidgets", "unsigned"))
            self.assertEqual(rows["python/python3.exe"]["sig"], "signed")
            # Without a manifest the CMake target names decide.
            rows = {r["path"]: r for r in
                    si.inventory(d, targets={"organizer"})}
            self.assertEqual(rows["bin/organizer.exe"]["owner"], "ours")
            self.assertEqual(rows["bin/builder"]["owner"], "third-party")
            # Report only: exit 0 even with unsigned files.
            self.assertEqual(si.main([d, "--manifest", man,
                                      "--out", os.path.join(d, "r.txt")]), 0)


if __name__ == "__main__":
    unittest.main()
