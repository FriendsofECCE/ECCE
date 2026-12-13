"""Raw-byte operations for Gaussian properties; numeric coercion uses xTB's helper."""
import os
import re
import sys

from xtb_parse import configure_streams, number as text_number

configure_streams()
stdin = sys.stdin.buffer
WS = b" \t\n\r\f\v"


def search(pattern, text, flags=0):
    return re.search(pattern, text, flags | re.ASCII)


def sub(pattern, replacement, text, count=0):
    return re.sub(pattern, replacement, text, count=count, flags=re.ASCII)


def findall(pattern, text):
    return re.findall(pattern, text, re.ASCII)


def split(pattern, text):
    # Perl drops trailing empty fields, but keeps a leading empty regex field.
    parts = re.split(pattern, text, flags=re.ASCII)
    while parts and not parts[-1]:
        parts.pop()
    return parts


def fields(text):
    return findall(rb"[^ \t\n\r\f\v]+", text)


def number(value):
    return text_number(value.decode("utf-8", "replace"))


def formatted(value):
    # Perl's default scalar representation has fifteen significant digits.
    return ("%.15g" % value if value else "0").encode("ascii")


def raw(value):
    return value if isinstance(value, bytes) else str(value).encode("ascii")


def output(value):
    sys.stdout.buffer.write(value)
    sys.stdout.buffer.flush()


def emit(key, value, units=None, spaced=False, labels=None):
    sep = b": \n" if spaced else b":\n"
    values = value if isinstance(value, list) else [value]
    output(b"key: " + raw(key) + b"\nsize" + sep + raw(len(values)) + b"\n")
    if labels is not None:
        output(b"rowlabels:\n" + labels + b"\n")
    output(b"values" + sep + b"\n".join(raw(v) for v in values) + b"\n")
    if units is not None:
        output(b"units:\n" + raw(units) + b"\n")
    output(b"END\n")


def die(message):
    sys.stderr.buffer.write(message + b"\n")
    sys.exit(255)


def read_lines(path):
    try:
        with open(path, "rb") as stream:
            return [line.rstrip(b"\n") for line in stream if line.rstrip(b"\n")]
    except OSError:
        return []


def write_file(path, value, append=False):
    try:
        with open(path, "ab" if append else "wb") as stream:
            stream.write(value)
    except OSError:
        pass


def remove(path):
    try:
        os.remove(path)
    except OSError:
        pass
