#include "book.hpp"
#include <algorithm>
#include <iterator>

namespace lob {
void Book::remove(Location loc, Events& out) {
    auto& [price, level] = *loc.level;
    level.size -= loc.order->size;
    live_.erase(loc.order->id);
    level.orders.erase(loc.order);
    out.push_back({EventType::depth, 0, 0, loc.side, price, level.size});
    if (level.orders.empty()) levels(loc.side).erase(loc.level);
}
void Book::submit(Command c, Events& out) {
    auto existing = live_.find(c.id);
    bool replacing = c.kind == Kind::modify;
    if (c.kind == Kind::cancel) {
        if (existing != live_.end()) remove(existing->second, out);
        return;
    }
    if (replacing && existing == live_.end()) return;
    auto reject = [&] { out.push_back({EventType::reject, 0, c.id, c.side, c.price, c.size}); };
    if (replacing) { c.side = existing->second.side; c.kind = Kind::gtc; }
    if ((!replacing && existing != live_.end()) || c.size == 0 ||
        (c.kind != Kind::market && c.price <= 0)) { reject(); return; }
    auto& own = levels(c.side);
    auto hint = own.end();
    if (c.kind == Kind::gtc) {
        hint = own.lower_bound(c.price);
        if (hint != own.end() && hint->first == c.price) {
            Qty aggregate = hint->second.size;
            if (replacing && existing->second.level->first == c.price)
                aggregate -= existing->second.order->size;
            if (c.size > std::numeric_limits<Qty>::max() - aggregate) { reject(); return; }
        }
    }
    if (replacing) {
        // Removing the final order at the hint invalidates that iterator.
        if (existing->second.level == hint && hint->second.orders.size() == 1) ++hint;
        remove(existing->second, out);
    }
    Side other = c.side == Side::buy ? Side::sell : Side::buy;
    auto& opposite = levels(other);
    auto eligible = [&](Price p) {
        return c.kind == Kind::market || (c.side == Side::buy ? p <= c.price : p >= c.price);
    };
    if (c.kind == Kind::fok) {
        Qty need = c.size;
        for (const auto& [p, level] : opposite) {
            if (!eligible(p)) break;
            need -= std::min(need, level.size);
            if (!need) break;
        }
        if (need) { out.push_back({EventType::expire, 0, c.id, c.side, c.price, c.size}); return; }
    }
    while (c.size && !opposite.empty() && eligible(opposite.begin()->first)) {
        auto it = opposite.begin();
        auto& [p, level] = *it;
        auto& maker = level.orders.front();
        Qty traded = std::min(maker.size, c.size);
        out.push_back({EventType::trade, maker.id, c.id, other, p, traded});
        maker.size -= traded;
        c.size -= traded;
        level.size -= traded;
        out.push_back({EventType::depth, 0, 0, other, p, level.size});
        if (!maker.size) { live_.erase(maker.id); level.orders.pop_front(); }
        if (level.orders.empty()) opposite.erase(it);
    }
    if (!c.size) return;
    if (c.kind != Kind::gtc) {
        out.push_back({EventType::expire, 0, c.id, c.side, c.price, c.size});
        return;
    }
    auto it = own.try_emplace(hint, c.price, &order_memory_);
    auto& level = it->second;
    level.orders.push_back({c.id, c.size});
    level.size += c.size;
    live_.emplace(c.id, Location{c.side, it, std::prev(level.orders.end())});
    out.push_back({EventType::depth, 0, 0, c.side, c.price, level.size});
}
std::vector<LevelView> Book::depth() const {
    std::vector<LevelView> view;
    for (const auto& [p, l] : bids_) view.push_back({Side::buy, p, l.size});
    for (const auto& [p, l] : asks_) view.push_back({Side::sell, p, l.size});
    return view;
}
}
