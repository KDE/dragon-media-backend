# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
#
# SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

find_package(Qt6 REQUIRED COMPONENTS Core Qml Test QuickTest)

if(NOT WIN32 AND ECM_ENABLE_SANITIZERS MATCHES "thread")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/tsan-logs")
    get_directory_property(_ecm_link_libraries LINK_LIBRARIES)
    set_directory_properties(PROPERTIES LINK_LIBRARIES "")
    add_library(tsan_clockjoin_shim MODULE tsan_clockjoin_shim.cpp)
    set_directory_properties(PROPERTIES LINK_LIBRARIES "${_ecm_link_libraries}")
    set_target_properties(tsan_clockjoin_shim PROPERTIES
        PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
    )
    target_compile_options(tsan_clockjoin_shim PRIVATE -fvisibility=default -fno-sanitize=all)
    target_link_options(tsan_clockjoin_shim PRIVATE -fno-sanitize=all)
endif()

# FLAC is a test-only dependency: libFLAC generates the deterministic
# fixtures used by the gapless tests. It is never checked or linked when
# tests are disabled.
pkg_check_modules(FLAC REQUIRED IMPORTED_TARGET flac)

include(ECMAddTests)

option(DRAGON_CI_PIPEWIRE "Start a headless PipeWire daemon for audio tests" OFF)
option(DRAGON_CI_NO_AUDIO "Disable tests that require a real audio device (for headless Windows CI)" OFF)

set(_qt_plugin_path "${PROJECT_BINARY_DIR}/bin")
if(DEFINED ENV{QT_PLUGIN_PATH} AND NOT "$ENV{QT_PLUGIN_PATH}" STREQUAL "")
    if(WIN32)
        string(APPEND _qt_plugin_path ";$ENV{QT_PLUGIN_PATH}")
    else()
        string(APPEND _qt_plugin_path ":$ENV{QT_PLUGIN_PATH}")
    endif()
endif()
# needed for Windows:
string(REPLACE ";" "\\;" _qt_plugin_path "${_qt_plugin_path}")

set(_dragon_common_test_env
    "QT_QPA_PLATFORM=offscreen"
    "QT_PLUGIN_PATH=${_qt_plugin_path}"
)

function(dragon_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "NO_LINK_BACKEND" "" "SOURCES;LIBRARIES;ENVIRONMENT")
    set(_link_libs Qt6::Test ${ARG_LIBRARIES})
    if(NOT ARG_NO_LINK_BACKEND)
        list(PREPEND _link_libs DragonMediaBackend)
    endif()
    ecm_add_test(${name}.cpp ${ARG_SOURCES}
        TEST_NAME ${name}
        LINK_LIBRARIES ${_link_libs}
        ENVIRONMENT ${_dragon_common_test_env} ${ARG_ENVIRONMENT}
    )
    target_include_directories(${name} PRIVATE
        ${PROJECT_SOURCE_DIR}/src
        ${PROJECT_SOURCE_DIR}/include/DragonMediaBackend
        ${PROJECT_BINARY_DIR}
    )
    target_compile_definitions(${name} PRIVATE
        DRAGON_SDL_TESTS_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    )
endfunction()

# Configures the "base" test to use SDL, and adds <base>_pulseaudio / _pipewire
# variants (each only when the backend was found).
#
# The pulseaudio/pipewire variants share the system audio graph (and, for
# capture-style tests, the dragon-test-sink monitor ports), so they must not
# run concurrently with each other or with other audio-playing tests.
function(dragon_add_backend_test_variants base)
    cmake_parse_arguments(PARSE_ARGV 1 ARG ""
        "" "EXTRA_ENV_PULSEAUDIO;EXTRA_ENV_PIPEWIRE")
    set_property(TEST ${base} APPEND PROPERTY ENVIRONMENT
        ${_dragon_common_test_env}
        "DRAGON_AUDIO_SINK=dragonsdlaudiosink"
    )
    if(PULSEAUDIO_FOUND)
        add_test(NAME ${base}_pulseaudio COMMAND ${base})
        set_property(TEST ${base}_pulseaudio APPEND PROPERTY ENVIRONMENT
            ${_dragon_common_test_env}
            "DRAGON_AUDIO_SINK=dragonpulseaudiosink"
            ${ARG_EXTRA_ENV_PULSEAUDIO}
        )
        set_tests_properties(${base}_pulseaudio PROPERTIES RUN_SERIAL TRUE)
    endif()
    if(PIPEWIRE_FOUND)
        add_test(NAME ${base}_pipewire COMMAND ${base})
        set_property(TEST ${base}_pipewire APPEND PROPERTY ENVIRONMENT
            ${_dragon_common_test_env}
            "DRAGON_AUDIO_SINK=dragonpipewireaudiosink"
            ${ARG_EXTRA_ENV_PIPEWIRE}
        )
        set_tests_properties(${base}_pipewire PROPERTIES RUN_SERIAL TRUE)
    endif()
endfunction()

set(_dragon_audio_tests
    test_player_basics
    test_player_playback
    test_player_playback_pulseaudio
    test_player_playback_pipewire
    test_player_fade
    test_player_fade_pulseaudio
    test_player_fade_pipewire
    test_player_signals
    test_player_setsource
    test_player_prefinish
    test_player_fft
    test_e2e
    test_e2e_pulseaudio
    test_e2e_pipewire
    test_network_playback
    test_audiooutput
    test_audiooutput_pulseaudio
    test_audiooutput_pipewire
    test_player_streamname
    test_player_streamname_pulseaudio
    test_player_streamname_pipewire
    test_e2e_gapless_data_streams
    test_e2e_gapless_data_streams_pulseaudio
    test_e2e_gapless_data_streams_pipewire
    test_cdstream
    test_qml_module
    test_qml_audiooutput
    test_qml_audiooutput_pulseaudio
    test_qml_audiooutput_pipewire
)

if(DRAGON_CI_PIPEWIRE AND NOT WIN32)
    add_test(NAME pipewire_setup
        COMMAND bash ${CMAKE_SOURCE_DIR}/ci/start-pipewire.sh
                ${CMAKE_SOURCE_DIR}/ci/pipewire-daemon.conf
    )
    set_tests_properties(pipewire_setup PROPERTIES
        FIXTURES_SETUP "dragon_pipewire"
    )

    add_test(NAME pipewire_cleanup
        COMMAND bash -c "killall pipewire wireplumber 2>/dev/null || true"
    )
    set_tests_properties(pipewire_cleanup PROPERTIES
        FIXTURES_CLEANUP "dragon_pipewire"
    )
endif()

# Unit tests
dragon_add_test(test_generator LIBRARIES Qt6::Core)
dragon_add_test(test_completion NO_LINK_BACKEND SOURCES ../src/decoder/completion.cpp LIBRARIES Qt6::Core QCoro6::Core)
dragon_add_test(test_fftprocessor SOURCES ../src/fft/fftprocessor.cpp ${PROJECT_BINARY_DIR}/dragonmediabackend_fft_logging.cpp LIBRARIES kissfft::kissfft spsc_queue)
target_include_directories(test_fftprocessor PRIVATE ${PROJECT_SOURCE_DIR}/src/fft)
dragon_add_test(test_decoder LIBRARIES Qt6::Network PkgConfig::FFmpeg)
dragon_add_test(test_decoder_fixtures LIBRARIES Qt6::Network PkgConfig::FFmpeg)
dragon_add_test(test_pipe LIBRARIES DragonMediaBackend spsc_queue)
dragon_add_test(test_positionestimator NO_LINK_BACKEND SOURCES ../src/player/positionestimator.cpp ${PROJECT_BINARY_DIR}/dragonmediabackend_logging.cpp LIBRARIES Qt6::Core)

# Stream tests
dragon_add_test(test_streambuffer SOURCES ../src/stream/bufferprogress.cpp LIBRARIES Qt6::Core)
target_include_directories(test_streambuffer PRIVATE ${PROJECT_SOURCE_DIR}/src/stream)
dragon_add_test(test_radiostream LIBRARIES Qt6::Network)
dragon_add_test(test_kiostream LIBRARIES Qt6::Network KF6::KIOCore)

# CD audio tests: run against generated bin/cue images through libcdio's
# bincue driver, so no CD hardware is required.
set(_player_libs Qt6::Network SDL3::SDL3 PkgConfig::FFmpeg spsc_queue kissfft::kissfft)

if(LIBCDIO_FOUND)
    dragon_add_test(test_cdstream LIBRARIES ${_player_libs} KF6::KIOCore)
    dragon_add_test(test_cd_toc LIBRARIES ${_player_libs} Qt6::Qml)
    target_compile_definitions(test_cd_toc PRIVATE
        DRAGON_QML_IMPORT_PATH="${PROJECT_BINARY_DIR}/bin"
    )
endif()

# Player tests
dragon_add_test(test_dragonduration LIBRARIES ${_player_libs})
dragon_add_test(test_dragonsourceoptions)
dragon_add_test(test_fadeenvelope NO_LINK_BACKEND SOURCES ../src/voice/fadeenvelope.cpp)
dragon_add_test(test_replaygain)

# Test-only QML module (org.kde.dragonmediabackend.test) providing C++-only
# seams (TestAnalyzerHost, TestFixtures) without polluting DragonMediaBackend.
qt_add_library(dragon_qml_test_helpers STATIC)
qt_add_qml_module(dragon_qml_test_helpers
    URI org.kde.dragonmediabackend.test
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/org/kde/dragonmediabackend/test"
    SOURCES
        qml_test_helpers/testqmlhelpers.h
        qml_test_helpers/testqmlhelpers.cpp
)
target_include_directories(dragon_qml_test_helpers PRIVATE
    ${PROJECT_SOURCE_DIR}/include/DragonMediaBackend
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/qml_test_helpers
)
target_compile_definitions(dragon_qml_test_helpers PRIVATE
    DRAGON_SDL_TESTS_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    $<$<BOOL:${LIBCDIO_FOUND}>:DRAGON_HAVE_LIBCDIO>
)
target_link_libraries(dragon_qml_test_helpers PRIVATE
    DragonMediaBackend::DragonMediaBackend
    Qt6::Qml
    Qt6::Network
)

# Compiled QML AOT smoke harness: exercises qmlcachegen C++ binding codegen
# against all DragonMediaBackend QML types at build time.
qt_add_library(dragon_qml_aot_harness STATIC)
qt_add_qml_module(dragon_qml_aot_harness
    URI org.kde.dragonmediabackend.aot
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml_aot/org/kde/dragonmediabackend/aot"
    QML_FILES
        qml_aot/BoundPlayerHarness.qml
)
target_link_libraries(dragon_qml_aot_harness PRIVATE
    DragonMediaBackend::DragonMediaBackend
    Qt6::Qml
)

# QML module Quick Test: loads org.kde.dragonmediabackend via an import path
# the way the standalone qml6 runtime does (no context properties), with
# test cases driven from QML via QtQuickTest.
dragon_add_test(test_qml_module
    LIBRARIES
        ${_player_libs}
        Qt6::Qml
        Qt6::QuickTest
        dragon_qml_test_helpers
        dragon_qml_test_helpersplugin
        dragon_qml_aot_harness
)
target_compile_definitions(test_qml_module PRIVATE
    DRAGON_QML_IMPORT_PATH="${PROJECT_BINARY_DIR}/bin"
    DRAGON_TEST_QML_IMPORT_PATH="${CMAKE_CURRENT_BINARY_DIR}/qml"
    QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml"
)
set_property(TEST test_qml_module APPEND PROPERTY ENVIRONMENT
    "DRAGON_AUDIO_SINK=dragonsdlaudiosink"
)

add_test(NAME test_qml_audiooutput
    COMMAND $<TARGET_FILE:test_qml_module>
        -input "${CMAKE_CURRENT_SOURCE_DIR}/qml_audiooutput"
)
set_property(TEST test_qml_audiooutput APPEND PROPERTY ENVIRONMENT
    ${_dragon_common_test_env}
    "DRAGON_AUDIO_SINK=dragonsdlaudiosink"
)
if(PULSEAUDIO_FOUND)
    add_test(NAME test_qml_audiooutput_pulseaudio
        COMMAND $<TARGET_FILE:test_qml_module>
            -input "${CMAKE_CURRENT_SOURCE_DIR}/qml_audiooutput"
    )
    set_property(TEST test_qml_audiooutput_pulseaudio APPEND PROPERTY ENVIRONMENT
        ${_dragon_common_test_env}
        "DRAGON_AUDIO_SINK=dragonpulseaudiosink"
    )
    set_tests_properties(test_qml_audiooutput_pulseaudio PROPERTIES RUN_SERIAL TRUE)
endif()
if(PIPEWIRE_FOUND)
    add_test(NAME test_qml_audiooutput_pipewire
        COMMAND $<TARGET_FILE:test_qml_module>
            -input "${CMAKE_CURRENT_SOURCE_DIR}/qml_audiooutput"
    )
    set_property(TEST test_qml_audiooutput_pipewire APPEND PROPERTY ENVIRONMENT
        ${_dragon_common_test_env}
        "DRAGON_AUDIO_SINK=dragonpipewireaudiosink"
    )
    set_tests_properties(test_qml_audiooutput_pipewire PROPERTIES RUN_SERIAL TRUE)
endif()

if(TARGET Qt6::qmllint)
    file(GLOB _dragon_qml_test_files CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_*.qml"
        "${CMAKE_CURRENT_SOURCE_DIR}/qml_audiooutput/tst_*.qml"
    )
    add_test(NAME test_qmllint
        COMMAND $<TARGET_FILE:Qt6::qmllint>
            -I "${PROJECT_BINARY_DIR}/bin"
            -I "${CMAKE_CURRENT_BINARY_DIR}/qml"
            --unqualified warning
            ${_dragon_qml_test_files}
            "${PROJECT_SOURCE_DIR}/examples/qml-only/WaterfallView.qml"
    )
    add_test(NAME test_qmllint_aot
        COMMAND $<TARGET_FILE:Qt6::qmllint>
            -I "${PROJECT_BINARY_DIR}/bin"
            -I "${CMAKE_CURRENT_BINARY_DIR}/qml"
            --unqualified warning
            --compiler warning
            "${PROJECT_SOURCE_DIR}/examples/qml-only/main.qml"
            "${CMAKE_CURRENT_SOURCE_DIR}/qml_aot/BoundPlayerHarness.qml"
    )
endif()
dragon_add_test(test_sink_null        LIBRARIES ${_player_libs})
dragon_add_test(test_sink_backends    LIBRARIES ${_player_libs})
dragon_add_test(test_voicechannel   LIBRARIES ${_player_libs})
dragon_add_test(test_voice           LIBRARIES ${_player_libs})
dragon_add_test(test_playbackpipeline LIBRARIES ${_player_libs})
dragon_add_test(test_streamclock      LIBRARIES ${_player_libs})
dragon_add_test(test_player_basics    LIBRARIES ${_player_libs})
dragon_add_test(test_player_playback  LIBRARIES ${_player_libs} PkgConfig::FLAC)
dragon_add_backend_test_variants(test_player_playback)
dragon_add_test(test_player_fade      LIBRARIES ${_player_libs} PkgConfig::FLAC)
dragon_add_backend_test_variants(test_player_fade)
dragon_add_test(test_player_signals   LIBRARIES ${_player_libs})
dragon_add_test(test_player_setsource LIBRARIES ${_player_libs})
dragon_add_test(test_player_prefinish LIBRARIES ${_player_libs} PkgConfig::FLAC)
dragon_add_test(test_player_fft       LIBRARIES ${_player_libs})

# Decode-pipeline gapless promotion race (no audio device needed: the
# pipeline is driven directly, without a sink).
dragon_add_test(test_decodepipeline_promotion LIBRARIES ${_player_libs} QCoro6::Core)

# Integration tests
dragon_add_test(test_e2e              LIBRARIES Qt6::Network PkgConfig::FFmpeg)
dragon_add_backend_test_variants(test_e2e)

dragon_add_test(test_network_playback LIBRARIES ${_player_libs})

# SDL gapless tests uses SDL disk driver for PCM capture verification
dragon_add_test(test_e2e_sdl_gapless LIBRARIES ${_player_libs} PkgConfig::FLAC)
set_property(TEST test_e2e_sdl_gapless APPEND PROPERTY ENVIRONMENT
    "DRAGON_AUDIO_SINK=dragonsdlaudiosink"
)

# SDL ReplayGain tests capture the gain that reaches the audio device via the
# SDL disk driver and measure the tone amplitude per window.
dragon_add_test(test_e2e_sdl_replaygain LIBRARIES ${_player_libs} PkgConfig::FLAC)
set_property(TEST test_e2e_sdl_replaygain APPEND PROPERTY ENVIRONMENT
    "DRAGON_AUDIO_SINK=dragonsdlaudiosink"
)

# SDL pause/stop fade PCM capture tests via the SDL disk driver.
dragon_add_test(test_e2e_sdl_fade LIBRARIES ${_player_libs} PkgConfig::FLAC)
set_property(TEST test_e2e_sdl_fade APPEND PROPERTY ENVIRONMENT
    "DRAGON_AUDIO_SINK=dragonsdlaudiosink"
)

dragon_add_test(test_e2e_gapless_data_streams LIBRARIES ${_player_libs} PkgConfig::FLAC)
dragon_add_backend_test_variants(test_e2e_gapless_data_streams
    EXTRA_ENV_PULSEAUDIO "PULSE_SINK=dragon-test-sink"
    EXTRA_ENV_PIPEWIRE "DRAGON_PW_TEST_SINK_NAME=dragon-test-sink"
)

# PipeWire gapless tests requires PipeWire + WirePlumber with dragon-test-sink (monitor ports).
# These capture audio from dragon-test-sink and require exclusive access to the audio graph
# so that other tests playing audio do not mix into the captured PCM stream.
if(PIPEWIRE_FOUND)
    dragon_add_test(test_e2e_pipewire_gapless LIBRARIES ${_player_libs} PkgConfig::FLAC PkgConfig::PIPEWIRE)
    set_tests_properties(test_e2e_pipewire_gapless PROPERTIES
        RUN_SERIAL TRUE
    )
    if(DRAGON_CI_PIPEWIRE AND NOT WIN32)
        set_tests_properties(test_e2e_pipewire_gapless PROPERTIES
            FIXTURES_REQUIRED "dragon_pipewire"
        )
    endif()
endif()

# PulseAudio gapless tests Pulse client output routed to dragon-test-sink,
# captured via PipeWire monitor ports (requires PulseAudio on PipeWire).
if(PIPEWIRE_FOUND AND PULSEAUDIO_FOUND)
    dragon_add_test(test_e2e_pulseaudio_gapless LIBRARIES ${_player_libs} PkgConfig::FLAC PkgConfig::PIPEWIRE)
    set_tests_properties(test_e2e_pulseaudio_gapless PROPERTIES
        RUN_SERIAL TRUE
    )
    if(DRAGON_CI_PIPEWIRE AND NOT WIN32)
        set_tests_properties(test_e2e_pulseaudio_gapless PROPERTIES
            FIXTURES_REQUIRED "dragon_pipewire"
        )
    endif()
endif()

# Audio output tests (one executable, run once per backend via env var)
dragon_add_test(test_audiooutput LIBRARIES SDL3::SDL3 spsc_queue Qt6::Gui)
dragon_add_backend_test_variants(test_audiooutput)

# Stream-name player semantics (one executable, run once per backend via env var)
dragon_add_test(test_player_streamname LIBRARIES ${_player_libs} Qt6::Gui)
dragon_add_backend_test_variants(test_player_streamname)

if(DRAGON_CI_PIPEWIRE AND NOT WIN32)
    foreach(_test ${_dragon_audio_tests} test_e2e_pipewire_gapless test_e2e_pulseaudio_gapless)
        if(TEST ${_test})
            set_tests_properties(${_test} PROPERTIES
                FIXTURES_REQUIRED "dragon_pipewire"
            )
        endif()
    endforeach()
endif()

if(DRAGON_CI_NO_AUDIO)
    set(_no_audio_tests ${_dragon_audio_tests} test_e2e_sdl_gapless test_e2e_sdl_replaygain test_e2e_sdl_fade test_e2e_pipewire_gapless test_e2e_pulseaudio_gapless)
    foreach(_test ${_no_audio_tests})
        if(TEST ${_test})
            set_tests_properties(${_test} PROPERTIES DISABLED TRUE)
        endif()
    endforeach()
endif()

if(NOT WIN32 AND ECM_ENABLE_SANITIZERS MATCHES "thread")
    get_directory_property(_all_tests TESTS)
    foreach(_test ${_all_tests})
        # Exclude daemon lifecycle fixture scripts from LD_PRELOAD;
        # all actual tests (including test_*_pipewire) are included.
        if(NOT _test STREQUAL "pipewire_setup" AND NOT _test STREQUAL "pipewire_cleanup")
            set_property(TEST ${_test} APPEND PROPERTY ENVIRONMENT
                "TSAN_OPTIONS=halt_on_error=0:suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tsan-suppressions.txt:log_path=${PROJECT_BINARY_DIR}/tsan-logs/tsan"
                "LD_PRELOAD=$<TARGET_FILE:tsan_clockjoin_shim>"
            )
        endif()
    endforeach()
endif()
