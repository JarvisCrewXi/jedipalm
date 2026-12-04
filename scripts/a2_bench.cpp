// A2 comparison bench: runs one .nam model through the plugin's own NAM core the way
// Monolith's CapturedChannel does (48 kHz, prewarm on reset, 128-sample blocks), writes
// what it rendered, and times every block.
//
//   a2_bench <model.nam> <in.f32> <out.f32> [slimmable size 0..1] [timing passes]
//
// in/out are raw mono float32 at 48 kHz. Prints one JSON line: microseconds per block
// (mean, median, p99) and the share of one core at real time.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <vector>
#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"

int main(int argc, char** argv) {
    if (argc < 4) { std::cerr << "usage: a2_bench model.nam in.f32 out.f32 [slim] [passes]\n"; return 2; }
    const double slim = argc > 4 ? std::atof(argv[4]) : -1.0;
    const int passes = argc > 5 ? std::atoi(argv[5]) : 3;
    constexpr int block = 128; constexpr double rate = 48000;

    std::ifstream f(argv[1]); const auto config = nlohmann::json::parse(f);
    auto model = nam::get_dsp(config, nam::DspLoadOptions{false});
    if (slim >= 0) {
        auto* s = dynamic_cast<nam::SlimmableModel*>(model.get());
        if (!s) { std::cerr << "model is not slimmable\n"; return 1; }
        s->SetSlimmableSize(slim);
    }
    model->SetPrewarmOnReset(true);

    std::ifstream in(argv[2], std::ios::binary | std::ios::ate);
    const size_t n = size_t(in.tellg()) / sizeof(float); in.seekg(0);
    std::vector<float> x(n), y(n, 0.f); in.read(reinterpret_cast<char*>(x.data()), std::streamsize(n * sizeof(float)));

    std::vector<double> times; times.reserve(passes * (n / block + 1));
    for (int pass = 0; pass < passes; ++pass) {
        model->Reset(rate, block);                       // prewarms, as the plugin does
        for (size_t at = 0; at < n; at += block) {
            const int count = int(std::min<size_t>(block, n - at));
            float* ip = x.data() + at; float* op = y.data() + at;
            const auto t0 = std::chrono::steady_clock::now();
            model->process(&ip, &op, count);
            const auto t1 = std::chrono::steady_clock::now();
            if (count == block) times.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
    }
    std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char*>(y.data()), std::streamsize(n * sizeof(float)));

    std::vector<double> sorted = times; std::sort(sorted.begin(), sorted.end());
    double mean = 0; for (double t : times) mean += t; mean /= double(times.size());
    const double budget = 1e6 * block / rate;            // 2666.7 us per block at real time
    std::printf("{\"model\":\"%s\",\"slim\":%.2f,\"blocks\":%zu,\"mean_us\":%.2f,\"median_us\":%.2f,\"p99_us\":%.2f,"
                "\"core_percent\":%.3f,\"prewarm_samples\":%d}\n",
                argv[1], slim, times.size(), mean, sorted[sorted.size() / 2], sorted[size_t(sorted.size() * .99)],
                100 * mean / budget, model->GetPrewarmSamples());
}
