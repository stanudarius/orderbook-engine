# Matching-engine measurements

Apple M4 MacBook Air, 10 CPU cores (4 performance, 6 efficiency), 24 GB RAM. Apple Clang 21.0.0, CMake Release, -O3 -DNDEBUG -std=c++20 -Wall -Wextra -Werror. Google Benchmark uses elapsed steady-clock time for batches of 4,096 commands. Setup, command generation and destruction are outside the timed interval. Each batch starts with 4,096 resting one-lot bids at 100 ticks. Adds distribute bids across 32 prices. Cancels remove seeded bids in reverse ID order. Matches sell one lot at market. The mixed generator uses a fixed seed and probabilities of 60% add, 35% cancel and 5% market. All three are valid operations in this workload.

Run ./build/book_bench --benchmark_min_time=0.15s and ./build/book_bench --latency. Latencies sample every command across 32 fresh batches (131,072 samples per workload) using two steady-clock reads. Quantiles use nearest rank. Apple clock quantization is visible around 41.7 ns. No thread affinity, isolated CPU, transport, disk or network is included. Small changes can be scheduling noise.

## Round 1 — reuse the price lookup

Pass the price-map lower bound from overflow validation into resting insertion. Advance the hint when a replacement removes its level.

| Workload | Baseline commands/s | Round 1 commands/s | Baseline p99 ns | Round 1 p99 ns |
|---|---:|---:|---:|---:|
| Add | 22,701,208 | 23,376,384 | 83 | 83 |
| Cancel | 55,277,902 | 54,975,652 | 42 | 42 |
| Match | 51,545,222 | 49,486,183 | 42 | 42 |
| Mixed | 27,116,712 | 27,232,296 | 84 | 84 |

Add throughput increased 3.0% in this run. The mixed improvement was 0.4%, with identical p99. Cancel and match throughput fell in independent timings of their unchanged paths.
