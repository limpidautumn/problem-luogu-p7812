#include <stlam/self_tuning_lam.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <numeric>
#include <random>
#include <thread>
#include <vector>

#include <p7812.hpp>

using Idx = std::uint16_t;
using Val = std::uint16_t;
using Cost = std::int64_t;  // E(p) = -Ans(p)
using IdxVec = std::vector<Idx>;
using Pos = std::array<Idx, 2>;
constexpr Idx kMaxN = 1000;

const unsigned worker_count = std::max(1u, std::thread::hardware_concurrency());
constexpr std::size_t kTasks = 24;
constexpr std::size_t kIterationBudget = 20'000'000;

// Initialized at the very beginning of the program, and read-only thereafter.
Idx n;
std::array<Val, kMaxN + 1> a;

std::uint64_t GetSeed() {
  static std::mutex mtx;
  static std::random_device rd;
  std::lock_guard lock(mtx);
  return (std::uint64_t(rd()) << 32) | rd();
}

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

  std::vector<Problem::Solution> results(kTasks);
  std::atomic<std::size_t> next_task{0};
  auto worker = [&] {
    while (true) {
      const std::size_t task =
          next_task.fetch_add(1, std::memory_order_relaxed);
      if (task >= kTasks) return;
      stlam::SelfTuningLam<Problem> annealer(problem, GetSeed());
      results[task] = annealer.Run(kIterationBudget);
    }
  };
  std::vector<std::thread> workers;
  workers.reserve(worker_count);
  for (unsigned i = 0; i < worker_count; ++i) workers.emplace_back(worker);
  for (auto& t : workers) t.join();

  auto ans = std::move(results[0]);
  for (std::size_t i = 1; i < kTasks; ++i)
    if (results[i].cost < ans.cost) ans = std::move(results[i]);

  // Cheap 2-opt polish (O(1) per candidate) on top of the SA result.
  p7812::TwoOptDescent(n, a.data(), ans.solution.data());
  for (Idx i = 1; i <= n; ++i) std::cout << ans.solution[i] << " ";
  std::cout << "\n";
  return 0;
}
