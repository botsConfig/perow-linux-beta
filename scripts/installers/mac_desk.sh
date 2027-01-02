#!/usr/bin/env bash
# Installs a built macOS .pkg and drives the browser on the machine's desktop: keys and pointer go in, pictures come out.
# Usage: mac_desk.sh <new.pkg> <out-dir> <scenario.steps> [...]
#        mac_desk.sh <new.pkg> <out-dir> <url or ""> [config.ini line ...] -- <step> [...]
# A scenario file holds one thing per line: "url <address>", "config <key=value>", or a step; "#" starts a comment line.
# Every scenario starts with an empty profile, its window at 0,25 with 1024x690 points.
# Steps (points of the screen): sleep:S  shot:NAME  key:cmd+shift+t  type:TEXT  click:X,Y  rclick:X,Y  mclick:X,Y
#   dblclick:X,Y  altclick:X,Y  cmdclick:X,Y  shiftclick:X,Y  move:X,Y  drag:X1,Y1:X2,Y2  scroll:X,Y,N (N>0 down)
#   lang:de (quit, set the language, start again)   restart (quit, start again without an address)
# The test pages (mac_desk/pages.py) are served at http://127.0.0.1:8765/.
# Exit 1: input is not allowed, a step failed, the browser was gone at a scenario's end, or there is a crash report.
set -u
[ $# -ge 3 ] || { echo "usage: $0 <new.pkg> <out-dir> <scenario.steps> [...]"; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"
PKG="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
mkdir -p "$2"; OUT="$(cd "$2" && pwd)"; shift 2
WORK="$(mktemp -d)"; WEB="$WORK/web"; mkdir -p "$WEB"
APP="/Applications/PEROW.app"; BIN="$APP/Contents/MacOS"
DATA="$HOME/Library/Application Support/perow"
INPUT="$WORK/desk_input"
SERVER=""; FAILED=0

say() { echo "$*" | tee -a "$OUT/summary.txt"; }
fail() { say "FAIL  $*"; FAILED=$((FAILED+1)); }
alive() { pgrep -x perow >/dev/null; }
wait_gone() { local i; for i in $(seq 1 20); do alive || return 0; sleep 0.5; done; return 1; }
stop_all() {
  pkill -x perow-launcher; pkill -x perow
  wait_gone || { pkill -9 -x perow; sleep 1; }
}
cleanup() { stop_all; [ -n "$SERVER" ] && kill "$SERVER" 2>/dev/null; }
trap cleanup EXIT

# The second form: one scenario from the command line.
adhoc=0
for a in "$@"; do [ "$a" = -- ] && adhoc=1; done
if [ $adhoc = 1 ]; then
  file="$WORK/adhoc.steps"; : > "$file"
  [ -n "$1" ] && echo "url $1" >> "$file"
  shift
  while [ "$1" != -- ]; do echo "config $1" >> "$file"; shift; done
  shift
  for a in "$@"; do printf '%s\n' "$a" >> "$file"; done
  set -- "$file"
fi

sudo installer -pkg "$PKG" -target / || { fail "the package did not install"; exit 1; }
clang -O1 -Wall -o "$INPUT" "$HERE/mac_desk/input.c" -framework ApplicationServices || { fail "the input helper did not build"; exit 1; }
python3 -I "$HERE/mac_desk/pages.py" "$WEB" || { fail "the test pages were not written"; exit 1; }
python3 -I -u -m http.server 8765 --bind 127.0.0.1 --directory "$WEB" > "$OUT/server.log" 2>&1 &
SERVER=$!
sw_vers
TRUSTED=1
"$INPUT" trusted > "$OUT/accessibility.txt" || TRUSTED=0
say "$(cat "$OUT/accessibility.txt")"
[ $TRUSTED = 1 ] || fail "input is not allowed here: only the pictures of each start are taken, input steps are skipped"

# send <command> [args]: one input event; nothing is sent without the right to send it.
send() {
  [ $TRUSTED = 1 ] || return 0
  "$INPUT" "$@" || fail "$SCENARIO: input $*"
  sleep 0.7
}

shot() {
  SHOTS=$((SHOTS+1))
  screencapture -x "$DIR/$(printf '%02d' $SHOTS)-$1.png" || fail "$SCENARIO: no picture $1"
}

# start_app [address]
start_app() {
  local i
  if [ -n "${1:-}" ]; then "$BIN/perow" "$1" >> "$DIR/browser.log" 2>&1 &
  else "$BIN/perow" >> "$DIR/browser.log" 2>&1 & fi
  for i in $(seq 1 30); do alive && break; sleep 1; done
  sleep 10
  if ! alive; then fail "$SCENARIO: the browser did not stay up"; return; fi
  [ $TRUSTED = 1 ] && "$INPUT" window "$(pgrep -x perow | head -n 1)" 0 25 1024 690 >> "$DIR/browser.log" 2>&1
  sleep 2
}

# Quit as a person does, so the session and the settings are written. A question about open tabs is answered with Return.
quit_app() {
  send key cmd+q
  wait_gone && return
  send key ret
  wait_gone && return
  say "note: $SCENARIO: the browser did not quit by itself"
  stop_all
}

set_config() {  # <key> <value>
  touch "$DATA/config.ini"
  grep -v "^$1=" "$DATA/config.ini" > "$WORK/config.tmp"
  echo "$1=$2" >> "$WORK/config.tmp"
  cp "$WORK/config.tmp" "$DATA/config.ini"
}

run_step() {
  local name="${1%%:*}" arg="" a b
  case "$1" in *:*) arg="${1#*:}" ;; esac
  case "$name" in
    sleep) sleep "$arg" ;;
    shot) shot "$arg" ;;
    key|type) send "$name" "$arg" ;;
    click|rclick|mclick|dblclick|altclick|cmdclick|shiftclick|move) send "$name" "${arg%,*}" "${arg#*,}" ;;
    drag) a="${arg%%:*}"; b="${arg#*:}"; send drag "${a%,*}" "${a#*,}" "${b%,*}" "${b#*,}" ;;
    scroll) a="${arg%,*}"; send scroll "${a%,*}" "${a#*,}" "${arg##*,}" ;;
    lang) quit_app; set_config ui_language "$arg"; start_app "$URL" ;;
    restart) quit_app; start_app "" ;;
    *) fail "$SCENARIO: unknown step $1" ;;
  esac
}

run_scenario() {
  SCENARIO="$(basename "$1" .steps)"; DIR="$OUT/$SCENARIO"; SHOTS=0; mkdir -p "$DIR"
  echo "== $SCENARIO"
  local line marker="$WORK/marker" reports
  stop_all
  rm -rf "$DATA"; mkdir -p "$DATA"
  # No first-run chooser and no page that opens by itself.
  printf '%s\n' beta_reskins_prompted=1 ai_onboarded_version=1 ai_autoopen_shown=1 > "$DATA/config.ini"
  URL="perow://home/"
  while IFS= read -r line || [ -n "$line" ]; do
    case "$line" in
      "url "*) URL="${line#url }" ;;
      "config "*) line="${line#config }"; set_config "${line%%=*}" "${line#*=}" ;;
    esac
  done < "$1"
  touch "$marker"; sleep 1
  start_app "$URL"
  while IFS= read -r line <&3 || [ -n "$line" ]; do
    case "$line" in ""|"#"*|"url "*|"config "*) continue ;; esac
    if ! alive; then say "note: $SCENARIO: the browser was gone before step $line"; break; fi
    run_step "$line"
  done 3< "$1"
  sleep 2
  shot end
  if alive; then say "ok    $SCENARIO: the browser is running at the end"
  else fail "$SCENARIO: the browser is GONE at the end"; sleep 10; fi  # a crash report takes a moment
  reports="$(find "$HOME/Library/Logs/DiagnosticReports" /Library/Logs/DiagnosticReports -type f -newer "$marker" \
               \( -iname '*perow*' -o -name 'com.apple.WebKit*' \) 2>/dev/null)"
  if [ -n "$reports" ]; then
    mkdir -p "$DIR/crash"
    echo "$reports" | while IFS= read -r line; do cp "$line" "$DIR/crash/"; done
    fail "$SCENARIO: crash report: $(ls "$DIR/crash" | tr '\n' ' ')"
  fi
  stop_all
}

for scenario in "$@"; do
  [ -f "$scenario" ] || { fail "no such scenario file: $scenario"; continue; }
  run_scenario "$scenario"
done

if [ $FAILED = 0 ]; then say "all scenarios ran"; else say "$FAILED failure(s)"; exit 1; fi
