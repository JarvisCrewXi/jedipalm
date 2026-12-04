juce_add_plugin(CompleteChain
 ICON_BIG "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"
 ICON_SMALL "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"
 VERSION 4.0.0
 COMPANY_NAME "JediPalm" BUNDLE_ID "com.jedipalm.completechain"
 PLUGIN_MANUFACTURER_CODE JdPm PLUGIN_CODE JpCc
 FORMATS ${JEDIPALM_FORMATS} PRODUCT_NAME "JediPalm Complete Chain"
 IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
 IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE
 MICROPHONE_PERMISSION_ENABLED TRUE MICROPHONE_PERMISSION_TEXT "Complete Chain processes your guitar through Lifeblood, Monolith, Revenant, Spectre and Aftermath."
 AU_MAIN_TYPE kAudioUnitType_Effect VST3_CATEGORIES Fx)
juce_add_binary_data(ChainPresets NAMESPACE ChainPresetData HEADER_NAME ChainPresetData.h SOURCES
 presets/abyss-octave.jpchain
 presets/anvil-crunch.jpchain
 presets/blue-ember.jpchain
 presets/cathedral-air.jpchain
 presets/copper-lead.jpchain
 presets/crystal-glass.jpchain
 presets/delta-tremble.jpchain
 presets/grey-steel.jpchain
 presets/iron-rhythm.jpchain
 presets/meaty.jpchain
 presets/midnight-pulse.jpchain
 presets/pnuema.jpchain
 presets/razor-tight.jpchain
 presets/russells-chain.jpchain
 presets/rust-slap.jpchain
 presets/silver-chorus.jpchain
 presets/slow-burn.jpchain
 presets/smoke-lead.jpchain
 presets/tool.jpchain
 presets/velvet-clean.jpchain
 presets/void-horizon.jpchain
 presets/world-breaker.jpchain)
target_compile_definitions(CompleteChain PRIVATE JEDIPALM_EMBEDDED=1)
# The footswitch (Footswitch.h): Windows only lists paired Bluetooth MIDI
# devices through its WinRT MIDI API, which JUCE leaves off by default.
if(WIN32)
 target_compile_definitions(CompleteChain PUBLIC JUCE_USE_WINRT_MIDI=1)
endif()
set(chain_sources Processor.cpp Editor.cpp StatusBar.cpp
 ../Processor.cpp ../Editor.cpp ../AmpArtwork.cpp ../FactoryPresets.cpp ../UserPresets.cpp
 ../lifeblood/Processor.cpp ../lifeblood/Editor.cpp ../lifeblood/EqDisplay.cpp
 ../aftermath/Processor.cpp ../aftermath/Editor.cpp ../aftermath/Sculpt.cpp
 ../revenant/Processor.cpp ../revenant/Editor.cpp
 ../spectre/Processor.cpp ../spectre/Editor.cpp)
set(chain_libraries monolith_engine lifeblood_engine aftermath_engine revenant_engine spectre_engine
 MonolithAssets MonolithControlAssets LifebloodArtwork AftermathArtwork RevenantArtwork SpectreArtwork ChainPresets jedipalm_common juce::juce_audio_utils)
target_sources(CompleteChain PRIVATE ${chain_sources})
target_link_libraries(CompleteChain PRIVATE ${chain_libraries}
 PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
target_include_directories(CompleteChain_Standalone BEFORE PRIVATE "${PROJECT_BINARY_DIR}/standalone-include")
foreach(format IN LISTS JEDIPALM_FORMATS)
 target_link_libraries(CompleteChain_${format} PRIVATE monolith_nam_core)
 if(APPLE)
  add_custom_command(TARGET CompleteChain_${format} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${PROJECT_SOURCE_DIR}/licenses/nam-core" "$<TARGET_BUNDLE_DIR:CompleteChain_${format}>/Contents/Resources/ThirdParty/NAMCore")
 endif()
endforeach()
# The Complete Chain Instrument: the same chain with GUITAR in front of it,
# played from the host's MIDI. An instrument in Logic's and Cubase's
# instrument slots; the effect above is untouched, so every session that
# uses it still loads. Its standalone (MIDI inputs in Audio Setup) comes later.
set(instrument_formats ${JEDIPALM_FORMATS})
list(REMOVE_ITEM instrument_formats Standalone)
juce_add_plugin(CompleteChainInstrument
 ICON_BIG "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"
 ICON_SMALL "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"
 VERSION 4.0.0
 COMPANY_NAME "JediPalm" BUNDLE_ID "com.jedipalm.completechain.instrument"
 PLUGIN_MANUFACTURER_CODE JdPm PLUGIN_CODE JpCi
 FORMATS ${instrument_formats} PRODUCT_NAME "JediPalm Complete Chain Instrument"
 IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE
 IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE
 AU_MAIN_TYPE kAudioUnitType_MusicDevice VST3_CATEGORIES Instrument)
target_compile_definitions(CompleteChainInstrument PRIVATE JEDIPALM_EMBEDDED=1 JEDIPALM_CHAIN_INSTRUMENT=1)
if(WIN32)
 target_compile_definitions(CompleteChainInstrument PUBLIC JUCE_USE_WINRT_MIDI=1)
endif()
target_sources(CompleteChainInstrument PRIVATE ${chain_sources} ../guitar/Processor.cpp ../guitar/Editor.cpp)
target_link_libraries(CompleteChainInstrument PRIVATE ${chain_libraries} guitar_engine
 PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
foreach(format IN LISTS instrument_formats)
 target_link_libraries(CompleteChainInstrument_${format} PRIVATE monolith_nam_core)
 if(APPLE)
  add_custom_command(TARGET CompleteChainInstrument_${format} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${PROJECT_SOURCE_DIR}/licenses/nam-core" "$<TARGET_BUNDLE_DIR:CompleteChainInstrument_${format}>/Contents/Resources/ThirdParty/NAMCore")
 endif()
endforeach()
# The instrument whole: MIDI through GUITAR and every stage, its state, its routing.
juce_add_console_app(chain_instrument_check PRODUCT_NAME "Complete Chain Instrument checks")
target_sources(chain_instrument_check PRIVATE InstrumentCheck.cpp)
target_compile_definitions(chain_instrument_check PRIVATE JEDIPALM_CHAIN_INSTRUMENT=1)
target_link_libraries(chain_instrument_check PRIVATE CompleteChainInstrument guitar_engine monolith_engine lifeblood_engine aftermath_engine revenant_engine spectre_engine jedipalm_common monolith_nam_core juce::juce_audio_utils)
add_test(NAME complete_chain_instrument COMMAND chain_instrument_check)
# The built instrument bundle, hosted on its own.
juce_add_console_app(chain_instrument_bundle_check PRODUCT_NAME "Complete Chain Instrument bundle checks")
target_sources(chain_instrument_bundle_check PRIVATE InstrumentBundleCheck.cpp)
target_link_libraries(chain_instrument_bundle_check PRIVATE juce::juce_audio_utils)
target_compile_definitions(chain_instrument_bundle_check PRIVATE JUCE_PLUGINHOST_AU=$<BOOL:${APPLE}> JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
add_dependencies(chain_instrument_bundle_check CompleteChainInstrument_VST3)
if(APPLE)
 set(instrument_bundle "$<TARGET_BUNDLE_DIR:CompleteChainInstrument_VST3>")
else()
 set(instrument_bundle "$<TARGET_FILE:CompleteChainInstrument_VST3>")
endif()
add_test(NAME complete_chain_instrument_packaged COMMAND chain_instrument_bundle_check "${instrument_bundle}")

juce_add_console_app(chain_check PRODUCT_NAME "Complete Chain checks")
target_sources(chain_check PRIVATE Check.cpp)
target_link_libraries(chain_check PRIVATE juce::juce_cryptography CompleteChain monolith_engine lifeblood_engine aftermath_engine revenant_engine spectre_engine jedipalm_common monolith_nam_core juce::juce_audio_utils)
add_test(NAME complete_chain COMMAND chain_check)
# A saved chain played over a WAV, with stages or controls overridden: for
# measuring what a player hears. A tool, never shipped.
juce_add_console_app(chain_render PRODUCT_NAME "Complete Chain renderer")
target_sources(chain_render PRIVATE Render.cpp)
target_link_libraries(chain_render PRIVATE CompleteChain monolith_engine lifeblood_engine aftermath_engine revenant_engine spectre_engine jedipalm_common monolith_nam_core juce::juce_audio_utils)

# Extend the tested individual-channel JUCE overlay for this standalone only.
file(READ "${PROJECT_BINARY_DIR}/standalone-include/juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h" _chain_standalone)
# Keep the default single guitar input, but allow both hardware inputs in Setup.
# JUCE otherwise derives this limit from the mono default bus, not supported layouts.
set(_input_limit "maxNumInputs = jmax (0, bus->getDefaultLayout().size());")
string(FIND "${_chain_standalone}" "${_input_limit}" _input_limit_position)
if(_input_limit_position EQUAL -1)
 message(FATAL_ERROR "JUCE standalone input limit changed; review stereo setup overlay")
endif()
string(REPLACE "${_input_limit}" "maxNumInputs = jmax (2, bus->getDefaultLayout().size());" _chain_standalone "${_chain_standalone}")
string(REPLACE "namespace juce\n{" "#include \"${PROJECT_SOURCE_DIR}/native/ui/StandaloneControls.h\"\nnamespace juce\n{" _chain_standalone "${_chain_standalone}")
string(REPLACE "        reloadPluginState();" "        if (auto* chain = dynamic_cast<jedipalm::StandaloneControls*>(processor.get())) chain->attachAudioDevice(&deviceManager, [this] { showAudioSettingsDialog(); });\n        reloadPluginState();" _chain_standalone "${_chain_standalone}")
string(REPLACE "Component::addAndMakeVisible (optionsButton);" "optionsButton.setVisible (false);" _chain_standalone "${_chain_standalone}")
# The status bar shows the interface, rate and buffer; no footer under it.
string(REPLACE "        bool showFooter = true;" "        bool showFooter = false;" _chain_standalone "${_chain_standalone}")
file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/chain-standalone-include/juce_audio_plugin_client/Standalone")
file(WRITE "${PROJECT_BINARY_DIR}/chain-standalone-include/juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h" "${_chain_standalone}")
target_include_directories(CompleteChain_Standalone BEFORE PRIVATE "${PROJECT_BINARY_DIR}/chain-standalone-include")
