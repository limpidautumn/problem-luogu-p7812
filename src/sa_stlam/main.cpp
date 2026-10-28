#include <stlam/self_tuning_lam.h>

#include <array>
#include <cstdint>
#include <iostream>
#include <tuple>
#include <vector>

using Idx = std::uint16_t;
using Val = std::uint16_t;
using Nrg = std::int64_t;  // E(p) = -Ans(p)
using IdxVec = std::vector<Idx>;
using Sta = std::tuple<IdxVec, Nrg>;
using Pos = std::array<Idx, 2>;
constexpr Idx kMaxN = 1000;

// Initialized at the very beginning of the program, and read-only thereafter.
Idx n;
std::array<Val, kMaxN + 1> a;

int main() {
  std::cin >> n;
  for (auto& x : a) std::cin >> x;
  for (const auto& x : a) std::cout << x << " ";
  std::cout << "\n";
  return 0;
}
