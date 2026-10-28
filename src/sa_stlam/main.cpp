#include <stlam/self_tuning_lam.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <random>
#include <vector>

using Idx = std::uint16_t;
using Val = std::uint16_t;
using Cost = std::int64_t;  // E(p) = -Ans(p)
using IdxVec = std::vector<Idx>;
using Pos = std::array<Idx, 2>;
constexpr Idx kMaxN = 1000;

// Initialized at the very beginning of the program, and read-only thereafter.
Idx n;
std::array<Val, kMaxN + 1> a;

class Problem : public stlam::ProblemBase {
 public:
  using Solution = stlam::ScoredSolution<IdxVec>;

  struct Token {
    Pos pos;         // The swapped position
    Cost init_cost;  // Cost before the swap
  };

  Solution RandomSolution(stlam::Rng& rng) const {
    IdxVec p(n + 1);
    std::iota(p.begin() + 1, p.end(), 1);
    std::shuffle(p.begin() + 1, p.end(), rng);
    const Cost c = CalcCost(p);
    return {std::move(p), static_cast<double>(c)};
  }

  Token Propose(Solution& s, stlam::Rng& rng) const {
    auto& [perm, cost] = s;

    Token token;
    auto& [pos, init_cost] = token;
    init_cost = s.cost;
    std::uniform_int_distribution<Idx> dist(1, n);
    for (auto& x : pos) x = dist(rng);

    // Apply the swap
    std::array<Idx, 6> affected{Prev(pos[0]), pos[0], Next(pos[0]),
                                Prev(pos[1]), pos[1], Next(pos[1])};
    std::sort(affected.begin(), affected.end());
    const auto last = std::unique(affected.begin(), affected.end());
    // d = -E(p_origin) + E(p_new)
    for (auto it = affected.begin(); it != last; ++it)
      cost -= CalcContribution(perm, *it);
    std::swap(perm[pos[0]], perm[pos[1]]);
    for (auto it = affected.begin(); it != last; ++it)
      cost += CalcContribution(perm, *it);

    return token;
  }

  void Reject(Solution& s, Token&& token) const {
    auto& [perm, cost] = s;
    auto& [pos, init_cost] = token;
    std::swap(perm[pos[0]], perm[pos[1]]);
    cost = init_cost;
  }

 private:
  using Pos = std::array<Idx, 2>;

  static Idx Prev(Idx i) { return i == 1 ? n : i - 1; }
  static Idx Next(Idx i) { return i == n ? 1 : i + 1; }

  static Cost CalcContribution(const IdxVec& p, const Idx i) {
    return -Cost{1} * p[i] * a[p[Prev(i)]] * a[p[i]] * a[p[Next(i)]];
  }
  static Cost CalcCost(const IdxVec& p) {
    Cost c = 0;
    for (Idx i = 1; i <= n; ++i) c += CalcContribution(p, i);
    return c;
  }
};

int main() {
  std::cin >> n;
  for (Idx i = 1; i <= n; ++i) std::cin >> a[i];
  Problem problem;
  stlam::SelfTuningLam<Problem> annealer(problem, 42);
  auto [p, cost] = annealer.Run(1e7);
  for (Idx i = 1; i <= n; ++i) std::cout << p[i] << " ";
  std::cout << "\n";
  return 0;
}
