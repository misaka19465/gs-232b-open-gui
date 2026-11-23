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

#include <QtMath>

#include <cmath>

namespace {

constexpr qreal EarthMeanRadiusKm = 6371.0088;
constexpr qreal MapRadiusKm = 20000.0;

struct Vector3
{
    qreal x;
    qreal y;
    qreal z;
};

qreal normalizedDegrees(qreal degrees)
{
    qreal normalized = std::fmod(degrees + 180.0, 360.0);
    if (normalized < 0.0)
        normalized += 360.0;
    return normalized - 180.0;
}

Vector3 geographicVector(qreal longitude, qreal latitude)
{
    const qreal longitudeRadians = qDegreesToRadians(longitude);
    const qreal latitudeRadians = qDegreesToRadians(latitude);
    const qreal latitudeCosine = qCos(latitudeRadians);
    return {latitudeCosine * qCos(longitudeRadians),
            latitudeCosine * qSin(longitudeRadians), qSin(latitudeRadians)};
}

qreal dot(const Vector3 &left, const Vector3 &right)
{
    return left.x * right.x + left.y * right.y + left.z * right.z;
}

} // namespace

std::optional<QPointF> SolarTerminator::subsolarPoint(const QDateTime &time)
{
    if (!time.isValid())
        return std::nullopt;

    const QDateTime utcTime = time.toUTC();
    const QTime utcClock = utcTime.time();
    const qreal secondsSinceMidnight = utcClock.hour() * 3600.0 + utcClock.minute() * 60.0 +
                                       utcClock.second() + utcClock.msec() / 1000.0;
    const qreal julianDay = utcTime.date().toJulianDay() - 0.5 +
                            secondsSinceMidnight / 86400.0;
    const qreal centuries = (julianDay - 2451545.0) / 36525.0;

    const qreal meanLongitude = normalizedDegrees(
        280.46646 + centuries * (36000.76983 + centuries * 0.0003032));
    const qreal meanAnomaly = normalizedDegrees(
        357.52911 + centuries * (35999.05029 - 0.0001537 * centuries));
    const qreal anomalyRadians = qDegreesToRadians(meanAnomaly);
    const qreal equationOfCenter =
        qSin(anomalyRadians) * (1.914602 - centuries * (0.004817 + 0.000014 * centuries)) +
        qSin(2.0 * anomalyRadians) * (0.019993 - 0.000101 * centuries) +
        qSin(3.0 * anomalyRadians) * 0.000289;
    const qreal orbitLongitude = meanLongitude + equationOfCenter;
    const qreal omega = 125.04 - 1934.136 * centuries;
    const qreal apparentLongitude = orbitLongitude - 0.00569 -
        0.00478 * qSin(qDegreesToRadians(omega));
    const qreal meanObliquity =
        23.0 + (26.0 + (21.448 - centuries *
            (46.815 + centuries * (0.00059 - centuries * 0.001813))) / 60.0) / 60.0;
    const qreal obliquity = meanObliquity + 0.00256 * qCos(qDegreesToRadians(omega));
    const qreal longitudeRadians = qDegreesToRadians(apparentLongitude);
    const qreal obliquityRadians = qDegreesToRadians(obliquity);
    const qreal rightAscension = qAtan2(qCos(obliquityRadians) * qSin(longitudeRadians),
                                        qCos(longitudeRadians));
    const qreal declination = qAsin(qSin(obliquityRadians) * qSin(longitudeRadians));

    const qreal greenwichSiderealTime = normalizedDegrees(
        280.46061837 + 360.98564736629 * (julianDay - 2451545.0) +
        0.000387933 * centuries * centuries -
        centuries * centuries * centuries / 38710000.0);
    const qreal subsolarLongitude = normalizedDegrees(
        qRadiansToDegrees(rightAscension) - greenwichSiderealTime);
    return QPointF(subsolarLongitude, qRadiansToDegrees(declination));
}

QImage SolarTerminator::nightMask(const QSize &size, const QPointF &mapCenter,
                                  const QDateTime &utcTime, const QColor &shade)
{
    if (size.isEmpty() || !std::isfinite(mapCenter.x()) || !std::isfinite(mapCenter.y()) ||
        mapCenter.x() < -180.0 || mapCenter.x() > 180.0 || mapCenter.y() < -90.0 ||
        mapCenter.y() > 90.0 || !shade.isValid() || shade.alpha() == 0)
        return {};

    const auto sunPoint = subsolarPoint(utcTime);
    if (!sunPoint)
        return {};

    const Vector3 sun = geographicVector(sunPoint->x(), sunPoint->y());
    const Vector3 center = geographicVector(mapCenter.x(), mapCenter.y());
    const qreal centerLongitude = qDegreesToRadians(mapCenter.x());
    const qreal centerLatitude = qDegreesToRadians(mapCenter.y());
    const Vector3 east{-qSin(centerLongitude), qCos(centerLongitude), 0.0};
    const Vector3 north{-qSin(centerLatitude) * qCos(centerLongitude),
                        -qSin(centerLatitude) * qSin(centerLongitude),
                        qCos(centerLatitude)};
    const qreal sunAtCenter = dot(sun, center);
    const qreal sunToEast = dot(sun, east);
    const qreal sunToNorth = dot(sun, north);
    const qreal mapAngularRadius = MapRadiusKm / EarthMeanRadiusKm;
    const qreal pixelRadius = qMin(size.width(), size.height()) / 2.0;
    const QRgb nightPixel = qRgba(shade.red(), shade.green(), shade.blue(), shade.alpha());

    QImage mask(size, QImage::Format_ARGB32);
    if (mask.isNull())
        return {};
    mask.fill(Qt::transparent);

    // NOTE: 方位等距投影的像素偏移可直接反投影到球面，再用太阳方向点积判定夜侧。
    for (int y = 0; y < size.height(); ++y) {
        auto *pixels = reinterpret_cast<QRgb *>(mask.scanLine(y));
        const qreal northOffset = (size.height() / 2.0 - (y + 0.5)) / pixelRadius *
                                  mapAngularRadius;
        for (int x = 0; x < size.width(); ++x) {
            const qreal eastOffset = ((x + 0.5) - size.width() / 2.0) / pixelRadius *
                                     mapAngularRadius;
            const qreal angularDistance = qSqrt(eastOffset * eastOffset +
                                                 northOffset * northOffset);
            if (angularDistance > mapAngularRadius)
                continue;

            const qreal radialSine = angularDistance < 1e-12
                ? 1.0 : qSin(angularDistance) / angularDistance;
            const qreal sunAltitudeSine =
                qCos(angularDistance) * sunAtCenter + radialSine *
                    (eastOffset * sunToEast + northOffset * sunToNorth);
            if (sunAltitudeSine < 0.0)
                pixels[x] = nightPixel;
        }
    }
    return mask;
}
