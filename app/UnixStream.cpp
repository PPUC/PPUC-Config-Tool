#include "UnixStream.h"

#ifdef Q_OS_WIN
#include <QDir>
#include <QSocketNotifier>
#include <QThread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
// clang-format off
#include <winsock2.h>
#include <ws2tcpip.h>
#include <afunix.h>
// clang-format on
#else
#include <QLocalSocket>
#endif

namespace ppucconfig::app {

#ifdef Q_OS_WIN

namespace {

bool startSockets() {
  static const bool started = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  return started;
}

QString socketError(int code) {
  return QStringLiteral("Winsock error %1").arg(code);
}

} // namespace

UnixStream::UnixStream(QObject *parent)
    : QObject(parent), m_socket(static_cast<quintptr>(INVALID_SOCKET)) {}

UnixStream::~UnixStream() { close(); }

bool UnixStream::connectTo(const QString &path, int timeoutMs) {
  close();
  if (!startSockets()) {
    m_error = tr("Winsock did not start.");
    return false;
  }
  const QByteArray native = QDir::toNativeSeparators(path).toLocal8Bit();
  sockaddr_un addr = {};
  addr.sun_family = AF_UNIX;
  if (native.size() >= static_cast<qsizetype>(sizeof(addr.sun_path))) {
    m_error = tr("The socket's path is too long: %1").arg(path);
    return false;
  }
  memcpy(addr.sun_path, native.constData(), static_cast<size_t>(native.size()));
  // The simulator may only just have opened it: tried again until the time is
  // up.
  for (int waited = 0;; waited += 50) {
    const SOCKET s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) {
      m_error = socketError(WSAGetLastError());
      return false;
    }
    if (::connect(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0) {
      u_long on = 1;
      ioctlsocket(s, FIONBIO, &on);
      m_socket = static_cast<quintptr>(s);
      break;
    }
    const int code = WSAGetLastError();
    closesocket(s);
    if (waited >= timeoutMs) {
      m_error = socketError(code);
      return false;
    }
    QThread::msleep(50);
  }
  m_notifier = new QSocketNotifier(static_cast<qintptr>(m_socket),
                                   QSocketNotifier::Read, this);
  connect(m_notifier, &QSocketNotifier::activated, this,
          &UnixStream::readAvailable);
  return true;
}

bool UnixStream::isConnected() const {
  return m_socket != static_cast<quintptr>(INVALID_SOCKET);
}

void UnixStream::readAvailable() {
  if (!isConnected()) {
    return;
  }
  bool gone = false;
  char chunk[8192];
  for (;;) {
    const int n = recv(static_cast<SOCKET>(m_socket), chunk, sizeof(chunk), 0);
    if (n > 0) {
      m_buffer.append(chunk, n);
      continue;
    }
    if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK) {
      break;
    }
    gone = true; // closed, or broken
    break;
  }
  if (!m_buffer.isEmpty()) {
    Q_EMIT readyRead();
  }
  if (gone) {
    close();
  }
}

QByteArray UnixStream::readAll() {
  QByteArray out;
  out.swap(m_buffer);
  return out;
}

void UnixStream::write(const QByteArray &data) {
  const char *p = data.constData();
  qsizetype left = data.size();
  int spins = 0;
  while (left > 0 && isConnected()) {
    const int n =
        send(static_cast<SOCKET>(m_socket), p, static_cast<int>(left), 0);
    if (n > 0) {
      p += n;
      left -= n;
      continue;
    }
    if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK && ++spins < 200) {
      QThread::msleep(5);
      continue;
    }
    m_error = socketError(WSAGetLastError());
    return;
  }
}

void UnixStream::close() {
  if (m_notifier) {
    m_notifier->setEnabled(false);
    m_notifier->deleteLater();
    m_notifier = nullptr;
  }
  if (isConnected()) {
    closesocket(static_cast<SOCKET>(m_socket));
    m_socket = static_cast<quintptr>(INVALID_SOCKET);
  }
}

#else

UnixStream::UnixStream(QObject *parent) : QObject(parent) {}

UnixStream::~UnixStream() { close(); }

bool UnixStream::connectTo(const QString &path, int timeoutMs) {
  close();
  m_local = new QLocalSocket(this);
  connect(m_local, &QLocalSocket::readyRead, this, &UnixStream::readyRead);
  m_local->connectToServer(path);
  if (!m_local->waitForConnected(timeoutMs)) {
    m_error = m_local->errorString();
    return false;
  }
  return true;
}

bool UnixStream::isConnected() const {
  return m_local && m_local->state() == QLocalSocket::ConnectedState;
}

QByteArray UnixStream::readAll() {
  return m_local ? m_local->readAll() : QByteArray();
}

void UnixStream::write(const QByteArray &data) {
  if (isConnected()) {
    m_local->write(data);
    m_local->flush();
  }
}

void UnixStream::close() {
  if (m_local) {
    m_local->disconnectFromServer();
    m_local->deleteLater();
    m_local = nullptr;
  }
}

#endif

} // namespace ppucconfig::app
