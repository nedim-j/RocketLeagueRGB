#include "StatsClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QRandomGenerator>

namespace rl {

namespace {

constexpr int CONNECT_TIMEOUT_MS = 5000;

bool isEmptyValue(const QJsonValue& v)  // null, false, 0 or "" Data counts as no data
{
    switch (v.type()) {
    case QJsonValue::Null:
    case QJsonValue::Undefined:
        return true;
    case QJsonValue::Bool:
        return !v.toBool();
    case QJsonValue::Double:
        return v.toDouble() == 0;
    case QJsonValue::String:
        return v.toString().isEmpty();
    case QJsonValue::Array:
        return v.toArray().isEmpty();
    case QJsonValue::Object:
        return v.toObject().isEmpty();
    }
    return false;
}

}  // namespace

std::optional<Message> parseMessage(const QJsonObject& message)
{
    const QJsonValue event = message.value("Event");
    if (!event.isString())
        return std::nullopt;
    QJsonValue data = message.value("Data");
    if (isEmptyValue(data))
        return Message{event.toString(), {}};
    if (data.isString()) {  // the payload may itself be JSON text
        const QJsonDocument inner = QJsonDocument::fromJson(data.toString().toUtf8());
        if (!inner.isObject())
            return std::nullopt;
        return Message{event.toString(), inner.object()};
    }
    if (!data.isObject())
        return std::nullopt;
    return Message{event.toString(), data.toObject()};
}

std::optional<Message> parseMessage(const QByteArray& text)
{
    const QJsonDocument doc = QJsonDocument::fromJson(text);
    if (!doc.isObject())
        return std::nullopt;
    return parseMessage(doc.object());
}

std::vector<QJsonObject> JsonSplitter::feed(const QByteArray& chunk)
{
    m_buffer += chunk;
    std::vector<QJsonObject> found;
    int start = -1, depth = 0, end = 0;
    bool inString = false, escaped = false;
    for (int i = 0; i < m_buffer.size(); i++) {
        const char c = m_buffer[i];
        if (start < 0) {
            if (c == '{') {
                start = i;
                depth = 1;
            }
            continue;
        }
        if (inString) {
            if (escaped)
                escaped = false;
            else if (c == '\\')
                escaped = true;
            else if (c == '"')
                inString = false;
        } else if (c == '"') {
            inString = true;
        } else if (c == '{') {
            depth++;
        } else if (c == '}') {
            if (--depth == 0) {
                const QJsonDocument doc = QJsonDocument::fromJson(m_buffer.mid(start, i + 1 - start));
                if (doc.isObject())
                    found.push_back(doc.object());
                start = -1;
                end = i + 1;
            }
        }
    }
    m_buffer = start >= 0 ? m_buffer.mid(end) : QByteArray();
    if (m_buffer.size() > MAX_BUFFER)
        m_buffer.clear();
    return found;
}

StatsClient::StatsClient(QObject* parent) : QObject(parent)
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, &StatsClient::failed);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] { attempt(WebSocket); });
}

StatsClient::~StatsClient()
{
    stop();
}

void StatsClient::start(const QString& host, int webPort, int tcpPort, int retryMs)
{
    stop();
    m_host = host;
    m_ports[WebSocket] = webPort;
    m_ports[Tcp] = tcpPort;
    m_retryMs = retryMs;
    m_running = true;
    attempt(WebSocket);
}

void StatsClient::stop()
{
    m_running = false;
    m_retry.stop();
    dropSocket();
    if (m_gotMessage) {
        m_gotMessage = false;
        emit receivingChanged(false);
    }
}

void StatsClient::dropSocket()
{
    m_timeout.stop();
    if (!m_socket)
        return;
    m_socket->disconnect(this);
    m_socket->abort();
    m_socket->deleteLater();
    m_socket = nullptr;
}

void StatsClient::attempt(int source)
{
    if (!m_running)
        return;
    while (source <= Tcp && m_ports[source] <= 0)
        source++;
    if (source > Tcp) {
        m_retry.start(m_retryMs);
        return;
    }
    m_source = source;
    m_handshakeDone = source == Tcp;
    m_gotMessage = false;
    m_buffer.clear();
    m_fragments.clear();
    m_splitter = JsonSplitter();
    m_socket = new QTcpSocket(this);
    m_socket->setProxy(QNetworkProxy::NoProxy);
    connect(m_socket, &QTcpSocket::connected, this, &StatsClient::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &StatsClient::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &StatsClient::onClosed);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &StatsClient::onClosed);
    m_timeout.start(CONNECT_TIMEOUT_MS);
    m_socket->connectToHost(m_host, quint16(m_ports[source]));
}

void StatsClient::failed()
{
    const bool wasReceiving = m_gotMessage;
    dropSocket();
    if (!m_running)
        return;
    if (wasReceiving) {
        m_gotMessage = false;
        emit receivingChanged(false);
        emit lost();
        m_retry.start(m_retryMs);
    } else if (m_source == WebSocket) {
        attempt(Tcp);
    } else {
        m_retry.start(m_retryMs);
    }
}

void StatsClient::onClosed()
{
    failed();
}

void StatsClient::onConnected()
{
    if (m_source == Tcp) {
        m_timeout.stop();
        return;
    }
    QByteArray key(16, '\0');
    for (char& c : key)
        c = char(QRandomGenerator::global()->bounded(256));
    const QByteArray request = "GET / HTTP/1.1\r\nHost: " + m_host.toUtf8() + ":" +
                               QByteArray::number(m_ports[WebSocket]) +
                               "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                               "Sec-WebSocket-Key: " + key.toBase64() +
                               "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    m_socket->write(request);
}

void StatsClient::onReadyRead()
{
    QTcpSocket* socket = m_socket;
    if (!socket)
        return;
    const QByteArray chunk = socket->readAll();
    if (m_source == Tcp) {
        for (const QJsonObject& object : m_splitter.feed(chunk)) {
            deliver(object);
            if (m_socket != socket)
                return;
        }
        return;
    }
    m_buffer += chunk;
    if (!m_handshakeDone && !readHandshake())
        return;
    readFrames();
}

// True once the server has agreed to talk WebSocket.
bool StatsClient::readHandshake()
{
    if (m_buffer.size() >= 5 && !m_buffer.startsWith("HTTP/")) {
        failed();  // not a WebSocket server
        return false;
    }
    const int end = m_buffer.indexOf("\r\n\r\n");
    if (end < 0) {
        if (m_buffer.size() > 65536)
            failed();
        return false;
    }
    const QByteArray status = m_buffer.left(m_buffer.indexOf("\r\n"));
    if (!status.contains(" 101")) {
        failed();
        return false;
    }
    m_buffer.remove(0, end + 4);
    m_handshakeDone = true;
    m_timeout.stop();
    return true;
}

void StatsClient::readFrames()
{
    QTcpSocket* socket = m_socket;
    while (m_socket == socket && m_buffer.size() >= 2) {
        const auto* b = reinterpret_cast<const uchar*>(m_buffer.constData());
        const bool fin = b[0] & 0x80;
        const int opcode = b[0] & 0x0F;
        const bool masked = b[1] & 0x80;
        quint64 length = b[1] & 0x7F;
        int offset = 2;
        if (length == 126) {
            if (m_buffer.size() < 4)
                return;
            length = (quint64(b[2]) << 8) | b[3];
            offset = 4;
        } else if (length == 127) {
            if (m_buffer.size() < 10)
                return;
            length = 0;
            for (int i = 2; i < 10; i++)
                length = (length << 8) | b[i];
            offset = 10;
        }
        if (length > quint64(MAX_BUFFER)) {
            failed();
            return;
        }
        uchar mask[4] = {0, 0, 0, 0};
        if (masked) {
            if (m_buffer.size() < offset + 4)
                return;
            std::copy(b + offset, b + offset + 4, mask);
            offset += 4;
        }
        if (quint64(m_buffer.size()) < offset + length)
            return;
        QByteArray payload = m_buffer.mid(offset, int(length));
        m_buffer.remove(0, offset + int(length));
        if (masked)
            for (int i = 0; i < payload.size(); i++)
                payload[i] = char(payload[i] ^ mask[i % 4]);

        switch (opcode) {
        case 0x0:  // continuation
            m_fragments += payload;
            if (m_fragments.size() > MAX_BUFFER) {
                failed();
                return;
            }
            if (fin) {
                const QByteArray text = m_fragments;
                m_fragments.clear();
                deliver(text);
            }
            break;
        case 0x1:  // text
        case 0x2:  // binary
            if (fin)
                deliver(payload);
            else
                m_fragments = payload;
            break;
        case 0x8:  // close
            failed();
            return;
        case 0x9:  // ping
            sendPong(payload);
            break;
        default:
            break;
        }
    }
}

void StatsClient::sendPong(const QByteArray& payload)
{
    if (!m_socket || payload.size() > 125)
        return;
    QByteArray frame;
    frame.append(char(0x8A));
    frame.append(char(0x80 | payload.size()));
    uchar mask[4];
    for (uchar& m : mask)
        m = uchar(QRandomGenerator::global()->bounded(256));
    frame.append(reinterpret_cast<const char*>(mask), 4);
    for (int i = 0; i < payload.size(); i++)
        frame.append(char(payload[i] ^ mask[i % 4]));
    m_socket->write(frame);
}

void StatsClient::deliver(const QByteArray& text)
{
    const QJsonDocument doc = QJsonDocument::fromJson(text);
    if (doc.isObject())
        deliver(doc.object());
}

void StatsClient::deliver(const QJsonObject& object)
{
    const std::optional<Message> parsed = parseMessage(object);
    if (!parsed)
        return;
    if (!m_gotMessage) {
        m_gotMessage = true;
        emit receivingChanged(true);
    }
    emit message(parsed->event, parsed->data);
}

}  // namespace rl
