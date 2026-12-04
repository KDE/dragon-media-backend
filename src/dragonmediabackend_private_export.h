/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 *
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_export.h"

// Symbols exported for audio sink plugin shared libraries
// that are not part of the public installed API.
#define DRAGONMEDIABACKEND_SINK_EXPORT DRAGONMEDIABACKEND_EXPORT

// Symbols exported only when tests or examples are built.
#if defined(DRAGONMEDIABACKEND_BUILD_TESTING) || defined(DRAGONMEDIABACKEND_BUILD_EXAMPLES)
#define DRAGONMEDIABACKEND_TESTS_EXPORT DRAGONMEDIABACKEND_EXPORT
#else
#define DRAGONMEDIABACKEND_TESTS_EXPORT
#endif
