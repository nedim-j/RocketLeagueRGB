// A small TCP client on the system's own sockets, driven by Qt's event loop.
//
// OpenRGB's Windows build doesn't ship Qt Network (its build script runs
// windeployqt --no-network), so the plugin can't use QTcpSocket there. This
// needs only Qt Core, which every OpenRGB has.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <cstdint>

class QSocketNotifier;

namespace rl {

class TcpSocket : public QObject {
    Q_OBJECT
public:
    explicit TcpSocket(QObject* parent = nullptr);
    ~TcpSocket() override;

    // Starts connecting; ends in connected() or closed().
    void connectToHost(const QString& host, quint16 port);
    // Queues data and sends it as the socket allows.
    void write(const QByteArray& data);
    QByteArray readAll();
    // Closes without signals.
    void abort();

signals:
    void connected();
    void readyRead();
    void closed();  // refused, failed or ended by the other side

private:
    void onWritable();
    void onReadable();
    void flush();
    void fail();

    std::intptr_t m_fd = -1;
    bool m_connected = false;
    QSocketNotifier* m_read = nullptr;
    QSocketNotifier* m_write = nullptr;
    QSocketNotifier* m_except = nullptr;  // Windows only
    QByteArray m_in;
    QByteArray m_out;
};

}  // namespace rl
