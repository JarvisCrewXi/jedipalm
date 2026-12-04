#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include "../ui/UserDataPaths.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

// A MIDI footswitch for Complete Chain: an M-Vave Chocolate (it calls itself
// "FootCtrl" over Bluetooth and "SINCO", its Jieli chip, over USB), or any
// pedal the player picks. Its four
// switches work the same everywhere:
//   TAP   switch n  picks amp channel n (CH1, CH1.5, CH2, CH3) the moment it goes down;
//   HOLD  switch n  loads the preset the player has put on it.
// The chain opens the pedal itself instead of taking MIDI from the host, so
// this works in the standalone app and in every plugin format (Logic gives an
// AU effect no MIDI at all). What each switch sends is learnt by pressing it.
// Out of the box a Chocolate Plus sends Program Change 0 to 3 on channel 1 as
// each switch goes down, and nothing as it comes up (measured), so taps work
// at once. Its bank up (C+D) makes them send PC 4 to 39, four to a bank, and
// each of those loads the preset the player put on it in FOOTSWITCH (by
// default the PRESETS menu's, in order: bank 2 its first four, bank 3 the
// next). Bank 1, PC 0 to 3, is always the amp channels. A hold
// needs the release: set the switches to momentary CC in M-Vave's app and
// learn them, and holds work too.
namespace chain_footswitch {
inline bool isKnownPedal(const juce::String& name) {
    for (auto* n : {"FootCtrl", "Chocolate", "M-VAVE", "SINCO"}) if (name.containsIgnoreCase(n)) return true;
    return false;
}

struct Trigger {
    enum Kind { none, cc, note, program };
    Kind kind = none;
    int number = 0;
    // Whether a message is this switch going down (+1), coming up (-1) or
    // neither (0). A program change has no release, so it can only tap.
    int edge(const juce::MidiMessage& m) const {
        switch (kind) {
            case cc: return m.isController() && m.getControllerNumber() == number ? (m.getControllerValue() >= 64 ? 1 : -1) : 0;
            case note: return (m.isNoteOn() || m.isNoteOff()) && m.getNoteNumber() == number ? (m.isNoteOn() ? 1 : -1) : 0;
            case program: return m.isProgramChange() && m.getProgramChangeNumber() == number ? 1 : 0;
            default: return 0;
        }
    }
    // A switch being learnt is whatever goes down next.
    static Trigger from(const juce::MidiMessage& m) {
        if (m.isController() && m.getControllerValue() >= 64) return {cc, m.getControllerNumber()};
        if (m.isNoteOn()) return {note, m.getNoteNumber()};
        if (m.isProgramChange()) return {program, m.getProgramChangeNumber()};
        return {};
    }
    juce::String describe() const {
        switch (kind) {
            case cc: return "CC " + juce::String(number);
            case note: return "NOTE " + juce::String(number);
            case program: return "PC " + juce::String(number);
            default: return "-";
        }
    }
    bool operator==(const Trigger& o) const { return kind == o.kind && number == o.number; }
};

// The player's footswitch setup: one for the whole computer, not per preset.
struct Settings {
    juce::String device;                      // empty: any M-Vave pedal
    std::array<Trigger, 4> switches{{{Trigger::program, 0}, {Trigger::program, 1}, {Trigger::program, 2}, {Trigger::program, 3}}};
    std::array<juce::String, 4> hold;         // bank 2's presets (PC 4 to 7), which a held switch loads too
    std::map<int, juce::String> banks;        // banks 3 to 10: preset names by program number (8 to 39)
    int holdMs = 600;
    // Eleven banks, display 000 to 043: the amp channels, nine of presets (36
    // switches) and the looper. The pedal counts on past 043; the chain ignores those.
    static constexpr int firstBankProgram = 4, lastProgram = 39, looperFirstProgram = 40, looperLastProgram = 43;
    // The preset a program change loads; empty: the PRESETS menu's in order.
    juce::String presetFor(int program) const {
        if (program >= 4 && program < 8) return hold[size_t(program - 4)];
        const auto it = banks.find(program);
        return it == banks.end() ? juce::String() : it->second;
    }
    void setPresetFor(int program, const juce::String& name) {
        if (program >= 4 && program < 8) hold[size_t(program - 4)] = name;
        else if (program >= 8 && program <= lastProgram) { if (name.isEmpty()) banks.erase(program); else banks[program] = name; }
    }

    // An M-Vave pedal has a different name over USB (SINCO) and Bluetooth
    // (FootCtrl). The device picked by name is used while it is there; when
    // it is not, a picked M-Vave pedal is followed to its other name, so a
    // pedal set up on the cable keeps working when it goes wireless. Any
    // other device is matched exactly.
    bool wants(const juce::String& name, bool pickedPresent) const {
        if (device.isEmpty()) return isKnownPedal(name);
        if (pickedPresent || !isKnownPedal(device)) return name == device;
        return isKnownPedal(name);
    }
    static juce::File defaultFile() { return jedipalm::userDataFolder("Complete Chain").getChildFile("Footswitch.xml"); }
    static Settings load(const juce::File& f) {
        Settings s;
        auto xml = juce::XmlDocument::parse(f);
        if (!xml || !xml->hasTagName("FOOTSWITCH")) return s;
        s.device = xml->getStringAttribute("device");
        s.holdMs = juce::jlimit(250, 3000, xml->getIntAttribute("holdMs", 600));
        for (auto* e = xml->getFirstChildElement(); e; e = e->getNextElement()) {
            if (e->hasTagName("BANK")) { s.setPresetFor(e->getIntAttribute("program", -1), e->getStringAttribute("preset")); continue; }
            const int i = e->getIntAttribute("index", -1);
            if (!e->hasTagName("SWITCH") || i < 0 || i > 3) continue;
            s.switches[size_t(i)] = {Trigger::Kind(juce::jlimit(0, 3, e->getIntAttribute("kind"))), juce::jlimit(0, 127, e->getIntAttribute("number"))};
            s.hold[size_t(i)] = e->getStringAttribute("hold");
        }
        return s;
    }
    bool save(const juce::File& f) const {
        juce::XmlElement xml("FOOTSWITCH");
        xml.setAttribute("device", device);
        xml.setAttribute("holdMs", holdMs);
        for (int i = 0; i < 4; ++i) {
            auto* e = xml.createNewChildElement("SWITCH");
            e->setAttribute("index", i);
            e->setAttribute("kind", int(switches[size_t(i)].kind));
            e->setAttribute("number", switches[size_t(i)].number);
            e->setAttribute("hold", hold[size_t(i)]);
        }
        for (const auto& [program, name] : banks) {
            auto* e = xml.createNewChildElement("BANK");
            e->setAttribute("program", program);
            e->setAttribute("preset", name);
        }
        return f.getParentDirectory().createDirectory().wasOk() && xml.writeTo(f);
    }
};

class Link;
// Several Complete Chains in one host would all play from one pedal: a press
// changed every track's chain, a looper switch ran every looper, and on
// Windows only one of them could open the pedal at all, whichever came first.
// The pedal goes to the chain whose window was opened or clicked last; the
// others close it, unless set to follow it always. Never clicked, the oldest
// has it. One per program: a standalone and a plugin both hear the pedal.
class Holders {
public:
    static Holders& shared() { static Holders h; return h; }
    void join(Link* l) { const juce::ScopedLock guard(lock); order.insert(order.begin(), l); }
    void leave(Link* l) { const juce::ScopedLock guard(lock); order.erase(std::remove(order.begin(), order.end(), l), order.end()); }
    void claim(Link* l) {
        { const juce::ScopedLock guard(lock);
          if (!order.empty() && order.back() == l) return;
          order.erase(std::remove(order.begin(), order.end(), l), order.end()); order.push_back(l); }
        rescanAll(l);
    }
    bool holds(const Link* l) const { const juce::ScopedLock guard(lock); return !order.empty() && order.back() == l; }
    void rescanAll(Link* last);   // message thread: the others let go first, so Windows lets the next one open it
private:
    juce::CriticalSection lock;
    std::vector<Link*> order;       // the holder last
};

// Watches for the pedal coming and going (a Bluetooth one connects whenever
// it is switched on) and hands what it sends to the message thread: a preset
// loads IRs, which must never happen on the MIDI or audio thread.
class Link final : private juce::MidiInputCallback, private juce::AsyncUpdater, private juce::Timer {
public:
    std::function<void(const juce::MidiMessage&)> onMessage;   // message thread
    std::function<bool(const juce::String&, bool)> wants;      // message thread: which devices to open (name, picked device present)
    std::function<juce::String()> picked;                    // the device picked by name; empty: none

    Link() { Holders::shared().join(this); startTimer(500); }
    ~Link() override {
        Holders::shared().leave(this);
        stopTimer();
        inputs.clear();                       // stops their callbacks before anything else goes
        cancelPendingUpdate();
    }
    bool connected() const { return !inputs.empty(); }
    juce::String deviceName() const { return inputs.empty() ? juce::String() : inputs.front()->getName(); }
    void rescan() { scan(); }
    // Whether this chain plays from the pedal: it has it, or follows it always.
    bool listening() const { return followAlways.load() || Holders::shared().holds(this); }
    bool holds() const { return Holders::shared().holds(this); }
    void claim() { Holders::shared().claim(this); }                    // message thread
    void setFollowAlways(bool on) { followAlways = on; }
    bool followsAlways() const { return followAlways.load(); }

private:
    std::atomic<bool> followAlways{false};
    std::vector<std::unique_ptr<juce::MidiInput>> inputs;
    juce::AbstractFifo fifo{64};
    std::array<juce::MidiMessage, 64> queue{};

    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m) override {
        if (!(m.isController() || m.isNoteOnOrOff() || m.isProgramChange())) return;
        const auto scope = fifo.write(1);
        if (scope.blockSize1 > 0) queue[size_t(scope.startIndex1)] = m;
        else if (scope.blockSize2 > 0) queue[size_t(scope.startIndex2)] = m;
        triggerAsyncUpdate();
    }
    void handleAsyncUpdate() override {
        const auto scope = fifo.read(fifo.getNumReady());
        const bool live = listening();   // a press already queued when another chain took the pedal goes nowhere
        scope.forEach([this, live](int index) { if (live && onMessage) onMessage(queue[size_t(index)]); });
    }
    void timerCallback() override { scan(); }
    // One pedal at a time. With a Chocolate on its cable and on Bluetooth at
    // once, both carry every press, and a looper switch would act twice.
    // The picked device comes first, then a cable over Bluetooth.
    void scan() {
        if (!listening()) { inputs.clear(); return; }
        const auto available = juce::MidiInput::getAvailableDevices();
        const auto pick = picked ? picked() : juce::String();
        const bool pickedPresent = pick.isNotEmpty() && std::any_of(available.begin(), available.end(), [&](auto& d) { return d.name == pick; });
        const juce::MidiDeviceInfo* best = nullptr;
        const auto rank = [&](const juce::MidiDeviceInfo& d) { return d.name == pick ? 0 : d.name.containsIgnoreCase("Bluetooth") ? 2 : 1; };
        for (const auto& d : available)
            if (wants && wants(d.name, pickedPresent) && (best == nullptr || rank(d) < rank(*best))) best = &d;
        inputs.erase(std::remove_if(inputs.begin(), inputs.end(), [&](auto& in) {
            return best == nullptr || in->getIdentifier() != best->identifier; }), inputs.end());
        if (best != nullptr && inputs.empty())
            if (auto in = juce::MidiInput::openDevice(best->identifier, this)) { in->start(); inputs.push_back(std::move(in)); }
    }
};
inline void Holders::rescanAll(Link* last) {
    std::vector<Link*> links;
    { const juce::ScopedLock guard(lock); links = order; }
    for (auto* l : links) if (l != last) l->rescan();
    if (last != nullptr) last->rescan();
}
}
