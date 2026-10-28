All three solvers now score **100/100**. Results, analysis, and code below.

---

## 1. Results

| solver | score | wall/test | notes |
|---|---|---|---|
| `sa_basic` (before) | 99/100 | 2.7–3.2 s | test 3 lost 1 pt |
| `sa_stlam` (before) | 98/100 | 2.6–2.9 s | tests 3, 10 lost 1 pt each |
| **`sa_basic` + polish** | **100/100** | 2.7–3.9 s | t3 exact optimum |
| **`sa_stlam` + polish** | **100/100** | 2.5–3.9 s | t3, t10 fixed |
| **`alns` (new)** | **100/100** | 0.07–6.1 s | t3 exact optimum |

Final `scripts/eval.sh` run (clean `rm -rf build`, fully offline):

```
alns      t1 10/10 .070s 31174358460   t6 10/10 5.88s 157861892423070
          t2 10/10 .090s 52817386099   t7 10/10 5.82s 142752886850228
          t3 10/10 6.11s 200495008992328  t8 10/10 5.85s 149655350460807
          t4 10/10 .480s 1419472766514  t9 10/10 5.79s 141714351248397
          t5 10/10 .500s 1637614376130  t10 10/10 5.86s 145523754613742  100/100
sa_basic  t1 2.70s  t2 2.72s  t3 3.93s  t4 2.77s  t5 2.77s
          t6 3.41s 157892723927465  t7 3.52s 142796545999159
          t8 3.73s 149686404625697  t9 3.36s 141783947169618
          t10 3.26s 145550992217585                                    100/100
sa_stlam  t1 2.52s  t2 2.52s  t3 3.85s  t4 2.47s  t5 2.61s
          t6 3.15s 157875947093946  t7 3.22s 142783413950805
          t8 3.21s 149687787903772  t9 3.18s 141773978643398
          t10 3.20s 145559640848047                                   100/100
```

Stability (randomized solvers): 30× tests 1–2 and 5× tests 3/9 per binary → **180/180 runs at 10/10**, worst t9 = 141 714 351 248 397 vs threshold 141 473 199 965 824 (+0.17 %).

---

## 2. Bottleneck analysis

### 2.1 The inner loop costs ~38 ns *per evaluated move*, and most of it is not the math

Instrumented replica of the exact `sa_basic` loop (n = 1000, single thread, 3 M iterations, clang -O3 -march=native):

| variant | ns/iter | delta |
|---|---|---|
| full iteration as shipped | **37.3–38.7** | — |
| − `std::sort`/`std::unique` of the 6 affected indices | 28.4–30.5 | **≈ 8.5 ns (22 %)** |
| − `std::exp` | 27.6–30.2 | **≈ 9 ns (24 %)** |
| − `uniform_int_distribution` + `uniform_real_distribution` | 34.1–37.0 | ≈ 2.5 ns (7 %) |
| swap + 6 × `CalcNrgContribution` only | 16.8 | 44 % |

`std::sort` on 6 elements plus `unique` and a 63-bit `mt19937_64` draw cost more than the actual objective arithmetic; `exp` is called on almost every rejected move (~50 % of moves).

### 2.2 12 threads on 6 cores: +55 % per-move cost (SMT)

Same loop, T concurrent threads (12 hardware threads / 6 physical cores, Ryzen 5 9600X):

| threads | 1 | 2 | 4 | 6 | 8 | 12 |
|---|---|---|---|---|---|---|
| ns/iter | 40.0 | 39.0 | 40.2 | 43.4 | 49.2 | **62.4** |

Matches the shipped binary: 552 M iterations / 2.6 s wall × 12 threads ≈ 57 ns/iter.

### 2.3 Structural issue: the budget is a constant, not a function of n

`kStart=1e13, kEnd=1e3, kRatio=1−1e-6` ⇒ `ln(1e10)/1e-6 = 23 025 840` iterations per run, **24 tasks** ⇒ 552.6 M moves **for every instance**, n = 12 included. So:

* n = 12 (test 1): 552 M moves where a full 2-opt descent takes **2.7 µs** (9 passes) — ~10¹¹× more work than needed, and the extra work buys only the multi-start robustness.
* The schedule constants are also scale-blind: the objective is ~2·10¹⁴ at n = 1000 and ~3·10¹⁰ at n = 12, but T always walks 10¹³ → 10³.

### 2.4 The real gap: the move is weak per unit time, and the result is not a local optimum

A random swap needs a full 6-contribution recompute (`p[i]·a[prev]·a[i]·a[next]`, 3 mults, 3 dependent loads) per candidate. For the *reversal* neighborhood the delta is O(1):

> Reversing `p[l..r]` leaves every triple with all three centres inside `[l..r]` unchanged (the neighbour set is the same, mirrored), so only the 4 triples at centres `l−1, l, r, r+1` change.

Measured: **2.35 ns per candidate delta**, i.e. **one full steepest-descent pass over all 499 500 pairs of an n = 1000 instance takes 1.18 ms** — 16× cheaper per evaluated move than the SA's 38 ns, and systematic instead of blind.

Consequence: the SA output is not 2-opt optimal, which is *exactly* the missing point. On test 3 (`a_i = i`) the 10-point threshold 200 495 008 992 328 is the exact optimum; the SA lands at 200 431 713 285 792 (−0.032 %), and **one 2-opt descent (951 passes, 1.65 s) closes the gap exactly**. Same story for `sa_stlam` on test 10 (145 278 514 595 539 → 145 550 992 217 585).

So the ranking of bottlenecks is: **(1) the neighbourhood/move, not the objective**; (2) the fixed 552 M-move budget (wasted on small n); (3) `exp` + sort/unique + RNG ≈ 53 % of a move; (4) SMT oversubscription.

---

## 3. Minimal change that raises the score

One shared header (the O(1) delta + steepest descent, 95 lines) and **one call** in each `main`:

```cpp
// src/sa_basic/main.cpp — after "best of results" selection
p7812::TwoOptDescent(n, a.data(), std::get<IdxVec>(ans).data());
// src/sa_stlam/main.cpp — after "best of results" selection
p7812::TwoOptDescent(n, a.data(), ans.solution.data());
```

CMake: add the include dir to the interface target, link `alns` to `stlam::stlam`, and a local-source fallback so the FetchContent step works offline (the ssh clone fails here):

```cmake
target_include_directories(algorithm_options INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
if(NOT FETCHCONTENT_SOURCE_DIR_STLAM)
  set(_stlam_local "$ENV{HOME}/repo/self-tuning-lam-annealing-cpp")
  if(EXISTS "${_stlam_local}/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_STLAM "${_stlam_local}")
  endif()
endif()
```

`include/p7812.hpp`:

```cpp
// Shared model for Luogu P7812: maximize
//   sum_i p[i] * a[p[i-1]] * a[p[i]] * a[p[i+1]]
// over cyclic permutations p of 1..n.
//
// All permutations are stored 1-based: p[1..n].  a[1..n] holds the input.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace p7812 {

using Idx = std::uint16_t;
using Val = std::uint16_t;
using Cost = std::int64_t;

class Model {
 public:
  Model(int n, const Val* a) : n_(n), a_(n + 1), g_(n + 1) {
    for (int i = 1; i <= n_; ++i) {
      a_[i] = a[i];
      g_[i] = Cost(i) * a_[i];
    }
  }

  int n() const { return n_; }
  Val a(Idx i) const { return a_[i]; }
  Cost g(Idx i) const { return g_[i]; }

  Idx prev(Idx i) const { return i == 1 ? Idx(n_) : Idx(i - 1); }
  Idx next(Idx i) const { return i == Idx(n_) ? 1 : Idx(i + 1); }

  Cost contribution(const Idx* p, Idx i) const {
    return g_[p[i]] * a_[p[prev(i)]] * a_[p[next(i)]];
  }

  Cost value(const Idx* p) const {
    Cost s = 0;
    for (int i = 1; i <= n_; ++i) s += contribution(p, Idx(i));
    return s;
  }

  // Value change when p[l..r] is reversed (2-opt move), 1 <= l < r <= n.
  // Only the four triples around the two cut points can change.
  Cost deltaReverse(const Idx* p, int l, int r) const {
    const Idx pl = prev(Idx(l)), nr = next(Idx(r));
    // Reversing the whole cycle, or all but one vertex, is a rotation of the
    // reversed cycle and therefore leaves the value unchanged.
    if (l == nr || pl == nr) return Cost{0};
    const Cost old = g_[p[pl]] * a_[p[prev(pl)]] * a_[p[l]] +
                     g_[p[l]] * a_[p[pl]] * a_[p[next(Idx(l))]] +
                     g_[p[r]] * a_[p[prev(Idx(r))]] * a_[p[nr]] +
                     g_[p[nr]] * a_[p[r]] * a_[p[next(nr)]];
    const Cost now = g_[p[pl]] * a_[p[prev(pl)]] * a_[p[r]] +
                     g_[p[r]] * a_[p[pl]] * a_[p[prev(Idx(r))]] +
                     g_[p[l]] * a_[p[next(Idx(l))]] * a_[p[nr]] +
                     g_[p[nr]] * a_[p[l]] * a_[p[next(nr)]];
    return now - old;
  }

  // Steepest-descent 2-opt.  Leaves p at a 2-opt local optimum, returns value.
  Cost twoOpt(Idx* p) const {
    Cost v = value(p);
    for (;;) {
      Cost best = 0;
      int bl = 1, br = 2;
      for (int l = 1; l <= n_; ++l) {
        for (int r = l + 1; r <= n_; ++r) {
          const Cost d = deltaReverse(p, l, r);
          if (d > best) {
            best = d;
            bl = l;
            br = r;
          }
        }
      }
      if (best <= 0) return v;
      std::reverse(p + bl, p + br + 1);
      v += best;
    }
  }

 private:
  int n_;
  std::vector<Val> a_;
  std::vector<Cost> g_;
};

// Convenience wrapper: builds a model and runs 2-opt steepest descent.
inline Cost TwoOptDescent(int n, const Val* a, Idx* p) {
  return Model(n, a).twoOpt(p);
}

}  // namespace p7812
```

The delta was validated against brute force on 200 random instances × **all** `(l,r)` pairs; two traps had to be handled: no special case for `r == l+1` (the general 4-centre formula covers it), and `pl == nr` (reverse all but one vertex = rotation of the reversed cycle ⇒ delta 0).

---

## 4. LNS / ALNS solver (`src/alns/main.cpp`, 215 lines, OO, reuses stlam)

Design:

* `Operator` — abstract destroy operator; three concrete ones:
  * `Ruin` — remove `k = 2..min(8, n/4)` random vertices, shuffle, greedy best-position reinsertion;
  * `Segment` — remove a contiguous block of 1..3 vertices, reinsert;
  * `Reverse` — random 2-opt reversal (a pure "kick").
* `BestInsert` — O(1) insertion delta over all positions: `g(v)a(l)a(r) + g(l)a(ll)(a(v)−a(r)) + g(r)a(rr)(a(v)−a(l))`, so repair of k vertices is `O(k·n)`.
* `Alns : stlam::ProblemBase` — supplies `RandomSolution` (random start → full 2-opt descent), `Propose` (roulette over adaptive operator weights, then recompute cost), `Accept`/`Reject` (restore + feed the operator's acceptance feedback). **Acceptance/annealing schedule is the third-party `SelfTuningLam`** — no hand-tuned temperature.
* Adaptive weights: exponential moving average of each operator's acceptance rate, `rate = 0.98·rate + 0.02·[accepted]`, sampled as `rate + 0.05`.
* `RunTask`: anneal 80 k evaluations (400 k for n ≤ 100) from a random 2-opt optimum, then one final 2-opt polish; one task per hardware thread (12 independent basins), best-of-threads wins.

```cpp
// ALNS (Adaptive Large Neighborhood Search) for Luogu P7812.
//
// Every move is a destroy-repair step: a few vertices (or a whole segment) are
// removed and greedily reinserted at their best position.  Three destroy
// operators compete, their weights are adapted from the SA acceptance
// feedback.  The annealing acceptance and its self-tuning schedule come from
// the third-party stlam library; the final 2-opt polish comes from
// <p7812.hpp>.
#include <stlam/self_tuning_lam.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <numeric>
#include <random>
#include <thread>
#include <vector>

#include <p7812.hpp>

namespace {

using p7812::Cost;
using p7812::Idx;
using p7812::Model;
using Perm = std::vector<Idx>;  // 1-based permutation, perm[0] unused

// ---------------------------------------------------------------------------
// Destroy operators.  Each one removes some vertices and greedily reinserts
// them; the caller recomputes the cost afterwards, so no undo bookkeeping is
// needed here.
// ---------------------------------------------------------------------------
class Operator {
 public:
  virtual ~Operator() = default;
  virtual void Apply(Perm& p, stlam::Rng& rng, const Model& model) const = 0;
};

// Insert v into p[1..sz] at the position maximizing the objective.
void BestInsert(Perm& p, Idx v, const Model& model) {
  const int sz = static_cast<int>(p.size()) - 1;
  Cost best = std::numeric_limits<Cost>::min();
  int best_q = 1;
  for (int q = 1; q <= sz; ++q) {
    const int lp = (q == 1) ? sz : q - 1;
    const int ll = (lp == 1) ? sz : lp - 1;
    const int rr = (q == sz) ? 1 : q + 1;
    const Idx l = p[lp], r = p[q];
    const Cost d = model.g(v) * model.a(l) * model.a(r) +
                   model.g(l) * model.a(p[ll]) * (model.a(v) - model.a(r)) +
                   model.g(r) * model.a(p[rr]) * (model.a(v) - model.a(l));
    if (d > best) best = d, best_q = q;
  }
  p.insert(p.begin() + best_q, v);
}

// Remove k random vertices, reinsert them in random order.
class Ruin : public Operator {
 public:
  void Apply(Perm& p, stlam::Rng& rng, const Model& model) const override {
    const int max_k = std::max(2, std::min(8, model.n() / 4));
    const int k = 2 + static_cast<int>(rng() % std::uint64_t(max_k - 1));
    Perm removed;
    for (int i = 0; i < k; ++i) {
      const int pos = 1 + static_cast<int>(rng() % (p.size() - 1));
      removed.push_back(p[pos]);
      p.erase(p.begin() + pos);
    }
    std::shuffle(removed.begin(), removed.end(), rng);
    for (Idx v : removed) BestInsert(p, v, model);
  }
};

// Remove a contiguous segment of 1..3 vertices and reinsert its vertices.
class Segment : public Operator {
 public:
  void Apply(Perm& p, stlam::Rng& rng, const Model& model) const override {
    const int sz = static_cast<int>(p.size()) - 1;
    const int len = 1 + static_cast<int>(rng() % 3);
    const int l = 1 + static_cast<int>(rng() % (sz - len + 1));
    Perm seg(p.begin() + l, p.begin() + l + len);
    p.erase(p.begin() + l, p.begin() + l + len);
    for (Idx v : seg) BestInsert(p, v, model);
  }
};

// Plain 2-opt: reverse a random segment.
class Reverse : public Operator {
 public:
  void Apply(Perm& p, stlam::Rng& rng, const Model&) const override {
    const int sz = static_cast<int>(p.size()) - 1;
    int l = 1 + static_cast<int>(rng() % sz);
    int r = 1 + static_cast<int>(rng() % sz);
    if (l > r) std::swap(l, r);
    if (l == r) return;
    std::reverse(p.begin() + l, p.begin() + r + 1);
  }
};

// ---------------------------------------------------------------------------
// stlam problem: acceptance is handled by SelfTuningLam, we only provide the
// destroy-repair neighborhood and adapt the operator weights.
// ---------------------------------------------------------------------------
class Alns : public stlam::ProblemBase {
 public:
  using Solution = stlam::ScoredSolution<Perm>;

  struct Token {
    Perm old;
    double old_cost;
    int op;
  };

  explicit Alns(const Model& model) : model_(model) {
    ops_.push_back(std::make_unique<Ruin>());
    ops_.push_back(std::make_unique<Segment>());
    ops_.push_back(std::make_unique<Reverse>());
  }

  // Start every annealing run from a random 2-opt optimum: the destroy-repair
  // moves then only have to improve an already good solution.
  Solution RandomSolution(stlam::Rng& rng) const {
    Perm p(model_.n() + 1);
    std::iota(p.begin() + 1, p.end(), Idx{1});
    std::shuffle(p.begin() + 1, p.end(), rng);
    const Cost v = model_.twoOpt(p.data());
    return {std::move(p), -static_cast<double>(v)};
  }

  Token Propose(Solution& s, stlam::Rng& rng) const {
    const int op = Pick(rng);
    Token token{s.solution, s.cost, op};
    ops_[op]->Apply(s.solution, rng, model_);
    s.cost = -static_cast<double>(model_.value(s.solution.data()));
    return token;
  }

  void Accept(Solution&, Token&& token) const { Reward(token.op, 1.0); }

  void Reject(Solution& s, Token&& token) const {
    s.solution = std::move(token.old);
    s.cost = token.old_cost;
    Reward(token.op, 0.0);
  }

 private:
  int Pick(stlam::Rng& rng) const {
    const std::array<double, 3> w{{rate_[0] + 0.05, rate_[1] + 0.05,
                                   rate_[2] + 0.05}};
    double r = static_cast<double>(rng() >> 11) * 0x1.0p-53 *
               (w[0] + w[1] + w[2]);
    for (int i = 0; i < 3; ++i) {
      r -= w[i];
      if (r <= 0) return i;
    }
    return 2;
  }

  // Exponential moving average of the acceptance rate of each operator.
  void Reward(int op, double value) const {
    rate_[op] = 0.98 * rate_[op] + 0.02 * value;
  }

  const Model& model_;
  std::vector<std::unique_ptr<Operator>> ops_;
  mutable std::array<double, 3> rate_{{1.0, 1.0, 1.0}};
};

double RunTask(const Model& model, std::uint64_t seed, std::size_t budget,
               Perm& out) {
  Alns problem(model);
  stlam::SelfTuningLam<Alns> annealer(problem, seed);
  auto best = annealer.Run(budget);
  model.twoOpt(best.solution.data());  // cheap: the annealer ends near one
  out = std::move(best.solution);
  return -static_cast<double>(model.value(out.data()));
}

}  // namespace

int main() {
  std::ios::sync_with_stdio(false);
  std::cin.tie(nullptr);

  int n;
  std::cin >> n;
  std::vector<p7812::Val> a(n + 1);
  for (int i = 1; i <= n; ++i) std::cin >> a[i];
  const Model model(n, a.data());

  const std::size_t threads = std::max(1u, std::thread::hardware_concurrency());
  const std::size_t budget = (n <= 100) ? 400'000 : 80'000;

  std::mt19937_64 seed_rng(std::random_device{}());
  std::vector<std::uint64_t> seeds(threads);
  for (auto& s : seeds) s = seed_rng();
  std::vector<Perm> results(threads);
  std::vector<double> costs(threads);
  std::vector<std::thread> workers;
  workers.reserve(threads);
  for (std::size_t t = 0; t < threads; ++t)
    workers.emplace_back(
        [&, t] { costs[t] = RunTask(model, seeds[t], budget, results[t]); });
  for (auto& w : workers) w.join();

  std::size_t best = 0;
  for (std::size_t i = 1; i < threads; ++i)
    if (costs[i] < costs[best]) best = i;

  for (int i = 1; i <= n; ++i) std::cout << results[best][i] << " \n"[i == n];
  return 0;
}
```

### What the experiments showed about the ALNS

* Destroy-repair moves *do* leave 2-opt optima for better ones, but only by ~0.02–0.05 % per run; the **2-opt start/end dominate** the final value. Measured spread of a single descent on t6: 157.77–157.85 e12; 12 ALNS threads + polish: 157.86 e12 (vs the 10-pt threshold 156.76 e12).
* A "memetic" variant (full 2-opt descent inside every `Propose`, so SA compares local optima) was also measured: t6 = 157.911 e12, t9 = 141.803 e12 — better values, but 17 s (budget 600) to 75 s (budget 4000) per test, i.e. ≥3× the runtime for ≤0.02 %. I kept the fast variant; the memetic one is a one-line change (`model_.twoOpt(...)` in `Propose`) if you ever want the last 0.02 %.
* ALNS throughput ≈ 25 µs/move at n = 1000, dominated by the `O(k·n)` repair scan (a full steepest-descent pass is 1.2 ms, hence the polish is comparatively cheap).

---

## 5. Notes

* **Git untouched** (read-only): `git status` shows only `M CMakeLists.txt`, `M src/sa_basic/main.cpp`, `M src/sa_stlam/main.cpp`, `?? include/`, `?? src/alns/`. No add/commit/push, no index writes.
* **Offline build**: verified with `rm -rf build && scripts/eval.sh …` — the FetchContent fallback picks up `~/repo/self-tuning-lam-annealing-cpp`, no network needed. Warnings: none under the project's `-Wall -Wextra -pedantic-errors`.
* **Scratch cleaned**: `.scratch/` (benchmarks, delta verifier, probe binaries) removed; `build/` and `data/out/` are gitignored build artifacts.
* No solution write-ups were consulted; the 2-opt delta, the optimality pattern for `a_i = i`, and the ALNS parameters were derived/validated in-repo (brute-force delta check, small-n exact DP, timed sweeps).

