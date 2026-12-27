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
#include "CalibrationDialog.h"
#include "ConnectionDialog.h"
#include "ConsolePanel.h"
#include "ControlPanel.h"
#include "MainWindow.h"
#include "gridtracker/GridTrackerController.h"
#include "n1mm/N1mmController.h"
#include "weather/WindProtectionController.h"
#include "wsjtx/WsjtXController.h"

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QtTest>

class WindProtectionIdleTests final : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void configuresIdleMinutesFromMenu();
    void switchesToWindProtectionAfterIdleTimeout();
    void resetsTimerOnConsoleSpeedAndBridgeCommands();
    void defersTimeoutDuringActiveMotionAndSliderDrag();
    void pausesTimerDuringCalibrationConfirmation();

private:
    bool connectDevice(QWebSocketServer &server, QPointer<QWebSocket> &peer);

    QTemporaryDir m_directory;
    int m_case = 0;
    MainWindow *m_window = nullptr;
    ConnectionDialog *m_connection = nullptr;
};

void WindProtectionIdleTests::init()
{
    QVERIFY(m_directory.isValid());
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                       m_directory.filePath(QString::number(++m_case)));
    QVERIFY(AppSettings().setWindProtectionIdleMinutes(1));
    m_window = new MainWindow;
    m_connection = m_window->findChild<ConnectionDialog *>();
}

void WindProtectionIdleTests::cleanup()
{
    delete m_window;
    m_window = nullptr;
}

bool WindProtectionIdleTests::connectDevice(QWebSocketServer &server, QPointer<QWebSocket> &peer)
{
    if (!server.listen(QHostAddress::LocalHost, 0))
        return false;
    connect(&server, &QWebSocketServer::newConnection, &server, [&server, &peer] {
        peer = server.nextPendingConnection();
        peer->setParent(&server);
    });
    m_window->findChild<QRadioButton *>(QStringLiteral("networkMode"))->setChecked(true);
    m_window->findChild<QLineEdit *>(QStringLiteral("websocketAddress"))
        ->setText(QStringLiteral("ws://127.0.0.1:%1").arg(server.serverPort()));
    m_connection->connectRequested();
    return QTest::qWaitFor([&] { return peer && m_connection->isConnected(); });
}

void WindProtectionIdleTests::configuresIdleMinutesFromMenu()
{
    QWebSocketServer server(QStringLiteral("idle-menu"), QWebSocketServer::NonSecureMode);
    QPointer<QWebSocket> peer;
    QVERIFY(connectDevice(server, peer));

    auto *timer = m_window->findChild<QTimer *>(QStringLiteral("windProtectionIdleTimer"));
    auto *action = m_window->findChild<QAction *>(QStringLiteral("windProtectionIdleAction"));
    QVERIFY(timer);
    QVERIFY(action);
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 60 * 1000);

    const auto saveIdleMinutes = [&](int value) {
        action->trigger();
        QTRY_VERIFY(m_window->findChild<QDialog *>(QStringLiteral("windProtectionIdleDialog")));
        auto *dialog = m_window->findChild<QDialog *>(QStringLiteral("windProtectionIdleDialog"));
        auto *minutes = dialog->findChild<QSpinBox *>(QStringLiteral("windProtectionIdleMinutes"));
        auto *save = dialog->findChild<QPushButton *>(QStringLiteral("saveWindProtectionIdle"));
        QVERIFY(minutes);
        QVERIFY(save);
        minutes->setValue(value);
        save->click();
        QTRY_VERIFY(!m_window->findChild<QDialog *>(QStringLiteral("windProtectionIdleDialog")));
    };

    saveIdleMinutes(0);
    QCOMPARE(AppSettings().windProtectionIdleMinutes(), 0);
    QVERIFY(!timer->isActive());

    saveIdleMinutes(2);
    QCOMPARE(AppSettings().windProtectionIdleMinutes(), 2);
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 2 * 60 * 1000);
}

void WindProtectionIdleTests::switchesToWindProtectionAfterIdleTimeout()
{
    auto *timer = m_window->findChild<QTimer *>(QStringLiteral("windProtectionIdleTimer"));
    auto *panel = m_window->findChild<ControlPanel *>();
    auto *windController = m_window->findChild<WindProtectionController *>();
    auto *windMode = m_window->findChild<QRadioButton *>(QStringLiteral("windProtectionMode"));
    auto *manualMode = m_window->findChild<QRadioButton *>(QStringLiteral("manualMode"));
    QVERIFY(timer);
    QVERIFY(panel);
    QVERIFY(windController);
    QVERIFY(windMode);
    QVERIFY(manualMode);
    QVERIFY(!timer->isActive());

    QWebSocketServer server(QStringLiteral("idle-test"), QWebSocketServer::NonSecureMode);
    QPointer<QWebSocket> peer;
    QVERIFY(connectDevice(server, peer));
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 60 * 1000);
    QVERIFY(!windMode->isChecked());

    // NOTE: 缩短测试定时器，再确认一次旋转器操作会把计时恢复为配置的完整时长。
    timer->start(1000);
    QTest::qWait(20);
    panel->requestAzimuthBearing(90);
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 60 * 1000);
    QVERIFY(timer->remainingTime() > 50 * 1000);

    // NOTE: 气象配置不完整时，空闲切换后应保留气象控制器发出的配置缺失提示，不被覆盖。
    QSignalSpy windStatus(windController, &WindProtectionController::statusChanged);
    timer->start(10);
    QTRY_VERIFY(windMode->isChecked());
    QVERIFY(!timer->isActive());
    QVERIFY(AppSettings().windProtectionEnabled());
    QVERIFY(!windStatus.isEmpty());
    QCOMPARE(m_window->statusBar()->currentMessage(), windStatus.last().first().toString());

    manualMode->setChecked(true);
    QTRY_VERIFY(!windMode->isChecked());
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 60 * 1000);

    m_connection->disconnectRequested();
    QTRY_VERIFY(!m_connection->isConnected());
    QVERIFY(!timer->isActive());
}

void WindProtectionIdleTests::resetsTimerOnConsoleSpeedAndBridgeCommands()
{
    QWebSocketServer server(QStringLiteral("idle-commands"), QWebSocketServer::NonSecureMode);
    QPointer<QWebSocket> peer;
    QVERIFY(connectDevice(server, peer));

    auto *timer = m_window->findChild<QTimer *>(QStringLiteral("windProtectionIdleTimer"));
    auto *console = m_window->findChild<ConsolePanel *>();
    auto *speed2 = m_window->findChild<QAction *>(QStringLiteral("speed2"));
    auto *trackingMode = m_window->findChild<QRadioButton *>(QStringLiteral("trackingMode"));
    auto *n1mm = m_window->findChild<N1mmController *>();
    auto *gridTracker = m_window->findChild<GridTrackerController *>();
    auto *wsjtX = m_window->findChild<WsjtXController *>();
    QVERIFY(timer);
    QVERIFY(console);
    QVERIFY(speed2);
    QVERIFY(trackingMode);
    QVERIFY(n1mm);
    QVERIFY(gridTracker);
    QVERIFY(wsjtX);

    const auto assertResets = [&](const auto &operation) {
        timer->start(1000);
        QTest::qWait(20);
        operation();
        QVERIFY(timer->isActive());
        QCOMPARE(timer->interval(), 60 * 1000);
        QVERIFY(timer->remainingTime() > 50 * 1000);
    };

    assertResets([&] { emit console->commandRequested(QStringLiteral("C")); });
    assertResets([&] { speed2->trigger(); });

    trackingMode->setChecked(true);
    assertResets([&] { emit n1mm->commandRequested(QStringLiteral("M090")); });
    assertResets([&] { emit gridTracker->commandRequested(QStringLiteral("M120")); });
    assertResets([&] { emit wsjtX->commandRequested(QStringLiteral("M180")); });
}

void WindProtectionIdleTests::defersTimeoutDuringActiveMotionAndSliderDrag()
{
    QWebSocketServer server(QStringLiteral("idle-motion"), QWebSocketServer::NonSecureMode);
    QPointer<QWebSocket> peer;
    QVERIFY(connectDevice(server, peer));

    auto *timer = m_window->findChild<QTimer *>(QStringLiteral("windProtectionIdleTimer"));
    auto *panel = m_window->findChild<ControlPanel *>();
    auto *windMode = m_window->findChild<QRadioButton *>(QStringLiteral("windProtectionMode"));
    auto *clockwise = m_window->findChild<QToolButton *>(QStringLiteral("azimuthClockwise"));
    auto *slider = m_window->findChild<QSlider *>(QStringLiteral("elevationSlider"));
    QVERIFY(timer);
    QVERIFY(panel);
    QVERIFY(windMode);
    QVERIFY(clockwise);
    QVERIFY(slider);

    // NOTE: 按住方向按钮期间不切换抗风，且单次定时器须重新计时而不能永久停止。
    emit clockwise->pressed();
    QVERIFY(panel->motionActive());
    timer->start(10);
    QTest::qWait(40);
    QVERIFY(!windMode->isChecked());
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 60 * 1000);
    emit clockwise->released();
    QVERIFY(!panel->motionActive());

    // NOTE: 按住仰角滑条未改值期间同样顺延计时，松手后再超时可正常切入抗风。
    slider->setSliderDown(true);
    QVERIFY(panel->motionActive());
    timer->start(10);
    QTest::qWait(40);
    QVERIFY(!windMode->isChecked());
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 60 * 1000);

    slider->setSliderDown(false);
    QVERIFY(!panel->motionActive());
    timer->start(10);
    QTRY_VERIFY(windMode->isChecked());
}

void WindProtectionIdleTests::pausesTimerDuringCalibrationConfirmation()
{
    QWebSocketServer server(QStringLiteral("idle-calibration"), QWebSocketServer::NonSecureMode);
    QPointer<QWebSocket> peer;
    QVERIFY(connectDevice(server, peer));

    auto *timer = m_window->findChild<QTimer *>(QStringLiteral("windProtectionIdleTimer"));
    auto *windMode = m_window->findChild<QRadioButton *>(QStringLiteral("windProtectionMode"));
    auto *calibrationAction = m_window->findChild<QAction *>(QStringLiteral("calibrationAction"));
    QVERIFY(timer);
    QVERIFY(windMode);
    QVERIFY(calibrationAction);

    calibrationAction->trigger();
    auto *dialog = m_window->findChild<CalibrationDialog *>();
    QVERIFY(dialog);
    auto *azimuthZero = dialog->findChild<QPushButton *>(QStringLiteral("azimuthZeroCalibration"));
    QVERIFY(azimuthZero);

    bool stoppedDuringPrompt = false;
    const auto triggerAndRespond = [&](QMessageBox::StandardButton button) {
        stoppedDuringPrompt = false;
        QTimer::singleShot(0, this, [&] {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                if (auto *message = qobject_cast<QMessageBox *>(widget)) {
                    stoppedDuringPrompt = !timer->isActive();
                    QTimer::singleShot(20, message, [message, button] {
                        message->button(button)->click();
                    });
                }
            }
        });
        azimuthZero->click();
    };

    // NOTE: 校准确认弹窗期间计时器停止，取消后恢复计时。
    triggerAndRespond(QMessageBox::Cancel);
    QVERIFY(stoppedDuringPrompt);
    QVERIFY(!windMode->isChecked());
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 60 * 1000);

    // NOTE: 确认后进入校准等待期间保持停止，收到设备完成响应后恢复计时。
    triggerAndRespond(QMessageBox::Ok);
    QVERIFY(stoppedDuringPrompt);
    QVERIFY(!windMode->isChecked());
    QVERIFY(!timer->isActive());

    peer->sendTextMessage(QStringLiteral("Completed\r\n"));
    QTRY_VERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 60 * 1000);
}

QTEST_MAIN(WindProtectionIdleTests)
#include "WindProtectionIdleTests.moc"
