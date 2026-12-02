#include "book.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
using namespace lob;
namespace {
bool read_record(std::istream& input, std::string& line) {
    if (!std::getline(input, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return true;
}
template<class T> T integer(std::string_view s) {
    T value{};
    auto [p, ec] = std::from_chars(s.data(),s.data()+s.size(),value);
    if (ec != std::errc{} || p != s.data()+s.size()) throw std::invalid_argument("invalid integer");
    return value;
}
Command parse(std::string_view line) {
    std::array<std::string_view,5> f;
    for (size_t i=0;i<f.size();++i) {
        auto comma = line.find(',');
        if ((comma == line.npos) != (i == f.size()-1)) throw std::invalid_argument("expected five fields");
        f[i] = line.substr(0,comma);
        if (comma != line.npos) line.remove_prefix(comma+1);
    }
    constexpr std::array names{"gtc","market","ioc","fok","cancel","modify"};
    auto kind = std::find(names.begin(), names.end(), f[0]);
    if (kind == names.end() || (f[2] != "buy" && f[2] != "sell")) throw std::invalid_argument("invalid kind or side");
    return {static_cast<Kind>(kind-names.begin()),integer<Id>(f[1]),f[2]=="buy"?Side::buy:Side::sell,integer<Price>(f[3]),integer<Qty>(f[4])};
}
}
int main(int argc,char** argv) {
    if (argc != 2) {std::cerr << "usage: replay EVENTS.csv\n"; return 2;}
    std::ifstream input(argv[1]); std::string line;
    if (!read_record(input,line) || line != "kind,id,side,price,size") {std::cerr<<"invalid CSV header\n";return 1;}
    Book book; Events out; size_t commands=0,trades=0,rejects=0;
    std::cout<<"maker,taker,price,lots\n";
    try {
        while (read_record(input,line)) {
            ++commands; out.clear(); book.submit(parse(line),out);
            for (auto e : out) {
                if (e.type == EventType::reject) ++rejects;
                if (e.type == EventType::trade) {
                    ++trades; std::cout<<e.maker<<','<<e.taker<<','<<e.price<<','<<e.size<<'\n';
                }
            }
        }
        if (input.bad()) throw std::runtime_error("read failed");
    } catch (const std::exception& e) {std::cerr<<"line "<<commands+1<<": "<<e.what()<<'\n';return 1;}
    std::cerr<<"commands="<<commands<<" trades="<<trades<<" rejects="<<rejects<<" levels="<<book.depth().size()<<'\n';
}
