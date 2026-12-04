// Plays a WAV through a saved Complete Chain preset and writes the result, so a
// player's report ("this chain sounds gritty") can be measured stage by stage.
//
//   chain_render <preset.jpchain> <in.wav> <out.wav> [stage.param=value ...]
// stage is lifeblood, monolith, aftermath, revenant or spectre; value is in the
// parameter's own units (dB, %, 0/1). e.g. aftermath.densityOn=0 monolith.bypass=1
// mode=0|1|2 picks Monolith's captures (Quality, CPU Efficiency, Balanced)
// for this run only; the saved machine-wide mode is left alone.
// switch=<preset.jpchain>@<seconds> recalls a second chain mid-render, as a
// footswitch does, to hear how the chain gets from one tone to the next.
// dump=<file> writes the chain's state at the end, to compare two runs.
// save=<file> name=<Name> writes the chain as set up here (preset, route and
// parameters, before any audio) as a preset under that name: how a new
// factory chain is dialled in from an existing one and then auditioned.
// route=standard|before35|<ten names, comma-separated> sets the order of the
// amp and pedals (Routing.h), e.g. route=amp,velvet,chorus,flanger,delay,
// tremolo,wraith,doppel,phantom,banshee.
// autolevel=0|1 turns AUTO LEVEL off or on for this run (default: as saved);
// levels=<file> keeps what it learns there (default: forgotten after the run).
// A mono input feeds the guitar input; the render runs at the file's rate.
#include "Processor.h"
#include "PresetLibrary.h"
#include "EngineMode.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>

int main(int argc, char** argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: chain_render preset.jpchain in.wav out.wav [stage.param=value ...]\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI gui;
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(juce::File(juce::String(argv[2]))));
    if (!reader) { std::fprintf(stderr, "cannot read %s\n", argv[2]); return 1; }
    const double rate = reader->sampleRate; constexpr int block = 128;
    const int length = int(reader->lengthInSamples);
    juce::AudioBuffer<float> in(int(reader->numChannels), length); reader->read(&in, 0, length, 0, true, true);

    ChainProcessor chain;
    for (int a = 4; a < argc; ++a) if (juce::String(argv[a]).startsWith("levels=")) chain.useLevelStore(juce::File(juce::String(argv[a]).fromFirstOccurrenceOf("=", false, false)));
    std::optional<bool> autoLevel;
    if (auto r = chain.loadPreset(juce::File(juce::String(argv[1]))); r.failed()) { std::fprintf(stderr, "preset: %s\n", r.getErrorMessage().toRawUTF8()); return 1; }
    const char* names[] = {"lifeblood", "monolith", "aftermath", "revenant", "spectre"};
    juce::File switchTo, dumpTo, saveTo; juce::String saveName; int switchAt = -1;
    for (int a = 4; a < argc; ++a) {
        const juce::String arg(argv[a]);
        if (arg.startsWith("levels=")) continue;
        if (arg.startsWith("autolevel=")) { autoLevel = arg.fromFirstOccurrenceOf("=", false, false).getIntValue() != 0; continue; }
        if (arg.startsWith("dump=")) { dumpTo = juce::File(arg.fromFirstOccurrenceOf("=", false, false)); continue; }
        if (arg.startsWith("save=")) { saveTo = juce::File(arg.fromFirstOccurrenceOf("=", false, false)); continue; }
        if (arg.startsWith("name=")) { saveName = arg.fromFirstOccurrenceOf("=", false, false).trim(); continue; }
        if (arg.startsWith("switch=")) { const auto v = arg.fromFirstOccurrenceOf("=", false, false);
            switchTo = juce::File(v.upToLastOccurrenceOf("@", false, false)); switchAt = int(v.fromLastOccurrenceOf("@", false, false).getDoubleValue() * rate); continue; }
        if (arg.startsWith("route=")) { const auto v = arg.fromFirstOccurrenceOf("=", false, false);
            const auto r = v == "standard" ? std::optional(chain_routing::standard) : v == "before35" ? std::optional(chain_routing::before35) : chain_routing::parse(v);
            if (!r) { std::fprintf(stderr, "bad route %s\n", argv[a]); return 1; }
            chain.setRoute(*r); continue; }
        if (arg.startsWith("mode=")) { monolith::engineModeStore().store(arg.fromFirstOccurrenceOf("=", false, false).getIntValue()); continue; }
        const auto stage = arg.upToFirstOccurrenceOf(".", false, false), id = arg.fromFirstOccurrenceOf(".", false, false).upToFirstOccurrenceOf("=", false, false);
        const float value = arg.fromFirstOccurrenceOf("=", false, false).getFloatValue();
        bool set = false;
        for (int s = 0; s < ChainProcessor::stageCount; ++s) if (stage == names[s])
            for (auto* p : chain.stages[size_t(s)]->getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p); ranged && ranged->paramID == id) { ranged->setValueNotifyingHost(ranged->convertTo0to1(value)); set = true; }
        if (!set) { std::fprintf(stderr, "no parameter %s\n", argv[a]); return 1; }
    }
    if (autoLevel) chain.setAutoLevel(*autoLevel);
    if (saveTo != juce::File()) {
        if (saveName.isEmpty()) { std::fprintf(stderr, "save= needs name=\n"); return 1; }
        juce::MemoryBlock state; chain.getStateInformation(state);
        if (!chain_presets::renamed(state, saveName) || !saveTo.replaceWithData(state.getData(), state.getSize())) { std::fprintf(stderr, "cannot save %s\n", saveTo.getFullPathName().toRawUTF8()); return 1; }
    }
    chain.updateLevel(false);   // the settings as given
    chain.setRateAndBufferSizeDetails(rate, block); chain.prepareToPlay(rate, block);
    const int channels = std::max(chain.getTotalNumInputChannels(), chain.getTotalNumOutputChannels());
    juce::AudioBuffer<float> out(2, length), b(channels, block); juce::MidiBuffer midi;
    for (int at = 0; at < length; at += block) {
        const int n = std::min(block, length - at);
        if (switchAt >= 0 && at >= switchAt) { switchAt = -1;
            if (auto r = chain.loadPreset(switchTo); r.failed()) { std::fprintf(stderr, "switch: %s\n", r.getErrorMessage().toRawUTF8()); return 1; }
            if (autoLevel) chain.setAutoLevel(*autoLevel); }
        if ((at / block) % 32 == 0) chain.updateLevel(false);   // as the plugin's timer does
        b.clear();
        for (int c = 0; c < std::min(chain.getTotalNumInputChannels(), in.getNumChannels()); ++c) b.copyFrom(c, 0, in, c, at, n);
        juce::AudioBuffer<float> view(b.getArrayOfWritePointers(), channels, n);
        chain.processBlock(view, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom(c, at, b, std::min(c, chain.getTotalNumOutputChannels() - 1), 0, n);
    }
    const juce::File target{juce::String(argv[3])}; target.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(target), rate, 2, 32, {}, 0));
    if (!writer) return 3;
    writer->writeFromAudioSampleBuffer(out, 0, length);
    chain.updateLevel(false); chain.saveLevels();
    if (dumpTo != juce::File()) { juce::MemoryBlock state; chain.getStateInformation(state); dumpTo.replaceWithData(state.getData(), state.getSize()); }
    std::printf("{\"latency\":%d,\"inputs\":%d,\"outputs\":%d}\n", chain.getLatencySamples(), chain.getTotalNumInputChannels(), chain.getTotalNumOutputChannels());
}
