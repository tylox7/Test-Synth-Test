cmake_minimum_required(VERSION 3.22)
project(MotorSynthClone VERSION 1.9.0 LANGUAGES C CXX)

# A DAW may have no VC++ redistributable, or may have loaded an older one.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "MotorSynthClone requires a 64-bit toolchain. For Visual Studio use -A x64.")
endif()

include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(JUCE
    URL https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/8.0.4
    URL_HASH SHA256=0effe9823a6fd8a4f98e5c08be7d308350e417b2d15dcf34011e778fefbbf005
    TLS_VERIFY ON
    PATCH_COMMAND "${CMAKE_COMMAND}" "-Djuce_dir=<SOURCE_DIR>"
                  -P "${CMAKE_CURRENT_SOURCE_DIR}/Source/GuardJuceText.cmake"
    COMMAND "${CMAKE_COMMAND}" "-Djuce_dir=<SOURCE_DIR>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/Source/GuardJuceVBlank.cmake")
FetchContent_MakeAvailable(JUCE)

# The generated manifest helper must run on the build host.
set(generate_manifest TRUE)
if(CMAKE_CROSSCOMPILING)
    set(generate_manifest FALSE)
endif()

juce_add_plugin(MotorSynthClone
    COMPANY_NAME "Rotor Works"
    BUNDLE_ID "audio.rotorworks.motorsynthclone"
    PLUGIN_MANUFACTURER_CODE Rtwk
    PLUGIN_CODE Msc1
    FORMATS VST3
    VST3_AUTO_MANIFEST ${generate_manifest}
    VST3_CATEGORIES Instrument Synth
    PRODUCT_NAME "MotorSynthClone"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(MotorSynthClone PRIVATE
    Source/Engine.h Source/Engine.cpp Source/FuzzFace.h Source/Sequencer.h
    Source/Processor.h Source/Processor.cpp
    Source/FactoryPresets.h Source/FactoryPresets.cpp
    Source/Editor.h Source/Editor.cpp)
target_compile_features(MotorSynthClone PUBLIC cxx_std_17)
target_compile_definitions(MotorSynthClone PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(MotorSynthClone PRIVATE juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags)

if(WIN32)
    # Windows hosts can also load this VST3 directly as a single file.
    set(flat_vst3_dir "${CMAKE_BINARY_DIR}/FLStudio/$<CONFIG>")
    set(flat_vst3 "${flat_vst3_dir}/MotorSynthClone.vst3")
    add_custom_command(TARGET MotorSynthClone_VST3 POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${flat_vst3_dir}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "$<TARGET_FILE:MotorSynthClone_VST3>" "${flat_vst3}" VERBATIM)
endif()

option(MOTOR_TESTS "Build offline engine and processor checks" OFF)
if(MOTOR_TESTS)
    enable_testing()
    add_executable(MotorTests Tests/Tests.cpp)
    target_include_directories(MotorTests PRIVATE Source "${juce_SOURCE_DIR}/modules")
    target_compile_definitions(MotorTests PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
    target_link_libraries(MotorTests PRIVATE MotorSynthClone)
    add_test(NAME MotorTests COMMAND MotorTests)
    if(WIN32 AND MSVC)
        # The FL prefix exercises JUCE 8.0.4's FruityLoops host-specific paths.
        add_executable(FLPluginLoadTests Tests/WindowsLoad.cpp)
        target_compile_features(FLPluginLoadTests PRIVATE cxx_std_17)
        target_include_directories(FLPluginLoadTests PRIVATE
            "${juce_SOURCE_DIR}/modules/juce_audio_processors/format_types/VST3_SDK")
        target_link_libraries(FLPluginLoadTests PRIVATE user32 ole32)
        add_dependencies(FLPluginLoadTests MotorSynthClone_VST3)
        add_test(NAME LoadBundle COMMAND FLPluginLoadTests "$<TARGET_FILE:MotorSynthClone_VST3>")
        add_test(NAME LoadSingleFile COMMAND FLPluginLoadTests "${flat_vst3}")
        set_tests_properties(LoadBundle LoadSingleFile PROPERTIES TIMEOUT 45)
    endif()
endif()

# Some LLVM-MinGW SDKs omit this UI Automation enum. MSVC has it.
if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_sources(MotorSynthClone PRIVATE Source/MinGW.cpp)
    target_link_libraries(MotorSynthClone PRIVATE sapi)
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("#include <windows.h>
        #include <uiautomationcore.h>
        int main() { return CaretPosition_Unknown; }" HAVE_CARET_POSITION)
    if(NOT HAVE_CARET_POSITION)
        set_source_files_properties("${juce_SOURCE_DIR}/modules/juce_gui_basics/juce_gui_basics.cpp"
            PROPERTIES COMPILE_DEFINITIONS
            "CaretPosition_Unknown=0;CaretPosition_EndOfLine=1;CaretPosition_BeginningOfLine=2")
    endif()
endif()
