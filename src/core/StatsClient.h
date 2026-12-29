// Reads Rocket League's local Stats API: WebSocket, or plain TCP as fallback.
//
// A port of src/rocketleague_rgb/stats_client.py. The WebSocket part is a small
// reader of its own, so the plugin needs nothing beyond what OpenRGB ships.
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include "TcpSocket.h"

#include <optional>
#include <utility>

namespace rl {

constexpr int MAX_BUFFER = 4 * 1024 * 1024;

struct Message {
    QString event;
    QJsonObject data;
};

// One message -> (event, data), or nothing if it is not one.
std::optional<Message> parseMessage(const QByteArray& text);
std::optional<Message> parseMessage(const QJsonObject& message);

// Splits a TCP stream of back-to-back JSON objects.
class JsonSplitter {
public:
    std::vector<QJsonObject> feed(const QByteArray& chunk);

private:
    QByteArray m_buffer;
};

class StatsClient : public QObject {
    Q_OBJECT
public:
    explicit StatsClient(QObject* parent = nullptr);
    ~StatsClient() override;

    void start(const QString& host, int webPort, int tcpPort, int retryMs = 3000);
    void stop();
    bool receiving() const { return m_gotMessage; }

signals:
    void message(const QString& event, const QJsonObject& data);
    void lost();  // a connection that gave messages has ended
    void receivingChanged(bool receiving);

private:
    enum Source { WebSocket, Tcp };

    void attempt(int source);
    void failed();
    void onConnected();
    void onReadyRead();
    void onClosed();
    bool readHandshake();
    void readFrames();
    void deliver(const QByteArray& text);
    void deliver(const QJsonObject& object);
    void sendPong(const QByteArray& payload);
    void dropSocket();

    QString m_host;
    int m_ports[2] = {0, 0};
    int m_retryMs = 3000;
    bool m_running = false;

    TcpSocket* m_socket = nullptr;
    QTimer m_timeout;
    QTimer m_retry;
    int m_source = WebSocket;
    bool m_handshakeDone = false;
    bool m_gotMessage = false;
    QByteArray m_buffer;
    QByteArray m_fragments;
    JsonSplitter m_splitter;
};

}  // namespace rl
