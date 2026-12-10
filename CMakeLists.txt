cmake_minimum_required(VERSION 3.22)
project(GOMBESMixPRO VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(external/JUCE)

juce_add_plugin(GOMBESMixPRO
    COMPANY_NAME "GOMBES Audio"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Gmbs
    PLUGIN_CODE Gmx1
    FORMATS VST3 Standalone
    PRODUCT_NAME "GOMBESMix PRO"
)

juce_generate_juce_header(GOMBESMixPRO)

target_include_directories(GOMBESMixPRO PRIVATE
    external/asiosdk/common
    external/asiosdk/host
    external/asiosdk/host/pc
)

target_sources(GOMBESMixPRO PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
)

target_compile_definitions(GOMBESMixPRO PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_ASIO=1
)

target_link_libraries(GOMBESMixPRO PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_devices
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
