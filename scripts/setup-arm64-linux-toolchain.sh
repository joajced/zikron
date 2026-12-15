#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export ZIKRON_ARM64_SYSROOT="${ZIKRON_ARM64_SYSROOT:-$repo_root/build/arm64-linux-sdk/sysroot}"

for tool in python3 ar tar clang clang++ clang-scan-deps ld.lld llvm-ar llvm-ranlib llvm-nm llvm-strip; do
  command -v "$tool" >/dev/null || { echo "Missing required tool: $tool" >&2; exit 1; }
done

python3 - <<'PY'
import concurrent.futures
import hashlib
import lzma
import os
from pathlib import Path
import subprocess
import tempfile
import urllib.request

# Use the Ubuntu 24.04 ARM64 target libraries for a glibc 2.39 baseline.
mirror = "https://ports.ubuntu.com/ubuntu-ports"
root = Path(os.environ["ZIKRON_ARM64_SYSROOT"]).resolve()
stamp = root / ".zikron-noble-arm64"
if stamp.is_file():
    print(f"ARM64 sysroot is ready at {root}")
    raise SystemExit(0)
if root.exists():
    raise SystemExit(f"Sysroot already exists at {root}. Set ZIKRON_ARM64_SYSROOT to a new directory.")

packages = {
    "main": {"libc6", "libc6-dev", "linux-libc-dev", "libgcc-13-dev", "libgcc-s1", "libatomic1"},
    "universe": {"libc++-19-dev", "libc++abi-19-dev", "libunwind-19-dev"},
}

def fetch(path):
    with urllib.request.urlopen(f"{mirror}/{path}", timeout=90) as response:
        return response.read()

def find_packages(component, required):
    found = {}
    for suite in ("noble-updates", "noble"):
        index = f"dists/{suite}/{component}/binary-arm64/Packages.xz"
        for record in lzma.decompress(fetch(index)).decode().split("\n\n"):
            lines = record.splitlines()
            if not lines or not lines[0].startswith("Package: "):
                continue
            name = lines[0].removeprefix("Package: ")
            if name in required and name not in found:
                fields = dict(line.split(": ", 1) for line in lines if line.startswith(("Filename: ", "SHA256: ")))
                found[name] = (fields["Filename"], fields["SHA256"])
        if found.keys() == required:
            return found
    raise RuntimeError(f"Missing ARM64 packages: {', '.join(sorted(required - found.keys()))}")

root.parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix="setup-", dir=root.parent) as temp:
    temp = Path(temp)
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        records = {}
        for result in pool.map(lambda item: find_packages(*item), packages.items()):
            records.update(result)

        def download(record):
            name, (path, checksum) = record
            data = fetch(path)
            if hashlib.sha256(data).hexdigest() != checksum:
                raise RuntimeError(f"Checksum mismatch for {name}")
            archive = temp / Path(path).name
            archive.write_bytes(data)
            return archive

        archives = list(pool.map(download, sorted(records.items())))

    sysroot = temp / "sysroot"
    (sysroot / "usr/lib").mkdir(parents=True)
    (sysroot / "lib").symlink_to("usr/lib")
    for archive in archives:
        members = subprocess.check_output(["ar", "t", archive], text=True).splitlines()
        data = next(member for member in members if member.startswith("data.tar"))
        payload = temp / data
        with payload.open("wb") as stream:
            subprocess.run(["ar", "p", archive, data], stdout=stream, check=True)
        subprocess.run(["tar", "-xf", payload, "-C", sysroot, "--no-same-owner"], check=True)

    (sysroot / stamp.name).touch()
    sysroot.rename(root)
print(f"ARM64 sysroot is ready at {root}")
PY
echo "Configure with: cmake --preset arm64-linux-release"
