# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PC_FFmpeg QUIET IMPORTED_TARGET GLOBAL
        libavformat>=60
        libavcodec>=60
        libswresample>=4
        libavutil>=58
    )
endif()

if(PC_FFmpeg_FOUND AND NOT TARGET FFmpeg::FFmpeg)
    add_library(FFmpeg::FFmpeg ALIAS PkgConfig::PC_FFmpeg)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(FFmpeg
    FOUND_VAR FFmpeg_FOUND
    REQUIRED_VARS PC_FFmpeg_LINK_LIBRARIES
    VERSION_VAR PC_FFmpeg_libavformat_VERSION
)

include(FeatureSummary)
set_package_properties(FFmpeg PROPERTIES
    DESCRIPTION "Multimedia framework for audio/video demuxing, decoding, and resampling"
    URL "https://ffmpeg.org"
)
