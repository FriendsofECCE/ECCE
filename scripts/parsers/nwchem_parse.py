"""Byte operations for ecce_print records; numeric coercion is shared with xTB."""
import re
import sys
from xtb_parse import configure_streams, number as text_number

WS = b" \t\n\r\f\v"


def match(pattern, value, flags=0):
    return re.search(pattern, value, flags | re.ASCII)


def split(pattern, value):
    # Regex split preserves a leading empty column; Perl drops trailing empties.
    result = re.split(pattern, value, flags=re.ASCII)
    while result and not result[-1]:
        result.pop()
    return result


def number(value, integer=False):
    return text_number(value.decode("utf-8", "replace"), integer)


def nv(value):
    # Perl's default numeric stringification uses DBL_DIG significant digits.
    return format(value if value else 0, ".15g").encode("ascii")


def out(value):
    sys.stdout.buffer.write(value)


def grouped(values, width, prefix=b"", suffix=b" "):
    for i, value in enumerate(values, 1):
        out(prefix + value + suffix)
        if i % width == 0:
            out(b"\n")
    if len(values) % width:
        out(b"\n")


def scientific(values, width=3):
    grouped([("%.15e" % number(v)).encode("ascii") for v in values], width)


def at(values, index):
    return values[index] if index < len(values) else b""
