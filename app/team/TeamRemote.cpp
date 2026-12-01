#include "TeamRemote.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSaveFile>

#include <algorithm>

#include "GitHub.h"

namespace ppucconfig::app {

namespace {

const QString kClaims = QStringLiteral("claims.json");
const QString kPackages = QStringLiteral("packages");

// A file's version is a hash of its content: a write over a file that changed meanwhile is a
// conflict, whatever its time stamp says on a synced folder.
QString versionOf(const QByteArray& bytes)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex());
}

bool safeName(const QString& name)
{
    return !name.isEmpty() && !name.contains(QLatin1Char('/')) &&
           !name.contains(QLatin1Char('\\')) && !name.startsWith(QLatin1Char('.'));
}

} // namespace

FolderRemote::FolderRemote(QString folder)
    : m_folder(std::move(folder))
{
}

QString FolderRemote::description() const
{
    return QObject::tr("the folder %1").arg(QDir::toNativeSeparators(m_folder));
}

void FolderRemote::readClaims(
    std::function<void(std::optional<QByteArray>, QString, QString)> done)
{
    QFile file(QDir(m_folder).filePath(kClaims));
    if (!file.exists()) {
        done(std::nullopt, QString(), QString());
        return;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        done(std::nullopt, QString(),
             QObject::tr("Cannot read %1: %2").arg(file.fileName(), file.errorString()));
        return;
    }
    const QByteArray bytes = file.readAll();
    done(bytes, versionOf(bytes), QString());
}

void FolderRemote::writeClaims(const QByteArray& text, const QString& version,
                               std::function<void(QString, bool)> done)
{
    const QString path = QDir(m_folder).filePath(kClaims);
    QFile current(path);
    const QString now =
        current.open(QIODevice::ReadOnly) ? versionOf(current.readAll()) : QString();
    current.close();
    if (now != version) {
        done(QString(), true);
        return;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit()) {
        done(QObject::tr("Cannot write %1: %2").arg(path, file.errorString()), false);
        return;
    }
    done(QString(), false);
}

void FolderRemote::listPackages(std::function<void(std::vector<QString>, QString)> done)
{
    QDir dir(QDir(m_folder).filePath(kPackages));
    std::vector<QString> names;
    if (dir.exists()) {
        for (const QString& name :
             dir.entryList({QStringLiteral("*.ppucchanges")}, QDir::Files, QDir::Name)) {
            names.push_back(name);
        }
    }
    done(std::move(names), QString());
}

void FolderRemote::readPackage(const QString& name,
                               std::function<void(std::optional<QByteArray>, QString)> done)
{
    if (!safeName(name)) {
        done(std::nullopt, QObject::tr("%1 is no package name").arg(name));
        return;
    }
    QFile file(QDir(QDir(m_folder).filePath(kPackages)).filePath(name));
    if (!file.open(QIODevice::ReadOnly)) {
        done(std::nullopt, QObject::tr("Cannot read %1: %2").arg(file.fileName(),
                                                                  file.errorString()));
        return;
    }
    done(file.readAll(), QString());
}

void FolderRemote::writePackage(const QString& name, const QByteArray& bytes,
                                std::function<void(QString)> done)
{
    if (!safeName(name)) {
        done(QObject::tr("%1 is no package name").arg(name));
        return;
    }
    QDir dir(m_folder);
    if (!dir.mkpath(kPackages)) {
        done(QObject::tr("Cannot create %1").arg(dir.filePath(kPackages)));
        return;
    }
    QSaveFile file(QDir(dir.filePath(kPackages)).filePath(name));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
        !file.commit()) {
        done(QObject::tr("Cannot write %1: %2").arg(file.fileName(), file.errorString()));
        return;
    }
    done(QString());
}

GitHubRemote::GitHubRemote(GitHubClient& client, QString repository)
    : m_client(client),
      m_repository(std::move(repository))
{
}

QString GitHubRemote::description() const
{
    return QObject::tr("the GitHub repository %1").arg(m_repository);
}

void GitHubRemote::readClaims(
    std::function<void(std::optional<QByteArray>, QString, QString)> done)
{
    m_client.getFile(m_repository, kClaims,
                     [done = std::move(done)](std::optional<GitHubClient::File> file,
                                              QString error) {
                         if (!file) {
                             done(std::nullopt, QString(), error);
                             return;
                         }
                         done(file->bytes, file->sha, QString());
                     });
}

void GitHubRemote::writeClaims(const QByteArray& text, const QString& version,
                               std::function<void(QString, bool)> done)
{
    m_client.putFile(m_repository, kClaims, text, QStringLiteral("Claims"), version,
                     [done = std::move(done)](QString, QString error, bool conflict) {
                         done(conflict ? QString() : error, conflict);
                     });
}

void GitHubRemote::listPackages(std::function<void(std::vector<QString>, QString)> done)
{
    m_client.listFolder(m_repository, kPackages, std::move(done));
}

void GitHubRemote::readPackage(const QString& name,
                               std::function<void(std::optional<QByteArray>, QString)> done)
{
    m_client.getFile(m_repository, kPackages + QLatin1Char('/') + name,
                     [done = std::move(done)](std::optional<GitHubClient::File> file,
                                              QString error) {
                         if (!file) {
                             done(std::nullopt, error.isEmpty()
                                                    ? QObject::tr("The package is gone.")
                                                    : error);
                             return;
                         }
                         done(file->bytes, QString());
                     });
}

void GitHubRemote::writePackage(const QString& name, const QByteArray& bytes,
                                std::function<void(QString)> done)
{
    m_client.putFile(m_repository, kPackages + QLatin1Char('/') + name, bytes,
                     QStringLiteral("Changes %1").arg(name), QString(),
                     [done = std::move(done)](QString, QString error, bool) { done(error); });
}

std::unique_ptr<TeamRemote> remoteFor(const QString& remote, GitHubClient* client)
{
    if (remote.startsWith(QLatin1String("folder:"))) {
        return std::make_unique<FolderRemote>(remote.mid(7));
    }
    if (remote.startsWith(QLatin1String("github:")) && client) {
        return std::make_unique<GitHubRemote>(*client, remote.mid(7));
    }
    return nullptr;
}

} // namespace ppucconfig::app
