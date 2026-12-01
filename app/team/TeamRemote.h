#pragma once

#include <QByteArray>
#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace ppucconfig::app {

class GitHubClient;

// Where a team's claims and change packages are: claims.json and the folder packages/, as in
// ColorizingDMD. A shared folder (FolderRemote): a NAS, a synced cloud folder, a stick passed
// around. Or a GitHub repository (GitHubRemote). Every call answers through its callback; an error is
// a text for the user, empty on success. A folder answers at once; a network remote later.
class TeamRemote {
public:
    virtual ~TeamRemote() = default;

    // The claims file and its version (what writeClaims() must replace); nothing for none.
    virtual void readClaims(
        std::function<void(std::optional<QByteArray>, QString version, QString error)> done) = 0;
    // `conflict`: the file changed since `version` was read; read it again and retry.
    virtual void writeClaims(const QByteArray& text, const QString& version,
                             std::function<void(QString error, bool conflict)> done) = 0;
    virtual void listPackages(std::function<void(std::vector<QString> names, QString error)>
                                  done) = 0;
    virtual void readPackage(const QString& name,
                             std::function<void(std::optional<QByteArray>, QString error)>
                                 done) = 0;
    virtual void writePackage(const QString& name, const QByteArray& bytes,
                              std::function<void(QString error)> done) = 0;
    // For the user: "the folder /Volumes/NAS/trinity-team".
    [[nodiscard]] virtual QString description() const = 0;
};

// A folder as the remote: claims.json and packages/ in it.
class FolderRemote final : public TeamRemote {
public:
    explicit FolderRemote(QString folder);

    void readClaims(std::function<void(std::optional<QByteArray>, QString, QString)> done)
        override;
    void writeClaims(const QByteArray& text, const QString& version,
                     std::function<void(QString, bool)> done) override;
    void listPackages(std::function<void(std::vector<QString>, QString)> done) override;
    void readPackage(const QString& name,
                     std::function<void(std::optional<QByteArray>, QString)> done) override;
    void writePackage(const QString& name, const QByteArray& bytes,
                      std::function<void(QString)> done) override;
    [[nodiscard]] QString description() const override;

private:
    QString m_folder;
};

// A GitHub repository as the remote, through the signed-in client.
class GitHubRemote final : public TeamRemote {
public:
    GitHubRemote(GitHubClient& client, QString repository);

    void readClaims(std::function<void(std::optional<QByteArray>, QString, QString)> done)
        override;
    void writeClaims(const QByteArray& text, const QString& version,
                     std::function<void(QString, bool)> done) override;
    void listPackages(std::function<void(std::vector<QString>, QString)> done) override;
    void readPackage(const QString& name,
                     std::function<void(std::optional<QByteArray>, QString)> done) override;
    void writePackage(const QString& name, const QByteArray& bytes,
                      std::function<void(QString)> done) override;
    [[nodiscard]] QString description() const override;

private:
    GitHubClient& m_client;
    QString m_repository;
};

// The remote a team state names: "folder:<path>", or "github:<owner>/<name>" through the client.
// Nothing for one this build cannot reach.
[[nodiscard]] std::unique_ptr<TeamRemote> remoteFor(const QString& remote, GitHubClient* client);

} // namespace ppucconfig::app
