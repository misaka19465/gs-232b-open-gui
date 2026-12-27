/*
 * GS-232B Open Control - rotator controller GUI.
 * Copyright (C) 2026 BG5GEB <bg5geb@misakanet.team>
 *
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "ControlPanel.h"
#include "AppSettings.h"
#include "weather/WindDirectionOffsetDialog.h"

#include <QCheckBox>
#include <QDialog>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TargetControlTests final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void submitsTargets_data();
    void submitsTargets();
    void rejectedInputCanBeCorrected();
    void stationGridChangesTakeEffect();
    void presetTargetsAreSavedWithoutMoving();
    void presetTargetRequiresStationGrid();
    void requestedBearingUsesCompensationAndNearestReachablePosition();
    void selectedAlertTargetsWorkInManualAndTrackingModes();
    void controlModesAreMutuallyExclusive();
    void windDirectionOffsetDialogPersistsAngle();
    void cancellationDoesNotMove();
    void disablingCancelsPendingInput();
    void elevationRemainsNumeric();

private:
    QTemporaryDir m_settingsDirectory;
};

namespace {

QLineEdit *edit(ControlPanel &panel, const QString &objectName, const QString &text)
{
    auto *editor = panel.findChild<QLineEdit *>(objectName);
    editor->setText(text);
    editor->setFocus();
    return editor;
}

} // namespace

void TargetControlTests::initTestCase()
{
    QVERIFY(m_settingsDirectory.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settingsDirectory.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDirectory.path());
}

void TargetControlTests::submitsTargets_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("command");
    QTest::newRow("grid") << QStringLiteral("FN31") << QStringLiteral("M023");
    QTest::newRow("eight-character-grid") << QStringLiteral("PM95AA12") << QStringLiteral("M246");
    QTest::newRow("callsign") << QStringLiteral("ja1abc") << QStringLiteral("M011");
    QTest::newRow("prefix") << QStringLiteral("JA") << QStringLiteral("M011");
    QTest::newRow("long-call") << QStringLiteral("EA8/K1ABC/P") << QStringLiteral("M335");
    QTest::newRow("numeric") << QStringLiteral("405") << QStringLiteral("M045");
    QTest::newRow("upper-limit") << QStringLiteral("450") << QStringLiteral("M090");
    QTest::newRow("north") << QStringLiteral("0") << QStringLiteral("M000");
}

void TargetControlTests::submitsTargets()
{
    QFETCH(QString, input);
    QFETCH(QString, command);
    ControlPanel panel;
    panel.setStationGrid(QStringLiteral("PM95AA"));
    panel.setCommandEnabled(true);
    panel.show();
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);
    auto *editor = edit(panel, QStringLiteral("azimuthInput"), input);
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(commands.size(), 1);
    QCOMPARE(commands.first().first().toString(), command);
}

void TargetControlTests::rejectedInputCanBeCorrected()
{
    ControlPanel panel;
    panel.setStationGrid(QStringLiteral("PM95AA"));
    panel.setCommandEnabled(true);
    panel.show();
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);
    QSignalSpy errors(&panel, &ControlPanel::inputError);
    auto *editor = panel.findChild<QLineEdit *>(QStringLiteral("azimuthInput"));
    for (const QString input : {QString(), QStringLiteral("Q1ABC"), QStringLiteral("9223372036854775808"),
                               QStringLiteral("PM95AA"), QStringLiteral("JA1ABC/MM")}) {
        editor->setText(input);
        QTest::keyClick(editor, Qt::Key_Return);
        QVERIFY(commands.isEmpty());
        QCOMPARE(errors.size(), 1);
        QVERIFY(!errors.takeFirst().first().toString().isEmpty());
        QCOMPARE(editor->text(), input);
        editor->setText(QStringLiteral("JA"));
        QTest::keyClick(editor, Qt::Key_Return);
        QCOMPARE(commands.size(), 1);
        QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M011"));
    }
}

void TargetControlTests::stationGridChangesTakeEffect()
{
    ControlPanel panel;
    panel.setCommandEnabled(true);
    panel.show();
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);
    auto *editor = edit(panel, QStringLiteral("azimuthInput"), QStringLiteral("JA"));
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(commands.isEmpty());
    panel.setStationGrid(QStringLiteral("PM95AA"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M011"));
    editor = edit(panel, QStringLiteral("azimuthInput"), QStringLiteral("PM95AA"));
    panel.setStationGrid(QStringLiteral("FN31"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M335"));
    panel.setStationGrid({});
    editor = edit(panel, QStringLiteral("azimuthInput"), QStringLiteral("JA"));
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(commands.isEmpty());
    editor->setText(QStringLiteral("360"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M000"));
}

void TargetControlTests::presetTargetsAreSavedWithoutMoving()
{
    QVERIFY(AppSettings().setShortestPathEnabled(true));
    QVERIFY(AppSettings().setAzimuthOffset(0));
    QVERIFY(AppSettings().setPresetAngle(AppSettings::Axis::Azimuth, 0, 0));
    ControlPanel panel;
    panel.setStationGrid(QStringLiteral("PM95AA"));
    panel.setCommandEnabled(true);
    panel.setPosition(0, 20);
    panel.show();
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);
    auto *button = panel.findChild<QPushButton *>(QStringLiteral("azimuthPreset0"));
    auto *editor = panel.findChild<QLineEdit *>(QStringLiteral("azimuthPresetEditor0"));
    auto *longPath = panel.findChild<QCheckBox *>(QStringLiteral("longPath"));

    button->customContextMenuRequested(QPoint());
    editor->setText(QStringLiteral("fn31"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(AppSettings().presetTarget(AppSettings::Axis::Azimuth, 0), QStringLiteral("FN31"));
    QCOMPARE(button->text(), QStringLiteral("FN31"));
    QVERIFY(commands.isEmpty());
    button->click();
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M023"));

    // Re-editing preserves the target string rather than a converted angle.
    button->customContextMenuRequested(QPoint());
    QCOMPARE(editor->text(), QStringLiteral("FN31"));
    editor->setText(QStringLiteral("ja1abc"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(AppSettings().presetTarget(AppSettings::Axis::Azimuth, 0), QStringLiteral("JA1ABC"));
    QCOMPARE(button->text(), QStringLiteral("JA1ABC"));
    QVERIFY(commands.isEmpty());
    button->click();
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M011"));

    // Toggling long path resolves the saved target at rotation time without altering the preset.
    longPath->setChecked(true);
    QCOMPARE(AppSettings().presetTarget(AppSettings::Axis::Azimuth, 0), QStringLiteral("JA1ABC"));
    QCOMPARE(button->text(), QStringLiteral("JA1ABC"));
    button->click();
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M191"));

    // Updating the station grid takes effect on subsequent clicks of the saved target preset.
    longPath->setChecked(false);
    button->customContextMenuRequested(QPoint());
    editor->setText(QStringLiteral("PM95AA"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(AppSettings().presetTarget(AppSettings::Axis::Azimuth, 0), QStringLiteral("PM95AA"));
    QCOMPARE(button->text(), QStringLiteral("PM95AA"));
    QVERIFY(commands.isEmpty());
    panel.setStationGrid(QStringLiteral("FN31"));
    button->click();
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M335"));

    // A reopened panel restores and displays the saved target preset directly.
    ControlPanel restored;
    restored.setStationGrid(QStringLiteral("FN31"));
    restored.setCommandEnabled(true);
    QSignalSpy restoredCommands(&restored, &ControlPanel::commandRequested);
    auto *restoredButton = restored.findChild<QPushButton *>(QStringLiteral("azimuthPreset0"));
    QCOMPARE(restoredButton->text(), QStringLiteral("PM95AA"));
    restoredButton->click();
    QCOMPARE(restoredCommands.takeFirst().first().toString(), QStringLiteral("M335"));

    // Overwriting with a numeric angle restores direct-angle behavior unaffected by LP.
    longPath->setChecked(true);
    button->customContextMenuRequested(QPoint());
    editor->setText(QStringLiteral("90"));
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(AppSettings().presetTarget(AppSettings::Axis::Azimuth, 0).isEmpty());
    QCOMPARE(AppSettings().presetAngle(AppSettings::Axis::Azimuth, 0), 90);
    button->click();
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M090"));
}

void TargetControlTests::presetTargetRequiresStationGrid()
{
    QVERIFY(AppSettings().setShortestPathEnabled(true));
    QVERIFY(AppSettings().setPresetAngle(AppSettings::Axis::Azimuth, 0, 45));
    ControlPanel panel;
    panel.show();
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);
    QSignalSpy errors(&panel, &ControlPanel::inputError);
    auto *button = panel.findChild<QPushButton *>(QStringLiteral("azimuthPreset0"));
    auto *editor = panel.findChild<QLineEdit *>(QStringLiteral("azimuthPresetEditor0"));

    // Invalid targets are still rejected at edit time.
    button->customContextMenuRequested(QPoint());
    editor->setText(QStringLiteral("Q1ABC"));
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(commands.isEmpty());
    QCOMPARE(errors.size(), 1);
    errors.clear();
    QCOMPARE(AppSettings().presetAngle(AppSettings::Axis::Azimuth, 0), 45);
    QVERIFY(AppSettings().presetTarget(AppSettings::Axis::Azimuth, 0).isEmpty());
    QVERIFY(editor->isVisible());

    // Valid targets are saved and displayed directly even before setting a station grid.
    editor->setText(QStringLiteral("JA"));
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(commands.isEmpty());
    QVERIFY(errors.isEmpty());
    QCOMPARE(AppSettings().presetTarget(AppSettings::Axis::Azimuth, 0), QStringLiteral("JA"));
    QCOMPARE(button->text(), QStringLiteral("JA"));
    QVERIFY(!editor->isVisible());

    // Clicking while disconnected does not move or emit an error.
    button->click();
    QVERIFY(commands.isEmpty());
    QVERIFY(errors.isEmpty());

    // Clicking while connected without a station grid reports an error and does not move.
    panel.setCommandEnabled(true);
    button->click();
    QVERIFY(commands.isEmpty());
    QCOMPARE(errors.size(), 1);
    errors.clear();

    // Setting the station grid allows the preserved target preset to resolve and rotate.
    panel.setStationGrid(QStringLiteral("PM95AA"));
    button->click();
    QVERIFY(errors.isEmpty());
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M011"));
}

void TargetControlTests::requestedBearingUsesCompensationAndNearestReachablePosition()
{
    QVERIFY(AppSettings().setShortestPathEnabled(true));
    QVERIFY(AppSettings().setAzimuthOffset(0));
    ControlPanel panel;
    panel.setCommandEnabled(true);
    panel.setPosition(400, 0);
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);

    panel.requestAzimuthBearing(10);
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M370"));

    panel.setShortestPathEnabled(false);
    panel.requestAzimuthBearing(10);
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M010"));

    panel.setShortestPathEnabled(true);
    panel.setAzimuthOffset(30);
    panel.requestAzimuthBearing(10);
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M340"));
}

void TargetControlTests::selectedAlertTargetsWorkInManualAndTrackingModes()
{
    ControlPanel panel;
    panel.setStationGrid(QStringLiteral("PM95AA"));
    panel.setAzimuthOffset(0);
    panel.setCommandEnabled(true);
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);
    auto *manual = panel.findChild<QRadioButton *>(QStringLiteral("manualMode"));
    auto *tracking = panel.findChild<QRadioButton *>(QStringLiteral("trackingMode"));
    QVERIFY(manual);
    QVERIFY(tracking);

    manual->click();
    QVERIFY(!panel.trackingEnabled());
    QVERIFY(panel.requestTarget(QStringLiteral("JA1ABC")));
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M011"));

    tracking->click();
    QVERIFY(panel.trackingEnabled());
    QVERIFY(panel.requestTarget(QStringLiteral("JA1ABC")));
    QCOMPARE(commands.takeFirst().first().toString(), QStringLiteral("M011"));
}

void TargetControlTests::controlModesAreMutuallyExclusive()
{
    QVERIFY(AppSettings().setWindProtectionEnabled(false));
    ControlPanel panel;
    auto *manual = panel.findChild<QRadioButton *>(QStringLiteral("manualMode"));
    auto *tracking = panel.findChild<QRadioButton *>(QStringLiteral("trackingMode"));
    auto *windProtection = panel.findChild<QRadioButton *>(QStringLiteral("windProtectionMode"));
    QVERIFY(manual);
    QVERIFY(tracking);
    QVERIFY(windProtection);
    QVERIFY(manual->isChecked());
    QVERIFY(!tracking->isChecked());
    QVERIFY(!windProtection->isChecked());

    QSignalSpy trackingChanges(&panel, &ControlPanel::trackingEnabledChanged);
    QSignalSpy windChanges(&panel, &ControlPanel::windProtectionEnabledChanged);
    tracking->click();
    QVERIFY(tracking->isChecked());
    QVERIFY(!manual->isChecked());
    QVERIFY(!windProtection->isChecked());
    QVERIFY(panel.trackingEnabled());
    QVERIFY(!panel.windProtectionEnabled());

    windProtection->click();
    QVERIFY(!tracking->isChecked());
    QVERIFY(!manual->isChecked());
    QVERIFY(windProtection->isChecked());
    QVERIFY(!panel.trackingEnabled());
    QVERIFY(panel.windProtectionEnabled());

    manual->click();
    QVERIFY(manual->isChecked());
    QVERIFY(!tracking->isChecked());
    QVERIFY(!windProtection->isChecked());
    QVERIFY(!panel.trackingEnabled());
    QVERIFY(!panel.windProtectionEnabled());
    QCOMPARE(trackingChanges.size(), 2);
    QCOMPARE(windChanges.size(), 2);

    QVERIFY(AppSettings().setWindProtectionEnabled(true));
    ControlPanel restoredPanel;
    QVERIFY(!restoredPanel.findChild<QRadioButton *>(QStringLiteral("manualMode"))->isChecked());
    QVERIFY(!restoredPanel.findChild<QRadioButton *>(QStringLiteral("trackingMode"))->isChecked());
    QVERIFY(restoredPanel.findChild<QRadioButton *>(QStringLiteral("windProtectionMode"))
                ->isChecked());
    QVERIFY(AppSettings().setWindProtectionEnabled(false));
}

void TargetControlTests::windDirectionOffsetDialogPersistsAngle()
{
    QVERIFY(AppSettings().setWindDirectionOffset(90));
    WindDirectionOffsetDialog dialog;
    auto *offset = dialog.findChild<QSpinBox *>(QStringLiteral("windDirectionOffset"));
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("saveWindDirectionOffset"));
    QVERIFY(offset);
    QVERIFY(save);
    QCOMPARE(offset->value(), 90);
    offset->setValue(270);
    save->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(AppSettings().windDirectionOffset(), 270);
}

void TargetControlTests::cancellationDoesNotMove()
{
    ControlPanel panel;
    panel.setStationGrid(QStringLiteral("PM95AA"));
    panel.setCommandEnabled(true);
    panel.show();
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);
    auto *input = edit(panel, QStringLiteral("azimuthInput"), QStringLiteral("JA"));
    QTest::keyClick(input, Qt::Key_Escape);
    QVERIFY(commands.isEmpty());
    edit(panel, QStringLiteral("azimuthInput"), QStringLiteral("JA"));
    panel.findChild<QLineEdit *>(QStringLiteral("elevationInput"))->setFocus();
    QCoreApplication::processEvents();
    QVERIFY(commands.isEmpty());
}

void TargetControlTests::disablingCancelsPendingInput()
{
    ControlPanel panel;
    panel.setStationGrid(QStringLiteral("PM95AA"));
    panel.setCommandEnabled(true);
    panel.show();
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);
    auto *editor = edit(panel, QStringLiteral("azimuthInput"), QStringLiteral("JA"));
    panel.setCommandEnabled(false);
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(commands.isEmpty());
}

void TargetControlTests::elevationRemainsNumeric()
{
    ControlPanel panel;
    panel.setCommandEnabled(true);
    panel.setPosition(405, 20);
    panel.show();
    QSignalSpy commands(&panel, &ControlPanel::commandRequested);
    auto *editor = edit(panel, QStringLiteral("elevationInput"), QStringLiteral("JA"));
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(commands.isEmpty());
    editor->setText(QStringLiteral("90"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(commands.size(), 1);
    QCOMPARE(commands.first().first().toString(), QStringLiteral("W405 090"));
}

QTEST_MAIN(TargetControlTests)
#include "TargetControlTests.moc"
