#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

class QLocalSocket;
class QSocketNotifier;

namespace ppucconfig::app {

// A stream to a Unix domain socket by its path: the board simulator's state API
// (io-boards docs/SIMULATOR.md). QLocalSocket is one on macOS and Linux; on
// Windows it is a named pipe, while ppuc-io-sim listens on an AF_UNIX socket
// there too (Windows 10 1803 and later), so Windows gets Winsock with a
// QSocketNotifier instead.
class UnixStream : public QObject {
  Q_OBJECT

public:
  explicit UnixStream(QObject *parent = nullptr);
  ~UnixStream() override;

  // Connects, waiting up to `timeoutMs`. False with the reason in
  // errorString().
  bool connectTo(const QString &path, int timeoutMs);
  [[nodiscard]] bool isConnected() const;
  [[nodiscard]] QString errorString() const { return m_error; }
  // What has arrived since the last call.
  QByteArray readAll();
  // All of it, waiting briefly when the socket is full.
  void write(const QByteArray &data);
  void close();

Q_SIGNALS:
  void readyRead();

private:
#ifdef Q_OS_WIN
  void readAvailable();

  quintptr m_socket;
  QSocketNotifier *m_notifier = nullptr;
  QByteArray m_buffer;
#else
  QLocalSocket *m_local = nullptr;
#endif
  QString m_error;
};

} // namespace ppucconfig::app
