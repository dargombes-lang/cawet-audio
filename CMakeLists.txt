cmake_minimum_required(VERSION 3.22)
project(GOMBESMixPRO VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Bersihkan cache WebView2 lama yang rusak / NOTFOUND
if(DEFINED JUCE_WEBVIEW2_PACKAGE_LOCATION AND JUCE_WEBVIEW2_PACKAGE_LOCATION MATCHES "NOTFOUND")
    unset(JUCE_WEBVIEW2_PACKAGE_LOCATION CACHE)
endif()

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

# 2b. Deteksi / Unduh Otomatis WebView2 SDK (Windows) untuk JUCE 8
set(WEBVIEW2_INCLUDE_DIR "")
set(_wv_root_resolved "")

if(WIN32)
    set(_wv_candidates "")
    if(DEFINED ENV{WEBVIEW2_INCLUDE} AND NOT "$ENV{WEBVIEW2_INCLUDE}" STREQUAL "")
        list(APPEND _wv_candidates "$ENV{WEBVIEW2_INCLUDE}")
    endif()
    if(DEFINED JUCE_WEBVIEW2_PACKAGE_LOCATION AND EXISTS "${JUCE_WEBVIEW2_PACKAGE_LOCATION}/build/native/include/WebView2.h")
        list(APPEND _wv_candidates "${JUCE_WEBVIEW2_PACKAGE_LOCATION}/build/native/include")
    endif()
    list(APPEND _wv_candidates "${CMAKE_CURRENT_SOURCE_DIR}/webview2/build/native/include")

    file(GLOB _wv_nuget_matches
        "${CMAKE_CURRENT_SOURCE_DIR}/webview2/Microsoft.Web.WebView2.*/build/native/include"
    )
    if(DEFINED JUCE_WEBVIEW2_PACKAGE_LOCATION AND EXISTS "${JUCE_WEBVIEW2_PACKAGE_LOCATION}")
        file(GLOB _wv_pkg_matches
            "${JUCE_WEBVIEW2_PACKAGE_LOCATION}/Microsoft.Web.WebView2.*/build/native/include"
        )
        list(APPEND _wv_nuget_matches ${_wv_pkg_matches})
    endif()
    list(APPEND _wv_candidates ${_wv_nuget_matches})

    foreach(_cand IN LISTS _wv_candidates)
        if(_cand AND EXISTS "${_cand}/WebView2.h")
            set(WEBVIEW2_INCLUDE_DIR "${_cand}")
            break()
        endif()
    endforeach()

    if(NOT WEBVIEW2_INCLUDE_DIR)
        include(FetchContent)
        FetchContent_Declare(
            webview2_nuget
            URL "https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/1.0.2903.40"
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(webview2_nuget)

        if(EXISTS "${webview2_nuget_SOURCE_DIR}/build/native/include/WebView2.h")
            set(WEBVIEW2_INCLUDE_DIR "${webview2_nuget_SOURCE_DIR}/build/native/include")
            set(_wv_root_resolved "${webview2_nuget_SOURCE_DIR}")
        endif()
    endif()

    if(WEBVIEW2_INCLUDE_DIR AND _wv_root_resolved STREQUAL "")
        get_filename_component(_wv_native "${WEBVIEW2_INCLUDE_DIR}" DIRECTORY)
        get_filename_component(_wv_build  "${_wv_native}" DIRECTORY)
        get_filename_component(_wv_root_resolved "${_wv_build}" DIRECTORY)
    endif()

    if(_wv_root_resolved AND EXISTS "${_wv_root_resolved}/build/native/x64/WebView2LoaderStatic.lib")
        set(JUCE_WEBVIEW2_PACKAGE_LOCATION "${_wv_root_resolved}" CACHE PATH "" FORCE)
        message(STATUS "WebView2 package location: ${JUCE_WEBVIEW2_PACKAGE_LOCATION}")
    else()
        unset(JUCE_WEBVIEW2_PACKAGE_LOCATION CACHE)
        set(_wv_root_resolved "")
        message(WARNING "WebView2 SDK/loader not complete; disabling NEEDS_WEBVIEW2")
    endif()
endif()

# 3. Target Plugin + Standalone (.exe)
set(_needs_wv2 FALSE)
if(WIN32 AND _wv_root_resolved)
    set(_needs_wv2 TRUE)
endif()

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
    NEEDS_WEBVIEW2 ${_needs_wv2}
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

# 6. Definisi kompilasi (ASIO aktif)
target_compile_definitions(GOMBESMixPRO PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

if(CAWET_HAS_ASIO AND WIN32)
    target_compile_definitions(GOMBESMixPRO PUBLIC JUCE_ASIO=1)
    target_include_directories(GOMBESMixPRO PRIVATE "${ASIO_SDK_COMMON_DIR}")
endif()

# 7. Modul JUCE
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
