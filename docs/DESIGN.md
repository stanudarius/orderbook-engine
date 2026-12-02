# Matching engine design

One single-threaded C++20 engine owns the book for one instrument. The caller submits commands serially. Arrival order determines time priority, including when timestamps tie. Prices use positive integer ticks and sizes use positive integer lots. Order IDs are unique among live orders. Invalid prices, sizes, duplicate live IDs and aggregate overflow cause a rejection before any mutation.

## Execution rules

A buy takes the lowest eligible ask first. A sell takes the highest eligible bid first. At a price, the earliest resting order trades first, at its own price. A partial fill retains its queue position. A fully filled order leaves the book immediately.

| Command | Outcome |
| --- | --- |
| Limit GTC | Match through the limit price, then rest any remainder at the limit. |
| Market | Consume available opposite liquidity, then expire any remainder. |
| Limit IOC | Match through the limit and expire any remainder. |
| Limit FOK | Check aggregate eligible liquidity first. Fill the entire order immediately or expire it with zero trades and zero book changes. |
| Cancel | Remove the live remainder. An unknown ID is a no-op. |
| Modify | Validate a replacement price and size first. Remove the old remainder and submit a fresh GTC with the same ID and side. The size is the new outstanding quantity. Every replacement loses time priority, including a size decrease. An unknown ID is a no-op. |

## Storage and cost

Each side uses an ordered price map, descending for bids and ascending for asks. Its first entry is the best price. Each level holds an aggregate remaining quantity and a doubly linked FIFO list of resting orders stored by value. A hash table maps each live ID to its side, price-map iterator and list iterator. Stable nodes allow direct cancellation and avoid moving orders on a partial fill. Node allocation and pointer chasing are baseline costs to measure. The levels and IDs own no duplicate order payloads.

With L price levels on a side, adding a resting order takes O(log(L+1)) plus expected constant-time ID indexing. Cancel takes expected amortized O(1), including erasing an empty level by iterator. Matching k resting orders takes expected amortized O(k+1), plus insertion if a remainder rests. Modify costs one cancel plus one incoming limit order. FOK also scans up to L eligible levels in its preflight. Hash operations can degrade to linear time under collisions. Memory scales with live orders and price levels.

## Events and verification

The core performs no I/O. It emits ordered events into a caller-supplied output buffer. Each trade identifies maker, taker, price and executed lots. Level updates carry side, price and remaining aggregate, including zero on removal. Expiry events report unfilled lots. Replay and benchmark code consume the same command interface.

Catch2 examples cover price priority, FIFO across partial fills and replacements, multi-level sweeps, FOK atomicity and unknown-ID operations. A separate vector-based reference matcher scans orders by price and arrival sequence. A fixed-seed CI run compares events and resulting depth after each of at least one million operations, checks that the book is uncrossed and reconciles quantities across fills, cancellations, replacements, expiries and live remainders. Sanitizer runs cover the same command paths.
