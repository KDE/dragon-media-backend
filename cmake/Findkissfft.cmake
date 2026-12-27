# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

unset(_kissfft_location)
unset(_kissfft_version)

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PC_kissfft QUIET IMPORTED_TARGET GLOBAL kissfft-float)
endif()

if(PC_kissfft_FOUND)
    if(NOT TARGET kissfft::kissfft)
        add_library(kissfft::kissfft ALIAS PkgConfig::PC_kissfft)
    endif()
    set(_kissfft_location "${PC_kissfft_LINK_LIBRARIES}")
    set(_kissfft_version "${PC_kissfft_VERSION}")
else()
    if(NOT TARGET kissfft::kissfft)
        find_package(kissfft CONFIG QUIET COMPONENTS float)
    endif()
    if(TARGET kissfft::kissfft)
        set(_kissfft_location "${kissfft_DIR}")
        set(_kissfft_version "${KISSFFT_VERSION}")
    endif()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(kissfft
    FOUND_VAR kissfft_FOUND
    REQUIRED_VARS _kissfft_location
    VERSION_VAR _kissfft_version
)

include(FeatureSummary)
set_package_properties(kissfft PROPERTIES
    DESCRIPTION "Fast Fourier transform library"
    URL "https://github.com/mborgerding/kissfft"
)
