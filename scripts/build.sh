#!/bin/bash
# Build every variant for this machine. Usage: scripts/build.sh [label]
# Environment (for cross-building only): CXX, CXXFLAGS_EXTRA.
# Writes bin/<label>/<variant> and bin/<label>/builds.txt (which variants built, which did not).
set -uo pipefail
cd "$(dirname "$0")/.."
label=${1:-$(hostname)}
CXX=${CXX:-g++}
ARCH=$(${CXX} -dumpmachine)
case "$ARCH" in
  x86_64*) MFLAGS="-march=native" ;;
  *)       MFLAGS="${CXXFLAGS_EXTRA:--mcpu=native}" ;;
esac
out=bin/$label; mkdir -p "$out"; : > "$out/builds.txt"
B="$CXX -O2 -std=c++17 $MFLAGS"
U="$CXX -O1 -g -std=c++17 $MFLAGS -fsanitize=undefined,float-cast-overflow"
build() {  # variant compiler define includes...
  local v=$1 cc=$2 def=$3; shift 3
  if $cc -D$def "$@" harness/lidiff.cpp -o "$out/$v" > "$out/$v.build.log" 2>&1; then
    echo "$v built" | tee -a "$out/builds.txt"
  else
    echo "$v BUILD FAILED: $(grep -m1 -E 'error' "$out/$v.build.log" | cut -c1-160)" | tee -a "$out/builds.txt"
  fi
}
SHIM=""; case "$ARCH" in x86_64*) ;; *) SHIM="-Ishim" ;; esac
build rs        "$B" WITH_RS   -Ilibs/RadixSpline/include
build rs-fixed  "$B" WITH_RS   -Ilibs-fixed/RadixSpline/include
build cht       "$B" WITH_CHT  -Ilibs/CHT/include
build cht-fixed "$B" WITH_CHT  -Ilibs-fixed/CHT/include
build pgm       "$B" WITH_PGM  -Ilibs/PGM-index/include
build pgm-i128  "$B" WITH_PGM  -Ilibs-fixed/PGM-index-i128/include
build pgm-fixed "$B" WITH_PGM  -Ilibs-fixed/PGM-index/include
build alex      "$B" WITH_ALEX -Ilibs/ALEX/src/core                  # as released
build alex-shim "$B" WITH_ALEX $SHIM -Ilibs/ALEX/src/core            # with shim/x86intrin.h off x86
build rs-ubsan   "$U" WITH_RS   -Ilibs/RadixSpline/include
build cht-ubsan  "$U" WITH_CHT  -Ilibs/CHT/include
build pgm-ubsan  "$U" WITH_PGM  -Ilibs/PGM-index/include
build pgm-i128-ubsan "$U" WITH_PGM -Ilibs-fixed/PGM-index-i128/include
build alex-ubsan "$U" WITH_ALEX $SHIM -Ilibs/ALEX/src/core
