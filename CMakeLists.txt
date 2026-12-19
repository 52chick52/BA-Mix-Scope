cmake_minimum_required(VERSION 3.22)
project(BAMixScope VERSION 2.1.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.6 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(BAMixScope BUNDLE_ID com.badactress.mixscope2 COMPANY_NAME "Bad Actress" PLUGIN_MANUFACTURER_CODE BaMx PLUGIN_CODE Bas2 FORMATS AU PRODUCT_NAME "BA Mix Scope 2" IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(BAMixScope PRIVATE Plugin.cpp)
target_compile_definitions(BAMixScope PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(BAMixScope PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)

# Reuse JUCE from the shared code archive for the integration check. This
# console executable is a development target and never enters the installer.
add_executable(ScopeCheck EXCLUDE_FROM_ALL tests/ScopeTest.cpp)
target_include_directories(ScopeCheck PRIVATE "${juce_SOURCE_DIR}/modules")
target_compile_definitions(ScopeCheck PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ScopeCheck PRIVATE BAMixScope)
