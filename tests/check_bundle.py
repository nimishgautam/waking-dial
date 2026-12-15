"""Reject a bundle with a wrong platform list, identity or type."""
import json
import sys
import zipfile
from pathlib import Path

path, metadata_path = sys.argv[1:]
expected = json.loads(Path(metadata_path).read_text())["pebble"]
with zipfile.ZipFile(path) as pbw:
    archives = {name for name in pbw.namelist() if name.endswith("/manifest.json")}
    if archives != {"emery/manifest.json"} or "emery/pebble-app.bin" not in pbw.namelist():
        sys.exit(f"{path}: expected one native Emery binary, got {sorted(archives)}")
    info = json.loads(pbw.read("appinfo.json"))
    if info["uuid"].lower() != expected["uuid"] or info["watchapp"] != expected["watchapp"]:
        sys.exit(f"{path}: unexpected UUID or launcher type")
    if info["longName"] != expected["displayName"]:
        sys.exit(f"{path}: unexpected launcher name")
    if info.get("manifestVersion") != 2 or info.get("usesPermissions") != expected["usesPermissions"]:
        sys.exit(f"{path}: expected manifest v2 with the declared permissions")
    if sorted(info.get("capabilities", [])) != sorted(expected.get("capabilities", [])):
        sys.exit(f"{path}: unexpected capabilities")
    if info.get("messageKeys") != expected["messageKeys"]:
        sys.exit(f"{path}: unexpected AppMessage keys")
    if "pebble-js-app.js" not in pbw.namelist():
        sys.exit(f"{path}: missing the phone script")
    print(f"{info['longName']}: Emery binary {pbw.getinfo('emery/pebble-app.bin').file_size} B")
