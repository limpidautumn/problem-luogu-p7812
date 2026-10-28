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
