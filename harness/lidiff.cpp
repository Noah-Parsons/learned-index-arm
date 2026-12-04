// lidiff.cpp: differential test of learned-index libraries against std::lower_bound.
//
// Usage: lidiff LIB KEYTYPE DATASET [N] [SEED]
//   LIB      rs | cht | pgm | alex
//   KEYTYPE  u32 | u64
//   DATASET  uniform | clustered | dense | skewed | narrow
// Builds the index on N sorted unique keys and checks, for every query, that the true
// lower bound lies in the range the index returns (for ALEX, that its lower_bound agrees).
// Queries: every 4th stored key, the same number of random keys between the smallest and
// largest stored key, and the two end keys. Prints one line:
//   LIB KEYTYPE DATASET n=.. queries=.. wrong=.. [first: q=.. truth=.. got=[lo,hi]]
// Exit status 0 if no wrong answers, 1 otherwise (a crash shows as a signal).
#include <algorithm>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <chrono>
#include <memory>
// Each library is compiled in only when asked for (-DWITH_RS, -DWITH_CHT, -DWITH_PGM,
// -DWITH_ALEX), so a library that does not compile on a target does not stop the others.
#ifdef WITH_RS
#include "rs/builder.h"
#include "rs/radix_spline.h"
#endif
#ifdef WITH_CHT
#include "cht/builder.h"
#include "cht/cht.h"
#endif
#ifdef WITH_PGM
#include "pgm/pgm_index.hpp"
#endif
#ifdef WITH_ALEX
#include "alex.h"
#endif

template <class K>
std::vector<K> make_data(const std::string &ds, size_t n, uint64_t seed) {
    std::mt19937_64 g(seed);
    const K top = std::numeric_limits<K>::max();
    std::vector<K> v;
    v.reserve(n);
    if (ds == "uniform") {
        std::uniform_int_distribution<K> d(0, top - 1);
        while (v.size() < n) v.push_back(d(g));
    } else if (ds == "clustered") {               // dense runs at random places
        const size_t per = 1000;
        const K stride = 7;
        std::uniform_int_distribution<K> d(0, top - K(per * stride) - 1);
        while (v.size() < n) { K s = d(g); for (size_t j = 0; j < per && v.size() < n; ++j) v.push_back(s + K(j) * stride); }
    } else if (ds == "dense") {                   // consecutive keys from a random start
        std::uniform_int_distribution<K> d(0, top - K(2 * n) - 1);
        K s = d(g);
        for (size_t i = 0; i < n; ++i) v.push_back(s + K(i));
    } else if (ds == "skewed") {                  // lognormal: most keys small, a long tail
        std::lognormal_distribution<double> d(0.0, 2.0);
        const double scale = double(top) / 1e4;
        while (v.size() < n) { double x = d(g) * scale; if (x < double(top) - 1) v.push_back(K(x)); }
    } else if (ds == "narrow") {                  // clustered, but every key below 2^32 (e.g. 32-bit ids in 64-bit keys)
        const size_t per = 1000;
        const K stride = 7;
        const K lim = K(std::min<uint64_t>(uint64_t(top), 0xFFFFFFFFull)) - K(per * stride) - 1;
        std::uniform_int_distribution<K> d(0, lim);
        while (v.size() < n) { K s = d(g); for (size_t j = 0; j < per && v.size() < n; ++j) v.push_back(s + K(j) * stride); }
    } else { std::fprintf(stderr, "unknown dataset %s\n", ds.c_str()); std::exit(2); }
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}

struct Bound { size_t lo, hi; };

template <class K>
int run(const std::string &lib, const std::string &kt, const std::string &ds, size_t n, uint64_t seed) {
    auto data = make_data<K>(ds, n, seed);
    n = data.size();
    std::vector<K> qs;
    for (size_t i = 0; i < n; i += 4) qs.push_back(data[i]);
    std::mt19937_64 g(seed + 1);
    std::uniform_int_distribution<K> d(data.front(), data.back());
    for (size_t i = 0; i < n / 4; ++i) qs.push_back(d(g));
    qs.push_back(data.front());
    qs.push_back(data.back());

    std::function<Bound(K)> search;
    // keep each index alive for the lifetime of `search`
    std::shared_ptr<void> keep;
    if (false) {
#ifdef WITH_RS
    } else if (lib == "rs") {
        rs::Builder<K> b(data.front(), data.back());
        for (auto k : data) b.AddKey(k);
        auto idx = std::make_shared<rs::RadixSpline<K>>(b.Finalize());
        keep = idx;
        search = [idx](K q) { auto s = idx->GetSearchBound(q); return Bound{s.begin, s.end}; };
#endif
#ifdef WITH_CHT
    } else if (lib == "cht") {
        cht::Builder<K> b(data.front(), data.back(), 64, 32, false, false);
        for (auto k : data) b.AddKey(k);
        auto idx = std::make_shared<cht::CompactHistTree<K>>(b.Finalize());
        keep = idx;
        search = [idx](K q) { auto s = idx->GetSearchBound(q); return Bound{s.begin, s.end}; };
#endif
#ifdef WITH_PGM
    } else if (lib == "pgm") {
        auto idx = std::make_shared<pgm::PGMIndex<K, 16>>(data.begin(), data.end());
        keep = idx;
        search = [idx](K q) { auto s = idx->search(q); return Bound{s.lo, s.hi}; };
#endif
#ifdef WITH_ALEX
    } else if (lib == "alex") {
        std::vector<std::pair<K, uint32_t>> vals(n);
        for (size_t i = 0; i < n; ++i) vals[i] = {data[i], uint32_t(i)};
        auto idx = std::make_shared<alex::Alex<K, uint32_t>>();
        idx->bulk_load(vals.data(), int(n));
        keep = idx;
        search = [idx, n](K q) {
            auto it = idx->lower_bound(q);
            size_t p = it.is_end() ? n : size_t(it.payload());
            return Bound{p, p};                     // ALEX answers exactly
        };
#endif
    } else { std::fprintf(stderr, "library %s not compiled in\n", lib.c_str()); return 2; }

    // timing pass: the index's search alone (no checking), three times, fastest kept
    double best = 1e300;
    size_t sink = 0;
    for (int rep = 0; rep < 3; ++rep) {
        auto t0 = std::chrono::steady_clock::now();
        for (K q : qs) { Bound b = search(q); sink += b.lo; }
        double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / qs.size();
        if (ns < best) best = ns;
    }
    size_t wrong = 0;
    char first[200] = "";
    for (K q : qs) {
        size_t truth = size_t(std::lower_bound(data.begin(), data.end(), q) - data.begin());
        Bound b = search(q);
        if (truth < b.lo || truth > b.hi) {
            if (!wrong) std::snprintf(first, sizeof first, " first: q=%" PRIu64 " truth=%zu got=[%zu,%zu]",
                                      uint64_t(q), truth, b.lo, b.hi);
            ++wrong;
        }
    }
    std::printf("%s %s %s n=%zu queries=%zu wrong=%zu search_ns=%.1f%s\n", lib.c_str(), kt.c_str(), ds.c_str(), n,
                qs.size(), wrong, best + 0.0 * double(sink % 2), first);
    return wrong ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: lidiff LIB u32|u64 DATASET [N] [SEED]\n"); return 2; }
    size_t n = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : (1u << 20);
    uint64_t seed = argc > 5 ? std::strtoull(argv[5], nullptr, 10) : 20261203;
    std::string kt = argv[2];
    if (kt == "u32") return run<uint32_t>(argv[1], kt, argv[3], n, seed);
    if (kt == "u64") return run<uint64_t>(argv[1], kt, argv[3], n, seed);
    std::fprintf(stderr, "key type must be u32 or u64\n");
    return 2;
}
