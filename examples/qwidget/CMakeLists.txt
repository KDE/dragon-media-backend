# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

if(Fetch OR FETCHCONTENT_SOURCE_DIR_KCDDB6)
    FetchContent_Declare(
        KCddb6
        URL https://download.kde.org/stable/release-service/26.12.0/src/libkcddb-26.12.0.tar.xz
        URL_HASH SHA256=64b05d782567ed3d16776f5cb04c1f1db20d0772af32a883328c91c49a88e150
        SYSTEM
        EXCLUDE_FROM_ALL
        FIND_PACKAGE_ARGS QUIET CONFIG
    )
    block()
        set(BUILD_DOC OFF)
        set(BUILD_TESTING OFF)
        FetchContent_MakeAvailable(KCddb6)
    endblock()
endif()
find_package(KCddb6 CONFIG REQUIRED)
set_package_properties(KCddb6 PROPERTIES
    TYPE REQUIRED
    DESCRIPTION "KDE CDDB client library"
    PURPOSE "CD metadata lookup for the qwidget example"
    URL "https://invent.kde.org/multimedia/libkcddb"
)

find_package(Taglib REQUIRED)
set_package_properties(Taglib PROPERTIES
    TYPE REQUIRED
    PURPOSE "Reading audio metadata and ReplayGain tags for the qwidget example"
)

add_executable(DragonMediaBackend-qwidget-example
    main.cpp
    mainwindow.cpp
    mainwindow.h
    dragonplaylist.cpp
    dragonplaylist.h
    dragonvisualizer.cpp
    dragonvisualizer.h
    dragonspectrogram.cpp
    dragonspectrogram.h
    replaygaindialog.cpp
    replaygaindialog.h
    taglibmetadata.cpp
    taglibmetadata.h
)

target_include_directories(DragonMediaBackend-qwidget-example PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/stream
)

target_link_libraries(DragonMediaBackend-qwidget-example PRIVATE
    DragonMediaBackend
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    KF6::I18n
    QCoro6::Core
    KCddb6
    Taglib::Taglib
)
