#!/usr/bin/env bash
# Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
set -euo pipefail

# The hosted images also configure unrelated vendor feeds. Only use Ubuntu's
# own source file for the build tools, without changing the runner's settings.
sources=/etc/apt/sources.list.d/ubuntu.sources
if [[ ! -s "$sources" ]]; then
  sources=/etc/apt/sources.list
fi
options=(-o "Dir::Etc::SourceList=$sources" -o "Dir::Etc::SourceParts=-")
sudo apt-get "${options[@]}" update
sudo apt-get "${options[@]}" install -y -- "$@"
