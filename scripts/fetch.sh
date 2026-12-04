#!/bin/bash
# Fetch the four libraries at the commits studied, and make the fixed copies.
#   libs/<name>        upstream, unchanged
#   libs-fixed/<name>  upstream plus the fix in fixes/ (PGM-index, CHT, RadixSpline)
#   libs-fixed/PGM-index-i128  PGM-index with only the 128-bit half of its fix
set -euo pipefail
cd "$(dirname "$0")/.."
fetch() {  # name url commit
  if [ ! -d "libs/$1" ]; then
    git clone -q "$2" "libs/$1"
    git -C "libs/$1" checkout -q "$3"
  fi
  echo "$1 $(git -C "libs/$1" rev-parse HEAD)"
}
mkdir -p libs
fetch RadixSpline https://github.com/learnedsystems/RadixSpline ab96aa59d429e7423beba2350bdcdf88952df282
fetch CHT         https://github.com/stoianmihail/CHT          8b6f7b3641c375a34506e808db9753384c44ca26
fetch ALEX        https://github.com/microsoft/ALEX            4370da6aa8b509fdc9b0d2c49faa0624b0078589
fetch PGM-index   https://github.com/gvinciguerra/PGM-index    c6fcf3d34e55eb0061b01e2f49dfcbdb711f1407
rm -rf libs-fixed && mkdir libs-fixed
for pair in "PGM-index pgm-index-32bit.patch" "CHT cht-clzll.patch" "RadixSpline radixspline-clzll.patch"; do
  set -- $pair
  cp -r "libs/$1" "libs-fixed/$1"
  patch -s -p1 -d "libs-fixed/$1" < "fixes/$2"
  echo "fixed copy: $1 (+ $2)"
done
# PGM-index with only the first half of its fix (the 128-bit type, so it builds on 32-bit
# targets) and the original segment evaluation: shows what the second half fixes.
cp -r libs-fixed/PGM-index libs-fixed/PGM-index-i128
cp libs/PGM-index/include/pgm/pgm_index.hpp libs-fixed/PGM-index-i128/include/pgm/pgm_index.hpp
echo "partly fixed copy: PGM-index-i128 (128-bit type only)"
