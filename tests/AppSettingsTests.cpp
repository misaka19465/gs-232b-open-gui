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

#include "AppSettings.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <array>
#include <limits>

class AppSettingsTests final : public QObject
{
    Q_OBJECT

private slots:
    void defaultsDoNotWrite();
    void savesImmediatelyAndPreservesOtherKeys();
    void persistsConnectionPreferences();
    void persistsWindowSize();
    void rejectsInvalidWindowSizes();
    void restoresSerialPortFromScan();
    void invalidConnectionPreferencesUseDefaults_data();
    void invalidConnectionPreferencesUseDefaults();
    void readsExistingPresets();
    void persistsPresetBoundaries();
    void persistsPresetTargets();
    void rejectsInvalidPresetTargets();
    void invalidValuesUseDefaults_data();
    void invalidValuesUseDefaults();
    void rejectsInvalidPresetWrites();
    void persistsAzimuthOffset();
    void invalidStoredAzimuthOffset_data();
    void invalidStoredAzimuthOffset();
    void persistsAntennaGain();
    void readsShortestPathPreference_data();
    void readsShortestPathPreference();
    void persistsN1mmPreferences();
    void invalidN1mmPreferencesUseDefaults();
    void persistsGridTrackerPreference();
    void persistsWsjtXPreferences();
    void persistsHamAlertPreferencesAndCredentials();
    void rejectsInvalidHamAlertCredentials();
    void persistsWindProtectionPreferencesAndCredentials();
    void persistsWindProtectionIdleMinutes();
    void legacyQWeatherCredentialsSelectQWeather();
    void invalidWindProtectionPreferencesUseDefaults();
    void validatesAndPersistsStationGrid_data();
    void validatesAndPersistsStationGrid();
    void clearsStationGrid();
    void invalidStoredGridDoesNotWrite();
    void reportsStorageFailure();
};

void AppSettingsTests::defaultsDoNotWrite()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.serialPort({}).isEmpty());
    QCOMPARE(settings.serialPort({QStringLiteral("COM3"), QStringLiteral("COM7")}), QStringLiteral("COM3"));
    QCOMPARE(settings.baudRate(), 9600);
    QCOMPARE(settings.connectionAddress(), QStringLiteral("192.168.1.50"));
    QVERIFY(!settings.networkMode());
    QVERIFY(!settings.consoleVisible());
    QCOMPARE(settings.windowSize(), QSize(1280, 360));
    QVERIFY(!settings.alwaysOnTop());
    QVERIFY(!settings.greatCircleMapEnabled());
    QCOMPARE(settings.antennaGain(), 0.0);
    QVERIFY(settings.stationGrid().isEmpty());
    QCOMPARE(settings.azimuthOffset(), 0);
    QVERIFY(settings.shortestPathEnabled());
    QVERIFY(!settings.windProtectionEnabled());
    QCOMPARE(settings.windProtectionIdleMinutes(), 0);
    QCOMPARE(settings.windDirectionOffset(), 90);
    QVERIFY(!settings.windWeatherTermsAccepted());
    QVERIFY(settings.qWeatherApiHost().isEmpty());
    QVERIFY(settings.qWeatherApiKey().isEmpty());
    QCOMPARE(settings.windWeatherProvider(), WindWeather::Provider::OpenMeteo);
    QVERIFY(!settings.n1mmEnabled());
    QVERIFY(!settings.gridTrackerEnabled());
    QVERIFY(!settings.hamAlertEnabled());
    QVERIFY(settings.hamAlertUsername().isEmpty());
    QVERIFY(settings.hamAlertTelnetPassword().isEmpty());
    QCOMPARE(settings.n1mmRotorName(), QStringLiteral("GS232B"));
    const std::array<int, 10> azimuth{0, 45, 90, 135, 180, 225, 270, 315, 360, 405};
    const std::array<int, 6> elevation{0, 25, 50, 75, 100, 125};
    QCOMPARE(AppSettings::presetCount(AppSettings::Axis::Azimuth), int(azimuth.size()));
    QCOMPARE(AppSettings::presetCount(AppSettings::Axis::Elevation), int(elevation.size()));
    for (int index = 0; index < int(azimuth.size()); ++index) {
        QCOMPARE(settings.presetAngle(AppSettings::Axis::Azimuth, index), azimuth[index]);
        QVERIFY(settings.presetTarget(AppSettings::Axis::Azimuth, index).isEmpty());
    }
    for (int index = 0; index < int(elevation.size()); ++index) {
        QCOMPARE(settings.presetAngle(AppSettings::Axis::Elevation, index), elevation[index]);
        QVERIFY(settings.presetTarget(AppSettings::Axis::Elevation, index).isEmpty());
    }
    QVERIFY(!QFile::exists(fileName));
}

void AppSettingsTests::savesImmediatelyAndPreservesOtherKeys()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    {
        QSettings existing(fileName, QSettings::IniFormat);
        existing.setValue(QStringLiteral("azimuthPreset3"), 123);
        existing.setValue(QStringLiteral("other/value"), QStringLiteral("keep"));
    }

    AppSettings settings(fileName);
    for (bool visible : {true, false}) {
        QVERIFY(settings.setConsoleVisible(visible));
        QVERIFY(settings.setAlwaysOnTop(visible));
        QVERIFY(settings.setGreatCircleMapEnabled(visible));
        QVERIFY(settings.setShortestPathEnabled(visible));
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray content = file.readAll();
        QVERIFY(content.contains(visible ? "consoleVisible=true" : "consoleVisible=false"));
        QVERIFY(content.contains(visible ? "alwaysOnTop=true" : "alwaysOnTop=false"));
        AppSettings reopened(fileName);
        QCOMPARE(reopened.consoleVisible(), visible);
        QCOMPARE(reopened.alwaysOnTop(), visible);
        QCOMPARE(reopened.greatCircleMapEnabled(), visible);
        QCOMPARE(reopened.shortestPathEnabled(), visible);
        QCOMPARE(reopened.presetAngle(AppSettings::Axis::Azimuth, 3), 123);
        QSettings raw(fileName, QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("other/value")).toString(), QStringLiteral("keep"));
    }
}

void AppSettingsTests::persistsConnectionPreferences()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.setPresetAngle(AppSettings::Axis::Azimuth, 3, 123));
    QVERIFY(settings.setSerialPort(QStringLiteral(" COM7 ")));
    QVERIFY(settings.setConnectionAddress(QStringLiteral(" ws://rotor.local:8080 ")));
    for (int baudRate : {1200, 2400, 4800, 9600}) {
        QVERIFY(settings.setBaudRate(baudRate));
        for (bool network : {true, false}) {
            QVERIFY(settings.setNetworkMode(network));
            QFile file(fileName);
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QByteArray content = file.readAll();
            QVERIFY(content.contains("serialPort=COM7"));
            QVERIFY(content.contains("address=ws://rotor.local:8080"));
            QVERIFY(content.contains("baudRate=" + QByteArray::number(baudRate)));
            QVERIFY(content.contains(network ? "networkMode=true" : "networkMode=false"));
            AppSettings reopened(fileName);
            QCOMPARE(reopened.serialPort({QStringLiteral("COM3"), QStringLiteral("COM7")}), QStringLiteral("COM7"));
            QCOMPARE(reopened.baudRate(), baudRate);
            QCOMPARE(reopened.connectionAddress(), QStringLiteral("ws://rotor.local:8080"));
            QCOMPARE(reopened.networkMode(), network);
            QCOMPARE(reopened.presetAngle(AppSettings::Axis::Azimuth, 3), 123);
        }
    }
    for (int invalid : {-1, 0, 9601, 115200}) {
        QVERIFY(!settings.setBaudRate(invalid));
        QCOMPARE(AppSettings(fileName).baudRate(), 9600);
    }
    QVERIFY(settings.setConnectionAddress(QString()));
    QVERIFY(AppSettings(fileName).connectionAddress().isEmpty());
}

void AppSettingsTests::persistsWindowSize()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    const QSize expected(1440, 720);
    QVERIFY(settings.setWindowSize(expected));
    QCOMPARE(AppSettings(fileName).windowSize(), expected);
}

void AppSettingsTests::rejectsInvalidWindowSizes()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(!settings.setWindowSize(QSize(0, 360)));
    QVERIFY(!settings.setWindowSize(QSize(1280, 0)));
    QVERIFY(!settings.setWindowSize(QSize(32769, 360)));
    QCOMPARE(settings.windowSize(), QSize(1280, 360));

    QSettings raw(fileName, QSettings::IniFormat);
    raw.setValue(QStringLiteral("view/windowSize"), QSize(-1, 360));
    raw.sync();
    QCOMPARE(AppSettings(fileName).windowSize(), QSize(1280, 360));
}

void AppSettingsTests::restoresSerialPortFromScan()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    QVERIFY(AppSettings(fileName).setSerialPort(QStringLiteral("COM7")));
    {
        AppSettings settings(fileName);
        QCOMPARE(settings.serialPort({QStringLiteral("COM3"), QStringLiteral("COM7")}), QStringLiteral("COM7"));
        QCOMPARE(settings.serialPort({QStringLiteral("COM3"), QStringLiteral("COM9")}), QStringLiteral("COM3"));
        QVERIFY(settings.serialPort({}).isEmpty());
        QVERIFY(settings.setBaudRate(4800));
        QVERIFY(settings.setConnectionAddress(QStringLiteral("192.0.2.10")));
    }
    QSettings raw(fileName, QSettings::IniFormat);
    QCOMPARE(raw.value(QStringLiteral("connection/serialPort")).toString(), QStringLiteral("COM7"));
    AppSettings restarted(fileName);
    QCOMPARE(restarted.serialPort({QStringLiteral("COM9"), QStringLiteral("COM7")}), QStringLiteral("COM7"));
    QVERIFY(restarted.setSerialPort(QString()));
    QCOMPARE(AppSettings(fileName).serialPort({QStringLiteral("COM3"), QStringLiteral("COM7")}), QStringLiteral("COM3"));
}

void AppSettingsTests::invalidConnectionPreferencesUseDefaults_data()
{
    QTest::addColumn<QByteArray>("baudRate");
    for (const QByteArray &value : {QByteArray(), QByteArray("bad"), QByteArray("true"),
                                   QByteArray("-1"), QByteArray("0"), QByteArray("9600.5"),
                                   QByteArray("115200"), QByteArray("2147483648")})
        QTest::newRow(value.isEmpty() ? "empty" : value.constData()) << value;
}

void AppSettingsTests::invalidConnectionPreferencesUseDefaults()
{
    QFETCH(QByteArray, baudRate);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    const QByteArray content = "[connection]\nbaudRate=" + baudRate + "\nnetworkMode=invalid\nserialPort=COM7\n";
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }
    const AppSettings settings(fileName);
    QCOMPARE(settings.baudRate(), 9600);
    QVERIFY(!settings.networkMode());
    QCOMPARE(settings.serialPort({QStringLiteral("COM3")}), QStringLiteral("COM3"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), content);
}

void AppSettingsTests::readsExistingPresets()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray content("[General]\nazimuthPreset0=450\nelevationPreset5=90\nelevationPreset7=77\n");
        QCOMPARE(file.write(content), content.size());
    }
    AppSettings settings(fileName);
    QCOMPARE(settings.presetAngle(AppSettings::Axis::Azimuth, 0), 450);
    QCOMPARE(settings.presetAngle(AppSettings::Axis::Elevation, 5), 90);
    QVERIFY(settings.setPresetAngle(AppSettings::Axis::Elevation, 5, 180));
    QSettings raw(fileName, QSettings::IniFormat);
    QCOMPARE(raw.value(QStringLiteral("azimuthPreset0")).toInt(), 450);
    QCOMPARE(raw.value(QStringLiteral("elevationPreset5")).toInt(), 180);
    QCOMPARE(raw.value(QStringLiteral("elevationPreset7")).toInt(), 77);
    QCOMPARE(raw.allKeys().size(), 3);
}

void AppSettingsTests::persistsPresetBoundaries()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    {
        AppSettings settings(fileName);
        QVERIFY(settings.setConsoleVisible(true));
        for (auto axis : {AppSettings::Axis::Azimuth, AppSettings::Axis::Elevation}) {
            const int maximum = axis == AppSettings::Axis::Azimuth ? 450 : 180;
            for (int index = 0; index < AppSettings::presetCount(axis); ++index)
                QVERIFY(settings.setPresetAngle(axis, index, index % 2 ? maximum : 0));
        }
    }
    AppSettings reopened(fileName);
    QVERIFY(reopened.consoleVisible());
    for (auto axis : {AppSettings::Axis::Azimuth, AppSettings::Axis::Elevation}) {
        const int maximum = axis == AppSettings::Axis::Azimuth ? 450 : 180;
        for (int index = 0; index < AppSettings::presetCount(axis); ++index)
            QCOMPARE(reopened.presetAngle(axis, index), index % 2 ? maximum : 0);
    }
}

void AppSettingsTests::persistsPresetTargets()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    {
        AppSettings settings(fileName);
        QVERIFY(settings.setPresetTarget(AppSettings::Axis::Azimuth, 0, QStringLiteral(" fn31 ")));
        QVERIFY(settings.setPresetTarget(AppSettings::Axis::Azimuth, 1, QStringLiteral("pm95aa12")));
        QVERIFY(settings.setPresetTarget(AppSettings::Axis::Azimuth, 2, QStringLiteral("ja1abc")));
        QVERIFY(settings.setPresetTarget(AppSettings::Axis::Azimuth, 3, QStringLiteral("JA")));
        QVERIFY(settings.setPresetTarget(AppSettings::Axis::Azimuth, 4, QStringLiteral("ea8/k1abc/p")));
        QVERIFY(settings.setPresetAngle(AppSettings::Axis::Azimuth, 5, 180));
    }

    AppSettings reopened(fileName);
    QCOMPARE(reopened.presetTarget(AppSettings::Axis::Azimuth, 0), QStringLiteral("FN31"));
    QCOMPARE(reopened.presetTarget(AppSettings::Axis::Azimuth, 1), QStringLiteral("PM95AA12"));
    QCOMPARE(reopened.presetTarget(AppSettings::Axis::Azimuth, 2), QStringLiteral("JA1ABC"));
    QCOMPARE(reopened.presetTarget(AppSettings::Axis::Azimuth, 3), QStringLiteral("JA"));
    QCOMPARE(reopened.presetTarget(AppSettings::Axis::Azimuth, 4), QStringLiteral("EA8/K1ABC/P"));
    QVERIFY(reopened.presetTarget(AppSettings::Axis::Azimuth, 5).isEmpty());
    QCOMPARE(reopened.presetAngle(AppSettings::Axis::Azimuth, 5), 180);

    // Overwriting a target preset with a numeric angle clears the target.
    QVERIFY(reopened.setPresetAngle(AppSettings::Axis::Azimuth, 0, 120));
    AppSettings afterOverwrite(fileName);
    QVERIFY(afterOverwrite.presetTarget(AppSettings::Axis::Azimuth, 0).isEmpty());
    QCOMPARE(afterOverwrite.presetAngle(AppSettings::Axis::Azimuth, 0), 120);
}

void AppSettingsTests::rejectsInvalidPresetTargets()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(!settings.setPresetTarget(AppSettings::Axis::Azimuth, -1, QStringLiteral("JA")));
    QVERIFY(!settings.setPresetTarget(AppSettings::Axis::Azimuth,
                                      AppSettings::presetCount(AppSettings::Axis::Azimuth),
                                      QStringLiteral("JA")));
    QVERIFY(!settings.setPresetTarget(AppSettings::Axis::Elevation, 0, QStringLiteral("JA")));
    for (const QString &invalid : {QString(), QStringLiteral("   "), QStringLiteral("123"),
                                   QStringLiteral("-30"), QStringLiteral("Q1ABC"),
                                   QStringLiteral("JA1ABC/MM"), QStringLiteral("garbage")}) {
        QVERIFY2(!settings.setPresetTarget(AppSettings::Axis::Azimuth, 0, invalid),
                 qPrintable(invalid));
    }
    QVERIFY(!QFile::exists(fileName));

    // Elevation keys manually containing a target string remain ignored.
    const QByteArray content("[General]\nelevationPreset0=FN31\nazimuthPreset1=Q1ABC\n");
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }
    AppSettings loaded(fileName);
    QVERIFY(loaded.presetTarget(AppSettings::Axis::Elevation, 0).isEmpty());
    QCOMPARE(loaded.presetAngle(AppSettings::Axis::Elevation, 0), 0);
    QVERIFY(loaded.presetTarget(AppSettings::Axis::Azimuth, 1).isEmpty());
    QCOMPARE(loaded.presetAngle(AppSettings::Axis::Azimuth, 1), 45);
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), content);
}

void AppSettingsTests::invalidValuesUseDefaults_data()
{
    QTest::addColumn<QByteArray>("azimuth");
    QTest::addColumn<QByteArray>("elevation");
    QTest::addColumn<QByteArray>("console");
    QTest::addColumn<bool>("visible");
    QTest::newRow("empty") << QByteArray() << QByteArray() << QByteArray() << false;
    QTest::newRow("non-numeric") << QByteArray("bad") << QByteArray("true") << QByteArray("bad") << false;
    QTest::newRow("negative") << QByteArray("-1") << QByteArray("-1") << QByteArray("-1") << false;
    QTest::newRow("too-large") << QByteArray("451") << QByteArray("181") << QByteArray("2") << false;
    QTest::newRow("fractional") << QByteArray("90.5") << QByteArray("10.5") << QByteArray("false") << false;
    QTest::newRow("overflow") << QByteArray("4294967296") << QByteArray("4294967296") << QByteArray("0") << false;
    QTest::newRow("bool-string") << QByteArray("bad") << QByteArray("bad") << QByteArray("true") << true;
    QTest::newRow("bool-number") << QByteArray("bad") << QByteArray("bad") << QByteArray("1") << true;
}

void AppSettingsTests::invalidValuesUseDefaults()
{
    QFETCH(QByteArray, azimuth);
    QFETCH(QByteArray, elevation);
    QFETCH(QByteArray, console);
    QFETCH(bool, visible);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    const QByteArray content = "[General]\nazimuthPreset1=" + azimuth +
                               "\nelevationPreset1=" + elevation +
                               "\n[view]\nconsoleVisible=" + console +
                               "\nalwaysOnTop=" + console +
                               "\ngreatCircleMapEnabled=" + console + '\n';
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }
    AppSettings settings(fileName);
    QCOMPARE(settings.presetAngle(AppSettings::Axis::Azimuth, 1), 45);
    QVERIFY(settings.presetTarget(AppSettings::Axis::Azimuth, 1).isEmpty());
    QCOMPARE(settings.presetAngle(AppSettings::Axis::Elevation, 1), 25);
    QVERIFY(settings.presetTarget(AppSettings::Axis::Elevation, 1).isEmpty());
    QCOMPARE(settings.consoleVisible(), visible);
    QCOMPARE(settings.alwaysOnTop(), visible);
    QCOMPARE(settings.greatCircleMapEnabled(), visible);
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), content);
}

void AppSettingsTests::rejectsInvalidPresetWrites()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    for (auto axis : {AppSettings::Axis::Azimuth, AppSettings::Axis::Elevation}) {
        const int beyondMaximum = axis == AppSettings::Axis::Azimuth ? 451 : 181;
        QVERIFY(!settings.setPresetAngle(axis, -1, 90));
        QVERIFY(!settings.setPresetAngle(axis, AppSettings::presetCount(axis), 90));
        QVERIFY(!settings.setPresetAngle(axis, 0, -1));
        QVERIFY(!settings.setPresetAngle(axis, 0, beyondMaximum));
        QCOMPARE(settings.presetAngle(axis, -1), 0);
        QCOMPARE(settings.presetAngle(axis, AppSettings::presetCount(axis)), 0);
    }
    QVERIFY(!QFile::exists(fileName));
}

void AppSettingsTests::persistsAzimuthOffset()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.setPresetAngle(AppSettings::Axis::Azimuth, 0, 450));
    for (int offset : {0, -30, 30, -360, 360,
                       std::numeric_limits<int>::min(), std::numeric_limits<int>::max()}) {
        QVERIFY(settings.setAzimuthOffset(offset));
        AppSettings reopened(fileName);
        QCOMPARE(reopened.azimuthOffset(), offset);
        QCOMPARE(reopened.presetAngle(AppSettings::Axis::Azimuth, 0), 450);
        QSettings raw(fileName, QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("rotor/azimuthOffset")).toInt(), offset);
    }
}

void AppSettingsTests::invalidStoredAzimuthOffset_data()
{
    QTest::addColumn<QByteArray>("value");
    for (const QByteArray &value : {QByteArray(), QByteArray("bad"), QByteArray("30.5"),
                                   QByteArray("true"), QByteArray("2147483648"), QByteArray("-2147483649")})
        QTest::newRow(value.isEmpty() ? "empty" : value.constData()) << value;
}

void AppSettingsTests::invalidStoredAzimuthOffset()
{
    QFETCH(QByteArray, value);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    const QByteArray content = "[rotor]\nazimuthOffset=" + value + '\n';
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }
    AppSettings settings(fileName);
    QCOMPARE(settings.azimuthOffset(), 0);
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), content);
}

void AppSettingsTests::persistsAntennaGain()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.setAntennaGain(12.5));
    QCOMPARE(AppSettings(fileName).antennaGain(), 12.5);
    QVERIFY(settings.setAntennaGain(AppSettings::maximumAntennaGain()));
    QCOMPARE(AppSettings(fileName).antennaGain(), AppSettings::maximumAntennaGain());
    QVERIFY(settings.setAntennaGain(AppSettings::minimumAntennaGain()));
    QCOMPARE(AppSettings(fileName).antennaGain(), 0.0);

    for (const double invalid : {-0.1, 60.1, std::numeric_limits<double>::quiet_NaN(),
                                 std::numeric_limits<double>::infinity()}) {
        QVERIFY(!settings.setAntennaGain(invalid));
        QCOMPARE(AppSettings(fileName).antennaGain(), 0.0);
    }

    QSettings raw(fileName, QSettings::IniFormat);
    raw.setValue(QStringLiteral("view/antennaGain"), QStringLiteral("not-a-gain"));
    raw.sync();
    QCOMPARE(AppSettings(fileName).antennaGain(), 0.0);
}

void AppSettingsTests::validatesAndPersistsStationGrid_data()
{
    QTest::addColumn<QString>("grid");
    QTest::addColumn<bool>("valid");
    QTest::newRow("four-characters") << QStringLiteral("PM95") << true;
    QTest::newRow("six-characters") << QStringLiteral("PM95AA") << true;
    QTest::newRow("eight-characters") << QStringLiteral("PM95AA12") << true;
    QTest::newRow("minimum") << QStringLiteral("AA00AA00") << true;
    QTest::newRow("maximum") << QStringLiteral("RR99XX99") << true;
    QTest::newRow("lowercase") << QStringLiteral("pm95aa") << true;
    QTest::newRow("trimmed") << QStringLiteral("  pM95aA12\n") << true;
    QTest::newRow("too-short") << QStringLiteral("PM") << false;
    QTest::newRow("odd-length") << QStringLiteral("PM95A") << false;
    QTest::newRow("field-out-of-range") << QStringLiteral("SS00") << false;
    QTest::newRow("subsquare-out-of-range") << QStringLiteral("PM95YA") << false;
    QTest::newRow("non-numeric-square") << QStringLiteral("PM9A") << false;
    QTest::newRow("non-numeric-extension") << QStringLiteral("PM95AAAA") << false;
    QTest::newRow("too-long") << QStringLiteral("PM95AA12AA") << false;
    QTest::newRow("internal-space") << QStringLiteral("PM 95AA") << false;
    QTest::newRow("internal-newline") << QStringLiteral("PM95\nAA") << false;
    QTest::newRow("fullwidth-digits") << QStringLiteral("PM９５") << false;
    QTest::newRow("unicode-case-expansion") << QStringLiteral("PM95ß") << false;
}

void AppSettingsTests::validatesAndPersistsStationGrid()
{
    QFETCH(QString, grid);
    QFETCH(bool, valid);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.setConsoleVisible(true));
    QVERIFY(settings.setStationGrid(QStringLiteral("AA00")));
    QFile before(fileName);
    QVERIFY(before.open(QIODevice::ReadOnly));
    const QByteArray original = before.readAll();
    before.close();

    QCOMPARE(AppSettings::isValidStationGrid(grid), valid);
    QCOMPARE(settings.setStationGrid(grid), valid);
    const QString expected = valid ? grid.trimmed().toUpper() : QStringLiteral("AA00");
    QCOMPARE(settings.stationGrid(), expected);
    AppSettings reopened(fileName);
    QCOMPARE(reopened.stationGrid(), expected);
    QVERIFY(reopened.consoleVisible());
    QFile after(fileName);
    QVERIFY(after.open(QIODevice::ReadOnly));
    const QByteArray content = after.readAll();
    if (valid)
        QVERIFY(content.contains("grid=" + expected.toUtf8()));
    else
        QCOMPARE(content, original);
}

void AppSettingsTests::clearsStationGrid()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    for (const QString &empty : {QString(), QStringLiteral("  ")}) {
        QVERIFY(settings.setStationGrid(QStringLiteral("PM95AA")));
        QVERIFY(!AppSettings::isValidStationGrid(empty));
        QVERIFY(settings.setStationGrid(empty));
        AppSettings reopened(fileName);
        QVERIFY(reopened.stationGrid().isEmpty());
    }
}

void AppSettingsTests::invalidStoredGridDoesNotWrite()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    const QByteArray content("[station]\ngrid=ZZ99AA\n");
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }
    AppSettings settings(fileName);
    QVERIFY(settings.stationGrid().isEmpty());
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), content);
}

void AppSettingsTests::readsShortestPathPreference_data()
{
    QTest::addColumn<QByteArray>("stored");
    QTest::addColumn<bool>("enabled");
    QTest::newRow("empty") << QByteArray() << true;
    QTest::newRow("invalid") << QByteArray("broken") << true;
    QTest::newRow("invalid-number") << QByteArray("2") << true;
    QTest::newRow("true") << QByteArray("true") << true;
    QTest::newRow("false") << QByteArray("false") << false;
    QTest::newRow("one") << QByteArray("1") << true;
    QTest::newRow("zero") << QByteArray("0") << false;
    QTest::newRow("mixed-case") << QByteArray("FaLsE") << false;
}

void AppSettingsTests::readsShortestPathPreference()
{
    QFETCH(QByteArray, stored);
    QFETCH(bool, enabled);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    const QByteArray content = "[rotor]\nshortestPathEnabled=" + stored + '\n';
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }
    QCOMPARE(AppSettings(fileName).shortestPathEnabled(), enabled);
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), content);
}

void AppSettingsTests::persistsN1mmPreferences()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.setN1mmEnabled(true));
    QVERIFY(settings.setN1mmRotorName(QStringLiteral(" Tower A ")));
    {
        AppSettings reopened(fileName);
        QVERIFY(reopened.n1mmEnabled());
        QCOMPARE(reopened.n1mmRotorName(), QStringLiteral("Tower A"));
    }
    for (const QString &invalid : {QString(), QStringLiteral("A,B"), QStringLiteral("A@B"),
                                   QStringLiteral("A\nB"), QString(65, QLatin1Char('A'))}) {
        QVERIFY(!settings.setN1mmRotorName(invalid));
        QCOMPARE(AppSettings(fileName).n1mmRotorName(), QStringLiteral("Tower A"));
    }
    QVERIFY(settings.setN1mmEnabled(false));
    QVERIFY(!AppSettings(fileName).n1mmEnabled());
}

void AppSettingsTests::invalidN1mmPreferencesUseDefaults()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    const QByteArray content("[n1mm]\nenabled=broken\nrotorName=Bad@Name\n");
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }
    AppSettings settings(fileName);
    QVERIFY(!settings.n1mmEnabled());
    QCOMPARE(settings.n1mmRotorName(), QStringLiteral("GS232B"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), content);
}

void AppSettingsTests::persistsGridTrackerPreference()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.setN1mmEnabled(true));
    for (bool enabled : {true, false}) {
        QVERIFY(settings.setGridTrackerEnabled(enabled));
        AppSettings reopened(fileName);
        QCOMPARE(reopened.gridTrackerEnabled(), enabled);
        QVERIFY(reopened.n1mmEnabled());
    }
    QSettings raw(fileName, QSettings::IniFormat);
    raw.setValue(QStringLiteral("gridtracker/enabled"), QStringLiteral("invalid"));
    raw.sync();
    QVERIFY(!AppSettings(fileName).gridTrackerEnabled());
    QCOMPARE(raw.value(QStringLiteral("gridtracker/enabled")).toString(), QStringLiteral("invalid"));
}

void AppSettingsTests::persistsWsjtXPreferences()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(!settings.wsjtXEnabled());
    QVERIFY(settings.setWsjtXEnabled(true));
    const AppSettings reopened(fileName);
    QVERIFY(reopened.wsjtXEnabled());
}

void AppSettingsTests::persistsHamAlertPreferencesAndCredentials()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.setHamAlertCredentials(QStringLiteral("N0CALL"),
                                            QStringLiteral("dedicated telnet password")));
    QVERIFY(settings.setHamAlertEnabled(true));

    const AppSettings reopened(fileName);
    QVERIFY(reopened.hamAlertEnabled());
    QCOMPARE(reopened.hamAlertUsername(), QStringLiteral("N0CALL"));
    QCOMPARE(reopened.hamAlertTelnetPassword(), QStringLiteral("dedicated telnet password"));
}

void AppSettingsTests::rejectsInvalidHamAlertCredentials()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.setHamAlertCredentials(QStringLiteral("N0CALL"), QStringLiteral("secret")));

    QVERIFY(!settings.setHamAlertCredentials(QString(), QStringLiteral("secret")));
    QVERIFY(!settings.setHamAlertCredentials(QStringLiteral("has space"), QStringLiteral("secret")));
    QVERIFY(!settings.setHamAlertCredentials(QStringLiteral("N0CALL"), QStringLiteral("line\nbreak")));
    QVERIFY(!settings.setHamAlertCredentials(QString(65, QLatin1Char('A')), QStringLiteral("secret")));
    QVERIFY(!settings.setHamAlertCredentials(QStringLiteral("N0CALL"), QString(257, QLatin1Char('x'))));
    QCOMPARE(settings.hamAlertUsername(), QStringLiteral("N0CALL"));
    QCOMPARE(settings.hamAlertTelnetPassword(), QStringLiteral("secret"));
}

void AppSettingsTests::persistsWindProtectionPreferencesAndCredentials()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QVERIFY(settings.setWindProtectionEnabled(true));
    QVERIFY(settings.setWindDirectionOffset(0));
    QVERIFY(settings.setWindDirectionOffset(359));
    QVERIFY(!settings.setWindDirectionOffset(-1));
    QVERIFY(!settings.setWindDirectionOffset(360));
    QVERIFY(!settings.setQWeatherCredentials(QStringLiteral("api.example.com"), QString()));
    QVERIFY(!settings.setQWeatherCredentials(QStringLiteral("https://abcxyz.qweatherapi.com"),
                                             QStringLiteral("dedicated-test-key")));
    QVERIFY(!settings.setQWeatherCredentials(QStringLiteral("abcxyz.qweatherapi.com"),
                                             QStringLiteral("key with spaces")));
    QVERIFY(settings.setQWeatherCredentials(QStringLiteral("abcxyz.qweatherapi.com"),
                                            QStringLiteral("dedicated-test-key")));
    QVERIFY(settings.setWindWeatherProvider(WindWeather::Provider::MetNorway, true));

    const AppSettings reopened(fileName);
    QVERIFY(reopened.windProtectionEnabled());
    QCOMPARE(reopened.windDirectionOffset(), 359);
    QCOMPARE(reopened.qWeatherApiHost(), QStringLiteral("abcxyz.qweatherapi.com"));
    QCOMPARE(reopened.qWeatherApiKey(), QStringLiteral("dedicated-test-key"));
    QCOMPARE(reopened.windWeatherProvider(), WindWeather::Provider::MetNorway);
    QVERIFY(reopened.windWeatherTermsAccepted());
    QVERIFY(settings.setWindWeatherProvider(WindWeather::Provider::QWeather));
    QCOMPARE(AppSettings(fileName).windWeatherProvider(), WindWeather::Provider::QWeather);
    QVERIFY(!AppSettings(fileName).windWeatherTermsAccepted());
    QVERIFY(settings.setWindWeatherProvider(WindWeather::Provider::OpenMeteo));
    QCOMPARE(AppSettings(fileName).windWeatherProvider(), WindWeather::Provider::OpenMeteo);

    QVERIFY(settings.setWindProtectionEnabled(false));
    QVERIFY(settings.setQWeatherCredentials(QString(), QString()));
    QVERIFY(!AppSettings(fileName).windProtectionEnabled());
    QVERIFY(AppSettings(fileName).qWeatherApiHost().isEmpty());
    QVERIFY(AppSettings(fileName).qWeatherApiKey().isEmpty());
}

void AppSettingsTests::persistsWindProtectionIdleMinutes()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    AppSettings settings(fileName);
    QCOMPARE(settings.windProtectionIdleMinutes(), 0);
    QVERIFY(settings.setWindProtectionIdleMinutes(15));
    QCOMPARE(AppSettings(fileName).windProtectionIdleMinutes(), 15);
    QVERIFY(settings.setWindProtectionIdleMinutes(AppSettings::maximumWindProtectionIdleMinutes()));
    QCOMPARE(AppSettings(fileName).windProtectionIdleMinutes(),
             AppSettings::maximumWindProtectionIdleMinutes());
    QVERIFY(!settings.setWindProtectionIdleMinutes(-1));
    QVERIFY(!settings.setWindProtectionIdleMinutes(
        AppSettings::maximumWindProtectionIdleMinutes() + 1));
    QCOMPARE(AppSettings(fileName).windProtectionIdleMinutes(),
             AppSettings::maximumWindProtectionIdleMinutes());
    QVERIFY(settings.setWindProtectionIdleMinutes(0));
    QCOMPARE(AppSettings(fileName).windProtectionIdleMinutes(), 0);
}

void AppSettingsTests::legacyQWeatherCredentialsSelectQWeather()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray content(
            "[weather]\nqweatherApiHost=abcxyz.qweatherapi.com\nqweatherApiKey=legacy-key\n");
        QCOMPARE(file.write(content), content.size());
    }
    QCOMPARE(AppSettings(fileName).windWeatherProvider(), WindWeather::Provider::QWeather);
}

void AppSettingsTests::invalidWindProtectionPreferencesUseDefaults()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    const QByteArray content(
        "[rotor]\nwindProtectionEnabled=invalid\nwindDirectionOffset=360\n"
        "windProtectionIdleMinutes=invalid\n"
        "[weather]\nqweatherApiHost=https://abcxyz.qweatherapi.com\nqweatherApiKey=key\n");
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }

    const AppSettings settings(fileName);
    QVERIFY(!settings.windProtectionEnabled());
    QCOMPARE(settings.windProtectionIdleMinutes(), 0);
    QCOMPARE(settings.windDirectionOffset(), 90);
    QVERIFY(settings.qWeatherApiHost().isEmpty());
    QCOMPARE(settings.qWeatherApiKey(), QStringLiteral("key"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), content);
}

void AppSettingsTests::reportsStorageFailure()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fileName = directory.filePath(QStringLiteral("settings.ini"));
    QVERIFY(QDir().mkdir(fileName));
    AppSettings settings(fileName);
    QVERIFY(!settings.setSerialPort(QStringLiteral("COM7")));
    QVERIFY(!settings.setBaudRate(4800));
    QVERIFY(!settings.setConnectionAddress(QStringLiteral("192.0.2.10")));
    QVERIFY(!settings.setNetworkMode(true));
    QVERIFY(!settings.setConsoleVisible(true));
    QVERIFY(!settings.setGreatCircleMapEnabled(true));
    QVERIFY(!settings.setAntennaGain(12.5));
    QVERIFY(!settings.setAzimuthOffset(-30));
    QVERIFY(!settings.setShortestPathEnabled(false));
    QVERIFY(!settings.setN1mmEnabled(true));
    QVERIFY(!settings.setGridTrackerEnabled(true));
    QVERIFY(!settings.setWsjtXEnabled(true));
    QVERIFY(!settings.setN1mmRotorName(QStringLiteral("Tower A")));
    QVERIFY(!settings.setStationGrid(QStringLiteral("PM95AA")));
    QVERIFY(!settings.setWindProtectionEnabled(true));
    QVERIFY(!settings.setWindProtectionIdleMinutes(15));
    QVERIFY(!settings.setWindDirectionOffset(90));
    QVERIFY(!settings.setQWeatherCredentials(QStringLiteral("abcxyz.qweatherapi.com"),
                                             QStringLiteral("dedicated-test-key")));
    QVERIFY(!settings.setPresetAngle(AppSettings::Axis::Azimuth, 0, 90));
    QVERIFY(!settings.setPresetTarget(AppSettings::Axis::Azimuth, 0, QStringLiteral("FN31")));
}

QTEST_GUILESS_MAIN(AppSettingsTests)
#include "AppSettingsTests.moc"
