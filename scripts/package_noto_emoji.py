from __future__ import annotations

import argparse
import gzip
import json
import re
import tarfile
from pathlib import Path

NOTO_VERSION = "2.051"
UNICODE_VERSION = "17.0"
ROOT = f"noto-emoji-{NOTO_VERSION}/"
ASSET_DIR = Path(__file__).resolve().parents[1] / "frontend/src/assets/noto-emoji"


def asset_key(codepoints: list[int]) -> str:
    return "_".join(f"{cp:04x}" for cp in codepoints if cp != 0xFE0F)


def package_emoji(archive_path: Path, sequences_path: Path, unicode_license: Path, apache_license: Path) -> None:
    sequences = sequences_path.read_text(encoding="utf-8")
    if f"# Version: {UNICODE_VERSION}\n" not in sequences:
        raise ValueError("Unexpected Unicode emoji data version")

    with tarfile.open(archive_path) as archive:
        assets = {}
        for member in archive.getmembers():
            if not member.name.startswith((ROOT + "svg/", ROOT + "third_party/region-flags/waved-svg/")):
                continue
            match = re.fullmatch(r"emoji_u([0-9a-f_]+)\.svg", Path(member.name).name)
            if match:
                assets[match[1]] = member

        aliases = {}
        for line in archive.extractfile(ROOT + "emoji_aliases.txt").read().decode().splitlines():
            value = line.split("#", 1)[0].strip()
            if value:
                source, target = value.split(";")
                aliases[source] = target

        manifest = {}
        for line in sequences.splitlines():
            value = line.split("#", 1)[0].strip()
            if not value:
                continue
            points, status = (part.strip() for part in value.split(";"))
            if status not in {"fully-qualified", "minimally-qualified", "unqualified"}:
                continue
            codepoints = [int(cp, 16) for cp in points.split()]
            if len(codepoints) > 10:
                continue
            key = asset_key(codepoints)
            key = aliases.get(key, key)
            if key in assets:
                manifest["".join(chr(cp) for cp in codepoints)] = key + ".svg"

        artwork = {}
        for filename in sorted(set(manifest.values())):
            artwork[filename] = archive.extractfile(assets[filename.removesuffix(".svg")]).read().decode("utf-8")

        ASSET_DIR.mkdir(parents=True, exist_ok=True)
        (ASSET_DIR / "manifest.json").write_text(
            json.dumps(manifest, ensure_ascii=False, sort_keys=True, separators=(",", ":")) + "\n",
            encoding="utf-8",
        )
        (ASSET_DIR / "artwork.json.gz").write_bytes(
            gzip.compress(json.dumps(artwork, ensure_ascii=False, separators=(",", ":")).encode(), mtime=0)
        )
        (ASSET_DIR / "LICENSE-NOTO.txt").write_bytes(archive.extractfile(ROOT + "svg/LICENSE").read())
        (ASSET_DIR / "LICENSE-FLAGS.txt").write_bytes(archive.extractfile(ROOT + "third_party/region-flags/LICENSE").read())
        (ASSET_DIR / "LICENSE-APACHE.txt").write_bytes(apache_license.read_bytes())
        (ASSET_DIR / "LICENSE-UNICODE.txt").write_bytes(unicode_license.read_bytes())

        print(f"Packaged {len(artwork)} official SVGs for {len(manifest)} accepted emoji sequences")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Package Noto Emoji 2.051 and Unicode 17.0 data")
    parser.add_argument("archive", type=Path)
    parser.add_argument("sequences", type=Path)
    parser.add_argument("unicode_license", type=Path)
    parser.add_argument("apache_license", type=Path)
    args = parser.parse_args()
    package_emoji(args.archive, args.sequences, args.unicode_license, args.apache_license)
