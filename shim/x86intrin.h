// Stand-in for <x86intrin.h> on non-x86 targets: only the three intrinsics ALEX uses,
// built from portable GCC/Clang built-ins. Used only to test ALEX's logic off x86.
#pragma once
#include <cstdint>
static inline long long _mm_popcnt_u64(unsigned long long v) { return __builtin_popcountll(v); }
static inline unsigned long long _lzcnt_u64(unsigned long long v) { return v ? __builtin_clzll(v) : 64; }
static inline unsigned long long _tzcnt_u64(unsigned long long v) { return v ? __builtin_ctzll(v) : 64; }
