# Keep JUCE's device management, persistence and feedback protection, but expose
# individual hardware channels. Generate a standalone-only include overlay rather
# than changing the JUCE checkout or the AU/VST3 wrappers.
set(_standalone_header "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/modules/juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_standalone_header}")
file(READ "${_standalone_header}" _standalone_contents)
string(REPLACE "\r\n" "\n" _standalone_contents "${_standalone_contents}")
set(_paired_selector "(pluginHolder.processor.get() != nullptr && pluginHolder.processor->producesMidi()),\n                              true, false)")
string(FIND "${_standalone_contents}" "${_paired_selector}" _selector_position)
if(_selector_position EQUAL -1)
    message(FATAL_ERROR "JUCE standalone channel selector changed; review the individual-channel overlay.")
endif()
string(REPLACE "${_paired_selector}"
    "(pluginHolder.processor.get() != nullptr && pluginHolder.processor->producesMidi()),\n                              false, false) /* Monolith: individual hardware inputs/outputs */"
    _standalone_contents "${_standalone_contents}")
# Windows first-launch device policy, and 64 samples on a new install or a new
# version (StandaloneBuffer.h); AU/VST3 continue using their host's driver.
set(_audio_init "deviceManager.initialise (enableAudioInput ? inputChannels : 0,\n                                  outputChannels,\n                                  savedState.get(),\n                                  true,\n                                  preferredDefaultDeviceName,\n                                  preferredSetupOptions);")
string(FIND "${_standalone_contents}" "${_audio_init}" _audio_init_position)
if(_audio_init_position EQUAL -1)
    message(FATAL_ERROR "JUCE standalone initialisation changed; review Windows audio startup.")
endif()
string(REPLACE "${_audio_init}"
    "#if JUCE_WINDOWS\n        jedipalm::initialiseWindowsAudio (deviceManager, enableAudioInput ? inputChannels : 0, outputChannels, savedState.get(), preferredDefaultDeviceName, preferredSetupOptions);\n        #else\n        ${_audio_init}\n        #endif\n        if (jedipalm::defaultBufferOnNewVersion (deviceManager, settings.get(), JucePlugin_VersionString, &shouldMuteInput))\n            saveAudioDeviceState();"
    _standalone_contents "${_standalone_contents}")
string(REPLACE "#pragma once" "#pragma once\n#include \"${PROJECT_SOURCE_DIR}/native/ui/StandaloneBuffer.h\"\n#include \"${PROJECT_SOURCE_DIR}/native/ui/WindowsAudioStartup.h\"\n#include \"${PROJECT_SOURCE_DIR}/native/ui/SteelLook.h\"\n#include \"${PROJECT_SOURCE_DIR}/native/ui/About.h\""
    _standalone_contents "${_standalone_contents}")
# The Audio Setup window. No product takes MIDI, so it lists no MIDI inputs and
# offers no Bluetooth MIDI pairing (which needs a Bluetooth permission the apps
# do not ask for, and quit them when pressed). It is drawn in brushed steel,
# and labels each buffer size with the whole round trip a player hears.
function(_jedipalm_standalone_patch find replace why)
    string(FIND "${_standalone_contents}" "${find}" _position)
    if(_position EQUAL -1)
        message(FATAL_ERROR "JUCE standalone settings changed; review ${why}.")
    endif()
    string(REPLACE "${find}" "${replace}" _patched "${_standalone_contents}")
    set(_standalone_contents "${_patched}" PARENT_SCOPE)
endfunction()
_jedipalm_standalone_patch(
    "true,\n                              (pluginHolder.processor.get() != nullptr && pluginHolder.processor->producesMidi()),"
    "false /* JediPalm: no MIDI inputs */,\n                              (pluginHolder.processor.get() != nullptr && pluginHolder.processor->producesMidi()),"
    "the hidden MIDI inputs")
# A guitar app starts with its input on. JUCE mutes it by default against a
# laptop's microphone feeding its speakers, which a player on headphones or
# monitors hears as silence on first launch (the box is in Audio Setup).
_jedipalm_standalone_patch("shouldMuteInput = ! isInterAppAudioConnected();"
    "shouldMuteInput = false; // JediPalm: unmuted by default" "the input mute default")
_jedipalm_standalone_patch("settings->getBoolValue (\"shouldMuteInput\", true)"
    "settings->getBoolValue (\"shouldMuteInput\", false)" "the saved input mute default")
# Four dropouts in a minute step the buffer up, to 128 at most (StandaloneBuffer.h).
_jedipalm_standalone_patch("        reloadPluginState();\n        startPlaying();\n"
    "        reloadPluginState();\n        startPlaying();\n        bufferGuard = std::make_unique<jedipalm::BufferGuard> (deviceManager, [this] { saveAudioDeviceState(); });\n"
    "the buffer guard")
_jedipalm_standalone_patch("        stopTimer();\n\n        handleDeletePlugin();"
    "        stopTimer();\n        bufferGuard.reset();\n\n        handleDeletePlugin();" "the buffer guard's shutdown")
_jedipalm_standalone_patch("    std::unique_ptr<FileChooser> stateFileChooser;\n    ScopedMessageBox messageBox;"
    "    std::unique_ptr<FileChooser> stateFileChooser;\n    ScopedMessageBox messageBox;\n    std::unique_ptr<jedipalm::BufferGuard> bufferGuard;" "the buffer guard member")
_jedipalm_standalone_patch("TRANS (\"Audio/MIDI Settings\")" "TRANS (\"Audio Setup\")" "the Audio Setup title")
_jedipalm_standalone_patch("TRANS (\"Audio/MIDI Settings...\")" "TRANS (\"Audio Setup...\")" "the Audio Setup menu item")
_jedipalm_standalone_patch(
    "        StandalonePluginHolder& owner;\n        AudioDeviceSelectorComponent deviceSelector;\n        Label shouldMuteLabel;\n        ToggleButton shouldMuteButton;\n        bool isResizing = false;"
    "        jedipalm::SteelLook steelLook; // first made, last destroyed\n        StandalonePluginHolder& owner;\n        AudioDeviceSelectorComponent deviceSelector;\n        Label shouldMuteLabel;\n        ToggleButton shouldMuteButton;\n        bool isResizing = false;\n        std::unique_ptr<jedipalm::RoundTripLabels> roundTrip;"
    "the Audio Setup look")
_jedipalm_standalone_patch(
    "            setOpaque (true);\n\n            shouldMuteButton.setClickingTogglesState (true);"
    "            setOpaque (true);\n            setLookAndFeel (&steelLook);\n            roundTrip = std::make_unique<jedipalm::RoundTripLabels> (deviceSelector, deviceManagerToUse, owner.processor.get());\n\n            shouldMuteButton.setClickingTogglesState (true);"
    "the Audio Setup look")
_jedipalm_standalone_patch(
    "        void paint (Graphics& g) override\n        {\n            g.fillAll (getLookAndFeel().findColour (ResizableWindow::backgroundColourId));\n        }"
    "        ~SettingsComponent() override\n        {\n            roundTrip.reset();\n            setLookAndFeel (nullptr);\n        }\n\n        void paint (Graphics& g) override\n        {\n            jedipalm::SteelLook::paintPanel (g, getLocalBounds());\n        }"
    "the Audio Setup background")
# Steinberg's ASIO compatible logo and attribution (About.h) along the foot of
# Audio Setup, where ASIO is chosen and set up, in the Windows standalones; and
# an About box at the end of the Options menu, which carries them too.
_jedipalm_standalone_patch("            addAndMakeVisible (deviceSelector);\n"
    "            addAndMakeVisible (deviceSelector);\n           #if JEDIPALM_ASIO\n            addAndMakeVisible (asioNotice);\n           #endif\n" "the ASIO notice")
_jedipalm_standalone_patch("            deviceSelector.setBounds (r);"
    "           #if JEDIPALM_ASIO\n            asioNotice.setBounds (r.removeFromBottom (jedipalm::AsioNotice::height));\n           #endif\n            deviceSelector.setBounds (r);" "the ASIO notice's place")
_jedipalm_standalone_patch("            setSize (getWidth(), deviceSelector.getHeight() + extraHeight);"
    "            setSize (getWidth(), deviceSelector.getHeight() + extraHeight + (JEDIPALM_ASIO ? jedipalm::AsioNotice::height : 0));" "the ASIO notice's height")
_jedipalm_standalone_patch("        std::unique_ptr<jedipalm::RoundTripLabels> roundTrip;\n"
    "        std::unique_ptr<jedipalm::RoundTripLabels> roundTrip;\n        jedipalm::AsioNotice asioNotice;\n" "the ASIO notice member")
_jedipalm_standalone_patch("        m.addItem (4, TRANS (\"Reset to default state\"));\n"
    "        m.addItem (4, TRANS (\"Reset to default state\"));\n        m.addSeparator();\n        m.addItem (5, \"About \" + String (JucePlugin_Name) + \"...\");\n" "the About item")
_jedipalm_standalone_patch("            case 4:  resetToDefaultState(); break;\n"
    "            case 4:  resetToDefaultState(); break;\n            case 5:  jedipalm::showAboutWindow (this, JucePlugin_Name, JucePlugin_VersionString, JEDIPALM_ASIO); break;\n" "the About box")
# The audio footer under the plug-in (SteelLook.h's AudioFooter): device, rate,
# buffer and round trip, a click away from Audio Setup. The Complete Chain turns
# it off; its status bar does this.
_jedipalm_standalone_patch(".addedTo (BorderSize<int> { shouldShowNotification ? NotificationArea::height : 0, 0, 0, 0 });"
    ".addedTo (BorderSize<int> { shouldShowNotification ? NotificationArea::height : 0, 0, footerHeight(), 0 });" "the footer's border")
_jedipalm_standalone_patch("                setSize (rect.getWidth(), rect.getHeight() + extraHeight);"
    "                setSize (rect.getWidth(), rect.getHeight() + extraHeight + footerHeight());" "the footer's height")
_jedipalm_standalone_patch("                         rect.getHeight() + (shouldShowNotification ? NotificationArea::height : 0));"
    "                         rect.getHeight() + (shouldShowNotification ? NotificationArea::height : 0) + footerHeight());" "the footer's height")
_jedipalm_standalone_patch("                notification.setBounds (r.removeFromTop (NotificationArea::height));\n"
    "                notification.setBounds (r.removeFromTop (NotificationArea::height));\n\n            if (showFooter)\n                footer.setBounds (r.removeFromBottom (footerHeight()));\n" "the footer's place")
_jedipalm_standalone_patch("            addChildComponent (notification);\n"
    "            addChildComponent (notification);\n\n            if (showFooter)\n            {\n                footer.attach (owner.pluginHolder->deviceManager, owner.pluginHolder->processor.get(), [this] { owner.pluginHolder->showAudioSettingsDialog(); });\n                addAndMakeVisible (footer);\n            }\n" "the footer")
_jedipalm_standalone_patch("        NotificationArea notification;\n"
    "        NotificationArea notification;\n        jedipalm::AudioFooter footer;\n        bool showFooter = true;\n        int footerHeight() const { return showFooter ? jedipalm::AudioFooter::height : 0; }\n" "the footer member")
set(_standalone_include "${CMAKE_CURRENT_BINARY_DIR}/standalone-include")
file(MAKE_DIRECTORY "${_standalone_include}/juce_audio_plugin_client/Standalone")
file(WRITE "${_standalone_include}/juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h" "${_standalone_contents}")
target_include_directories(Monolith_Standalone BEFORE PRIVATE "${_standalone_include}")
