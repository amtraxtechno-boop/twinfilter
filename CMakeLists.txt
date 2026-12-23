cmake_minimum_required(VERSION 3.22)
project(TwinFilter VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(TwinFilter
    PRODUCT_NAME "TwinFilter"
    COMPANY_NAME "Homemade"
    PLUGIN_MANUFACTURER_CODE Home
    PLUGIN_CODE Twfl
    FORMATS AU Standalone
    COPY_PLUGIN_AFTER_BUILD TRUE)

target_sources(TwinFilter PRIVATE Plugin.cpp)
target_compile_definitions(TwinFilter PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(TwinFilter PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
