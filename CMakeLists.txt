# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

cmake_minimum_required(VERSION 3.28)

project(DragonMediaBackend
    VERSION 0.91.0
    DESCRIPTION "KDE audio library using SDL3, ffmpeg, kissfft, and C++23"
    LANGUAGES CXX
)

find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    message(STATUS "ccache found and enabled")
else()
    message(STATUS "ccache not found")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ECM 6.13.0 NO_MODULE)
set(CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake" ${ECM_MODULE_PATH})

include(FeatureSummary)
set_package_properties(ECM PROPERTIES
    TYPE REQUIRED
    DESCRIPTION "Extra CMake Modules."
    URL "https://invent.kde.org/frameworks/extra-cmake-modules"
)
feature_summary(WHAT REQUIRED_PACKAGES_NOT_FOUND FATAL_ON_MISSING_REQUIRED_PACKAGES)

option(BUILD_TESTING "Build the testing tree." OFF)
option(BUILD_EXAMPLES "Build examples" OFF)
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMGenerateExportHeader)
include(ECMGenerateHeaders)
include(ECMQtDeclareLoggingCategory)
include(ECMSetupVersion)
include(ECMFeatureSummary)
include(ECMGenerateQDoc)
include(KDEClangFormat)
include(KDEGitCommitHooks)
include(ECMUninstallTarget)
if(ECM_VERSION VERSION_GREATER_EQUAL 6.34.0)
    include(ECMInstalledLibraryCheck)
endif()

if(BUILD_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    # workaround for https://gcc.gnu.org/bugzilla/show_bug.cgi?id=68080
    add_compile_options(-fprofile-update=atomic)
endif()

ecm_setup_version(PROJECT
    VARIABLE_PREFIX DRAGONMEDIABACKEND
    VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/dragonmediabackend_version.h"
    PACKAGE_VERSION_FILE "${CMAKE_CURRENT_BINARY_DIR}/DragonMediaBackendConfigVersion.cmake"
    COMPATIBILITY SameMajorVersion
    SOVERSION ${PROJECT_VERSION_MAJOR}
)

include(FetchContent)

option(Fetch "Allow CMake FetchContent to download dependencies that are not found" OFF)

# Allow CI to provide local source clones instead of downloading
if(EXISTS "${PROJECT_SOURCE_DIR}/kissfft-src" AND NOT DEFINED FETCHCONTENT_SOURCE_DIR_KISSFFT)
    set(FETCHCONTENT_SOURCE_DIR_KISSFFT "${PROJECT_SOURCE_DIR}/kissfft-src")
endif()
if(EXISTS "${PROJECT_SOURCE_DIR}/sdl3-src" AND NOT DEFINED FETCHCONTENT_SOURCE_DIR_SDL3)
    set(FETCHCONTENT_SOURCE_DIR_SDL3 "${PROJECT_SOURCE_DIR}/sdl3-src")
endif()

# hey libc++ please implement C++23
block()
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_FLAGS "-std=c++23")
    check_cxx_source_compiles("
        #include <thread>
        int main() { std::stop_token t; return t.stop_possible() ? 1 : 0; }
    " DRAGON_HAVE_STD_STOP_TOKEN)
    if(NOT DRAGON_HAVE_STD_STOP_TOKEN)
        set(CMAKE_REQUIRED_FLAGS "-std=c++23 -fexperimental-library")
        check_cxx_source_compiles("
            #include <thread>
            int main() { std::stop_source s; std::jthread j; return 0; }
        " DRAGON_STOP_TOKEN_WITH_EXPERIMENTAL_LIBRARY)
        if(NOT DRAGON_STOP_TOKEN_WITH_EXPERIMENTAL_LIBRARY)
            message(FATAL_ERROR
                "std::stop_token/std::jthread are unavailable and -fexperimental-library "
                "did not enable them: the C++ standard library is too old for this pipeline.")
        endif()
        add_compile_options(-fexperimental-library)
        message(STATUS "std::stop_token needs -fexperimental-library")
    endif()
endblock()


set(DRAGON_MIN_QT_VERSION 6.8)
find_package(Qt6 ${DRAGON_MIN_QT_VERSION} REQUIRED COMPONENTS Core Network Gui Qml QmlIntegration)
find_package(KF6KIO REQUIRED)
find_package(KF6CoreAddons REQUIRED)
find_package(KF6I18n REQUIRED)

if(ANDROID)
    message(STATUS "Android build: SDK=${ANDROID_SDK_ROOT} NDK=${ANDROID_NDK} ABI=${ANDROID_ABI}")
endif()

if(Fetch OR FETCHCONTENT_SOURCE_DIR_SDL3)
    FetchContent_Declare(
        SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.4.12
        SYSTEM
        FIND_PACKAGE_ARGS QUIET
    )
    block()
        set(SDL_SHARED ON)
        set(SDL_STATIC OFF)
        set(SDL_TEST_LIBRARY OFF)
        set(SDL_TESTS OFF)
        # Only build the audio subsystem; dragon-media-backend only uses SDL for audio output
        set(SDL_VIDEO OFF)
        set(SDL_JOYSTICK OFF)
        set(SDL_HAPTIC OFF)
        set(SDL_SENSOR OFF)
        set(SDL_POWER OFF)
        set(SDL_GPU OFF)
        set(SDL_CAMERA OFF)
        set(SDL_DIALOG OFF)
        set(SDL_RENDER OFF)
        set(SDL_UNIX_CONSOLE_BUILD ON)
        FetchContent_MakeAvailable(SDL3)
    endblock()
    # Disable PCH on MSVC; it fails on virtiofs/network drives with C1083
    if(TARGET SDL3-shared)
        set_target_properties(SDL3-shared PROPERTIES DISABLE_PRECOMPILE_HEADERS ON)
    endif()
endif()
find_package(SDL3 CONFIG REQUIRED)
set_package_properties(SDL3 PROPERTIES
    TYPE REQUIRED
    PURPOSE "SDL3 audio output sink"
)

find_package(FFmpeg REQUIRED)
set_package_properties(FFmpeg PROPERTIES
    TYPE REQUIRED
    PURPOSE "Audio demuxing, decoding, and resampling"
)

if(NOT ANDROID)
    find_package(PipeWire)
    set_package_properties(PipeWire PROPERTIES
        TYPE OPTIONAL
        PURPOSE "PipeWire audio output sink"
    )

    find_package(PulseAudio)
    set_package_properties(PulseAudio PROPERTIES
        TYPE OPTIONAL
        PURPOSE "PulseAudio audio output sink"
    )

    find_package(Libcdio)
    set_package_properties(Libcdio PROPERTIES
        TYPE OPTIONAL
        PURPOSE "Playing audio CDs through audiocd:/ URLs"
    )
endif()

if(Fetch OR FETCHCONTENT_SOURCE_DIR_KISSFFT)
    FetchContent_Declare(
        kissfft
        GIT_REPOSITORY https://github.com/mborgerding/kissfft.git
        GIT_TAG 131.2.0
        SYSTEM
        EXCLUDE_FROM_ALL
        FIND_PACKAGE_ARGS QUIET
    )
    block()
        set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
        set(KISSFFT_DATATYPE "float")
        set(KISSFFT_TEST OFF)
        set(KISSFFT_TOOLS OFF)
        set(KISSFFT_STATIC OFF)
        set(KISSFFT_PKGCONFIG OFF)
        FetchContent_MakeAvailable(kissfft)
    endblock()
endif()
find_package(kissfft REQUIRED)
set_package_properties(kissfft PROPERTIES
    TYPE REQUIRED
    PURPOSE "Spectrum analysis for the visualization pipeline"
)

if(Fetch OR FETCHCONTENT_SOURCE_DIR_QCORO6)
    FetchContent_Declare(
        QCoro6
        GIT_REPOSITORY https://github.com/qcoro/qcoro.git
        GIT_TAG v0.13.0
        PATCH_COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch-qcoro.sh" "<SOURCE_DIR>"
        SYSTEM
        EXCLUDE_FROM_ALL
        FIND_PACKAGE_ARGS QUIET CONFIG COMPONENTS Core Network
    )
    block()
        set(QCORO_BUILD_EXAMPLES OFF)
        set(QCORO_BUILD_TESTING OFF)
        set(QCORO_WITH_QTDBUS OFF)
        set(QCORO_WITH_QTNETWORK ON)
        set(QCORO_WITH_QTQUICK OFF)
        set(QCORO_WITH_QTWEBSOCKETS OFF)
        set(QCORO_WITH_QML OFF)
        set(QCORO_WITH_QTTEST OFF)
        set(BUILD_SHARED_LIBS ON)
        set(BUILD_TESTING OFF)
        FetchContent_MakeAvailable(QCoro6)
    endblock()

    foreach(_qcoro_target IN ITEMS QCoro6Core QCoro6Network)
        if(TARGET ${_qcoro_target})
            kde_target_enable_exceptions(${_qcoro_target} PRIVATE)
            set_target_properties(${_qcoro_target} PROPERTIES COMPILE_WARNING_AS_ERROR OFF)
        endif()
    endforeach()
endif()
find_package(QCoro6 CONFIG REQUIRED COMPONENTS Core Network)
set_package_properties(QCoro6 PROPERTIES
    TYPE REQUIRED
    DESCRIPTION "Coroutines for Qt6"
    PURPOSE "Asynchronous stream handling"
    URL "https://github.com/qcoro/qcoro"
)

add_library(spsc_queue INTERFACE)
target_include_directories(spsc_queue INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/LockFreeSpscQueue>
)

set(CMAKE_AUTOMOC ON)

ecm_qt_declare_logging_category(DragonMediaBackend_SOURCES
    HEADER "dragonmediabackend_logging.h"
    IDENTIFIER "dragonMediaBackendPlayer"
    CATEGORY_NAME "org.kde.dragonmediabackend.player"
    DESCRIPTION "DragonMediaBackend (player core)"
    EXPORT DragonMediaBackend
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(DragonMediaBackend_SOURCES
    HEADER "dragonmediabackend_decoder_logging.h"
    IDENTIFIER "dragonMediaBackendDecoder"
    CATEGORY_NAME "org.kde.dragonmediabackend.decoder"
    DESCRIPTION "DragonMediaBackend (ffmpeg decoder)"
    EXPORT DragonMediaBackend
    DEFAULT_SEVERITY Info
)

ecm_qt_export_logging_category(
    IDENTIFIER "dragonMediaBackendAudio"
    CATEGORY_NAME "org.kde.dragonmediabackend.audio"
    DESCRIPTION "DragonMediaBackend (SDL audio output)"
    EXPORT DragonMediaBackend
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(DragonMediaBackend_SOURCES
    HEADER "dragonmediabackend_fft_logging.h"
    IDENTIFIER "dragonMediaBackendFft"
    CATEGORY_NAME "org.kde.dragonmediabackend.fft"
    DESCRIPTION "DragonMediaBackend (FFT processor)"
    EXPORT DragonMediaBackend
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(DragonMediaBackend_SOURCES
    HEADER "dragonmediabackend_network_logging.h"
    IDENTIFIER "dragonMediaBackendNetwork"
    CATEGORY_NAME "org.kde.dragonmediabackend.network"
    DESCRIPTION "DragonMediaBackend (radio stream)"
    EXPORT DragonMediaBackend
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(DragonMediaBackend_SOURCES
    HEADER "dragonmediabackend_decode_logging.h"
    IDENTIFIER "dragonMediaBackendDecode"
    CATEGORY_NAME "org.kde.dragonmediabackend.decode"
    DESCRIPTION "DragonMediaBackend (decode pipeline)"
    EXPORT DragonMediaBackend
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(DragonMediaBackend_SOURCES
    HEADER "dragonmediabackend_factory_logging.h"
    IDENTIFIER "dragonMediaBackendFactory"
    CATEGORY_NAME "org.kde.dragonmediabackend.factory"
    DESCRIPTION "DragonMediaBackend (sink factory)"
    EXPORT DragonMediaBackend
    DEFAULT_SEVERITY Info
)

ecm_qt_install_logging_categories(
    EXPORT DragonMediaBackend
    FILE dragonmediabackend.categories
    DESTINATION "${KDE_INSTALL_LOGGINGCATEGORIESDIR}"
    SORT
)

set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(BUILD_EXAMPLES)
    add_compile_definitions(DRAGONMEDIABACKEND_BUILD_EXAMPLES)
endif()

if(BUILD_TESTING)
    add_compile_definitions(DRAGONMEDIABACKEND_BUILD_TESTING)
endif()

add_subdirectory(src)

ecm_generate_export_header(DragonMediaBackend
    BASE_NAME DragonMediaBackend
    EXPORT_MACRO_NAME DRAGONMEDIABACKEND_EXPORT
    EXPORT_FILE_NAME dragonmediabackend_export.h
    VERSION ${PROJECT_VERSION}
    USE_VERSION_HEADER "\"dragonmediabackend_version.h\""
    DEPRECATED_BASE_VERSION 0
)

ecm_generate_headers(DragonMediaBackend_CamelCase_HEADERS
    HEADER_NAMES
        DragonAudioOutput
        DragonCdToc
        DragonCdTocReader
        DragonCdTrack
        DragonFftChannel
        DragonFftFrame
        DragonIcyMetadata
        DragonPlayer
        DragonReplayGain
        DragonReplayGainTags
        DragonSpectrumAnalyzer
        DragonSourceOptions
    RELATIVE include/DragonMediaBackend
    REQUIRED_HEADERS DragonMediaBackend_HEADERS
)

target_sources(DragonMediaBackend
    PUBLIC
        FILE_SET HEADERS
            BASE_DIRS
                ${CMAKE_CURRENT_SOURCE_DIR}/include/DragonMediaBackend
                ${CMAKE_CURRENT_BINARY_DIR}
            FILES
                ${DragonMediaBackend_HEADERS}
                ${DragonMediaBackend_CamelCase_HEADERS}
                ${CMAKE_CURRENT_BINARY_DIR}/dragonmediabackend_export.h
                ${CMAKE_CURRENT_BINARY_DIR}/dragonmediabackend_version.h
)

install(TARGETS DragonMediaBackend
    EXPORT DragonMediaBackend-targets
    FILE_SET HEADERS
        DESTINATION ${KDE_INSTALL_INCLUDEDIR}/DragonMediaBackend
    ${KF_INSTALL_TARGETS_DEFAULT_ARGS}
)

# DLL hell, not clear if we should do this or not
if(WIN32 AND TARGET SDL3-shared)
    install(TARGETS SDL3-shared
        RUNTIME DESTINATION ${KDE_INSTALL_BINDIR}
    )
endif()

install(FILES org.kde.dragonmediabackend.metainfo.xml
    DESTINATION ${KDE_INSTALL_METAINFODIR}
)

include(CMakePackageConfigHelpers)

set(CMAKECONFIG_INSTALL_DIR "${KDE_INSTALL_CMAKEPACKAGEDIR}/DragonMediaBackend")

install(EXPORT DragonMediaBackend-targets
    FILE DragonMediaBackend-targets.cmake
    NAMESPACE DragonMediaBackend::
    DESTINATION ${CMAKECONFIG_INSTALL_DIR}
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/DragonMediaBackendConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/DragonMediaBackendConfig.cmake
    INSTALL_DESTINATION ${CMAKECONFIG_INSTALL_DIR}
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/DragonMediaBackendConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/DragonMediaBackendConfigVersion.cmake
    DESTINATION ${CMAKECONFIG_INSTALL_DIR}
    COMPONENT Devel
)

if(ECM_VERSION VERSION_GREATER_EQUAL 6.34.0)
    ecm_add_installed_library_check(DragonMediaBackend
        PACKAGE_NAME "DragonMediaBackend"
        PACKAGE_TARGET_NAMESPACE "DragonMediaBackend::"
        QT_STRICT_MODE_LEVEL ${DRAGON_MIN_QT_VERSION}
    )

    ecm_installed_library_check_include_strings(DragonMediaBackend
        HEADERS ${DragonMediaBackend_CamelCase_HEADERS}
    )

    ecm_installed_library_check_version_preprocessor_macros(DragonMediaBackend
        PREFIX DRAGONMEDIABACKEND
    )
endif()

file(GLOB ALL_ROOT_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)
file(GLOB_RECURSE ALL_SRC_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
)
file(GLOB_RECURSE ALL_INCLUDE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
)
file(GLOB_RECURSE ALL_EXAMPLE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/*.h"
)
file(GLOB_RECURSE ALL_TEST_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.h"
)
set(ALL_CLANG_FORMAT_SOURCE_FILES
    ${ALL_ROOT_FILES}
    ${ALL_SRC_FILES}
    ${ALL_INCLUDE_FILES}
    ${ALL_EXAMPLE_FILES}
    ${ALL_TEST_FILES}
)

kde_clang_format(${ALL_CLANG_FORMAT_SOURCE_FILES})
kde_configure_git_pre_commit_hook(CHECKS CLANG_FORMAT)

if(BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

ecm_feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
