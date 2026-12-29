#include "TcpSocket.h"

#include <QMetaObject>
#include <QPointer>
#include <QSocketNotifier>

#ifdef Q_OS_WIN
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace rl {

namespace {

#ifdef Q_OS_WIN
using Native = SOCKET;
using OptionLength = int;
const Native BAD = INVALID_SOCKET;
const int SEND_FLAGS = 0;

bool ready()
{
    // Reference-counted by Windows; OpenRGB starts Winsock too.
    static const bool started = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return started;
}
int lastError()
{
    return WSAGetLastError();
}
bool wouldBlock(int error)
{
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS;
}
void closeNative(Native s)
{
    closesocket(s);
}
bool setNonBlocking(Native s)
{
    u_long on = 1;
    return ioctlsocket(s, FIONBIO, &on) == 0;
}
#else
using Native = int;
using OptionLength = socklen_t;
const Native BAD = -1;
const int SEND_FLAGS = MSG_NOSIGNAL;  // a closed connection is an error, not a signal

bool ready()
{
    return true;
}
int lastError()
{
    return errno;
}
bool wouldBlock(int error)
{
    return error == EINPROGRESS || error == EAGAIN || error == EWOULDBLOCK || error == EINTR;
}
void closeNative(Native s)
{
    ::close(s);
}
bool setNonBlocking(Native s)
{
    fcntl(s, F_SETFD, FD_CLOEXEC);
    const int flags = fcntl(s, F_GETFL, 0);
    return flags >= 0 && fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

Native native(std::intptr_t fd)
{
    return Native(fd);
}

}  // namespace

TcpSocket::TcpSocket(QObject* parent) : QObject(parent) {}

TcpSocket::~TcpSocket()
{
    abort();
}

void TcpSocket::connectToHost(const QString& host, quint16 port)
{
    abort();
    // Failures are reported later, like a refused connection, never from here.
    const auto failLater = [this] {
        QMetaObject::invokeMethod(this, [this] { emit closed(); }, Qt::QueuedConnection);
    };
    if (!ready()) {
        failLater();
        return;
    }
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* found = nullptr;
    const QByteArray service = QByteArray::number(port);
    if (getaddrinfo(host.toUtf8().constData(), service.constData(), &hints, &found) != 0 ||
        !found) {
        failLater();
        return;
    }
    const Native s = ::socket(found->ai_family, found->ai_socktype, found->ai_protocol);
    if (s == BAD || !setNonBlocking(s)) {
        if (s != BAD)
            closeNative(s);
        freeaddrinfo(found);
        failLater();
        return;
    }
    const int result = ::connect(s, found->ai_addr, int(found->ai_addrlen));
    const int error = result == 0 ? 0 : lastError();
    freeaddrinfo(found);
    if (result != 0 && !wouldBlock(error)) {
        closeNative(s);
        failLater();
        return;
    }
    m_fd = std::intptr_t(s);
    // Writable once connected, or once the attempt has failed: onWritable tells.
    m_write = new QSocketNotifier(qintptr(m_fd), QSocketNotifier::Write, this);
    connect(m_write, &QSocketNotifier::activated, this, &TcpSocket::onWritable);
#ifdef Q_OS_WIN
    // Windows may report a failed connection as an exception instead.
    m_except = new QSocketNotifier(qintptr(m_fd), QSocketNotifier::Exception, this);
    connect(m_except, &QSocketNotifier::activated, this, &TcpSocket::fail);
#endif
}

void TcpSocket::onWritable()
{
    if (m_fd == -1)
        return;
    if (m_connected) {
        flush();
        return;
    }
    int error = 0;
    OptionLength length = sizeof(error);
    if (getsockopt(native(m_fd), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &length) !=
            0 ||
        error != 0) {
        fail();
        return;
    }
    m_connected = true;
#ifdef Q_OS_WIN
    m_except->setEnabled(false);
    m_except->deleteLater();
    m_except = nullptr;
#endif
    m_read = new QSocketNotifier(qintptr(m_fd), QSocketNotifier::Read, this);
    connect(m_read, &QSocketNotifier::activated, this, &TcpSocket::onReadable);
    m_write->setEnabled(!m_out.isEmpty());
    emit connected();
}

void TcpSocket::write(const QByteArray& data)
{
    m_out += data;
    if (m_connected)
        flush();
}

void TcpSocket::flush()
{
    while (m_fd != -1 && !m_out.isEmpty()) {
        const auto sent = ::send(native(m_fd), m_out.constData(), int(m_out.size()), SEND_FLAGS);
        if (sent > 0) {
            m_out.remove(0, int(sent));
        } else if (sent < 0 && wouldBlock(lastError())) {
            break;
        } else {
            fail();
            return;
        }
    }
    if (m_write)
        m_write->setEnabled(!m_out.isEmpty());
}

void TcpSocket::onReadable()
{
    QPointer<TcpSocket> self(this);
    bool ended = false;
    char chunk[65536];
    while (m_fd != -1) {
        const auto got = ::recv(native(m_fd), chunk, int(sizeof(chunk)), 0);
        if (got > 0) {
            m_in.append(chunk, int(got));
            continue;
        }
        ended = got == 0 || !wouldBlock(lastError());
        break;
    }
    if (!m_in.isEmpty()) {
        emit readyRead();
        if (!self || m_fd == -1)
            return;
    }
    if (ended)
        fail();
}

QByteArray TcpSocket::readAll()
{
    QByteArray out;
    out.swap(m_in);
    return out;
}

void TcpSocket::abort()
{
    for (QSocketNotifier** n : {&m_read, &m_write, &m_except}) {
        if (*n) {
            (*n)->setEnabled(false);
            (*n)->deleteLater();
            *n = nullptr;
        }
    }
    if (m_fd != -1)
        closeNative(native(m_fd));
    m_fd = -1;
    m_connected = false;
    m_in.clear();
    m_out.clear();
}

void TcpSocket::fail()
{
    if (m_fd == -1)
        return;
    abort();
    emit closed();
}

}  // namespace rl
