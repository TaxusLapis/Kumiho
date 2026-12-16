cmake_minimum_required(VERSION 3.22)
project(Kumiho VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# C++-Laufzeit fest einbinden: läuft ohne installiertes Visual C++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE wird beim ersten Konfigurieren einmalig von GitHub geladen (nur diese Version, ohne Historie).
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

if(MSVC)
    add_compile_options(/utf-8)   # Umlaute im Quelltext als UTF-8 lesen
endif()

set(KUMIHO_DEFINITIONS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_PLUGINHOST_VST3=1)
set(KUMIHO_SOURCES Source/PluginPool.cpp Source/PoolView.cpp Source/Chain.cpp Source/Dice.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp)

# Icons der Wildheitsstufen, aus Sirens.
file(GLOB KUMIHO_ART CONFIGURE_DEPENDS art/*.png)
juce_add_binary_data(KumihoArt SOURCES ${KUMIHO_ART})

# Hilfsprozess: öffnet genau eine VST3-Datei. Stürzt sie ab, trifft es nur ihn.
juce_add_console_app(KumihoScanner PRODUCT_NAME "KumihoScanner")
target_sources(KumihoScanner PRIVATE Source/Scanner.cpp)
target_compile_definitions(KumihoScanner PRIVATE ${KUMIHO_DEFINITIONS})
target_link_libraries(KumihoScanner
    PRIVATE juce::juce_audio_processors_headless
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

juce_add_plugin(Kumiho
    COMPANY_NAME "Eigenbau"
    PRODUCT_NAME "Kumiho"
    PLUGIN_MANUFACTURER_CODE Eign
    PLUGIN_CODE Kmh1
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(Kumiho PRIVATE ${KUMIHO_SOURCES})
target_compile_definitions(Kumiho PUBLIC ${KUMIHO_DEFINITIONS})
target_link_libraries(Kumiho
    PRIVATE juce::juce_audio_utils KumihoArt
    PUBLIC  juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

# Der Hilfsprozess liegt immer neben der Programmdatei, die ihn startet.
foreach(target Kumiho_VST3 Kumiho_Standalone)
    add_dependencies(${target} KumihoScanner)
    add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:KumihoScanner> $<TARGET_FILE_DIR:${target}>)
endforeach()

# ---------- Tests ----------
set(TEST_PLUGINS "${CMAKE_BINARY_DIR}/testplugins")

# Zwei kaputte „Plugins“: eines stürzt beim Öffnen ab, eines antwortet nie.
foreach(bad Crash Hang)
    add_library(Test${bad} SHARED EXCLUDE_FROM_ALL Tests/BadPlugin.cpp)
    target_compile_definitions(Test${bad} PRIVATE TEST_${bad}=1)
    set_target_properties(Test${bad} PROPERTIES SUFFIX ".vst3" RUNTIME_OUTPUT_DIRECTORY "${TEST_PLUGINS}/$<0:>")
endforeach()

# Ein heiler Testeffekt; ohne Manifest, damit der Scan die DLL wirklich öffnet.
juce_add_plugin(TestFx
    COMPANY_NAME "Eigenbau" PRODUCT_NAME "Testeffekt"
    PLUGIN_MANUFACTURER_CODE Eign PLUGIN_CODE Ktfx
    FORMATS VST3 VST3_CATEGORIES Fx VST3_AUTO_MANIFEST FALSE COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(TestFx PRIVATE Tests/TestFx.cpp)
target_compile_definitions(TestFx PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(TestFx PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)

juce_add_console_app(KumihoTests PRODUCT_NAME "KumihoTests")
target_sources(KumihoTests PRIVATE Tests/KumihoTests.cpp ${KUMIHO_SOURCES})
target_compile_definitions(KumihoTests PRIVATE ${KUMIHO_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=1 TEST_PLUGIN_DIR="${TEST_PLUGINS}")
target_link_libraries(KumihoTests
    PRIVATE juce::juce_audio_utils KumihoArt
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
add_dependencies(KumihoTests KumihoScanner TestCrash TestHang TestFx_VST3)
add_custom_command(TARGET KumihoTests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:KumihoScanner> $<TARGET_FILE_DIR:KumihoTests>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:TestFx_VST3> "${TEST_PLUGINS}")
