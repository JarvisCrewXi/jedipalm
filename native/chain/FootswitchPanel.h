#pragma once
#include "Processor.h"
#include "PresetLibrary.h"
#include "HardwareTabs.h"
#include "../ui/PresetControls.h"

// The FOOTSWITCH key's panel, laid out the way the pedal counts: which pedal,
// then its banks as its display numbers them. Bank 1 (000 to 003) is always
// the amp channels, CH1 to CH3. Bank 2 and up (C+D on the pedal) put a preset
// on each switch: A 004, B 005, C 006, D 007, then A 008 and on.
class FootswitchPanel final : public juce::Component, private juce::Timer {
public:
    static constexpr int panelWidth = 480, panelHeight = 494;
    explicit FootswitchPanel(ChainProcessor& p) : processor(p) {
        setLookAndFeel(&look);
        addAndMakeVisible(device);
        device.getProperties().set("steel", true);
        device.onChange = [this] { pickDevice(); };
        for (auto* b : {&previous, &next}) {
            b->getProperties().set("steel", true);
            b->setWantsKeyboardFocus(false);
            addAndMakeVisible(b);
        }
        previous.setTooltip("The bank below (A+B on the pedal)");
        next.setTooltip("The bank above (C+D on the pedal)");
        previous.onClick = [this] { showBank(bank - 1); };
        next.onClick = [this] { showBank(bank + 1); };
        for (size_t i = 0; i < 4; ++i) {
            slot[i].getProperties().set("steel", true);
            slot[i].onChange = [this, i] { pickPreset(i); };
            addAndMakeVisible(slot[i]);
        }
        // Several Complete Chains in one host: the pedal plays the window opened
        // or clicked last. ALWAYS keeps this one playing from it as well.
        always.setTooltip("ALWAYS: this chain follows the footswitch even while another Complete Chain window has it, for a doubled part that changes with it");
        always.setToggleState(processor.footswitchFollowsAlways(), juce::dontSendNotification);
        always.onClick = [this] { processor.setFootswitchFollowsAlways(always.getToggleState()); repaint(); };
        addAndMakeVisible(always);
        fill();
        setSize(panelWidth, panelHeight);
        startTimerHz(10);
    }
    ~FootswitchPanel() override {
        stopTimer();
        if (!released && processor.footswitchLearning() >= 0) processor.learnFootswitch(-1);
        setLookAndFeel(nullptr);
    }
    // The editor is going. JUCE deletes this callout on the message loop's
    // next pass, and the host may delete the plugin before then: from here on
    // the panel never touches the processor again.
    void release() { stopTimer(); released = true; }
    bool isReleased() const { return released; }
    void resized() override {
        always.setBounds(362, 14, 100, 30);
        device.setBounds(96, 76, 366, 30);
        previous.setBounds(74, bankTop - 4, 30, 26);
        next.setBounds(146, bankTop - 4, 30, 26);
        for (int i = 0; i < 4; ++i) slot[size_t(i)].setBounds(112, rowTop + i * rowPitch, 350, 32);
    }
    void paint(juce::Graphics& g) override {
        const juce::Colour light(0xffe8f0ec), muted(0xff96b3b0), lime(0xffc4f477), amber(0xffe8b45a);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff22363a), 0, 0, juce::Colour(0xff0a1416), 0, float(getHeight()), false));
        g.fillAll();
        g.setColour(light);
        g.setFont(jedipalm::steel::caps(17.f));
        g.drawText("FOOTSWITCH", 18, 16, 300, 24, juce::Justification::centredLeft);
        const bool listening = processor.footswitchListening(), connected = listening && processor.footswitchConnected();
        g.setColour(connected ? lime : amber);
        g.fillEllipse(19.f, 51.f, 9.f, 9.f);
        g.setFont(juce::Font(juce::FontOptions(13.f)));
        g.drawText(!listening ? juce::String("Another Complete Chain window has the pedal. Click here to take it.")
                   : connected ? processor.footswitchDevice() + " connected" : juce::String("No pedal found: switch it on and connect it"),
                   36, 44, 426, 22, juce::Justification::centredLeft);
        g.setColour(muted);
        g.setFont(jedipalm::readable(jedipalm::steel::caps(10.f)));
        g.drawText("PEDAL", 18, 76, 70, 30, juce::Justification::centredLeft);

        // Bank 1: the amp channels, fixed. The one playing is lit.
        g.drawText("BANK 1  /  AMP CHANNELS", 18, tileTop - 22, 260, 14, juce::Justification::centredLeft);
        g.drawText("DISPLAY 000-003", 300, tileTop - 22, 162, 14, juce::Justification::centredRight);
        const int playing = processor.ampChannelGroup();
        for (int i = 0; i < 4; ++i) {
            const auto r = juce::Rectangle<float>(18.f + float(i) * 112.f, float(tileTop), 104.f, 56.f);
            const bool on = i == playing;
            g.setColour(juce::Colour(0xff0d1a1c));
            g.fillRoundedRectangle(r, 6.f);
            g.setColour(on ? lime : muted.withAlpha(.35f));
            g.drawRoundedRectangle(r.reduced(.5f), 6.f, on ? 1.6f : 1.f);
            g.setColour(on ? lime : light);
            g.setFont(jedipalm::steel::caps(18.f));
            g.drawText(letter(i), r.withTrimmedLeft(10).withHeight(30).toNearestInt(), juce::Justification::centredLeft);
            g.setColour(muted);
            g.setFont(juce::Font(juce::FontOptions(12.f)));
            g.drawText(display(i), r.withTrimmedRight(10).withHeight(30).toNearestInt(), juce::Justification::centredRight);
            g.setColour(on ? lime : light);
            g.setFont(juce::Font(juce::FontOptions(14.f)));
            g.drawText(juce::String(chain_presets::categories[size_t(i)]).replace(" - ", " "),
                       r.withTrimmedLeft(10).withTrimmedTop(28).withHeight(22).toNearestInt(), juce::Justification::centredLeft);
        }

        // The bank shown, and the preset on each of its switches.
        g.setColour(muted);
        g.setFont(jedipalm::readable(jedipalm::steel::caps(10.f)));
        g.drawText("BANK", 18, bankTop, 52, 18, juce::Justification::centredLeft);
        g.drawText("/  PRESETS", 186, bankTop, 120, 18, juce::Justification::centredLeft);
        g.drawText("DISPLAY " + display(first()) + "-" + display(first() + 3), 300, bankTop, 162, 18, juce::Justification::centredRight);
        g.setColour(light);
        g.setFont(jedipalm::steel::caps(18.f));
        g.drawText(juce::String(bank), 104, bankTop - 4, 42, 26, juce::Justification::centred);
        for (int i = 0; i < 4; ++i) {
            const int y = rowTop + i * rowPitch;
            g.setColour(light);
            g.setFont(jedipalm::steel::caps(20.f));
            g.drawText(letter(i), 18, y, 30, 32, juce::Justification::centredLeft);
            g.setColour(muted);
            g.setFont(juce::Font(juce::FontOptions(13.f)));
            g.drawText(display(first() + i), 50, y, 56, 32, juce::Justification::centredLeft);
        }
        g.setColour(muted);
        g.setFont(juce::Font(juce::FontOptions(12.f)));
        g.drawFittedText("C+D on the pedal: the next bank. A+B: back down. Its display shows the number.\n"
                         "B+C or bank 11 (040): looper. A rec, B play/stop, C undo, D mute newest.\n"
                         "Mac: connect the pedal in Audio MIDI Setup (Bluetooth) or by USB.",
                         18, getHeight() - 58, getWidth() - 36, 54, juce::Justification::topLeft, 3);
    }

private:
    static constexpr int tileTop = 146, bankTop = 228, rowTop = 262, rowPitch = 42;
    static constexpr int lastBank = chain_footswitch::Settings::lastProgram / 4 + 1;   // 10: PC 36 to 39
    ChainProcessor& processor;
    jedipalm::PresetLook look;
    juce::ComboBox device;
    chain_ui::LampKey always{"ALWAYS"};
    jedipalm::PresetActionButton previous{"<"}, next{">"};
    std::array<juce::ComboBox, 4> slot;
    juce::StringArray devices;
    std::vector<ChainProcessor::PresetEntry> presets;
    int bank = 2;

    static juce::String letter(int i) { return juce::String::charToString(juce::juce_wchar('A' + i)); }
    static juce::String display(int program) { return juce::String(program).paddedLeft('0', 3); }
    int first() const { return (bank - 1) * 4; }

    void fill() {
        const auto& s = processor.footswitchSettings();
        device.clear(juce::dontSendNotification);
        device.addItem("Any M-Vave pedal (automatic)", 1);
        devices.clear();
        for (const auto& d : juce::MidiInput::getAvailableDevices()) devices.addIfNotAlreadyThere(d.name);
        if (s.device.isNotEmpty()) devices.addIfNotAlreadyThere(s.device);
        for (int i = 0; i < devices.size(); ++i) device.addItem(devices[i], i + 2);
        device.setSelectedId(s.device.isEmpty() ? 1 : devices.indexOf(s.device) + 2, juce::dontSendNotification);
        presets = processor.presetMenuOrder();
        showBank(bank);
    }
    // Each switch's list: every preset under its channel. A switch with none
    // put on it shows the one it loads anyway, the menu's in order.
    void showBank(int b) {
        bank = juce::jlimit(2, lastBank, b);
        previous.setEnabled(bank > 2);
        next.setEnabled(bank < lastBank);
        const auto& s = processor.footswitchSettings();
        for (size_t i = 0; i < 4; ++i) {
            const int program = first() + int(i);
            const auto chosen = s.presetFor(program);
            auto& box = slot[i];
            box.clear(juce::dontSendNotification);
            int group = -1, selected = 0;
            for (size_t k = 0; k < presets.size(); ++k) {
                if (presets[k].group != group) { group = presets[k].group; box.addSectionHeading(chain_presets::categories[size_t(group)]); }
                box.addItem(presets[k].name, int(k) + 1);
                // The player's own chain over a factory one of the same name, as the switch loads it.
                if (chosen.isNotEmpty() ? presets[k].name == chosen && (selected == 0 || presets[k].factory < 0) : int(k) == program - 4) selected = int(k) + 1;
            }
            if (chosen.isNotEmpty() && selected == 0) { box.addItem(chosen + " (missing)", 9999); selected = 9999; }
            box.setTextWhenNothingSelected("No preset this far down the list");
            box.setSelectedId(selected, juce::dontSendNotification);
            box.setTooltip("Switch " + letter(int(i)) + " in bank " + juce::String(bank) + " (display " + display(program) + ") loads this preset");
        }
        repaint();
    }
    void pickDevice() {
        auto s = processor.footswitchSettings();
        const int id = device.getSelectedId();
        s.device = id <= 1 ? juce::String() : devices[id - 2];
        processor.setFootswitchSettings(s);
    }
    void pickPreset(size_t i) {
        const int id = slot[i].getSelectedId();
        if (id == 9999 || id < 1 || size_t(id - 1) >= presets.size()) return;
        auto s = processor.footswitchSettings();
        s.setPresetFor(first() + int(i), presets[size_t(id - 1)].name);
        processor.setFootswitchSettings(s);
    }
    void timerCallback() override { always.setToggleState(processor.footswitchFollowsAlways(), juce::dontSendNotification); repaint(); }
    bool released = false;
};
