/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 *
 * Qt Quick Test runner for the org.kde.dragonmediabackend QML module.
 * Loads the module the way a standalone engine process (qml6) loads it:
 * via an import path, with no context properties and no imperative
 * registration, driving all test cases from QML in tests/qml/tst_*.qml.
 */

#include "logging_timestamp_init.h"
#include "qml_test_helpers/testqmlhelpers.h"

#include <QQmlEngine>
#include <QtQml/qqmlextensionplugin.h>
#include <QtQuickTest>

Q_IMPORT_QML_PLUGIN(org_kde_dragonmediabackend_testPlugin)

class QmlModuleSetup : public QObject
{
    Q_OBJECT

public Q_SLOTS:
    void applicationAvailable()
    {
        QmlWarningCollector::install();
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->addImportPath(QStringLiteral(DRAGON_QML_IMPORT_PATH));
        engine->addImportPath(QStringLiteral(DRAGON_TEST_QML_IMPORT_PATH));
    }

    void cleanupTestCase()
    {
        const QStringList warnings = QmlWarningCollector::take();
        if (!warnings.isEmpty()) {
            qFatal("Unexpected QML warnings during test run:\n%s", qPrintable(warnings.join(QLatin1Char('\n'))));
        }
    }
};

QUICK_TEST_MAIN_WITH_SETUP(dragonmediabackend_qml, QmlModuleSetup)

#include "test_qml_module.moc"
