# SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

add_executable(DragonMediaBackend-playcd-example
    main.cpp
)

target_link_libraries(DragonMediaBackend-playcd-example PRIVATE
    DragonMediaBackend
    Qt6::Core
)
