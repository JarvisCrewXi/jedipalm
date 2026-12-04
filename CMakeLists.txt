cmake_minimum_required(VERSION 3.22)
# Before project(): after it the compiler is already set up for the Mac it runs
# on (every Mac release before 3.5.0 needed macOS 15 that way). FORCE replaces
# the empty value an older build folder keeps.
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS" FORCE)
endif()
project(Monolith VERSION 4.0.0 LANGUAGES C CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(JEDIPALM_FORMATS VST3 Standalone)
if(APPLE)
    list(PREPEND JEDIPALM_FORMATS AU)
endif()
# ASIO in the Windows standalones, under the proprietary Steinberg ASIO SDK
# agreement (CrewXi LLC d/b/a JediPalm, countersigned by Steinberg Oct 2026).
# The agreement requires Steinberg's notice wherever "ASIO" appears and the
# ASIO compatible logo in the app; see docs/windows-audio.md before changing.
option(JEDIPALM_ENABLE_ASIO "Include ASIO in Windows builds (Steinberg agreement in place)" ON)
if(WIN32 AND JEDIPALM_ENABLE_ASIO)
    add_compile_definitions(JUCE_ASIO=1)
endif()
add_subdirectory(third_party/JUCE EXCLUDE_FROM_ALL)


include(cmake/Common.cmake)
# Package only the Git revision configured into this build, with the approved icon.
execute_process(COMMAND git -C "${PROJECT_SOURCE_DIR}" rev-parse HEAD
    OUTPUT_VARIABLE JEDIPALM_SOURCE_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png" JEDIPALM_ICON_SHA256)
file(WRITE "${PROJECT_BINARY_DIR}/jedipalm-build-source.json"
    "{\"sourceCommit\":\"${JEDIPALM_SOURCE_COMMIT}\",\"iconSha256\":\"${JEDIPALM_ICON_SHA256}\"}\n")

include(cmake/CaptureLab.cmake)
# The captured channels (CH1, CH1.5, CH3) are NAM A2 models in two sizes, chosen by the
# editor's Mode menu: Quality (8-channel), Balanced (8-channel, trained with Tanh) and
# CPU Efficiency (3-channel). 3.0's captures
# stay in native/models for reference and are no longer built in.
set(monolith_a2_models "${PROJECT_SOURCE_DIR}/native/models/a2")
juce_add_binary_data(MonolithModelAssets NAMESPACE MonolithModelData HEADER_NAME MonolithModelData.h
    SOURCES ${monolith_a2_models}/ch3-full.nam ${monolith_a2_models}/ch1-full.nam ${monolith_a2_models}/ch15-full.nam
            ${monolith_a2_models}/ch3-lite.nam ${monolith_a2_models}/ch1-lite.nam ${monolith_a2_models}/ch15-lite.nam
            ${monolith_a2_models}/ch3-full-tanh.nam ${monolith_a2_models}/ch1-full-tanh.nam ${monolith_a2_models}/ch15-full-tanh.nam)
target_compile_definitions(monolith_nam_core PUBLIC NAM_ENABLE_A2_FAST)
add_library(monolith_engine STATIC native/Engine.cpp native/CabinetSlot.cpp native/CapturedChannel.cpp)
target_include_directories(monolith_engine PUBLIC native)
target_link_libraries(monolith_engine PUBLIC juce::juce_dsp juce::juce_audio_formats MonolithModelAssets monolith_nam_core)
target_compile_definitions(monolith_engine PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
set_target_properties(monolith_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

juce_add_plugin(Monolith
 ICON_BIG "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"
 ICON_SMALL "${PROJECT_SOURCE_DIR}/native/assets/jedipalm-app-icon.png"

    COMPANY_NAME "Nullforge" BUNDLE_ID "audio.nullforge.monolith"
    PLUGIN_MANUFACTURER_CODE Nlfg PLUGIN_CODE Mnlt
    FORMATS ${JEDIPALM_FORMATS} PRODUCT_NAME "Monolith"
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Monolith processes your guitar input."
    AU_MAIN_TYPE kAudioUnitType_Effect VST3_CATEGORIES Fx Distortion)
include(cmake/StandaloneChannels.cmake)
juce_add_binary_data(MonolithAssets SOURCES native/assets/volcanic-teal.png
    native/assets/monolith-still.png
    native/assets/monolith-ch3.png
    native/assets/monolith-ch1.png
    native/assets/monolith-ch15.png
    native/assets/monolith-tubes-drive-ch1.png
    native/assets/monolith-tubes-boost-ch1.png
    native/assets/monolith-tubes-drive-ch15.png
    native/assets/monolith-tubes-boost-ch15.png
    native/assets/monolith-tubes-drive-ch2.png
    native/assets/monolith-tubes-boost-ch2.png
    native/assets/monolith-tubes-drive-ch3.png
    native/assets/monolith-tubes-boost-ch3.png
    native/presets/sovereign.monolith native/presets/riftbreaker.monolith
    native/presets/iron-verdict.monolith native/presets/grave-current.monolith native/presets/drive-it-deep.monolith
    native/presets/blacksteel.monolith native/presets/glassfang.monolith native/presets/cathedral-surge.monolith native/presets/abyssal-crown.monolith native/presets/worldbreaker.monolith)
target_link_libraries(Monolith PRIVATE MonolithAssets)
juce_add_binary_data(MonolithControlAssets NAMESPACE MonolithControlArt HEADER_NAME MonolithControlArt.h
    SOURCES native/assets/v3/hardware.png)
target_link_libraries(Monolith PRIVATE MonolithControlAssets)
target_sources(Monolith PRIVATE native/Processor.cpp native/Editor.cpp native/AmpArtwork.cpp native/FactoryPresets.cpp native/UserPresets.cpp)
target_link_libraries(Monolith PRIVATE monolith_engine juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

juce_add_console_app(monolith_check PRODUCT_NAME "Monolith engine checks")
target_sources(monolith_check PRIVATE native/EngineCheck.cpp)
target_link_libraries(monolith_check PRIVATE monolith_engine)
enable_testing()
add_test(NAME engine COMMAND monolith_check)
juce_add_console_app(monolith_host_check PRODUCT_NAME "Monolith host checks")
target_sources(monolith_host_check PRIVATE native/HostCheck.cpp)
target_link_libraries(monolith_host_check PRIVATE Monolith monolith_engine jedipalm_common juce::juce_audio_utils)
add_test(NAME host_state COMMAND monolith_host_check)
juce_add_console_app(monolith_cabinet_check PRODUCT_NAME "Monolith cabinet checks")
target_sources(monolith_cabinet_check PRIVATE native/CabinetCheck.cpp)
target_link_libraries(monolith_cabinet_check PRIVATE monolith_engine)
add_test(NAME custom_cabinets COMMAND monolith_cabinet_check)

juce_add_console_app(monolith_feature_check PRODUCT_NAME "Monolith feature checks")
target_sources(monolith_feature_check PRIVATE native/FeatureCheck.cpp)
target_link_libraries(monolith_feature_check PRIVATE monolith_engine)
add_test(NAME metal_space_visuals COMMAND monolith_feature_check)

juce_add_console_app(monolith_reverb_check PRODUCT_NAME "Monolith reverb checks")
target_sources(monolith_reverb_check PRIVATE native/ReverbCheck.cpp)
target_link_libraries(monolith_reverb_check PRIVATE monolith_engine)
add_test(NAME reverb COMMAND monolith_reverb_check)

juce_add_console_app(monolith_pitch_check PRODUCT_NAME "Monolith pitch checks")
target_sources(monolith_pitch_check PRIVATE native/PitchCheck.cpp)
target_link_libraries(monolith_pitch_check PRIVATE monolith_engine)
add_test(NAME transpose COMMAND monolith_pitch_check)

juce_add_console_app(monolith_artwork_check PRODUCT_NAME "Monolith artwork checks")
target_sources(monolith_artwork_check PRIVATE native/ArtworkCheck.cpp)
target_link_libraries(monolith_artwork_check PRIVATE Monolith juce::juce_audio_utils)
add_test(NAME rendered_artwork COMMAND monolith_artwork_check)

juce_add_console_app(monolith_standalone_check PRODUCT_NAME "Monolith standalone routing checks")
target_sources(monolith_standalone_check PRIVATE native/StandaloneCheck.cpp)
target_link_libraries(monolith_standalone_check PRIVATE Monolith monolith_engine jedipalm_common juce::juce_audio_utils)
add_test(NAME standalone_routing COMMAND monolith_standalone_check)

juce_add_console_app(monolith_channel_check PRODUCT_NAME "Monolith CH3 integration checks")
target_sources(monolith_channel_check PRIVATE native/ChannelCheck.cpp)
target_link_libraries(monolith_channel_check PRIVATE monolith_engine)
add_test(NAME captured_channel COMMAND monolith_channel_check)

# Carry inference dependency notices even when a native bundle is copied alone.
foreach(format IN LISTS JEDIPALM_FORMATS)
    if(APPLE)
    add_custom_command(TARGET Monolith_${format} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/licenses/nam-core"
            "$<TARGET_BUNDLE_DIR:Monolith_${format}>/Contents/Resources/ThirdParty/NAMCore")
    endif()
endforeach()

# JUCE's wrapper targets consume SharedCode as a static archive. Registration-only
# NAM objects in that archive were discarded by the final native bundle linker.
# Attach them to each final format, not just the intermediate SharedCode target.
foreach(format IN LISTS JEDIPALM_FORMATS)
    target_link_libraries(Monolith_${format} PRIVATE monolith_nam_core)
endforeach()

# This host must NOT link Monolith/engine/NAM: test exactly what customers load.
juce_add_console_app(monolith_bundle_check PRODUCT_NAME "Monolith installed bundle channel checks")
target_sources(monolith_bundle_check PRIVATE native/BundleCheck.cpp)
target_link_libraries(monolith_bundle_check PRIVATE juce::juce_audio_utils)
target_compile_definitions(monolith_bundle_check PRIVATE JUCE_PLUGINHOST_AU=$<BOOL:${APPLE}> JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
if(APPLE)
 set(MONOLITH_BUNDLE_PATH "$<TARGET_BUNDLE_DIR:Monolith_VST3>")
else()
 set(MONOLITH_BUNDLE_PATH "$<TARGET_FILE:Monolith_VST3>")
endif()
add_test(NAME packaged_vst3_channels COMMAND monolith_bundle_check "${MONOLITH_BUNDLE_PATH}")

juce_add_console_app(monolith_no_ir_check PRODUCT_NAME "Monolith independent cabinet off checks")
target_sources(monolith_no_ir_check PRIVATE native/NoIRCheck.cpp)
target_link_libraries(monolith_no_ir_check PRIVATE monolith_engine)
add_test(NAME independent_cabinet_off COMMAND monolith_no_ir_check)

# Separate companion effect; independent identity, presets, and native bundles.
add_subdirectory(native/lifeblood)
add_subdirectory(native/revenant)
# Pitch-pedal and pitch-shifter board.
add_subdirectory(native/spectre)

# Guitar finishing rack, with an independent host identity.
add_subdirectory(native/aftermath)

foreach(plugin Monolith Lifeblood Aftermath)
 target_link_libraries(${plugin} PRIVATE jedipalm_common)
endforeach()

add_executable(jedipalm_layout_check native/ui/LayoutCheck.cpp)
add_test(NAME native_screen_layout COMMAND jedipalm_layout_check)
juce_add_console_app(jedipalm_ui_check PRODUCT_NAME "JediPalm UI layout checks")
target_sources(jedipalm_ui_check PRIVATE native/ui/PluginLayoutCheck.cpp)
target_link_libraries(jedipalm_ui_check PRIVATE Monolith monolith_engine monolith_nam_core juce::juce_audio_utils jedipalm_common)
target_compile_definitions(jedipalm_ui_check PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)

# The Complete Chain Instrument's MIDI guitar source.
add_subdirectory(native/guitar)
# One audio device and an ordered chain of all three products.
add_subdirectory(native/chain)

# Explicit, non-distributed DSP performance/reference harness.
juce_add_console_app(chain_performance_check PRODUCT_NAME "Chain performance check")
target_sources(chain_performance_check PRIVATE native/PerformanceCheck.cpp)
target_link_libraries(chain_performance_check PRIVATE monolith_engine lifeblood_engine revenant_engine aftermath_engine)
juce_add_console_app(chain_idle_check PRODUCT_NAME "Chain idle processing checks")
target_sources(chain_idle_check PRIVATE native/IdleCheck.cpp)
target_link_libraries(chain_idle_check PRIVATE monolith_engine lifeblood_engine revenant_engine aftermath_engine)
add_test(NAME chain_idle_processing COMMAND chain_idle_check)

# A2 tools, off by default: render a DI file through the Monolith engine in either mode
# (or switching mid-file) and time it; picture the Mode button and its dialog.
option(MONOLITH_A2_TOOLS "Build the A2 renderer and Mode pictures" OFF)
if(MONOLITH_A2_TOOLS)
    juce_add_console_app(monolith_a2_render PRODUCT_NAME "Monolith A2 renderer")
    target_sources(monolith_a2_render PRIVATE native/experimental/a2/Render.cpp)
    target_link_libraries(monolith_a2_render PRIVATE monolith_engine juce::juce_audio_formats)
    juce_add_console_app(monolith_mode_shot PRODUCT_NAME "Monolith Mode pictures")
    target_sources(monolith_mode_shot PRIVATE native/experimental/a2/ModeShot.cpp)
    target_link_libraries(monolith_mode_shot PRIVATE Monolith monolith_engine jedipalm_common juce::juce_audio_utils)
endif()
# The low-latency transposer measured against the spectral one. Not shipped.
juce_add_console_app(monolith_fastpitch_probe PRODUCT_NAME "Monolith FastPitch probe")
target_sources(monolith_fastpitch_probe PRIVATE native/FastPitchProbe.cpp)
target_link_libraries(monolith_fastpitch_probe PRIVATE monolith_engine)
