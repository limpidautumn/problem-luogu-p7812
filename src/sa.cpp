#include <iostream>
using namespace std;

constexpr size_t kMaxItems = 1002;
size_t n;
int a[kMaxItems];

signed main() {
  cin >> n;
  for (size_t i = 1; i <= n; ++i) cin >> a[i];
  for (size_t i = 1; i <= n; ++i) cout << i << ' ';
  return 0;
}
