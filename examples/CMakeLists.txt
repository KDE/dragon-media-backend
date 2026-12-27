# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

if(NOT ANDROID)
    find_package(Qt6Widgets ${DRAGON_MIN_QT_VERSION} CONFIG REQUIRED)
    set_package_properties(Qt6Widgets PROPERTIES
        TYPE REQUIRED
        PURPOSE "QWidget example application"
    )
    add_subdirectory(qwidget)
endif()

find_package(Qt6QuickControls2 ${DRAGON_MIN_QT_VERSION} CONFIG REQUIRED)
set_package_properties(Qt6QuickControls2 PROPERTIES
    TYPE REQUIRED
    PURPOSE "QML example application"
)
find_package(Qt6Quick ${DRAGON_MIN_QT_VERSION} CONFIG REQUIRED)
set_package_properties(Qt6Quick PROPERTIES
    TYPE REQUIRED
    PURPOSE "QML example application"
)
add_subdirectory(qml)

if(Libcdio_FOUND)
    add_subdirectory(playcd)
endif()
