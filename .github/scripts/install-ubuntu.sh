#!/usr/bin/env bash
# Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
set -euo pipefail

# The hosted images can provide Ninja outside APT. Avoid upgrading an
# already usable compiler and its runtime just to run a header-only test.
missing=()
for package in "$@"; do
  case "$package" in
    ninja-build) tool=ninja ;;
    clang-[0-9]*) tool="clang++-${package#clang-}" ;;
    g++-[0-9]*|gcovr) tool="$package" ;;
    *)
      if [[ $(dpkg-query -W -f='${db:Status-Status}' "$package" 2>/dev/null) != installed ]]; then
        missing+=("$package")
      fi
      continue
      ;;
  esac
  if ! command -v "$tool" >/dev/null; then
    missing+=("$package")
  fi
done
if (( ${#missing[@]} == 0 )); then
  echo "All requested build tools are available."
  exit 0
fi

# The hosted images also configure unrelated vendor feeds. Only use Ubuntu's
# own source file for the build tools, without changing the runner's settings.
sources=/etc/apt/sources.list.d/ubuntu.sources
if [[ ! -s "$sources" ]]; then
  sources=/etc/apt/sources.list
fi
options=(-o "Dir::Etc::SourceList=$sources" -o "Dir::Etc::SourceParts=-")
sudo apt-get "${options[@]}" update
sudo apt-get "${options[@]}" install -y -- "${missing[@]}"
