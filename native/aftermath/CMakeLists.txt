juce_add_plugin(Aftermath
 ICON_BIG "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"
 ICON_SMALL "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"
 VERSION 4.0.0 COMPANY_NAME "JediPalm" BUNDLE_ID "com.jedipalm.aftermath"
 PLUGIN_MANUFACTURER_CODE JdPm PLUGIN_CODE Afmt FORMATS ${JEDIPALM_FORMATS} PRODUCT_NAME "Aftermath"
 IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
 EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE
 MICROPHONE_PERMISSION_ENABLED TRUE MICROPHONE_PERMISSION_TEXT "Aftermath processes your audio input."
 AU_MAIN_TYPE kAudioUnitType_Effect VST3_CATEGORIES Fx Mastering)
add_library(aftermath_engine STATIC Engine.cpp)
set_target_properties(aftermath_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(aftermath_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(aftermath_engine PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(aftermath_engine PUBLIC juce::juce_dsp)
juce_add_binary_data(AftermathArtwork NAMESPACE AftermathArt HEADER_NAME AftermathArt.h SOURCES assets/v3/plate.jpg assets/v3/lit.png assets/knobbody.png "${PROJECT_SOURCE_DIR}/website/public/fonts/anton.ttf" "${PROJECT_SOURCE_DIR}/website/public/fonts/oxanium-variable.ttf")
set_target_properties(AftermathArtwork PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_sources(Aftermath PRIVATE Processor.cpp Editor.cpp Sculpt.cpp)
target_link_libraries(Aftermath PRIVATE aftermath_engine AftermathArtwork juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
target_include_directories(Aftermath_Standalone BEFORE PRIVATE "${PROJECT_BINARY_DIR}/standalone-include")
juce_add_console_app(aftermath_check PRODUCT_NAME "Aftermath checks")
target_sources(aftermath_check PRIVATE Check.cpp)
# The UI gesture check pumps asynchronous slider notifications on every desktop platform.
target_compile_definitions(aftermath_check PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(aftermath_check PRIVATE Aftermath jedipalm_common juce::juce_audio_utils)
add_test(NAME aftermath_audio_state_ui COMMAND aftermath_check)
juce_add_console_app(aftermath_bundle_check PRODUCT_NAME "Aftermath bundle checks")
target_sources(aftermath_bundle_check PRIVATE BundleCheck.cpp)
target_link_libraries(aftermath_bundle_check PRIVATE juce::juce_audio_utils)
target_compile_definitions(aftermath_bundle_check PRIVATE JUCE_PLUGINHOST_AU=$<BOOL:${APPLE}> JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
if(APPLE)
 set(aftermath_bundle "$<TARGET_BUNDLE_DIR:Aftermath_VST3>")
else()
 set(aftermath_bundle "$<TARGET_FILE:Aftermath_VST3>")
endif()
add_test(NAME aftermath_packaged COMMAND aftermath_bundle_check "${aftermath_bundle}")

