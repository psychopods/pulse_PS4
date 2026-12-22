#!/usr/bin/env python3

import sys
import xml.etree.ElementTree as ET
from pathlib import Path, PurePosixPath


def ensure_directory(parent: ET.Element, name: str) -> ET.Element:
    for child in parent.findall("dir"):
        if child.get("targ_name") == name:
            return child
    return ET.SubElement(parent, "dir", targ_name=name)


def main() -> None:
    gp4_path = Path(sys.argv[1])
    project_root = Path.cwd()
    asset_root = (project_root / sys.argv[2]).resolve()
    tree = ET.parse(gp4_path)
    files = tree.getroot().find("files")
    rootdir = tree.getroot().find("rootdir")
    if files is None or rootdir is None:
        raise ValueError(f"{gp4_path} is missing the GP4 files or rootdir element")

    existing_files = {entry.get("targ_path") for entry in files.findall("file")}
    for asset in sorted(asset_root.rglob("*")):
        if not asset.is_file() or asset.name == ".gitkeep":
            continue

        relative_path = asset.relative_to(project_root).as_posix()
        if relative_path not in existing_files:
            ET.SubElement(
                files,
                "file",
                targ_path=relative_path,
                orig_path=relative_path,
            )
            existing_files.add(relative_path)

        parent = rootdir
        for directory in PurePosixPath(relative_path).parent.parts:
            parent = ensure_directory(parent, directory)

    ET.indent(tree, space="\t")
    tree.write(gp4_path, encoding="utf-8", xml_declaration=True)


if __name__ == "__main__":
    main()
