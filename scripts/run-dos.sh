#!/bin/bash
# Runs a DOS program headless with the built mididos (scripts/build-linux.sh) in Docker, as the R36S's machine: for testing a
# program on this computer against the same emulator the handheld runs. It says nothing about speed or sound on a real R36S.
#
#   scripts/run-dos.sh [-t SECONDS] [-c SETTINGS.conf] [-p PADSCRIPT] [-s FOLDER] PROGRAM_FOLDER PROGRAM [ARGUMENTS...]
#
#   -t  give up after this long (default 300)
#   -c  DOSBox settings that replace those of config/r36s.conf
#   -p  scripted pad presses (tests/pad-scripts.py makes examples)
#   -s  where the script's screenshots go
#
# PROGRAM_FOLDER is C:, and what the program writes stays there: read its report or log from it afterwards. The program is told it
# runs on an R36S. Both folders must be ones Docker can see (with Colima: under your home folder).
# Ends with 0 when the program has finished, 124 when the time ran out, 2 when it could not be started. DOS gives no way to pass
# on the program's own exit code.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
usage() { echo "usage: $0 [-t SECONDS] [-c SETTINGS.conf] [-p PADSCRIPT] [-s FOLDER] PROGRAM_FOLDER PROGRAM [ARGUMENTS...]" >&2; exit 2; }
die() { echo "run-dos: $*" >&2; exit 2; }

seconds=300 settings= pad= shots=
while getopts t:c:p:s: o; do
  case $o in t) seconds=$OPTARG ;; c) settings=$OPTARG ;; p) pad=$OPTARG ;; s) shots=$OPTARG ;; *) usage ;; esac
done
shift $((OPTIND - 1))
[ $# -ge 2 ] || usage
case $seconds in ''|*[!0-9]*) die "-t takes a number of seconds" ;; esac
[ -d "$1" ] || die "no such folder: $1"
folder=$(cd "$1" && pwd); shift
program=$1; shift

# a program that is not there would only be a "bad command" inside DOS, and then a clean end
found=
for f in "$folder"/*; do
  have=$(basename "$f" | tr '[:upper:]' '[:lower:]')
  want=$(printf '%s' "$program" | tr '[:upper:]' '[:lower:]')
  case $have in "$want"|"$want".com|"$want".exe|"$want".bat) [ -f "$f" ] && found=$have ;; esac
done
[ -n "$found" ] || die "$program is not in $folder"
[ -z "$settings" ] || [ -f "$settings" ] || die "no such file: $settings"
[ -z "$pad" ] || [ -f "$pad" ] || die "no such file: $pad"
[ -x "$REPO/build/linux/mididos" ] || die "build first: scripts/build-linux.sh"

mkdir -p "$REPO/build"
work=$(mktemp -d "$REPO/build/run.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir "$work/y"
# DELAY.COM waits a second: the core runs a program twice if it ends before the first video frame
printf '\264\206\271\017\000\272\100\102\315\025\315\040' > "$work/y/DELAY.COM"
printf 'GameConsole R36S\n' > "$work/model"
call=
case $found in *.bat) call="call " ;; esac
{
  cat "$REPO/config/r36s.conf"
  if [ -n "$settings" ]; then echo; cat "$settings"; fi
  # the unit has a pad, which a container does not
  printf '\n[autoexec]\n@echo off\n@set AH_INPUT=pad,mouse,keyboard\nmount y "/w/y"\ny:\\delay.com\nmount c "/c"\nc:\n%s\nexit\n' "$call$program${*:+ $*}"
} > "$work/run.conf"

args=(--rm --init --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$work":/w -v "$folder":/c
  -e SDL_VIDEODRIVER=dummy -e SDL_AUDIODRIVER=dummy -e MIDIDOS_MODEL_FILE=/w/model)
if [ -n "$pad" ]; then cp "$pad" "$work/pad.txt"; args+=(-e MIDIDOS_PAD_SCRIPT=/w/pad.txt); fi
if [ -n "$shots" ]; then mkdir -p "$shots"; args+=(-v "$(cd "$shots" && pwd)":/shots -e MIDIDOS_SHOT_DIR=/shots); fi

rc=0
docker run "${args[@]}" mididos-build timeout "$seconds" /md/mididos --core /md/dosbox_pure_libretro.so /w/run.conf || rc=$?
[ $rc != 124 ] || echo "run-dos: still running after $seconds seconds, stopped" >&2
exit $rc
