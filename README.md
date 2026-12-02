# C++20 limit order book

A single-writer price-time matcher for one instrument. Prices are integer ticks and quantities are integer lots. Trades execute at the resting price. Modify is a cancel-replace that loses queue position. See [the design](docs/DESIGN.md) for the full command and event contracts.

## Single-threaded benchmark

| Workload | Commands/s | p50 ns | p99 ns | p99.9 ns |
|---|---:|---:|---:|---:|
| Add | 26,450,919 | 41 | 42 | 416 |
| Cancel | 71,683,839 | 41 | 42 | 42 |
| Match | 59,562,415 | 41 | 42 | 83 |
| Mixed | 35,243,721 | 41 | 42 | 84 |

Measured on an Apple M4 with Apple Clang 21 and Release optimization. The mixed figure counts submitted commands, including cancellations. These in-process microbenchmarks exclude transport and replay I/O. See [measurements and both optimization rounds](docs/PERFORMANCE.md).

The pooled FIFO allocator increased mixed throughput **29.4%** over the previous implementation. Add p99.9 rose from 125 ns to 416 ns. The [first](https://github.com/stanudarius/orderbook-engine/pull/1) and [second](https://github.com/stanudarius/orderbook-engine/pull/2) optimization PRs record both sides of that trade-off.

```mermaid
flowchart LR
  CSV[CSV replay] --> Command
  Command --> Book[Matching engine]
  Book --> Bids[Bid map and FIFO queues]
  Book --> Asks[Ask map and FIFO queues]
  Book --> IDs[Live ID index]
  Book --> Events[Trades, depth, expiries and rejections]
```

## Build, test and replay

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
ctest --test-dir build --output-on-failure
BOOK_OPERATIONS=3000000 ./build/book_tests
python3 scripts/generate.py --count 10000 > orders.csv
./build/replay orders.csv > tape.csv
./build/book_bench --benchmark_min_time=0.15s
./build/book_bench --latency
```

CMake fetches Catch2 and Google Benchmark on initial configuration. CI runs one million fixed-seed operations in each of two builds, including combined ASan and UBSan. Locally the same seed ran for three million operations with zero differential mismatches. The reference keeps an arrival-ordered vector and searches it linearly for each match.

The CSV generator draws GTC, market, IOC, FOK, cancel and modify with probabilities 50%, 5%, 5%, 5%, 25% and 10%. Sides are equiprobable. Prices are uniform from 95 to 105, sizes from 1 to 25, and cancel/modify targets are sampled from the most recent 101 sequence numbers. Unknown targets exercise the no-op path. The default 10,000-command replay produced 5,069 trades, zero rejections and seven final levels.
