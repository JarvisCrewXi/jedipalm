# The GUITAR source of the Complete Chain Instrument: MIDI in, a DI guitar out.
add_library(guitar_engine STATIC Performer.cpp Engine.cpp Phrases.cpp)
set_target_properties(guitar_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(guitar_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(guitar_engine PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(guitar_engine PUBLIC juce::juce_audio_basics)

# The engine on its own: no plugin wrapper, no editor, no licensing.
juce_add_console_app(guitar_check PRODUCT_NAME "Guitar source checks")
target_sources(guitar_check PRIVATE Check.cpp)
target_link_libraries(guitar_check PRIVATE guitar_engine
 PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_test(NAME guitar_source COMMAND guitar_check)

# A riff or a MIDI file through the engine, to a WAV. Not shipped.
juce_add_console_app(guitar_render PRODUCT_NAME "Guitar source render")
target_sources(guitar_render PRIVATE Render.cpp)
target_link_libraries(guitar_render PRIVATE guitar_engine juce::juce_audio_formats)
