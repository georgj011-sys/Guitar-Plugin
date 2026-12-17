cmake_minimum_required(VERSION 3.22)
project(GlizzarineHollow VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sound tests (-DGZH_TESTS=ON): need nothing but a compiler, so JUCE is not loaded for them
option(GZH_TESTS "Build only the sound tests" OFF)
if(GZH_TESTS)
    add_executable(engine_test engine_test.cpp)
    set_target_properties(engine_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
    return()
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# the build date is shown in the plugin, so you can always tell versions apart
string(TIMESTAMP GZH_DATE "%Y-%m-%d" UTC)
add_compile_definitions(GZH_BUILD_DATE="${GZH_DATE}")

# Never change the name or the codes: songs find the plugin by them.
juce_add_plugin(GlizzarineHollow
    COMPANY_NAME                "NebulaAudio"
    PLUGIN_MANUFACTURER_CODE    Nbla
    PLUGIN_CODE                 Gzhw
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "Glizzarine Hollow"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    VST3_CATEGORIES             Fx)

juce_add_binary_data(HollowData SOURCES logo.png)

target_sources(GlizzarineHollow PRIVATE
    PluginProcessor.cpp
    PluginEditor.cpp)

target_compile_definitions(GlizzarineHollow PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(GlizzarineHollow
    PRIVATE
        HollowData
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)