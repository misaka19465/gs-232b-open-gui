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

#pragma once

#include <QColor>
#include <QDateTime>
#include <QImage>
#include <QPointF>

#include <optional>

namespace SolarTerminator {

/** @return 指定时刻太阳下点坐标（x 为东经、y 为北纬，单位为度）；无效时间返回空值。 */
std::optional<QPointF> subsolarPoint(const QDateTime &utcTime);

/**
 * @brief 生成半径 20,000 km 的方位等距投影夜侧遮罩。
 * @param size 遮罩尺寸；正方形时直径对应完整地图圆盘。
 * @param mapCenter 地图中心（x 为东经、y 为北纬，单位为度）。
 * @param utcTime 计算太阳位置的时刻；接受任意有效时区的时间值。
 * @param shade 夜侧像素的颜色和透明度。
 * @return 日侧透明、夜侧使用 shade 的图像；输入无效时返回空图像。
 */
QImage nightMask(const QSize &size, const QPointF &mapCenter, const QDateTime &utcTime,
                 const QColor &shade);

} // namespace SolarTerminator
