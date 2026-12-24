#!/usr/bin/env python3
"""The stored/ folders of each example set as one archive, for the install.

    pack_stored.py EXAMPLES OUT

Writes OUT/<set>/stored.zip for each set of data/client/examples.  Not
compressed: the packages do that, better over the whole than file by file.
Read by StoredFiles.C.  An archive that would not change is not written.
"""
import io
import sys
import zipfile
from pathlib import Path


def pack(folder):
    """The archive's bytes; the same files give the same bytes."""
    out = io.BytesIO()
    # The reader knows no zip64: more than 65,535 files or 4 GB is an error.
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_STORED, allowZip64=False) as z:
        for path in sorted(folder.rglob('*')):
            name = path.relative_to(folder)
            if path.is_file() and 'stored' in name.parts[:-1]:
                info = zipfile.ZipInfo(name.as_posix())     # dated 1980
                info.external_attr = 0o644 << 16
                z.writestr(info, path.read_bytes())
    return out.getvalue()


def main():
    examples, out = Path(sys.argv[1]), Path(sys.argv[2])
    sets = sorted(p.parent for p in examples.glob('*/set.txt'))
    if not sets:
        sys.exit('no example sets in %s' % examples)
    for folder in sets:
        data, dest = pack(folder), out / folder.name / 'stored.zip'
        if not dest.is_file() or dest.read_bytes() != data:
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)


if __name__ == '__main__':
    main()
