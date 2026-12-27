# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PC_FLAC QUIET IMPORTED_TARGET GLOBAL flac)
endif()

if(PC_FLAC_FOUND AND NOT TARGET FLAC::FLAC)
    add_library(FLAC::FLAC ALIAS PkgConfig::PC_FLAC)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(FLAC
    FOUND_VAR FLAC_FOUND
    REQUIRED_VARS PC_FLAC_LINK_LIBRARIES
    VERSION_VAR PC_FLAC_VERSION
)

include(FeatureSummary)
set_package_properties(FLAC PROPERTIES
    DESCRIPTION "Free Lossless Audio Codec library"
    URL "https://xiph.org/flac/"
)
