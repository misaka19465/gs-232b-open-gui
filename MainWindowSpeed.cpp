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

#include "MainWindow.h"
#include "FaultStatusMonitor.h"

#include <QAction>
#include <QActionGroup>
#include <QMenu>

void MainWindow::createSpeedMenu(QMenu *settings)
{
    m_speedMenu = settings->addMenu(tr("Azimuth speed"));
    m_speedMenu->setObjectName(QStringLiteral("azimuthSpeedMenu"));
    m_speedActions = new QActionGroup(m_speedMenu);
    m_speedActions->setExclusive(true);
    for (int speed = 1; speed <= 4; ++speed) {
        const QString command = QStringLiteral("X%1").arg(speed);
        auto *action = m_speedMenu->addAction(command);
        action->setObjectName(QStringLiteral("speed%1").arg(speed));
        action->setData(speed);
        action->setCheckable(true);
        m_speedActions->addAction(action);
        connect(action, &QAction::triggered, this, [this, command] {
            // NOTE: 点击仅提交请求；控制权冲突或故障可能拒绝写入，勾选以回读为准。
            updateAzimuthSpeed();
            resetWindProtectionIdleTimer();
            sendControlCommand(command);
            m_faultStatus->requestStatus();
        });
    }
    connect(m_faultStatus, &FaultStatusMonitor::stateChanged,
            this, &MainWindow::updateAzimuthSpeed);
}

void MainWindow::updateAzimuthSpeed()
{
    // NOTE: 暂时取消互斥才能清空未知档位；更新勾选不会触发设备写入。
    m_speedActions->setExclusive(false);
    for (auto *action : m_speedActions->actions())
        action->setChecked(action->data().toInt() == m_faultStatus->azimuthSpeedLevel());
    m_speedActions->setExclusive(true);
}
