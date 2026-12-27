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

#include "AzimuthScale.h"
#include "weather/WindWeatherProvider.h"

#include <QWidget>
#include <QString>

#include <optional>

class AnglePresets;
class Compass;
class QLabel;
class QLineEdit;
class MotionButtons;
class QRadioButton;
class QSlider;
class QTimer;
class QWidget;

/** @brief 方位与俯仰读数、选角控件及十个方位、六个仰角预设的视图。 */
class ControlPanel final : public QWidget
{
    Q_OBJECT

public:
    /** @brief 创建零读数、载入已保存预设且命令控件禁用的面板。 */
    explicit ControlPanel(QWidget *parent = nullptr);
    /** @brief 按设备确认的型号显示仰角区；隐藏时取消待提交的仰角操作。 */
    void setElevationSupported(bool supported);
    /** @return 设备型号是否支持并显示仰角区。 */
    bool elevationSupported() const;
    /** @brief 按实际连接、透传及校准状态统一切换命令控件。 */
    void setCommandEnabled(bool enabled);
    /** @brief 取消待发滑条命令并停止正在点动的轴；定位、停止或断开前调用。 */
    void cancelPendingMotion();
    /** @return 方向按钮是否正被按住，或仰角滑条是否正在拖动或等待防抖发送。 */
    bool motionActive() const;
    /** @return 是否允许桥接应用控制设备；手动模式仍保留位置反馈。 */
    bool trackingEnabled() const { return m_trackingEnabled; }
    /** @return 本地网格/DXCC 及 GridTracker 目标是否使用长径；直接角度及实测值不变。 */
    bool longPathEnabled() const { return m_longPathEnabled; }
    /** @brief 更新设备实测角度。仅收到仰角时，方位传入 std::nullopt。 */
    void setPosition(std::optional<int> azimuth, int elevation);
    /** @brief 断线时清除实测角度和本连接的方位目标。 */
    void resetPosition();
    /** @brief 在命令成功交给传输层后更新方位目标或停止状态。 */
    void recordCommandSent(const QString &command);
    /** @brief 更新显示、数字输入和预设的方位补偿；保留设备读数，不发送命令。 */
    void setAzimuthOffset(int degrees);
    /** @brief 切换方位取模显示与最近可达位置选解；取消待提交输入，不发送旋转命令。 */
    void setShortestPathEnabled(bool enabled);
    /** @brief 切换方位罗盘的大圆图显示，不影响设备连接或角度读数。 */
    void setGreatCircleMapEnabled(bool enabled);
    /** @brief 更新大圆图与目标方位计算使用的本站网格，后续提交立即使用新值。 */
    void setStationGrid(const QString &grid);
    /** @brief 更新大圆图参考波瓣的天线增益；0 dBi 时隐藏波瓣。 */
    void setAntennaGain(double gain);
    /** @brief 显示最近一次成功获取的气象风向。 */
    void setWindDirection(int direction);
    /** @brief 切换抗风模式单选状态；关闭时回到手动模式。 */
    void setWindProtectionEnabled(bool enabled);
    /** @brief 更新风向来源标注并清除前一个来源的读数。 */
    void setWindWeatherProvider(WindWeather::Provider provider);
    /** @brief 按圆周方位及当前最短路径设置选择可达行程并请求定位。 */
    void requestAzimuthBearing(int bearing);
    /** @brief 按当前方位目标或实测方位合成双轴命令，调用方须提供 0–180°。 */
    void requestElevation(int angle);
    /** @brief 按本站网格及长径偏好解析目标并请求定位；不依赖手动/追踪模式。 */
    bool requestTarget(const QString &target);
    /** @return 已保存的抗风模式状态。 */
    bool windProtectionEnabled() const { return m_windProtectionEnabled; }
    /** @return 界面保留的机械方位读数，不包含补偿。 */
    int azimuth() const;
    /** @return 当前界面保留的仰角读数。 */
    int elevation() const;

signals:
    /** @brief 用户通过控制控件请求发送一条 GS-232B 命令。 */
    void commandRequested(const QString &command);
    /** @brief 大圆图生成或缓存失败，供主窗口显示状态提示。 */
    void mapError(const QString &message);
    /** @brief 角度或目标输入无效，未发送旋转命令，供主窗口展示错误。 */
    void inputError(const QString &message);
    /** @brief 用户切换桥接控制权限；宿主应立即同步到所有桥接应用。 */
    void trackingEnabledChanged(bool enabled);
    /** @brief 用户切换网格/DXCC 及 GridTracker 目标的长径选路；N1MM 不使用该设置。 */
    void longPathEnabledChanged(bool enabled);
    /** @brief 用户切换抗风自动定位模式。 */
    void windProtectionEnabledChanged(bool enabled);

private:
    void setupMotionButtons();
    void requestAzimuth(int mechanical);
    void requestLocalElevation(int angle);
    void refreshPositionDisplay();
    void submitAzimuthInput();
    void submitElevationInput();
    void updateAzimuthInput();
    void updateWindStatus();
    std::optional<int> resolveTargetBearing(const QString &text, QString &error) const;

    Compass *m_compass;
    QWidget *m_elevationControls;
    MotionButtons *m_azimuthMotion;
    MotionButtons *m_elevationMotion;
    QLabel *m_azimuth;
    QLabel *m_elevation;
    QLabel *m_windStatus;
    QRadioButton *m_manualMode;
    QRadioButton *m_windProtectionMode;
    QLineEdit *m_azimuthInput;
    QLineEdit *m_elevationInput;
    QSlider *m_slider;
    QTimer *m_elevationCommandTimer;
    AnglePresets *m_azimuthPresets;
    AnglePresets *m_elevationPresets;
    QString m_stationGrid;
    AzimuthScale m_azimuthScale;
    int m_azimuthValue = 0;
    int m_elevationValue = 0;
    std::optional<int> m_measuredAzimuth;
    std::optional<int> m_azimuthTarget;
    bool m_azimuthJogging = false;
    bool m_shortestPathEnabled = true;
    bool m_commandEnabled = false;
    bool m_elevationSupported = true;
    bool m_trackingEnabled = false;
    bool m_longPathEnabled = false;
    bool m_windProtectionEnabled = false;
    int m_windDirection = -1;
    WindWeather::Provider m_windWeatherProvider = WindWeather::Provider::OpenMeteo;
};
