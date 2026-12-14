"""Build changed Cardputer applications and produce a catalog of release URLs."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

out = Path("dist")
out.mkdir(exist_ok=True)
before = os.getenv("BEFORE", "")
repo = os.getenv("GITHUB_REPOSITORY", "ziarkomarcin/PocketOps-Apps")
apps = sorted(Path("apps").glob("*/app.json"))
changed = None
if re.fullmatch("[0-9a-f]{40}", before) and int(before, 16):
    diff = subprocess.run(["git", "diff", "--name-only", before, "HEAD"], capture_output=True, text=True)
    paths = diff.stdout.splitlines()
    if diff.returncode == 0 and paths and all(p.startswith("apps/") and not p.startswith("apps/common/") for p in paths):
        changed = {p.split("/")[1] for p in paths}

catalog = []
for manifest in apps:
    folder = manifest.parent
    slug = folder.name
    data = json.loads(manifest.read_text())
    version = data["version"]
    if not re.fullmatch(r"[a-z][a-z0-9-]*", slug) or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError(f"Invalid app ID or version in {manifest}")
    tag = f"{slug}-v{version}"
    filename = tag + ".bin"
    url = f"https://github.com/{repo}/releases/download/{tag}/{filename}"
    catalog.append(dict(id=slug, name=data["name"], version=version, url=url))
    if changed is not None and slug not in changed:
        continue
    subprocess.run(["pio", "run", "-d", str(folder), "-e", "adv"], check=True)
    dest = out / filename
    shutil.copyfile(folder / ".pio/build/adv/firmware.bin", dest)
    binary = dest.read_bytes()
    if len(binary) < 24 or binary[0] != 0xE9 or binary[12:14] != b"\x09\x00":
        raise ValueError("Expected ESP32-S3 application image")
    digest = hashlib.sha256(binary).hexdigest()
    print(filename, len(binary), digest, flush=True)
    (out / (filename + ".sha256")).write_text(f"{digest}  {filename}\n")
(out / "catalog.json").write_text(json.dumps(catalog, indent=2) + "\n")
