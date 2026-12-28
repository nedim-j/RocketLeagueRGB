// The Stats API client, ported from tests/test_core.py.
#include "StatsClient.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
#include <functional>

using namespace rl;

namespace {

QByteArray frame(int opcode, const QByteArray& payload, bool fin = true)
{
    QByteArray out;
    out.append(char((fin ? 0x80 : 0) | opcode));
    const int n = payload.size();
    if (n < 126) {
        out.append(char(n));
    } else if (n < 65536) {
        out.append(char(126));
        out.append(char(n >> 8));
        out.append(char(n & 0xFF));
    } else {
        out.append(char(127));
        for (int shift = 56; shift >= 0; shift -= 8)
            out.append(char((quint64(n) >> shift) & 0xFF));
    }
    return out + payload;
}

// Answers each connection with handler(socket) once the client has spoken
// (WebSocket) or straight away (plain TCP).
class Server : public QTcpServer {
public:
    using Handler = std::function<void(QTcpSocket*)>;
    Server(bool websocket, Handler handler) : m_websocket(websocket), m_handler(std::move(handler))
    {
        listen(QHostAddress::LocalHost, 0);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = nextPendingConnection()) {
                if (!m_websocket) {
                    m_handler(s);
                    continue;
                }
                auto* buffer = new QByteArray;
                connect(s, &QTcpSocket::readyRead, s, [this, s, buffer] {
                    *buffer += s->readAll();
                    if (buffer->contains("\r\n\r\n") && !s->property("open").toBool()) {
                        s->setProperty("open", true);
                        const QByteArray key = findKey(*buffer);
                        const QByteArray accept =
                            QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11",
                                                     QCryptographicHash::Sha1)
                                .toBase64();
                        s->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                                 "Connection: Upgrade\r\nSec-WebSocket-Accept: " +
                                 accept + "\r\n\r\n");
                        buffer->clear();
                        m_handler(s);
                    } else if (s->property("open").toBool()) {
                        received += *buffer;
                        buffer->clear();
                    }
                });
                connect(s, &QObject::destroyed, [buffer] { delete buffer; });
            }
        });
    }
    static QByteArray findKey(const QByteArray& request)
    {
        for (const QByteArray& line : request.split('\n'))
            if (line.toLower().startsWith("sec-websocket-key:"))
                return line.mid(line.indexOf(':') + 1).trimmed();
        return {};
    }
    int port() const { return serverPort(); }
    QByteArray received;

private:
    bool m_websocket;
    Handler m_handler;
};

void closeSoon(QTcpSocket* s)
{
    s->flush();
    QTimer::singleShot(20, s, [s] {
        s->disconnectFromHost();
        s->deleteLater();
    });
}

QStringList collect(int webPort, int tcpPort, int count)
{
    StatsClient client;
    QStringList got;
    QObject::connect(&client, &StatsClient::message, [&](const QString& e, const QJsonObject&) {
        got << e;
    });
    QObject::connect(&client, &StatsClient::lost, [&] { got << "None"; });
    client.start("127.0.0.1", webPort, tcpPort, 50);
    QElapsedTimer timer;
    timer.start();
    while (got.size() < count && timer.elapsed() < 10000)
        QTest::qWait(10);
    return got;
}

}  // namespace

class TestStats : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void parse()
    {
        auto check = [](const char* text, const char* event, const QJsonObject& data) {
            const auto m = parseMessage(QByteArray(text));
            QVERIFY2(m, text);
            QCOMPARE(m->event, QString(event));
            QCOMPARE(m->data, data);
        };
        check("{\"Event\":\"A\",\"Data\":{\"x\":1}}", "A", {{"x", 1}});
        check("{\"Event\":\"A\",\"Data\":\"{\\\"x\\\":1}\"}", "A", {{"x", 1}});
        check("{\"Event\":\"A\"}", "A", {});
        check("{\"Event\":\"A\",\"Data\":[]}", "A", {});
        for (const char* bad : {"nope", "[]", "3", "{\"Data\":{}}", "{\"Event\":1}",
                                "{\"Event\":\"A\",\"Data\":[1]}", "{\"Event\":\"A\",\"Data\":\"[1]\"}"})
            QVERIFY2(!parseMessage(QByteArray(bad)), bad);
    }

    void tcpSplitterAnyChunking()
    {
        const QByteArray raw = "{\"Event\":\"A\",\"Data\":{\"n\":\"br}ace \\\"q\\\" \\\\ é\"}}"
                               "\r\n"
                               "{\"Event\":\"B\",\"Data\":{}}";
        for (int size : {1, 2, 7, 1000}) {
            JsonSplitter s;
            std::vector<QJsonObject> got;
            for (int i = 0; i < raw.size(); i += size)
                for (const QJsonObject& o : s.feed(raw.mid(i, size)))
                    got.push_back(o);
            QCOMPARE(int(got.size()), 2);
            QCOMPARE(got[0]["Data"].toObject()["n"].toString(), QString("br}ace \"q\" \\ é"));
            QCOMPARE(got[1]["Event"].toString(), QString("B"));
        }
    }

    void websocketDisconnectAndReconnect()
    {
        Server server(true, [](QTcpSocket* s) {
            s->write(frame(0x1, "{\"Event\":\"A\",\"Data\":{}}"));
            closeSoon(s);
        });
        QCOMPARE(collect(server.port(), 0, 4), (QStringList{"A", "None", "A", "None"}));
    }

    void tcpFallback()
    {
        Server server(false, [](QTcpSocket* s) {
            s->write("{\"Event\":\"A\",\"Data\":{}}{\"Event\":\"B\",\"Data\":{}}");
            closeSoon(s);
        });
        // The same port as WebSocket fails the handshake, then TCP is used.
        QCOMPARE(collect(server.port(), server.port(), 3), (QStringList{"A", "B", "None"}));
    }

    void websocketFramesLongFragmentedAndPing()
    {
        const QByteArray big = "{\"Event\":\"Big\",\"Data\":{\"x\":\"" + QByteArray(70000, 'x') +
                               "\"}}";
        const QByteArray medium =
            "{\"Event\":\"Medium\",\"Data\":{\"x\":\"" + QByteArray(300, 'y') + "\"}}";
        Server server(true, [&](QTcpSocket* s) {
            s->write(frame(0x9, "hi"));
            s->write(frame(0x1, medium));
            s->write(frame(0x1, "{\"Event\":\"Fr", false));
            s->write(frame(0x0, "ag\",\"Data\":{}}", true));
            s->write(frame(0x1, big));
            closeSoon(s);
        });
        QCOMPARE(collect(server.port(), 0, 4), (QStringList{"Medium", "Frag", "Big", "None"}));
        QVERIFY(server.received.startsWith(char(0x8A)));  // the pong, masked
        QCOMPARE(server.received.size(), 2 + 4 + 2);
    }

    void nothingListeningKeepsTrying()
    {
        QTcpServer probe;
        probe.listen(QHostAddress::LocalHost, 0);
        const int port = probe.serverPort();
        probe.close();
        StatsClient client;
        int lost = 0;
        QObject::connect(&client, &StatsClient::lost, [&] { lost++; });
        client.start("127.0.0.1", port, port, 20);
        QTest::qWait(200);
        QCOMPARE(lost, 0);
        QVERIFY(!client.receiving());
    }
};

QTEST_GUILESS_MAIN(TestStats)
#include "test_stats.moc"
