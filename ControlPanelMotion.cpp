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
#include "MotionButtons.h"

#include <QRegularExpression>
#include <QSlider>
#include <QTimer>

void ControlPanel::setupMotionButtons()
{
    const auto wireAxis = [this](MotionButtons *buttons, const QString &negative,
                                  const QString &positive, const QString &stop) {
        connect(buttons, &MotionButtons::motionStarted, this,
                [this, negative, positive](bool forward) {
                    m_elevationCommandTimer->stop();
                    emit commandRequested(forward ? positive : negative);
                });
        connect(buttons, &MotionButtons::motionStopped, this, [this, stop] {
            m_elevationCommandTimer->stop();
            emit commandRequested(stop);
        });
        connect(buttons, &MotionButtons::stopAllRequested, this, [this] {
            cancelPendingMotion();
            emit commandRequested(QStringLiteral("S"));
        });
    };
    wireAxis(m_azimuthMotion, QStringLiteral("L"), QStringLiteral("R"), QStringLiteral("A"));
    wireAxis(m_elevationMotion, QStringLiteral("D"), QStringLiteral("U"), QStringLiteral("E"));
}

void ControlPanel::requestAzimuth(int mechanical)
{
    if (!m_commandEnabled)
        return;
    cancelPendingMotion();
    emit commandRequested(QStringLiteral("M%1").arg(mechanical, 3, 10, QLatin1Char('0')));
}

void ControlPanel::requestLocalElevation(int angle)
{
    if (m_elevationSupported)
        requestElevation(angle);
}

void ControlPanel::requestElevation(int angle)
{
    if (!m_commandEnabled)
        return;
    cancelPendingMotion();
    const auto azimuth = m_azimuthTarget ? m_azimuthTarget : m_measuredAzimuth;
    if (m_azimuthJogging || !azimuth || *azimuth < 0 || *azimuth > 450) {
        emit inputError(tr("Elevation positioning requires a valid azimuth target or position."));
        return;
    }
    // NOTE: W 的方位字段沿用机械角，避免中途的反馈改写仍在执行的方位目标。
    emit commandRequested(QStringLiteral("W%1 %2")
                              .arg(*azimuth, 3, 10, QLatin1Char('0'))
                              .arg(angle, 3, 10, QLatin1Char('0')));
}

void ControlPanel::recordCommandSent(const QString &command)
{
    static const QRegularExpression pointTarget(QStringLiteral("^(?:M|W)([0-9]{3})(?: +([0-9]{3}))?$"));
    const QString line = command.trimmed().toUpper();
    if (line.startsWith(QLatin1Char('M')) || line.startsWith(QLatin1Char('W'))) {
        const auto match = pointTarget.match(line);
        const int azimuth = match.captured(1).toInt();
        const bool dualAxis = line.startsWith(QLatin1Char('W'));
        if (match.hasMatch() && azimuth <= 450 && dualAxis == !match.captured(2).isEmpty() &&
            (!dualAxis || match.captured(2).toInt() <= 180)) {
            m_azimuthTarget = azimuth;
            m_azimuthJogging = false;
            return;
        }
    } else if (line != QStringLiteral("A") && line != QStringLiteral("S") &&
               line != QStringLiteral("L") && line != QStringLiteral("R") &&
               line != QStringLiteral("P36") && line != QStringLiteral("P45") &&
               line != QStringLiteral("Z")) {
        return;
    }
    // NOTE: 停止、点动和坐标模式变化后，旧样本不能用于下一条 W。
    m_azimuthTarget.reset();
    m_measuredAzimuth.reset();
    m_azimuthJogging = line == QStringLiteral("L") || line == QStringLiteral("R");
}

void ControlPanel::cancelPendingMotion()
{
    m_elevationCommandTimer->stop();
    m_azimuthMotion->cancelMotion();
    m_elevationMotion->cancelMotion();
}

bool ControlPanel::motionActive() const
{
    return m_azimuthMotion->isActive() || m_elevationMotion->isActive() ||
           m_slider->isSliderDown() || m_elevationCommandTimer->isActive();
}
