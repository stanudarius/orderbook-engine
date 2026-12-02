#include "book.hpp"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cstdlib>
#include <random>
using namespace lob;
namespace {
// Arrival order is vector order. No price levels, locators or engine helpers.
class Reference {
public:
    std::vector<Command> resting;
    Qty total(Side s, Price p) const {
        Qty q = 0;
        for (auto r : resting) if (r.side == s && r.price == p) q += r.size;
        return q;
    }
    Events submit(Command c) {
        Events e;
        auto found = std::find_if(resting.begin(), resting.end(), [&](auto r){return r.id == c.id;});
        auto depth = [&](Side s, Price p){e.push_back({EventType::depth,0,0,s,p,total(s,p)});};
        if (c.kind == Kind::cancel || c.kind == Kind::modify) {
            if (found == resting.end()) return e;
            c.side = found->side;
            if (c.kind == Kind::modify && (c.price <= 0 || !c.size))
                return {{EventType::reject,0,c.id,c.side,c.price,c.size}};
            Price p = found->price;
            resting.erase(found);
            depth(c.side,p);
            if (c.kind == Kind::cancel) return e;
            c.kind = Kind::gtc;
        } else if (found != resting.end() || !c.size || (c.kind != Kind::market && c.price <= 0)) {
            return {{EventType::reject,0,c.id,c.side,c.price,c.size}};
        }
        auto crosses = [&](Command r) {
            return c.side != r.side && (c.kind == Kind::market ||
                (c.side == Side::buy ? r.price <= c.price : r.price >= c.price));
        };
        if (c.kind == Kind::fok) {
            Qty available = 0;
            for (auto r : resting) if (crosses(r)) available += r.size;
            if (available < c.size) return {{EventType::expire,0,c.id,c.side,c.price,c.size}};
        }
        while (c.size) {
            auto best = resting.end();
            for (auto it = resting.begin(); it != resting.end(); ++it)
                if (crosses(*it) && (best == resting.end() ||
                    (c.side == Side::buy ? it->price < best->price : it->price > best->price))) best = it;
            if (best == resting.end()) break;
            auto [kind,id,side,p,size] = *best;
            Qty q = std::min(c.size,size);
            e.push_back({EventType::trade,id,c.id,side,p,q});
            c.size -= q;
            best->size -= q;
            if (!best->size) resting.erase(best);
            depth(side,p);
        }
        if (c.size && c.kind == Kind::gtc) { resting.push_back(c); depth(c.side,c.price); }
        else if (c.size) e.push_back({EventType::expire,0,c.id,c.side,c.price,c.size});
        return e;
    }
    std::vector<LevelView> snapshot() const {
        std::map<Price,Qty,std::greater<>> bids;
        std::map<Price,Qty> asks;
        for (auto r : resting) {
            if (r.side == Side::buy) bids[r.price] += r.size;
            else asks[r.price] += r.size;
        }
        std::vector<LevelView> result;
        for (auto [p,q] : bids) result.push_back({Side::buy,p,q});
        for (auto [p,q] : asks) result.push_back({Side::sell,p,q});
        return result;
    }
};
}
TEST_CASE("replacement goes behind a partially filled maker at its price") {
    Book b; Events e;
    for (Id id : {1,2}) b.submit({Kind::gtc,id,Side::sell,101,5},e);
    b.submit({Kind::market,3,Side::buy,0,2},e);
    b.submit({Kind::modify,1,Side::buy,101,1},e);
    e.clear();
    b.submit({Kind::market,4,Side::buy,0,6},e);
    REQUIRE(e[0].maker == 2);
    REQUIRE(e[0].size == 5);
    REQUIRE(e[2].maker == 1);
    REQUIRE(b.depth().empty());
}
TEST_CASE("failed FOK and unknown cancel preserve depth") {
    Book b; Events e;
    b.submit({Kind::gtc,1,Side::sell,10,3},e);
    auto before = b.depth(); e.clear();
    b.submit({Kind::fok,2,Side::buy,10,4},e);
    REQUIRE(e == Events{{EventType::expire,0,2,Side::buy,10,4}});
    e.clear(); b.submit({Kind::cancel,3,Side::buy,0,0},e);
    REQUIRE(e.empty()); REQUIRE(b.depth() == before);
}
TEST_CASE("level overflow rejects atomically") {
    Book b; Events e;
    b.submit({Kind::gtc,1,Side::buy,100,std::numeric_limits<Qty>::max()},e);
    b.submit({Kind::gtc,2,Side::buy,100,1},e);
    REQUIRE(e.back().type == EventType::reject);
    REQUIRE(b.depth().at(0).size == std::numeric_limits<Qty>::max());
}
TEST_CASE("fixed-seed differential stream") {
    Book b; Reference ref; std::mt19937_64 rng(20261202); Events actual;
    const char* count = std::getenv("BOOK_OPERATIONS");
    std::uint64_t n = count ? std::stoull(count) : 1000000;
    Qty previousTotal = 0;
    for (std::uint64_t i=0; i<n; ++i) {
        Kind k = static_cast<Kind>(rng()%6);
        Id id = rng()%128;
        if ((k == Kind::cancel || k == Kind::modify) && !ref.resting.empty() && rng()%4)
            id = ref.resting[rng()%ref.resting.size()].id;
        Command c{k,id,rng()%2 ? Side::buy : Side::sell,static_cast<Price>(96+rng()%9),rng()%16};
        auto old = std::find_if(ref.resting.begin(), ref.resting.end(), [&](Command r){ return r.id == id; });
        const bool known = old != ref.resting.end();
        const Qty removed = known && (k == Kind::cancel || k == Kind::modify) ? old->size : 0;
        actual.clear(); b.submit(c,actual);
        auto expected = ref.submit(c);
        auto observed = b.depth();
        if (actual != expected || observed != ref.snapshot()) FAIL("Mismatch at operation " << i);
        Qty after = 0, filled = 0, expired = 0;
        bool rejected = false;
        for (auto e : actual) {
            if (e.type == EventType::trade) filled += e.size;
            if (e.type == EventType::expire) expired += e.size;
            if (e.type == EventType::reject) rejected = true;
        }
        for (auto level : observed) after += level.size;
        Qty incoming = (k == Kind::cancel || (k == Kind::modify && !known)) ? 0 : c.size;
        if (rejected ? after != previousTotal :
            previousTotal + incoming != after + removed + 2*filled + expired)
            FAIL("Quantity imbalance at " << i);
        previousTotal = after;
        Price bid = 0;
        for (auto l : observed) {
            if (!l.size) FAIL("Empty level at " << i);
            if (l.side == Side::buy) bid = std::max(bid,l.price);
            else if (bid >= l.price) FAIL("Crossed at " << i);
        }
    }
    SUCCEED();
}
