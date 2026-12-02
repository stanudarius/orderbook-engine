#include "book.hpp"
#include <benchmark/benchmark.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <random>
#include <string_view>
using namespace lob;
namespace {
constexpr int batch = 4096;
enum class Work { add, cancel, match, mixed };
std::vector<Command> workload(Work w) {
    std::vector<Command> commands;
    std::mt19937 rng(20261202);
    Id cancel = batch;
    for (int i=0; i<batch; ++i) {
        auto id = static_cast<Id>(batch + 1 + i);
        auto pick = rng()%100;
        if (w == Work::cancel || (w == Work::mixed && pick < 35))
            commands.push_back({Kind::cancel,cancel--,Side::buy,0,0});
        else if (w == Work::match || (w == Work::mixed && pick < 40))
            commands.push_back({Kind::market,id,Side::sell,0,1});
        else commands.push_back({Kind::gtc,id,Side::buy,100-static_cast<Price>(rng()%32),1});
    }
    return commands;
}
void seed(Book& book, Events& out) {
    for (int i=1;i<=batch;++i) {
        out.clear(); book.submit({Kind::gtc,static_cast<Id>(i),Side::buy,100,1},out);
    }
}
void measure(benchmark::State& state, Work w) {
    const auto commands = workload(w);
    for (auto _ : state) {
        Book book; Events out; seed(book,out);
        auto start = std::chrono::steady_clock::now();
        for (auto c : commands) { out.clear(); book.submit(c,out); benchmark::ClobberMemory(); }
        auto elapsed = std::chrono::steady_clock::now()-start;
        state.SetIterationTime(std::chrono::duration<double>(elapsed).count());
    }
    state.SetItemsProcessed(state.iterations()*batch);
}
void latency(Work w, std::string_view name) {
    const auto commands = workload(w); std::vector<long long> samples;
    for (int pass=0; pass<32; ++pass) {
        Book book; Events out; seed(book,out);
        for (auto c : commands) {
            out.clear();
            auto start = std::chrono::steady_clock::now();
            book.submit(c,out);
            auto end = std::chrono::steady_clock::now();
            samples.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(end-start).count());
        }
    }
    std::sort(samples.begin(),samples.end());
    std::cout << name;
    for (double p : {.50,.99,.999}) std::cout << ',' << samples[static_cast<size_t>(std::ceil(p*samples.size()))-1];
    std::cout << '\n';
}
}
int main(int argc,char** argv) {
    bool lat = argc == 2 && std::string_view(argv[1]) == "--latency";
    if (lat) std::cout << "workload,p50_ns,p99_ns,p99_9_ns\n";
    for (auto [w,name] : {std::pair{Work::add,"add"}, {Work::cancel,"cancel"},
                          {Work::match,"match"}, {Work::mixed,"mixed"}}) {
        if (lat) latency(w,name);
        else benchmark::RegisterBenchmark(name,measure,w)->UseManualTime();
    }
    if (!lat) { benchmark::Initialize(&argc,argv); benchmark::RunSpecifiedBenchmarks(); benchmark::Shutdown(); }
}
