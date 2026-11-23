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

#include "SolarTerminator.h"

#include <QtTest>

class SolarTerminatorTests final : public QObject
{
    Q_OBJECT

private slots:
    void calculatesSubsolarPoint_data();
    void calculatesSubsolarPoint();
    void classifiesNightSide();
    void projectsNightAndDayOnOppositeSides();
    void rejectsInvalidInputs();
};

void SolarTerminatorTests::calculatesSubsolarPoint_data()
{
    QTest::addColumn<QDateTime>("utcTime");
    QTest::addColumn<double>("minimumLatitude");
    QTest::addColumn<double>("maximumLatitude");
    QTest::addColumn<double>("minimumLongitude");
    QTest::addColumn<double>("maximumLongitude");

    QTest::newRow("march-equinox")
        << QDateTime(QDate(2024, 3, 20), QTime(12, 0), Qt::UTC)
        << -1.0 << 1.0 << -3.0 << 3.0;
    QTest::newRow("june-solstice")
        << QDateTime(QDate(2024, 6, 20), QTime(12, 0), Qt::UTC)
        << 23.0 << 24.0 << -3.0 << 3.0;
    QTest::newRow("december-solstice")
        << QDateTime(QDate(2024, 12, 21), QTime(12, 0), Qt::UTC)
        << -24.0 << -23.0 << -3.0 << 3.0;
}

void SolarTerminatorTests::calculatesSubsolarPoint()
{
    QFETCH(QDateTime, utcTime);
    QFETCH(double, minimumLatitude);
    QFETCH(double, maximumLatitude);
    QFETCH(double, minimumLongitude);
    QFETCH(double, maximumLongitude);

    const auto point = SolarTerminator::subsolarPoint(utcTime);
    QVERIFY(point.has_value());
    QVERIFY(point->y() >= minimumLatitude);
    QVERIFY(point->y() <= maximumLatitude);
    QVERIFY(point->x() >= minimumLongitude);
    QVERIFY(point->x() <= maximumLongitude);
}

void SolarTerminatorTests::classifiesNightSide()
{
    const QPointF center(0.0, 0.0);
    const QColor shade(Qt::black);
    const auto noon = SolarTerminator::nightMask(
        QSize(1, 1), center, QDateTime(QDate(2024, 3, 20), QTime(12, 0), Qt::UTC), shade);
    const auto midnight = SolarTerminator::nightMask(
        QSize(1, 1), center, QDateTime(QDate(2024, 3, 20), QTime(0, 0), Qt::UTC), shade);
    const auto beforeTerminator = SolarTerminator::nightMask(
        QSize(1, 1), center, QDateTime(QDate(2024, 3, 20), QTime(17, 50), Qt::UTC), shade);
    const auto afterTerminator = SolarTerminator::nightMask(
        QSize(1, 1), center, QDateTime(QDate(2024, 3, 20), QTime(18, 20), Qt::UTC), shade);

    QVERIFY(!noon.isNull());
    QCOMPARE(noon.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(midnight.pixelColor(0, 0).alpha(), 255);
    QCOMPARE(beforeTerminator.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(afterTerminator.pixelColor(0, 0).alpha(), 255);
}

void SolarTerminatorTests::projectsNightAndDayOnOppositeSides()
{
    const QImage mask = SolarTerminator::nightMask(
        QSize(512, 512), QPointF(0.0, 0.0),
        QDateTime(QDate(2024, 3, 20), QTime(12, 0), Qt::UTC), QColor(0, 0, 0, 72));

    QVERIFY(!mask.isNull());
    QCOMPARE(mask.pixelColor(128, 256).alpha(), 72);
    QCOMPARE(mask.pixelColor(384, 256).alpha(), 0);
    QCOMPARE(mask.pixelColor(0, 0).alpha(), 0);
}

void SolarTerminatorTests::rejectsInvalidInputs()
{
    QVERIFY(!SolarTerminator::subsolarPoint({}).has_value());
    QVERIFY(SolarTerminator::nightMask(QSize(), QPointF(0, 0),
                                       QDateTime::currentDateTimeUtc(), Qt::black).isNull());
    QVERIFY(SolarTerminator::nightMask(QSize(3, 3), QPointF(181, 0),
                                       QDateTime::currentDateTimeUtc(), Qt::black).isNull());
    QVERIFY(SolarTerminator::nightMask(QSize(3, 3), QPointF(0, 0), {}, Qt::black).isNull());
}

QTEST_APPLESS_MAIN(SolarTerminatorTests)
#include "SolarTerminatorTests.moc"
