# Scores a submitted permutation for the problem.
# Usage: python script/checker.py <input_path> <output_path> <scoring_path>

import sys

input_path, output_path, scoring_path = sys.argv[1:4]

# input
input_data = open(input_path).read().split()
n = int(input_data[0])
a = list(map(int, input_data[1 : 1 + n]))  # 0<=i<=n-1

# output
p = list(map(int, open(output_path).read().split()))  # 1<=p[i]<=n

if sorted(p) != list(range(1, n + 1)):
    print(0, 0)
    sys.exit()

value = 0
for i in range(n):
    prev_i = (i - 1) % n
    next_i = (i + 1) % n
    value += p[i] * a[p[prev_i] - 1] * a[p[i] - 1] * a[p[next_i] - 1]

th = list(map(int, open(scoring_path).read().split()))  # Scoring thresholds
print(value, max((i for i, t in enumerate(th, 1) if value >= t), default=0))
