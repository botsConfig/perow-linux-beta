#!/usr/bin/env bash
# Measures how heavy a built PEROW is, inside a container with a headless desktop (throwaway profile, no network).
# Usage: PEROW_TOOLS=<folder with pointer.py> measure_quiet.sh <folder with ./perow> <mode> [args]
# Modes (one JSON line each):
#   rest [--hidden] [--page FILE]
#   memory [N...]                      (default 1 8 30)
#   tabs [N]                           (default 20)
#   scroll
#   draw [--hz 60|240] [--page FILE] [--hidden]
#   end
# --hz N sets the refresh rate of the headless screen in every mode.
# Env: IMAGE (default perow-dev), TIMEOUT (seconds, default 900), W, H (default 1280x800)
set -euo pipefail
usage() { sed -n '3,12p' "$0" >&2; exit 2; }
[[ $# -ge 2 ]] || usage
[[ -n ${PEROW_TOOLS:-} ]] || { echo "set PEROW_TOOLS to the folder that holds pointer.py" >&2; exit 2; }
app=$(realpath "$1"); tools=$(realpath "$PEROW_TOOLS"); here=$(dirname "$(realpath "$0")"); shift
[[ -x $app/perow ]] || { echo "no program ./perow in $app" >&2; exit 2; }
[[ -f $tools/pointer.py ]] || { echo "no pointer.py in PEROW_TOOLS" >&2; exit 2; }
mounts=(-v "$app:/app:ro" -v "$tools/pointer.py:/tools/pointer.py:ro" -v "$here/measure_quiet.py:/measure/measure_quiet.py:ro")
args=()
while [[ $# -gt 0 ]]; do
  if [[ $1 == --page ]]; then
    [[ $# -ge 2 && -f $2 ]] || { echo "--page needs a file" >&2; exit 2; }
    mounts+=(-v "$(realpath "$2"):/given/page.html:ro"); args+=(--page /given/page.html); shift 2
  else args+=("$1"); shift; fi
done
# measurements take the same run slots as other test runs, where the tools folder has them
if [[ -d $tools/locks ]]; then
  while :; do
    for n in 1 2 3; do exec 9>"$tools/locks/drive$n"; flock -n 9 && break 2; done
    sleep 1
  done
fi
exec podman run --rm --network=none --userns=keep-id --security-opt label=disable --security-opt seccomp=unconfined --init --shm-size=1g \
  "${mounts[@]}" -w /app -e HOME=/tmp/home -e W="${W:-1280}" -e H="${H:-800}" \
  "${IMAGE:-perow-dev}" timeout "${TIMEOUT:-900}" dbus-run-session python3 -I /measure/measure_quiet.py "${args[@]}"
