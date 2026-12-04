# Settings every JediPalm plugin and check shares. The plugins never open a web
# view and never use the network.
add_library(jedipalm_common INTERFACE)
target_compile_definitions(jedipalm_common INTERFACE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(jedipalm_common INTERFACE juce::juce_gui_extra)
