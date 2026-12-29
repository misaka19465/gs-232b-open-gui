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

#include "CommunicationProtocol.h"

#include <QDeadlineTimer>
#include <QSerialPort>
#include <QSignalBlocker>
#include <QWebSocket>

namespace Communication {

namespace {

const QLatin1String kGs232bPath("/ws/gs232b");
const QLatin1String kManagePath("/ws/manage");

QLatin1String endpointPath(WebSocketEndpoint endpoint)
{
    return endpoint == WebSocketEndpoint::Manage ? kManagePath : kGs232bPath;
}

QUrl normalizedAddress(const QString &address)
{
    QString value = address.trimmed();
    if (value.isEmpty())
        return {};
    if (!value.contains(QStringLiteral("://")))
        value.prepend(QStringLiteral("ws://"));
    return QUrl::fromUserInput(value);
}

} // namespace

QUrl makeWebSocketUrl(const QString &address, WebSocketEndpoint endpoint)
{
    QUrl url = normalizedAddress(address);
    if (!url.isValid() || url.host().isEmpty())
        return {};

    if (url.scheme() != QStringLiteral("ws") && url.scheme() != QStringLiteral("wss"))
        return {};

    url.setPath(endpointPath(endpoint));
    url.setQuery({});
    url.setFragment({});
    return url;
}

QByteArray encodeCommand(const QString &command)
{
    QByteArray bytes = command.toUtf8();
    while (bytes.endsWith('\r') || bytes.endsWith('\n'))
        bytes.chop(1);
    bytes.append('\r');
    return bytes;
}

Transport::Transport(QObject *parent)
    : QObject(parent), m_serial(new QSerialPort(this)),
      m_webSocket(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this))
{
    connect(m_serial, &QSerialPort::readyRead, this, &Transport::onSerialReadyRead);
    connect(m_serial, &QSerialPort::errorOccurred, this, &Transport::onSerialError);
    connect(m_webSocket, &QWebSocket::connected, this, &Transport::onWebSocketConnected);
    connect(m_webSocket, &QWebSocket::disconnected, this, &Transport::onWebSocketDisconnected);
    connect(m_webSocket, &QWebSocket::textMessageReceived,
            this, &Transport::onWebSocketTextMessage);
    connect(m_webSocket, &QWebSocket::binaryMessageReceived,
            this, &Transport::onWebSocketBinaryMessage);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    connect(m_webSocket, &QWebSocket::errorOccurred, this, &Transport::onWebSocketError);
#else
    connect(m_webSocket, qOverload<QAbstractSocket::SocketError>(&QWebSocket::error),
            this, &Transport::onWebSocketError);
#endif
}

Transport::~Transport()
{
    // NOTE: 父窗口析构时界面子控件可能已销毁，关闭传输不再发出状态回调。
    const QSignalBlocker blocker(this);
    close();
}

bool Transport::open(const ConnectionOptions &options)
{
    close();
    m_options = options;
    m_opening = true;

    if (options.kind == TransportKind::Serial) {
        if (options.serialPort.trimmed().isEmpty()) {
            reportError(tr("Serial port is empty"));
            markDisconnected();
            return false;
        }
        m_serial->setPortName(options.serialPort);
        m_serial->setBaudRate(options.baudRate);
        m_serial->setDataBits(QSerialPort::Data8);
        m_serial->setParity(QSerialPort::NoParity);
        m_serial->setStopBits(QSerialPort::OneStop);
        m_serial->setFlowControl(QSerialPort::NoFlowControl);
        if (!m_serial->open(QIODevice::ReadWrite)) {
            reportError(m_serial->errorString());
            markDisconnected();
            return false;
        }
        markConnected();
        return true;
    }

    const QUrl url = makeWebSocketUrl(options.address, options.endpoint);
    if (!url.isValid()) {
        reportError(tr("Invalid WebSocket address"));
        markDisconnected();
        return false;
    }
    m_webSocket->open(url);
    return true;
}

void Transport::close()
{
    const bool wasActive = m_open || m_opening;
    m_opening = false;
    QString serialError;
    if (m_serial->isOpen()) {
        // NOTE: close 会丢弃 Qt 写缓存；最多等待一秒，确保点动停止字节在断开前发出。
        // NOTE: 排空期间不向界面交付串口回调，避免关闭流程被读数、错误或弹窗重入。
        const QSignalBlocker blocker(m_serial);
        QDeadlineTimer deadline(1000);
        while (m_serial->isOpen() && m_serial->bytesToWrite() > 0) {
            if (!m_serial->waitForBytesWritten(int(deadline.remainingTime()))) {
                serialError = m_serial->errorString();
                break;
            }
        }
        m_serial->close();
    }
    if (m_webSocket->isValid() || m_webSocket->state() != QAbstractSocket::UnconnectedState)
        m_webSocket->close();
    m_open = false;
    if (wasActive)
        emit disconnected();
    if (!serialError.isEmpty())
        reportError(serialError);
}

bool Transport::isOpen() const
{
    return m_open;
}

TransportKind Transport::kind() const
{
    return m_options.kind;
}

WebSocketEndpoint Transport::endpoint() const
{
    return m_options.endpoint;
}

bool Transport::sendCommand(const QString &command, bool reportAsSent)
{
    const QByteArray bytes = encodeCommand(command);
    if (m_options.kind != TransportKind::WebSocket)
        return sendBytes(bytes, reportAsSent);
    if (!m_open) {
        reportError(QStringLiteral("Transport is not connected"));
        return false;
    }

    // NOTE: 终端命令使用文本帧；sendBytes 保留原始二进制帧给其他协议调用方。
    if (m_webSocket->sendTextMessage(QString::fromUtf8(bytes)) < 0) {
        reportError(QStringLiteral("WebSocket send failed"));
        return false;
    }
    if (reportAsSent)
        emit bytesSent(bytes);
    return true;
}

bool Transport::sendBytes(const QByteArray &bytes, bool reportAsSent)
{
    if (!m_open) {
        reportError(QStringLiteral("Transport is not connected"));
        return false;
    }

    if (m_options.kind == TransportKind::Serial) {
        if (m_serial->write(bytes) < 0) {
            reportError(m_serial->errorString());
            return false;
        }
        if (reportAsSent)
            emit bytesSent(bytes);
        return true;
    }

    if (m_webSocket->sendBinaryMessage(bytes) < 0) {
        reportError(QStringLiteral("WebSocket send failed"));
        return false;
    }
    if (reportAsSent)
        emit bytesSent(bytes);
    return true;
}

void Transport::onSerialReadyRead()
{
    const QByteArray bytes = m_serial->readAll();
    if (!bytes.isEmpty())
        emit bytesReceived(bytes);
}

void Transport::onSerialError()
{
    const auto error = m_serial->error();
    if (error == QSerialPort::NoError)
        return;
    reportError(m_serial->errorString());
    if (error == QSerialPort::ResourceError || error == QSerialPort::DeviceNotFoundError) {
        if (m_serial->isOpen())
            m_serial->close();
        markDisconnected();
    }
}

void Transport::onWebSocketConnected()
{
    markConnected();
}

void Transport::onWebSocketDisconnected()
{
    markDisconnected();
}

void Transport::onWebSocketTextMessage(const QString &message)
{
    const QByteArray bytes = message.toUtf8();
    if (!bytes.isEmpty())
        emit bytesReceived(bytes);
}

void Transport::onWebSocketBinaryMessage(const QByteArray &message)
{
    if (!message.isEmpty())
        emit bytesReceived(message);
}

void Transport::onWebSocketError()
{
    reportError(m_webSocket->errorString());
}

void Transport::markConnected()
{
    m_opening = false;
    if (m_open)
        return;
    m_open = true;
    emit connected();
}

void Transport::markDisconnected()
{
    const bool wasActive = m_open || m_opening;
    m_open = false;
    m_opening = false;
    if (wasActive)
        emit disconnected();
}

void Transport::reportError(const QString &error)
{
    if (!error.isEmpty())
        emit errorOccurred(error);
}

} // namespace Communication
