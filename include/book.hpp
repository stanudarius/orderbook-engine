#pragma once
#include <cstdint>
#include <limits>
#include <list>
#include <memory_resource>
#include <map>
#include <unordered_map>
#include <vector>

namespace lob {
using Id = std::uint64_t;
using Qty = std::uint64_t;
using Price = std::int64_t;
enum class Side { buy, sell };
enum class Kind { gtc, market, ioc, fok, cancel, modify };
enum class EventType { trade, depth, expire, reject };
struct Command { Kind kind; Id id; Side side; Price price; Qty size; };
struct Event {
    EventType type;
    Id maker, taker;
    Side side;
    Price price;
    Qty size;
    bool operator==(const Event&) const = default;
};
using Events = std::vector<Event>;
struct LevelView {
    Side side;
    Price price;
    Qty size;
    bool operator==(const LevelView&) const = default;
};
class Book {
    struct Order { Id id; Qty size; };
    using Queue = std::pmr::list<Order>;
    struct Level {
        explicit Level(std::pmr::memory_resource* resource) : orders(resource) {}
        Qty size = 0;
        Queue orders;
    };
    // A runtime comparator keeps iterator types identical for both sides.
    struct Priority {
        Side side;
        bool operator()(Price a, Price b) const { return side == Side::buy ? a > b : a < b; }
    };
    using Levels = std::map<Price, Level, Priority>;
    struct Location { Side side; Levels::iterator level; Queue::iterator order; };
    std::pmr::unsynchronized_pool_resource order_memory_;
    Levels bids_{Priority{Side::buy}}, asks_{Priority{Side::sell}};
    std::unordered_map<Id, Location> live_;
    Levels& levels(Side side) { return side == Side::buy ? bids_ : asks_; }
    void remove(Location loc, Events& out);
public:
    Book() = default;
    Book(const Book&) = delete;
    Book& operator=(const Book&) = delete;
    void submit(Command c, Events& out);
    std::vector<LevelView> depth() const;
};
}
