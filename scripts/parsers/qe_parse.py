"""QE's byte records and Perl scalar formatting; numeric coercion is shared."""
import os
import re
import sys

from xtb_parse import configure_streams, number as text_number


def search(pattern, value, ignorecase=False):
    # Perl matched job bytes; even valid UTF-8 must not broaden its classes.
    return re.search(pattern, value, re.ASCII | (re.IGNORECASE if ignorecase else 0))


def number(value):
    return text_number(value.decode("utf-8", "replace").replace("D", "E").replace("d", "E"))


def scalar(key, value, units="Hartree"):
    # Raw fields stay raw; only arithmetic results get Perl's NV string form.
    if not isinstance(value, bytes):
        text = format(0 if value == 0 else value, ".15g")
        value = text.replace("inf", "Inf").replace("nan", "NaN").encode("ascii")
    sys.stdout.buffer.write(("key: %s\nsize:\n1\nvalues:\n" % key).encode("ascii") + value + b"\n" +
                            (("units:\n%s\n" % units).encode("ascii") if units else b"") + b"END\n")


def remove(path):
    try:
        os.remove(path)
    except OSError:
        pass


def read_file(path):
    try:
        with open(path, "rb") as stream:
            return stream.read()
    except OSError:
        return b""


def write_file(path, value):
    try:
        with open(path, "wb") as stream:
            stream.write(value)
    except OSError:
        pass
