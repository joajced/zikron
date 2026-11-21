#!/usr/bin/env bash
set -euo pipefail

# Extract target libraries locally instead of installing foreign-architecture packages.
sdk_root="${ZIKRON_ARM64_LIBCXX_ROOT:-$HOME/.local/share/zikron/arm64-libcxx19}"
mkdir -p "$sdk_root/packages"
for tool in clang-19 clang++-19 aarch64-linux-gnu-ld curl dpkg-deb apt-cache; do
  command -v "$tool" >/dev/null || { echo "Missing required tool: $tool" >&2; exit 1; }
done
if [[ ! -f /usr/aarch64-linux-gnu/lib/crt1.o ]]; then
  echo "Install the ARM64 C runtime in WSL: sudo apt install libc6-dev-arm64-cross libgcc-13-dev-arm64-cross binutils-aarch64-linux-gnu" >&2
  exit 1
fi

for package in libc++-19-dev libc++abi-19-dev libc++1-19 libc++abi1-19 libunwind-19-dev libunwind-19; do
  # Ubuntu publishes both architectures from the same source-package version.
  filename="$(apt-cache show "$package" | awk '/^Filename: / { print $2; exit }')"
  [[ -n "$filename" ]] || { echo "No Ubuntu package metadata for $package; run sudo apt update." >&2; exit 1; }
  filename="${filename/_amd64.deb/_arm64.deb}"
  archive="$sdk_root/packages/${filename##*/}"
  if [[ ! -f "$archive" ]]; then
    curl --fail --location --retry 3 "https://ports.ubuntu.com/ubuntu-ports/$filename" -o "$archive.part"
    mv "$archive.part" "$archive"
  fi
  [[ "$(dpkg-deb -f "$archive" Architecture)" == arm64 ]] || { echo "Unexpected package architecture: $archive" >&2; exit 1; }
  dpkg-deb -x "$archive" "$sdk_root"
done
echo "ARM64 libc++ is ready at $sdk_root"
echo "Configure with: cmake --preset raspi4-arm64-release"
