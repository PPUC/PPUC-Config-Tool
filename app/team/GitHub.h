#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QNetworkAccessManager;

namespace ppucconfig::app {

// What the team features need of GitHub, after ColorizingDMD's app/team/GitHub: signing in with
// the device flow (a code entered in the browser; the tool never sees the password), the team's
// repository, its partners, and its files (claims.json, packages/). Every call answers through
// its callback; an error is a text for the user, empty on success.

// One HTTP request and its answer: what the GitHub client needs of the network.
struct HttpRequest {
    QByteArray method;
    QUrl url;
    QList<QPair<QByteArray, QByteArray>> headers;
    QByteArray body;
};

struct HttpReply {
    // 0 when no answer came; networkError says why.
    int status = 0;
    QByteArray body;
    QString networkError;
};

class HttpTransport {
public:
    virtual ~HttpTransport() = default;
    // `done` is called once, from the caller's event loop.
    virtual void send(const HttpRequest& request, std::function<void(HttpReply)> done) = 0;
};

// Through Qt's network access (HTTPS with the platform's TLS backend).
class NetworkTransport final : public HttpTransport {
public:
    NetworkTransport();
    ~NetworkTransport() override;
    void send(const HttpRequest& request, std::function<void(HttpReply)> done) override;

private:
    std::unique_ptr<QNetworkAccessManager> m_manager;
};

class GitHubClient {
public:
    // clientId: the GitHub OAuth app the tool signs in through, with the device flow on.
    GitHubClient(HttpTransport& transport, QString clientId);

    [[nodiscard]] const QString& clientId() const { return m_clientId; }
    void setToken(QString token) { m_token = std::move(token); }
    [[nodiscard]] const QString& token() const { return m_token; }
    // The API's address; the tests use another.
    void setApiBase(QUrl api, QUrl web);

    struct DeviceCode {
        QString deviceCode;
        // What the user enters at verificationUri.
        QString userCode;
        QString verificationUri;
        int intervalSeconds = 5;
        int expiresSeconds = 900;
    };
    void requestDeviceCode(std::function<void(std::optional<DeviceCode>, QString error)> done);

    enum class TokenPoll {
        // The code has not been entered yet: ask again after the interval.
        Pending,
        // Asked too often: ask again after five seconds more.
        SlowDown,
        // The token is there (and set).
        Granted,
        Denied,
        Expired,
        Failed,
    };
    void pollAccessToken(const DeviceCode& code,
                         std::function<void(TokenPoll, QString error)> done);

    // The login of the user the token belongs to.
    void currentUser(std::function<void(QString login, QString error)> done);
    // A private repository; owner empty: the user's own, else an organization's. Answers its
    // full name, "owner/name".
    void createRepository(const QString& owner, const QString& name, const QString& description,
                          std::function<void(QString fullName, QString error)> done);
    void inviteCollaborator(const QString& repository, const QString& login,
                            std::function<void(QString error)> done);

    struct File {
        QByteArray bytes;
        // What putFile() needs to replace it.
        QString sha;
    };
    // Nothing (and no error) for a file that does not exist.
    void getFile(const QString& repository, const QString& path,
                 std::function<void(std::optional<File>, QString error)> done);
    // sha: the file's present one, empty for a new file. `conflict`: the file changed meanwhile;
    // read it again and retry.
    void putFile(const QString& repository, const QString& path, const QByteArray& bytes,
                 const QString& message, const QString& sha,
                 std::function<void(QString newSha, QString error, bool conflict)> done);
    // The names of the files of a folder; none (and no error) for a folder that does not exist.
    void listFolder(const QString& repository, const QString& path,
                    std::function<void(std::vector<QString> names, QString error)> done);

private:
    [[nodiscard]] HttpRequest apiRequest(const QByteArray& method, const QString& path) const;

    HttpTransport& m_transport;
    QString m_clientId;
    QString m_token;
    QUrl m_api{QStringLiteral("https://api.github.com")};
    QUrl m_web{QStringLiteral("https://github.com")};
};

// The client ID the tool was built with (PPUC_CONFIG_GITHUB_CLIENT_ID), or the environment's of
// the same name; empty when there is none, and signing in cannot work.
[[nodiscard]] QString gitHubClientId();

} // namespace ppucconfig::app
