# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PC_PipeWire QUIET IMPORTED_TARGET GLOBAL libpipewire-0.3)
endif()

if(PC_PipeWire_FOUND AND NOT TARGET PipeWire::PipeWire)
    add_library(PipeWire::PipeWire ALIAS PkgConfig::PC_PipeWire)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(PipeWire
    FOUND_VAR PipeWire_FOUND
    REQUIRED_VARS PC_PipeWire_LINK_LIBRARIES
    VERSION_VAR PC_PipeWire_VERSION
)

include(FeatureSummary)
set_package_properties(PipeWire PROPERTIES
    DESCRIPTION "PipeWire multimedia server"
    URL "https://pipewire.org"
)
