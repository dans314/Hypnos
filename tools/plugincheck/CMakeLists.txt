# plugincheck: loads a built VST3 the way a DAW does, renders test signals through it,
# and reports problems (NaN, blow-ups, clicks, broken save/restore, buffer-size and
# sample-rate bugs, stuck notes, CPU spikes, changes against a saved baseline).
juce_add_console_app(plugincheck PRODUCT_NAME "plugincheck")

target_sources(plugincheck PRIVATE main.cpp)

target_compile_definitions(plugincheck PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)

target_link_libraries(plugincheck
    PRIVATE
        juce::juce_audio_processors_headless
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags)
