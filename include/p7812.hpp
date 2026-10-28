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
