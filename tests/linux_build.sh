#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -f "$work/calls"; rmdir "$work"' EXIT
export calls="$work/calls"

# Exercise the real entry points without configuring a project or downloading ports.
cmake() {
    printf '%s\n' "$*" >> "$calls"
    if [[ $1 == --build ]]; then
        return "$build_status"
    fi
    return "$configure_status"
}
export -f cmake
cd "$work"
for suffix in '' '-console'; do
    script="$root/script/build-linux$suffix.sh"
    for scenario in '42 0 42 1' '0 43 43 2' '0 0 0 2'; do
        read -r configure_status build_status expected count <<< "$scenario"
        export configure_status build_status
        : > "$calls"
        status=0
        bash "$script" || status=$?
        if [[ $status != "$expected" || $(wc -l < "$calls") -ne $count ]]; then
            echo "$script: expected exit $expected and $count calls, got $status" >&2
            cat "$calls" >&2
            exit 1
        fi
    done
done
