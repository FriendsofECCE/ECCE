"""Checksum of a kernel source with the local headers it includes; with --check, whether its PTX was made from them."""
import hashlib, os, re, sys

def text(path, seen):
    if path in seen:
        return b""
    seen.add(path)
    data = open(path, "rb").read().replace(b"\r\n", b"\n")
    for name in re.findall(rb'#include "([^"]+)"', data):
        for folder in (os.path.dirname(os.path.abspath(path)), os.path.dirname(os.path.abspath(__file__))):
            p = os.path.join(folder, name.decode())
            if os.path.exists(p):
                data += text(p, seen)
                break
    return data

check = sys.argv[1] == "--check"
for source in sys.argv[2 if check else 1:]:
    want = hashlib.sha256(text(os.path.abspath(source), set())).hexdigest()[:16]
    if not check:
        print(want)
    elif want not in open(source[:-2] + "_ptx.inc").readline():
        sys.exit(source + ": the PTX is older than the source; run src/gpu/make_ptx.sh " + source)
