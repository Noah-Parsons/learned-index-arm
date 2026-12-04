#!/bin/bash
# Run the matrix for one machine. Usage: scripts/run.sh [label] [quick]
# Environment (for emulation only): RUNNER, e.g. RUNNER=qemu-arm.
# Writes results/<label>/matrix.txt, ubsan.txt and machine.txt. Resumable: cells already in
# matrix.txt or ubsan.txt are skipped, so the run can be stopped and restarted.
set -uo pipefail
cd "$(dirname "$0")/.."
label=${1:-$(hostname)}; quick=${2:-}
RUNNER=${RUNNER:-}
bin=bin/$label; res=results/$label; mkdir -p "$res"
{ echo "label: $label"; echo "date: $(date -u +%FT%TZ)"; uname -a; grep -m1 -E 'model name|Model' /proc/cpuinfo || true
  ${CXX:-g++} --version | head -1; free -m | sed -n 2p; cat "$bin/builds.txt"; } > "$res/machine.txt" 2>/dev/null
SIZES="300000 1048576"; [ -n "$quick" ] && SIZES="100000"
DATASETS="uniform clustered dense skewed narrow"
cell() {  # file variant lib kt ds n
  local f=$1 v=$2 lib=$3 kt=$4 ds=$5 n=$6 key="$2 $4 $5 $6"
  grep -q "^$key |" "$f" 2>/dev/null && return
  [ -x "$bin/$v" ] || { echo "$key | not built" >> "$f"; return; }
  local o rc
  o=$(timeout 3600 $RUNNER "$bin/$v" "$lib" "$kt" "$ds" "$n" 2>"$res/stderr.tmp"); rc=$?
  if [ "$f" = "$res/ubsan.txt" ]; then
    local ub; ub=$(grep 'runtime error' "$res/stderr.tmp" | sed -E 's%^.*/(include|src/core)/%%' | sort -u | tr '\n' ';')
    local body; body=$(echo "$o" | tail -1 | sed 's/search_ns=[0-9.]*//')
    [ $rc -ge 128 ] && body="CRASHED (signal $((rc - 128)))"
    echo "$key | rc=$rc | $body | ubsan: ${ub:-none}" >> "$f"
  else
    [ $rc -ge 128 ] && o="CRASHED (signal $((rc - 128))): $(tail -c 200 "$res/stderr.tmp" | tr '\n' ' ')"
    echo "$key | rc=$rc | $(echo "$o" | tail -1)" >> "$f"
  fi
  echo "$(date +%T) $key -> $(tail -1 "$f" | cut -d'|' -f3 | cut -c1-80)"
}
for v in rs rs-fixed cht cht-fixed pgm pgm-i128 pgm-fixed alex alex-shim; do
  lib=${v%%-*}
  for kt in u32 u64; do for ds in $DATASETS; do for n in $SIZES; do
    cell "$res/matrix.txt" "$v" "$lib" "$kt" "$ds" "$n"
  done; done; done
done
for v in rs-ubsan cht-ubsan pgm-ubsan pgm-i128-ubsan alex-ubsan; do
  lib=${v%%-*}
  for kt in u32 u64; do for ds in $DATASETS; do
    cell "$res/ubsan.txt" "$v" "$lib" "$kt" "$ds" 300000
  done; done
done
rm -f "$res/stderr.tmp"
echo "done: $(grep -c . "$res/matrix.txt") matrix cells, $(grep -c . "$res/ubsan.txt") sanitizer cells in $res"
