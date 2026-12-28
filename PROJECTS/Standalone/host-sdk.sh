#!/usr/bin/env bash
# Use the same MIT-licensed interfaces as Windows, separate from the DAW plug-in SDK.
set -euo pipefail
interfaces=31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c
dir="${1:?Expected SDK root}/pluginterfaces"
git init -q "$dir"
git -C "$dir" fetch --depth 1 https://github.com/steinbergmedia/vst3_pluginterfaces.git "$interfaces"
git -C "$dir" checkout --detach FETCH_HEAD
test "$(git -C "$dir" rev-parse HEAD)" = "$interfaces"
test -s "$dir/LICENSE.txt"
