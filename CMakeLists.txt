cmake_minimum_required(VERSION 3.22)
project(GOMBESMixPRO VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 1. Lokasi JUCE (lokal, JUCE_DIR, atau FetchContent)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
elseif(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" JUCE_build)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# 2. Path Steinberg ASIO SDK (folder common saja)
set(ASIO_SDK_COMMON_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/ASIO-SDK_2.3.5_2026-12-10/ASIOSDK/common"
)

if(EXISTS "${ASIO_SDK_COMMON_DIR}/iasiodrv.h")
    message(STATUS "ASIO SDK found: ${ASIO_SDK_COMMON_DIR}")
    juce_set_asio_sdk_path("${ASIO_SDK_COMMON_DIR}")
    set(CAWET_HAS_ASIO ON)
else()
    message(WARNING "ASIO SDK common headers not found at ${ASIO_SDK_COMMON_DIR}")
    set(CAWET_HAS_ASIO OFF)
endif()

# 2b. Deteksi / Unduh Otomatis WebView2 SDK (Windows) - DINONAKTIFKAN SEMENTARA UNTUK TES ISOLASI
set(WEBVIEW2_INCLUDE_DIR "")

# 3. Target Plugin + Standalone (.exe)
juce_add_plugin(GOMBESMixPRO
    COMPANY_NAME "Synowski"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE CwtP
    PLUGIN_CODE Gm32
    FORMATS VST3 Standalone
    PRODUCT_NAME "GOMBESMix PRO"
    NEEDS_WEB_BROWSER TRUE
)

juce_generate_juce_header(GOMBESMixPRO)

# 4. Sumber C++
file(GLOB_RECURSE CAWET_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp"
)

target_sources(GOMBESMixPRO PRIVATE ${CAWET_SOURCES})

# 5. Embed aset web (index.html, app.js, logo bintoro.jpg) ke BinaryData
set(WEB_ASSETS "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/index.html")
    list(APPEND WEB_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/index.html")
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app.js")
    list(APPEND WEB_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/app.js")
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/logo bintoro.jpg")
    list(APPEND WEB_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/logo bintoro.jpg")
endif()

if(WEB_ASSETS)
    juce_add_binary_data(CawetWebAssets
        NAMESPACE CawetWebAssets
        SOURCES ${WEB_ASSETS}
    )
    target_link_libraries(GOMBESMixPRO PRIVATE CawetWebAssets)
    target_compile_definitions(GOMBESMixPRO PRIVATE CAWET_HAS_EMBEDDED_WEB=1)
else()
    target_compile_definitions(GOMBESMixPRO PRIVATE CAWET_HAS_EMBEDDED_WEB=0)
endif()

# 6. Definisi kompilasi (ASIO aktif, WebView2 dimatikan sementara untuk tes isolasi)
target_compile_definitions(GOMBESMixPRO PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

if(CAWET_HAS_ASIO AND WIN32)
    target_compile_definitions(GOMBESMixPRO PUBLIC JUCE_ASIO=1)
    target_include_directories(GOMBESMixPRO PRIVATE "${ASIO_SDK_COMMON_DIR}")
endif()

# 7. Modul JUCE (tanpa link WebView2LoaderStatic.lib)
target_link_libraries(GOMBESMixPRO
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# 8. Salin aset web ke folder output Standalone (.exe) sebagai fallback lokal
if(TARGET GOMBESMixPRO_Standalone AND WEB_ASSETS)
    add_custom_command(TARGET GOMBESMixPRO_Standalone POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${WEB_ASSETS}
            $<TARGET_FILE_DIR:GOMBESMixPRO_Standalone>
    )
endif()
