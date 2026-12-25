"""The job codes an administrator can select, from the installed ECCE."""

from __future__ import annotations

import importlib.util
import xml.etree.ElementTree as ET
from pathlib import Path

# They come with ECCE: no path to register.
BUILT_IN = ("ECCE-QM", "ECCE-MD", "ECCE-PW", "ECCE-SE")


def _pack_folders(ecce_home: Path) -> list[Path]:
    """Packs in use, first wins, by the rule the programs go by (#475). Not
    this administrator's own: other users do not have them."""
    source = ecce_home / "scripts" / "ecce_codefiles.py"
    if not source.is_file():        # a build with the codes built in
        return []
    spec = importlib.util.spec_from_file_location("ecce_codefiles", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return [Path(root) for root in module.pack_roots(str(ecce_home), user=False)]


def available_codes(ecce_home: Path) -> list[str]:
    """Read selectable job codes from the installed ECCE capability files."""
    paths = {}
    for folder in _pack_folders(ecce_home) + [ecce_home / "data" / "client"]:
        for path in (folder / "cap").glob("*.edml"):
            paths.setdefault(path.stem, path)
    result = []
    for path in sorted(paths.values(), key=lambda item: item.stem.casefold()):
        try:
            root = ET.parse(path).getroot()
        except (ET.ParseError, OSError):
            continue
        elements = {element.tag.rsplit("}", 1)[-1].casefold(): element
                    for element in root.iter()}
        if "template" not in elements or not (
            "inputgenerator" in elements or "taskinputgenerator" in elements
        ):
            continue
        name = path.stem
        if name not in BUILT_IN:
            result.append(name)
    return result
