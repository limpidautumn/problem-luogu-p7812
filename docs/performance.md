# P7812 SA performance evaluation

## TL;DR

* Both programs are **compute-bound SA loops**: ~36–37 ns/iteration on one core, ~5 ns/iteration effective at 12 threads. The **O(1) energy delta is ~55–60 %** of the time, the **6-element `sort`/`unique` alone ~25 %**, `std::exp` ~8 %, RNG ~8 %.
* Parallel speedup saturates at **7.4× (basic) / 8.0× (stlam)** on this 6-core/12-thread CPU; 24 threads is no better than 12.
* Both use a **fixed evaluation budget** (basic: 23,025,840 × 24 = 552.6 M; stlam: 20 M × 24 = 480 M), so **every test takes ~2.3–2.6 s regardless of `n`**. For `n=12` the 10-point optimum is reached after 5.5 M iterations (basic) or 11.7 k (stlam) — most of the run is wasted.
* `sa_basic` starts at `T=1e13`, which is **450× the energy scale at n=12**; that is the root cause of the small-`n` waste. `sa_stlam`'s adaptive `T0` fixes it (100–400× sooner to the optimum), but its Lam controller keeps acceptance ≈44 % at high `T` for the first ~65 % of the budget, so **basic is 0.02–0.06 % better per iteration on n=1000**.
* **Under equal wall time** (time-scaled schedules, 3 seeds, n=1000 tests): basic is ahead by **+0.014…+0.032 % objective value** (≈ +0.3…0.6 score at 1 s, +0.3 at 2 s, 0 at 3 s), while stlam does ~5 % more iterations and finishes ~5–8 % sooner. At natural settings: **99/100 (basic, 2.52 s/test) vs 98/100 (stlam, 2.33 s/test)**.
* The gap between the two is **much smaller than the inefficiencies they share**. A one-task-per-thread split is worth +0.03–0.06 %; a sort-free delta is **1.44× faster with bit-identical results**; an adaptive `T0` removes the small-`n` waste; a deadline-aware schedule removes the 2.5 s cliff. A combined variant reaches equal/better value **1.5× faster**.

---

## 1. Setup and methodology

**Machine.** AMD Ryzen 5 9600X, 6 physical cores / 12 SMT threads, 32 MiB L3, 11 GiB RAM. Clang 22.1.8, `-O3 -std=c++17 -pthread` (Release, same flags as `CMakeLists.txt`). `perf` is blocked (`perf_event_paranoid=4`), so timing/breakdown came from an instrumented harness using `steady_clock`, per-iteration counters, and single-thread runs pinned with `taskset -c 0`.

**Data.** The 10 repo tests: `n=12, 18, 100, 100, 1000 ×6`. Values below are from `scripts/eval.sh` and from a validated instrumented copy of both algorithms.

**Validation of the instrumented copies.**

* The fast/ultra delta was checked against the original energy function over 200 random states × 500 random swaps for `n=12/100/1000` (zero mismatches).
* The instrumented Lam reproduces the real `stlam::SelfTuningLam` **bit-for-bit** for the same seed/budget (2 M evaluations on `n=12/100/1000`).
* Fast/ultra variants produced **identical best values** to the originals at the same seed and iteration count on tests 3, 6, 10 (552 M evaluations each). The reason is that libstdc++ 15 implements `uniform_int_distribution` with Lemire's multiply-high mapping, exactly the mapping used by the fast RNG.

**Time-budget methodology.** A single calibration pass is not fair because the two codes have different per-iteration costs. For the headline comparison I used a **two-pass calibration**: first run, measure wall time, then scale the per-task iteration count so the second run lands at the target wall time; 3 independent seeds; 12 tasks / 12 threads. This is the only way to compare “same time budget” rather than “same iteration budget”.

---

## 2. Baseline results (as shipped)

Median of 4 full `eval.sh` repetitions (values are means; run-to-run value spread is ~0.01–0.03 %).

| # | n | basic time | basic value | score | stlam time | stlam value | score |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 12 | 2.55 s | 31,174,358,460 | 10 | 2.41 s | 31,174,358,460 | 10 |
| 2 | 18 | 2.55 s | 52,817,386,099 | 10 | 2.39 s | 52,817,386,099 | 10 |
| 3 | 1000 | 2.55 s | 200,437,303,434,563 | 9 | 2.36 s | 200,396,848,011,673 | 9 |
| 4 | 100 | 2.51 s | 1,419,614,933,091 | 10 | 2.34 s | 1,419,409,914,456 | 10 |
| 5 | 100 | 2.52 s | 1,637,633,456,077 | 10 | 2.35 s | 1,637,685,126,853 | 10 |
| 6 | 1000 | 2.56 s | 157,670,606,267,497 | 10 | 2.33 s | 157,607,857,128,659 | 10 |
| 7 | 1000 | 2.53 s | 142,566,797,521,714 | 10 | 2.33 s | 142,506,480,917,534 | 10 |
| 8 | 1000 | 2.53 s | 149,452,839,752,862 | 10 | 2.35 s | 149,386,033,709,991 | 10 |
| 9 | 1000 | 2.53 s | 141,562,075,695,857 | 10 | 2.36 s | 141,514,537,466,255 | 10 |
| 10 | 1000 | 2.53 s | 145,336,031,424,106 | 10 | 2.34 s | 145,278,650,692,405 | 9 |
| **total** | | **25.4 s** | | **99/100** | **23.6 s** | | **98/100** |

Observations:

* **Wall time is flat in `n`** (2.51–2.56 s basic, 2.33–2.41 s stlam). The only thing that changes is the amount of useful work.
* The score difference is **one threshold on one test**: test 10’s 10-point threshold is 145,302,138,855,600; basic is +0.023 % above it, stlam is −0.016 % below it. Test 3’s 10-point threshold (200,495,008,992,328) is above both (best seen: 200,470.9e9 with the combined variant), so test 3 caps both at 9.
* Basic does **552.6 M evaluations** vs stlam’s **480 M** (15.1 % more), and uses **30.1 s vs 27.8 s of CPU** on test 10. Per evaluation, stlam actually uses ~6 % more CPU (57.9 vs 54.5 ns); its wall-time win comes from doing 13 % fewer evaluations.

---

## 3. Where the time goes

### 3.1 Per-iteration cost (single thread, n=1000)

| Component | ns/iter | Share of basic iteration |
|---|---:|---:|
| 2 bounded integer draws (`uniform_int_distribution`) | 3.0 | 8 % |
| Energy delta (original: 6 contributions + sort/unique), incl. draws | 21.5 | 59 % |
| — of which the 6-element `sort` + `unique` + branches | ≈ 9 | ≈ 25 % |
| `std::exp` + compare (on uphill moves) | 2.9 | 8 % |
| **Full basic iteration** | **36.6** | **100 %** |
| **Full stlam iteration** | **36.2** | 100 % |
| Basic, fast delta + fast RNG | 26.3 | 72 % |
| Basic, ultra delta (cached weights) | 25.7 | 70 % |
| stlam, fast delta + fast RNG | 24.8 | 69 % |

The remaining ~39 % of a basic iteration is the acceptance machinery: `exp`, the uniform draw, the unpredictable accept/reject branch, and the **undo swap + state restore on rejection** (78 % of moves are rejected at the end of the schedule). This is why removing the sort alone gives 1.4×, not 2×: after the delta is optimized, the acceptance/undo path dominates.

The delta is **O(1) in `n`** (only 6 positions are affected), which is why runtime does not grow with `n`; the working set (`p` 2 KB + `a` 2 KB per thread) fits L1. Memory is **not** a bottleneck: RSS is 4.5–4.8 MiB, constant, and per-iteration cost at `n=12` (39.0 ns) is actually slightly *worse* than at `n=1000` (38.2 ns) because the `|i−j| ≤ 2` sort fallback is much more frequent on small `n`.

### 3.2 Parallel scaling

24 tasks × 5 M iterations (120 M total), same total work:

| Threads | basic wall | speedup | stlam wall | speedup |
|---:|---:|---:|---:|---:|
| 1 | 4.39 s | 1.00× | 4.37 s | 1.00× |
| 2 | 2.38 s | 1.85× | 2.31 s | 1.89× |
| 3 | 1.61 s | 2.73× | — | — |
| 4 | 1.24 s | 3.54× | 1.18 s | 3.70× |
| 6 | 0.886 s | 4.95× | 0.862 s | 5.07× |
| 8 | 0.728 s | 6.03× | 0.712 s | 6.14× |
| 12 | 0.596 s | **7.37×** | 0.544 s | **8.03×** |
| 24 | 0.594 s | 7.39× | 0.569 s | 7.68× |

* The process gets **7.4×/8.0×**, not 12×, because there are only **6 physical cores**. SMT adds 1.49× (basic) / 1.58× (stlam) over 6 threads, and 24 threads adds nothing (slightly hurts stlam).
* `hardware_concurrency()` returns 12, so both codes launch 12 workers and 24 tasks — **two sequential waves**. The second wave does not start until the first finishes, so wall time is ~2× the per-task time. This is a structural cost, not a CPU limitation.

### 3.3 Fixed budget vs problem size

Iterations needed by a **single task** to reach the 10-point threshold (seed 1):

| Test | n | basic | adaptive-`T0` basic | stlam |
|---|---:|---:|---:|---:|
| 1 | 12 | 5,526,762 | **13,579** | **11,710** |
| 2 | 18 | 10,542,574 | **180,050** | 725,180 |
| 4 | 100 | 10,022,776 | **38,583** | 97,464 |
| 10 | 1000 | **13,588,351** | 22,238,060 | not reached in 20 M (single run) |

Both programs always run 23.03 M / 20 M iterations per task, so:

* `n=12`: basic spends 24 % of its schedule to reach the optimum; adaptive `T0` spends 0.06 %. Wall-time-wise, with 12 tasks in parallel, the optimum is available after ~0.2 s (basic) or ~0.5 ms (adaptive), but the program runs 2.5 s.
* `n=100`: basic needs 43 % of its schedule; adaptive `T0` 0.17 %.
* `n=1000`: basic needs 59 % to reach the 10-point threshold, and further iterations only buy ~0.02 % value. Adaptive `T0` is worse for this metric (96 %) but final quality at 46 M is tied.

The root cause is the **fixed temperature range**. A random permutation has value ≈2.2e10 at `n=12`, ≈6.5e11 at `n=100`, ≈6.2e13 at `n=1000`, but `kStart` is always 1e13:

| n | random-permutation energy | `T0 / E0` |
|---:|---:|---:|
| 12 | ~2.2e10 | **450×** |
| 100 | ~6.5e11 | 15× |
| 1000 | ~6.2e13 | 0.16× |

At `n=12` the first ~21 % of the schedule is spent at temperatures far above the energy scale (every move accepted), and the optimum is only found when `T` falls to ~1e10 around iteration 5.5 M. `sa_stlam` avoids this by estimating `T0` from a short random walk.

### 3.4 Schedule shape

Temperature and acceptance-rate trace on test 10, `N=5 M`:

| fraction of run | 10 % | 20 % | 30 % | 40 % | 50 % | 60 % | 70 % | 80 % | 90 % | 100 % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| basic `T` | 1e12 | 1e11 | 1e10 | 1e9 | 1e8 | 1e7 | 1e6 | 1e5 | 1e4 | 1e3 |
| stlam `T` | 8.5e10 | 5.0e10 | 6.2e10 | 3.5e10 | 1.7e11 | 3.9e10 | 4.8e9 | 1.4e8 | 2.5e7 | ~0 |
| stlam accept | .475 | .414 | .421 | .428 | .450 | .424 | .192 | .034 | .006 | .002 |

Basic cools **monotonically** and spends the last ~30 % of the run at low `T` doing local search. The Lam controller holds acceptance near **44 %** (temperature ~1e11) for the first ~60–65 % of the budget, then freezes rapidly. That is why stlam is worse **per iteration** on `n=1000` but excellent on small `n` (its `T0` is already at the right scale).

Equal-iteration comparison on test 10 (12 tasks, 3 seeds, values ×1e9):

| iterations/task | basic | stlam | gap (stlam − basic) |
|---:|---:|---:|---:|
| 5 M | 145,097.2 | 144,838.9 | **−0.178 %** |
| 9 M | 145,185.2 | 145,110.1 | −0.052 % |
| 15 M | 145,297.0 | 145,209.4 | −0.060 % |
| 23 M | 145,324.7 | 145,284.9 | −0.027 % |
| 46 M | 145,414.1 | 145,376.2 | −0.026 % |

The gap is largest for short schedules (Lam’s high-`T` plateau) and shrinks to ~0.026 % for long ones.

### 3.5 Task structure: one wave beats two

At equal total work, 12 longer tasks consistently beat 24 shorter tasks (values ×1e9, test 10):

| total work | basic 12×N | basic 24×N/2 | gain | stlam 12×N | stlam 24×N/2 | gain |
|---:|---:|---:|---:|---:|---:|---:|
| 480 M | 145,385.7 | 145,324.1 | **+0.042 %** | 145,365.8 | 145,281.4 | **+0.058 %** |
| 1104 M | 145,454.1 | 145,415.1 | **+0.027 %** | 145,440.1 | 145,382.6 | **+0.040 %** |

SA needs a long cooling schedule; best-of-24 short runs does not compensate for halving each schedule. Since `kTasks = 24` and there are 12 threads, both programs are paying this cost for no reason.

---

## 4. Same time budget

### 4.1 As shipped: a cliff, not a trade-off

Neither program is time-aware. On test 10 the natural runtimes are **2.52 s (basic)** and **2.33 s (stlam)**, with a hard kill:

| time limit | sa_basic | sa_stlam |
|---:|---|---|
| 1.0 s | killed, 0 bytes | killed, 0 bytes |
| 2.0 s | killed, 0 bytes | killed, 0 bytes |
| 2.5 s | **killed, 0 bytes** | **completes, 98/100** |
| 3.0 s | completes, 99/100 | completes, 98/100 |

So in the narrow 2.33–2.52 s window, stlam’s 8 % shorter runtime is worth **98 points vs 0**. Outside that window the time budget is irrelevant: both finish, or both die. There is no graceful degradation.

### 4.2 Equal-time, time-scaled schedules

To compare *quality under a budget*, each schedule is stretched/compressed so its per-task iteration count fills the budget (two-pass calibration). Six n=1000 tests, 3 seeds, actual times ≈1.08 / 2.16 / 3.24 s. “rel %” = mean(value / 10-point threshold × 100).

| Budget | Variant | time | iters | score/10 | rel % |
|---:|---|---:|---:|---:|---:|
| 1 s | basic | 1.080 s | 208 M | 9.78 | 100.1270 |
| 1 s | stlam | 1.068 s | 216 M | 9.56 | 100.0948 |
| 1 s | basic_fast | 1.072 s | 296 M | 9.83 | 100.1482 |
| 1 s | stlam_fast | 1.086 s | 312 M | 9.83 | 100.1296 |
| 2 s | basic | 2.161 s | 417 M | 9.83 | 100.1755 |
| 2 s | stlam | 2.180 s | 439 M | 9.83 | 100.1571 |
| 2 s | basic_fast | 2.163 s | 599 M | 9.83 | 100.1907 |
| 2 s | stlam_fast | 2.158 s | 623 M | 9.83 | 100.1811 |
| 3 s | basic | 3.243 s | 628 M | 9.83 | 100.1979 |
| 3 s | stlam | 3.247 s | 658 M | 9.83 | 100.1842 |
| 3 s | basic_fast | 3.198 s | 888 M | 9.83 | 100.2152 |
| 3 s | stlam_fast | 3.151 s | 914 M | 9.83 | 100.2055 |

Per-test stlam-vs-basic gaps on the six n=1000 tests are **−0.002 % … −0.064 %** at 1 s, **−0.005 % … −0.032 %** at 2 s, **−0.002 % … −0.023 %** at 3 s (mean ≈ −0.02 %). Basic_fast vs basic is **+0.008 % … +0.034 %** (mean ≈ +0.017 %).

**Total score over all 10 tests** (single-pass calibration, 3 seeds):

| Budget | basic | stlam | basic_fast | stlam_fast |
|---:|---:|---:|---:|---:|
| 1 s | 98.3 | 97.7 | 98.3 | 98.0 |
| 2 s | 99.0 | 98.7 | 99.0 | 99.0 |
| 3 s | 99.0 | 99.0 | 99.0 | 99.0 |
| 0.5 s (tests 3,10 only) | 18.0/20 | 14.3/20 | 18.0/20 | 17.7/20 |
| 5 s (tests 3,10 only) | 19.0/20 | 19.0/20 | 19.0/20 | 19.0/20 |

At 0.5 s stlam is also hurt by the short-schedule plateau (equal-iteration data at 5 M shows basic +0.178 %), so the 14.3 is not only a calibration artifact.

### 4.3 Reading the gap

* At equal **time**, basic is ahead by **~0.014–0.032 %** objective value; stlam compensates for its worse schedule by doing ~5 % more iterations. The score difference is 0.3–0.6 points at 1 s, 0.3 at 2 s, 0 at 3 s.
* At equal **iterations**, basic is ahead by **~0.026 %** (long schedules) to **~0.18 %** (5 M schedules). So the schedule difference is real but small; the wall-time difference is what makes stlam competitive.
* At **natural** settings, the 1-point score gap (99 vs 98) is a threshold effect: basic is 0.023 % above test 10’s threshold, stlam 0.016 % below. Test 3’s threshold is above both, so neither can reach 100.
* The gap is much smaller than the shared losses: 1.5× from the delta, 0.03–0.06 % from the task split, 100–400× time-to-optimum on small `n` from the temperature scale.

---

## 5. Optimization experiments

All variants below were validated to produce the **same best value** as the original at the same seed/iteration count (tests 3, 6, 10; 552 M evaluations), except the adaptive/combined variants which intentionally change the schedule.

| Variant | ns/iter (1 thread) | 12×46 M wall | value (test 10) | note |
|---|---:|---:|---:|---|
| `sa_basic` (reference) | 36.6 | 2.82 s | 145,414.1e9 | — |
| fast delta + fast RNG | 26.3 | 2.01 s | 145,414.1e9 | **1.44×**, bit-identical |
| ultra delta (cached `a[p[i]]`, `p[i]·a[p[i]]`) | 25.7 | 1.88 s | 145,414.1e9 | **1.54×**, bit-identical |
| adaptive `T0` + ultra + fast RNG (“best”) | 25.6 | 1.84 s | 145,410.8e9 | 1.53×, small-`n` fix |
| best at equal time (66 M/task) | — | 2.65 s | **145,425.4e9** | +0.008 % vs basic on t10; +0.019 % avg over t3,6–9 |
| basic + `-ffast-math` (64 M/task) | 20.1 | 2.38 s (vs 2.76 s) | 145,421.4e9 | +16 % speed, same value |

Key points:

* **The sort removal is the single biggest micro-win.** Replacing `sort`+`unique` of the 6 affected positions with a disjoint fast path (`circular distance > 2`, which is >99 % of moves at n=1000), plus sentinel padding (`p[0]=p[n]`, `p[n+1]=p[1]`) and a Lemire RNG, drops the delta from 21.5 to 12.6 ns and the full iteration from 36.6 to 26.3 ns. At 12 threads this is **2.89 s → 2.01 s** on test 3 with identical values.
* **Caching weights** (`b[i]=a[p[i]]`, `w[i]=p[i]·b[i]`, contribution `w[i]·b[i-1]·b[i+1]`) drops the delta further to 11.0 ns, but the full iteration only improves to 25.7 ns because refreshing the two swapped positions adds work on every commit. Net 1.54×.
* **Adaptive `T0`** (estimate `ΔE` with a 2 k-step random walk, set `T0 = ΔE/0.0222`, keep geometric cooling) gives the small-`n` benefit without hurting n=1000: time-to-threshold improves from 5.53 M to 13.6 k (n=12), 10.5 M to 180 k (n=18), 10.0 M to 38.6 k (n=100); on five n=1000 tests the final value is within **−0.017 % … +0.006 %** of basic, and it is ~3.5 % faster per iteration.
* **One task per thread** is a free +0.03–0.06 % at equal work (table in §3.5). With 12 threads, use 12 tasks, not 24.
* **`-ffast-math`** buys another ~16 % on the full run with identical decisions on this data, but it changes floating-point semantics; `-march=native` alone is only 1–5 %.
* **Time-aware schedule scaling** removes the cliff: at a 3 s budget both codes reach 99/100 (stlam gains a point vs its 2.33 s natural run), and at 2 s basic stays at 99.0 vs stlam 98.7.

---

## 6. Conclusions and recommendations

### `src/sa_basic/main.cpp`

1. **Replace the 6-element `sort`/`unique`** with a disjoint fast path + sentinels. Biggest single win (1.44×, identical results).
2. **Scale `T0` to the energy scale** (adaptive start) instead of hard-coding 1e13. This removes the 450× mismatch at n=12 and the 100–400× time-to-optimum waste; n=1000 quality is unchanged.
3. **Set `kTasks = worker_count`** and size the per-task iteration budget from the available time. One wave, longer schedules: +0.03–0.06 % at equal work.
4. **Add a wall-clock deadline** and compress/stretch the cooling ratio to it. Without this, the program is a 2.5 s cliff: fine at 3 s, zero at 2.5 s.
5. **Track best-so-far** (currently only the final state is returned; stlam already does this). It matters for truncated runs and costs ~0.1 ns/iter amortized.

### `src/sa_stlam/main.cpp`

1. The **library abstraction is not a bottleneck**: the instrumented copy and the real library match bit-for-bit and run at the same ns/iteration as the hand-written code. Token-by-value and `Reject` are cheap.
2. Apply the **same delta/RNG optimization**; the Lam schedule arithmetic itself is only ~2 ns/iter.
3. The **Lam high-`T` plateau is the quality problem**: holding 44 % acceptance for 65 % of the budget is worse than geometric cooling on this problem, especially for short schedules (0.18 % at 5 M). Either retune the target acceptance/phase lengths for this landscape, or use the adaptive `T0` estimate and then cool geometrically.
4. **`Run()` needs a deadline-aware variant.** It currently takes a fixed evaluation count; under a time budget the caller must guess the count, and the self-tuning constants depend on it.
5. Use **12 tasks (one per thread)**, not 24.

### Shared

* The two implementations are **within ~0.02 % of each other in objective value at equal time**, and within 1 point of score at natural settings. The meaningful differences are **time** (stlam 8 % faster naturally; basic 1.5× faster after delta optimization) and **robustness to the time limit** (stlam survives 2.5 s, basic does not).
* The dominant costs are shared and fixable: **delta** (1.4–1.5× available), **two-wave task structure** (+0.03–0.06 %), **fixed iteration count independent of `n`** (up to 400× wasted work on small `n`), and **no time awareness** (cliff).
* A combined variant (adaptive `T0` + fast/ultra delta + one wave) reaches the same or better value **1.5× faster** than either shipped program, and with a deadline it degrades gracefully instead of dying.

### Caveats

* All numbers are for this 6-core/12-thread machine; on a CPU with a different core/SMT count the parallel scaling and the exact wall times will differ. The qualitative bottlenecks (delta, two waves, fixed budget, temperature scale) do not depend on the machine.
* Values vary ~0.01–0.03 % between seeds; score differences of 1 point near a threshold are not statistically strong, but the ordering was stable across 4 full evaluations and 3-seed sweeps.
* The equal-time comparison necessarily modifies the schedules (stretching cooling to the budget). That is the fair way to answer “same time budget”, but it is not the shipped behavior; the as-shipped behavior is the cliff in §4.1.
* `perf` counters were unavailable (`perf_event_paranoid=4`), so the breakdown uses isolated microbenchmarks and counters rather than hardware PMU data.

**Reproduction summary.** Baseline: `scripts/eval.sh sa_basic` / `sa_stlam` (4 repetitions). Component/thread/schedule measurements: an instrumented copy of both algorithms compiled with `-O3 -std=c++17 -pthread`, single-thread runs pinned with `taskset -c 0`, multi-thread runs with 12 workers, 3 seeds per configuration. The stlam dependency was built from the local checkout via `-DFETCHCONTENT_SOURCE_DIR_STLAM=/home/ubuntu/repo/self-tuning-lam-annealing-cpp`. Temporary experiment artifacts were removed; no tracked file was modified and no Git write operation was performed.

