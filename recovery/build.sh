#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
profile=desktop
snapshot=
clean=0
out=
usage() {
    echo 'Usage: bash recovery/build.sh --output DIR [--profile core|desktop] [--snapshot YYYYMMDDTHHMMSSZ] [--clean]'
}
while [[ $# -gt 0 ]]; do
    case "$1" in
        --profile) profile=${2:?Missing profile}; shift 2 ;;
        --snapshot) snapshot=${2:?Missing snapshot timestamp}; shift 2 ;;
        --output) out=${2:?Missing output directory}; shift 2 ;;
        --clean) clean=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
done
if [[ -z "$out" || ! "$profile" =~ ^(core|desktop)$ ]]; then usage >&2; exit 2; fi
if [[ -n "$snapshot" && ! "$snapshot" =~ ^[0-9]{8}T[0-9]{6}Z$ ]]; then
    echo 'Invalid Debian Snapshot timestamp' >&2
    exit 2
fi
cd "$root"
if ! git diff --quiet HEAD -- recovery || [[ -n $(git ls-files --others --exclude-standard recovery) ]]; then
    echo 'Commit Recovery build inputs before using this entry point.' >&2
    exit 1
fi
commit=$(git rev-parse HEAD)
umask 077
mkdir -p "$out/runs"
out=$(cd "$out" && pwd)
if [[ "$out" == "$root" || "$out" == "$root/"* ]] && ! git check-ignore -q "$out"; then
    echo 'Use an ignored directory or an output directory outside the checkout.' >&2
    exit 1
fi
run=$(mktemp -d "$out/runs/$profile.XXXXXXXX")
echo "Build run: $run"
cache="$out/cache"
if [[ "$clean" == 1 ]]; then cache="$run/cache"; fi
mkdir -p "$cache"
lock="$cache/lock"
if ! mkdir "$lock"; then
    echo "Recovery build cache already in use: $cache" >&2
    exit 1
fi
trap 'rmdir "$lock"' EXIT
SECONDS=0
case "$(uname -s):$(uname -m)" in
    Darwin:arm64)
        bash recovery/build/build-hvf.sh "$run" "$cache" "$profile" "$snapshot" "$commit" 2>&1 | tee "$run/build.log"
        ;;
    Linux:aarch64)
        privilege=()
        if [[ $(id -u) != 0 ]]; then privilege=(sudo); fi
        "${privilege[@]}" bash recovery/build/build-linux.sh "$run" "$cache/linux-$profile-${snapshot:-rolling}" "$profile" "$snapshot" "$commit" \
            2>&1 | tee "$run/build.log"
        ;;
    *) echo 'Use Apple Silicon macOS or a native Debian ARM64 Linux environment.' >&2; exit 1 ;;
esac
printf 'total_seconds=%s\n' "$SECONDS" | tee "$run/elapsed.txt"
