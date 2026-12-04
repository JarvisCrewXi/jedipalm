// Plays a DI file through the Monolith engine on one channel, with the factory settings
// except Drive 10 / Boost 0 (the gain the captures were recorded at), writes the result
// and times every block. A build of 3.0's source (3d8dd84) rendered 3.0 for comparison.
//
//   monolith_a2_render <di.wav> <out.wav> <channel: 1 | 1.5 | 2 | 3> [start s] [length s] [mode]
// mode is quality, efficiency, or e.g. quality>efficiency@5 to switch 5 s in.
#include "Engine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: monolith_a2_render di.wav out.wav channel [start] [length]\n"); return 2; }
    const juce::String which(argv[3]);
    // DSP channel IDs: 0 = CH2 (modelled), 1 = CH3, 2 = CH1, 3 = CH1.5.
    const int channel = which == "1" ? 2 : which == "1.5" ? 3 : which == "2" ? 0 : 1;
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(juce::File(juce::String(argv[1]))));
    if (!reader || reader->sampleRate != 48000) { std::fprintf(stderr, "need a 48 kHz WAV\n"); return 1; }
    const double rate = 48000; constexpr int block = 128;
    const auto start = juce::int64((argc > 4 ? std::atof(argv[4]) : 0.0) * rate);
    const auto length = std::min<juce::int64>(reader->lengthInSamples - start, juce::int64((argc > 5 ? std::atof(argv[5]) : 1e9) * rate));
    juce::AudioBuffer<float> in(1, int(length)); reader->read(&in, 0, int(length), start, true, false);

    monolith::Engine amp; amp.prepare(rate, block);
    monolith::Settings s; s.ampChannel = channel;
    const juce::String mode(argc > 6 ? argv[6] : "quality");
    const auto modeOf = [](const juce::String& m) { return m.upToFirstOccurrenceOf("@", false, false).trim() == "efficiency" ? 1 : 0; };
    const int before = modeOf(mode.upToFirstOccurrenceOf(">", false, false));
    const int after = mode.contains(">") ? modeOf(mode.fromFirstOccurrenceOf(">", false, false)) : before;
    const auto switchAt = mode.contains("@") ? juce::int64(mode.fromFirstOccurrenceOf("@", false, false).getDoubleValue() * rate) : length;
    s.value[monolith::Drive] = 10; s.value[monolith::Boost] = 0;
    juce::AudioBuffer<float> out(2, int(length)), b(2, block);
    std::vector<double> times;
    for (int at = 0; at < length; at += block) {
        const int n = int(std::min<juce::int64>(block, length - at));
        b.clear(); b.copyFrom(0, 0, in, 0, at, n);
        s.engineMode = at >= switchAt ? after : before;
        const auto t0 = std::chrono::steady_clock::now();
        amp.process(b, 1, s);                               // a mono guitar, as Monolith sees it
        const auto t1 = std::chrono::steady_clock::now();
        if (n == block && at > rate) times.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        for (int c = 0; c < 2; ++c) out.copyFrom(c, at, b, c, 0, n);
    }
    const juce::File target{juce::String(argv[2])}; target.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(target), rate, 2, 32, {}, 0));
    if (!writer) return 3;
    writer->writeFromAudioSampleBuffer(out, 0, out.getNumSamples());
    std::sort(times.begin(), times.end()); double mean = 0; for (double t : times) mean += t; mean /= double(times.size());
    std::printf("{\"channel\":\"%s\",\"a2\":%d,\"latency\":%d,\"mean_us\":%.2f,\"median_us\":%.2f,\"p99_us\":%.2f,\"core_percent\":%.3f}\n",
                argv[3],
                1,
                amp.latency(), mean, times[times.size() / 2], times[size_t(times.size() * .99)], 100 * mean / (1e6 * block / rate));
}
