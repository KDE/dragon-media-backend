# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PC_Libcdio QUIET IMPORTED_TARGET GLOBAL libcdio)
endif()

if(PC_Libcdio_FOUND AND NOT TARGET Libcdio::Libcdio)
    add_library(Libcdio::Libcdio ALIAS PkgConfig::PC_Libcdio)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Libcdio
    FOUND_VAR Libcdio_FOUND
    REQUIRED_VARS PC_Libcdio_LINK_LIBRARIES
    VERSION_VAR PC_Libcdio_VERSION
)

include(FeatureSummary)
set_package_properties(Libcdio PROPERTIES
    DESCRIPTION "GNU Compact Disc Input and Control Library"
    URL "https://www.gnu.org/software/libcdio/"
)
