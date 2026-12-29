#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
fixture=$(mktemp -d)
trap 'rm -rf "$fixture"' EXIT

# Simulate pkg-config and a configure step without changing host packages.
cat > "$fixture/pkg-config" <<'STUB'
#!/usr/bin/env bash
[[ "$*" == '--exists libmosquitto' ]] || exit 2
exit "$ZOEY_TEST_PKG_STATUS"
STUB
cat > "$fixture/cmake" <<'STUB'
#!/usr/bin/env bash
printf 'configure reached\n'
exit 73
STUB
chmod +x "$fixture/pkg-config" "$fixture/cmake"

set +e
missing=$(PATH="$fixture:$PATH" ZOEY_TEST_PKG_STATUS=1 bash "$repo/demo.sh" 2>&1)
missing_status=$?
present=$(PATH="$fixture:$PATH" ZOEY_TEST_PKG_STATUS=0 bash "$repo/demo.sh" 2>&1)
present_status=$?
set -e

[[ $missing_status == 1 && "$missing" == *'sudo apt install'* && "$missing" == *'libmosquitto-dev'* && "$missing" != *'configure reached'* ]] || {
    printf 'Expected missing dependency diagnostic before CMake, got %s: %s\n' "$missing_status" "$missing" >&2
    exit 1
}
[[ $present_status == 73 && "$present" == *'configure reached'* ]] || {
    printf 'Expected available dependency to reach CMake, got %s: %s\n' "$present_status" "$present" >&2
    exit 1
}
