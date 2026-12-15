#!/bin/sh
# Remove X4 Online for Linux (Proton): exactly what install.sh recorded in <data>/installed.txt (the command's link,
# the menu entry, the Steam library entry), then X4 Online's own folder: its versions, the run script, the game views
# it made for X4 (lanes/: links only; the Steam copy of X4 is never touched). Its logs folder stays unless --purge.
#
#   uninstall.sh [--data DIR] [--purge]
#
# X4's own profiles in its Proton prefix (Documents/Egosoft/X4) are not touched: X4 Online's multiplayer profiles stay
# there, as on Windows.
set -eu

here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
data=''
purge=0

say() { printf '%s\n' "$*"; }
fail() { code=$1; shift; printf 'X4 Online: %s\n' "$*" >&2; exit "$code"; }

while [ $# -gt 0 ]; do
  case $1 in
    --data) [ $# -ge 2 ] || fail 64 '--data needs a folder'; data=$2; shift ;;
    --data=*) data=${1#--data=} ;;
    --purge) purge=1 ;;
    -h|--help) sed -n '2,10p' "$here/uninstall.sh" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) fail 64 "unknown option: $1" ;;
  esac
  shift
done
if [ -z "$data" ]; then
  if [ -f "$here/installed.txt" ]; then data=$here; else data=${XDG_DATA_HOME:-$HOME/.local/share}/x4-online; fi
fi
[ -f "$data/installed.txt" ] || fail 1 "no X4 Online installation in $data (no installed.txt)."
data=$(CDPATH='' cd -- "$data" && pwd)

# never under a running X4 Online: its X4 runs from a view in lanes/
for cmdline in /proc/[0-9]*/cmdline; do
  if tr '\0' ' ' < "$cmdline" 2>/dev/null | grep -qF -- "$data/lanes/"; then
    fail 3 'X4 Online'\''s X4 is running: quit it first, then run this again.'
  fi
done

PYTHON=${X4ONLINE_PYTHON:-python3}
kit="$data/current/kit"
py() { PYTHONPATH="$kit/repo/src" PYTHONDONTWRITEBYTECODE=1 X4ONLINE_PLATFORM='' "$PYTHON" "$@"; }

# the Steam entry first: it needs Steam closed, and nothing is removed until it is out
if grep -q '^steam-entry ' "$data/installed.txt"; then
  program=$(sed -n 's/^steam-entry //p' "$data/installed.txt" | head -n 1)
  py -m lockstep.launcher.linuxplat steam-entry remove "$program" ||
    fail 5 'the Steam library entry "X4 Online" could not be removed (see above): close Steam, then run this again.'
fi

while IFS= read -r line; do
  kind=${line%% *}
  path=${line#* }
  case $kind in
    link)   # ours only: the link to this install's command
      if [ -L "$path" ] && [ "$(readlink "$path")" = "$data/x4-online" ]; then rm -f "$path"; say "removed $path"; fi ;;
    desktop)
      if [ -f "$path" ] && grep -qxF "X-X4Online-Data=$data" "$path"; then rm -f "$path"; say "removed $path"; fi ;;
  esac
done < "$data/installed.txt"

# X4 Online's folder: the versions, the views (rm never follows the links in them), the scripts, the record
for entry in "$data"/*; do
  if [ -d "$entry" ] && [ ! -L "$entry" ] && [ -f "$entry/kit/release.json" ]; then
    rm -rf "$entry"
  fi
done
rm -rf "$data/lanes" "$data/.installing-"*
rm -f "$data/current" "$data/x4-online" "$data/installed.txt" "$data/uninstall.sh"
if [ "$purge" -eq 1 ]; then
  rm -rf "$data"
  say "X4 Online is removed (with its logs)."
else
  rmdir "$data" 2>/dev/null || say "X4 Online is removed; its logs stay in $data (remove that folder when you no longer need them)."
  [ -d "$data" ] || say 'X4 Online is removed.'
fi
