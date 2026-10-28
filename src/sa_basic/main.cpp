#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <numeric>
#include <random>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include <p7812.hpp>

constexpr double kStart = 1e13;
constexpr double kEnd = 1e3;
constexpr double kRatio = 1 - 1e-6;

using Idx = std::uint16_t;
using Val = std::uint16_t;
using Cost = std::int64_t;  // E(p) = -Ans(p)
using IdxVec = std::vector<Idx>;
using Sta = std::tuple<IdxVec, Cost>;
using Pos = std::array<Idx, 2>;
constexpr Idx kMaxN = 1000;

inline bool operator<(const Sta& a, const Sta& b) {
  return std::get<Cost>(a) < std::get<Cost>(b);
}

const unsigned worker_count = std::max(1u, std::thread::hardware_concurrency());
constexpr std::size_t kTasks = 24;

// Initialized at the very beginning of the program, and read-only thereafter.
Idx n;
std::array<Val, kMaxN + 1> a;

std::mt19937_64& GetRng() {
  thread_local std::mt19937_64 rng = [] {
    std::array<std::uint32_t, 8> seeds{};
    static std::mutex mtx;
    static std::random_device rd;
    std::lock_guard lock(mtx);
    for (auto& s : seeds) s = rd();
    std::seed_seq seq(seeds.begin(), seeds.end());
    return std::mt19937_64{seq};
  }();
  return rng;
}

inline Idx Prev(Idx i) { return i == 1 ? n : i - 1; }
inline Idx Next(Idx i) { return i == n ? 1 : i + 1; }

Cost CalcNrgContribution(const IdxVec& p, const Idx i) {
  return -static_cast<Cost>(p[i]) * a[p[Prev(i)]] * a[p[i]] * a[p[Next(i)]];
}
Cost CalcNrg(const IdxVec& p) {
  Cost nrg = 0;
  for (Idx i = 1; i <= n; ++i) nrg += CalcNrgContribution(p, i);
  return nrg;
}

Pos GenPos() {
  auto& rng = GetRng();
  std::uniform_int_distribution<Idx> dist(1, n);
  const std::array<Idx, 2> pos{dist(rng), dist(rng)};
  return pos;
}

void ApplySwap(Sta& sta, Pos pos) {
  auto& [p, nrg] = sta;

  // d = -E(p_origin) + E(p_new)
  std::array<Idx, 6> affected{Prev(pos[0]), pos[0], Next(pos[0]),
                              Prev(pos[1]), pos[1], Next(pos[1])};
  std::sort(affected.begin(), affected.end());
  const auto last = std::unique(affected.begin(), affected.end());
  for (auto it = affected.begin(); it != last; ++it)
    nrg -= CalcNrgContribution(p, *it);
  std::swap(p[pos[0]], p[pos[1]]);  // p_new
  for (auto it = affected.begin(); it != last; ++it)
    nrg += CalcNrgContribution(p, *it);
}
void ApplySwap(Sta& sta, Pos pos, Cost e_n) {
  auto& [p, e] = sta;
  std::swap(p[pos[0]], p[pos[1]]);
  e = e_n;
}

Sta SA() {
  auto& rng = GetRng();

  Sta sta = [&] {
    IdxVec p(n + 1);
    std::iota(p.begin() + 1, p.end(), Idx{1});
    std::shuffle(p.begin() + 1, p.end(), rng);
    return Sta{std::move(p), CalcNrg(p)};
  }();
  const auto& [p, e] = sta;
  Sta sta_n = sta;

  std::uniform_real_distribution<double> dist(0, 1);
  for (double T = kStart; T >= kEnd; T *= kRatio) {
    const Pos pos = GenPos();
    ApplySwap(sta_n, pos);
    const auto& [p_n, e_n] = sta_n;
    if (e_n < e || dist(rng) <= std::exp(-(e_n - e) / T))
      ApplySwap(sta, pos, e_n);
    else
      ApplySwap(sta_n, pos, e);
  }

  return sta;
}

int main() {
  std::cin >> n;
  for (Idx i = 1; i <= n; ++i) std::cin >> a[i];

  std::vector<Sta> results(kTasks);
  std::atomic<std::size_t> next_task{0};
  auto worker = [&] {
    while (true) {
      const std::size_t task =
          next_task.fetch_add(1, std::memory_order_relaxed);
      if (task >= kTasks) return;
      results[task] = SA();
    }
  };
  std::vector<std::thread> workers;
  workers.reserve(worker_count);
  for (unsigned i = 0; i < worker_count; ++i) workers.emplace_back(worker);
  for (auto& t : workers) t.join();

  Sta ans = std::move(results[0]);
  for (std::size_t i = 1; i < kTasks; ++i)
    if (results[i] < ans) ans = std::move(results[i]);
  // Cheap 2-opt polish: O(1) per candidate, turns a near-optimal SA result
  // into a 2-opt local optimum (and reaches the optimum on the hard tests).
  p7812::TwoOptDescent(n, a.data(), std::get<IdxVec>(ans).data());
  for (Idx i = 1; i <= n; ++i) std::cout << std::get<IdxVec>(ans)[i] << ' ';

  return 0;
}
