juce_add_plugin(Lifeblood
 ICON_BIG "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"
 ICON_SMALL "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"
 VERSION 4.0.0
 COMPANY_NAME "JediPalm" BUNDLE_ID "com.jedipalm.lifeblood"
 PLUGIN_MANUFACTURER_CODE JdPm PLUGIN_CODE Lfbd
 FORMATS ${JEDIPALM_FORMATS} PRODUCT_NAME "Lifeblood"
 IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
 IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE
 MICROPHONE_PERMISSION_ENABLED TRUE MICROPHONE_PERMISSION_TEXT "Lifeblood processes your guitar input."
 AU_MAIN_TYPE kAudioUnitType_Effect VST3_CATEGORIES Fx Dynamics EQ)
add_library(lifeblood_engine STATIC Engine.cpp)
set_target_properties(lifeblood_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(lifeblood_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(lifeblood_engine PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(lifeblood_engine PUBLIC juce::juce_dsp)
# Lifeblood V3, as Revenant V3: the board as one image (art/v3/build.py), the
# lit parts laid over it, the slide-switch thumb, and Revenant's label weight of
# Oxanium for the text the editor draws live. The Complete Chain takes its
# heading and toolbar faces from here too.
juce_add_binary_data(LifebloodArtwork NAMESPACE LifebloodArt HEADER_NAME LifebloodArt.h SOURCES
 assets/v3/plate.jpg assets/v3/lit.png assets/v3/thumb.png "${PROJECT_SOURCE_DIR}/native/revenant/assets/v3/oxanium-semibold.ttf"
 "${PROJECT_SOURCE_DIR}/website/public/fonts/anton.ttf" "${PROJECT_SOURCE_DIR}/website/public/fonts/oxanium-variable.ttf")
set_target_properties(LifebloodArtwork PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_sources(Lifeblood PRIVATE Processor.cpp Editor.cpp EqDisplay.cpp)
target_link_libraries(Lifeblood PRIVATE lifeblood_engine LifebloodArtwork juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
target_include_directories(Lifeblood_Standalone BEFORE PRIVATE "${PROJECT_BINARY_DIR}/standalone-include")
# Hand the standalone app's audio device to the processor: the looper lines
# loops up against the device's round trip, as it does in the Complete Chain.
file(READ "${PROJECT_BINARY_DIR}/standalone-include/juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h" _lifeblood_standalone)
string(FIND "${_lifeblood_standalone}" "        reloadPluginState();" _lifeblood_attach)
if(_lifeblood_attach EQUAL -1)
 message(FATAL_ERROR "JUCE standalone holder changed; review Lifeblood's device hand-off")
endif()
string(REPLACE "namespace juce\n{" "#include \"${PROJECT_SOURCE_DIR}/native/ui/StandaloneControls.h\"\nnamespace juce\n{" _lifeblood_standalone "${_lifeblood_standalone}")
string(REPLACE "        reloadPluginState();" "        if (auto* controls = dynamic_cast<jedipalm::StandaloneControls*>(processor.get())) controls->attachAudioDevice(&deviceManager, [this] { showAudioSettingsDialog(); });\n        reloadPluginState();" _lifeblood_standalone "${_lifeblood_standalone}")
file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/lifeblood-standalone-include/juce_audio_plugin_client/Standalone")
file(WRITE "${PROJECT_BINARY_DIR}/lifeblood-standalone-include/juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h" "${_lifeblood_standalone}")
target_include_directories(Lifeblood_Standalone BEFORE PRIVATE "${PROJECT_BINARY_DIR}/lifeblood-standalone-include")
juce_add_console_app(lifeblood_check PRODUCT_NAME "Lifeblood checks")
target_sources(lifeblood_check PRIVATE Check.cpp)
target_link_libraries(lifeblood_check PRIVATE Lifeblood jedipalm_common juce::juce_audio_utils)
add_test(NAME lifeblood_audio_state COMMAND lifeblood_check)
# The looper engine alone, without JUCE: timing on the grid, every block size,
# both threads, and no allocation on the audio thread.
add_executable(lifeblood_looper_check LooperCheck.cpp)
target_compile_features(lifeblood_looper_check PRIVATE cxx_std_20)
add_test(NAME lifeblood_looper COMMAND lifeblood_looper_check)
# Independent host: never link the processor under test into this executable.
juce_add_console_app(lifeblood_bundle_check PRODUCT_NAME "Lifeblood package checks")
target_sources(lifeblood_bundle_check PRIVATE BundleCheck.cpp)
target_link_libraries(lifeblood_bundle_check PRIVATE juce::juce_audio_utils)
target_compile_definitions(lifeblood_bundle_check PRIVATE JUCE_PLUGINHOST_AU=$<BOOL:${APPLE}> JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
if(APPLE)
 set(lifeblood_bundle "$<TARGET_BUNDLE_DIR:Lifeblood_VST3>")
else()
 set(lifeblood_bundle "$<TARGET_FILE:Lifeblood_VST3>")
endif()
add_test(NAME lifeblood_packaged COMMAND lifeblood_bundle_check "${lifeblood_bundle}")

