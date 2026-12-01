#pragma once

// GitHub in memory, for the tests of the team features (as ColorizingDMD tests its client against
// canned answers): the device flow, users by token, repositories, collaborators, and the contents
// API with shas, a write over a file that changed meanwhile refused with 409. Answers come from
// the event loop, later, as the network's do.

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QUrlQuery>

#include <map>
#include <set>

#include "team/GitHub.h"

namespace ppucconfig::test {

class FakeGitHub final : public app::HttpTransport {
public:
    // Tokens and whose they are.
    std::map<QString, QString> users = {{QStringLiteral("alice-token"), QStringLiteral("alice")},
                                        {QStringLiteral("bob-token"), QStringLiteral("bob")}};
    // "owner/name" -> path -> {bytes, sha}.
    std::map<QString, std::map<QString, std::pair<QByteArray, QString>>> repositories;
    std::map<QString, std::set<QString>> collaborators;
    int tokenPolls = 0;

    static QUrl api() { return QUrl(QStringLiteral("https://api.fake.test")); }
    static QUrl web() { return QUrl(QStringLiteral("https://fake.test")); }

    void send(const app::HttpRequest& request, std::function<void(app::HttpReply)> done) override
    {
        app::HttpReply reply = answer(request);
        QTimer::singleShot(0, [reply, done = std::move(done)] { done(reply); });
    }

private:
    static app::HttpReply json(int status, const QJsonValue& value)
    {
        app::HttpReply reply;
        reply.status = status;
        reply.body = value.isArray() ? QJsonDocument(value.toArray()).toJson()
                                     : QJsonDocument(value.toObject()).toJson();
        return reply;
    }

    QString userOf(const app::HttpRequest& request) const
    {
        for (const auto& [name, value] : request.headers) {
            if (name == "Authorization" && value.startsWith("Bearer ")) {
                const auto it = users.find(QString::fromUtf8(value.mid(7)));
                return it == users.end() ? QString() : it->second;
            }
        }
        return {};
    }

    app::HttpReply answer(const app::HttpRequest& request)
    {
        const QString path = QUrl::fromPercentEncoding(request.url.path(QUrl::FullyEncoded)
                                                           .toLatin1());
        const bool isWeb = request.url.host() == web().host();
        if (isWeb && path == QStringLiteral("/login/device/code")) {
            return json(200, QJsonObject{{"device_code", "device"},
                                         {"user_code", "ABCD-1234"},
                                         {"verification_uri", "https://fake.test/login/device"},
                                         {"interval", 0},
                                         {"expires_in", 900}});
        }
        if (isWeb && path == QStringLiteral("/login/oauth/access_token")) {
            // Pending once, as a user takes a moment to enter the code.
            if (tokenPolls++ == 0) {
                return json(200, QJsonObject{{"error", "authorization_pending"}});
            }
            return json(200, QJsonObject{{"access_token", "alice-token"}});
        }
        const QString user = userOf(request);
        if (user.isEmpty()) {
            return json(401, QJsonObject{{"message", "Bad credentials"}});
        }
        if (request.method == "GET" && path == QStringLiteral("/user")) {
            return json(200, QJsonObject{{"login", user}});
        }
        if (request.method == "POST" && path == QStringLiteral("/user/repos")) {
            const QString name =
                QJsonDocument::fromJson(request.body).object().value("name").toString();
            const QString full = user + QLatin1Char('/') + name;
            if (repositories.count(full)) {
                return json(422, QJsonObject{{"message", "name already exists"}});
            }
            repositories[full];
            collaborators[full].insert(user);
            return json(201, QJsonObject{{"full_name", full}});
        }
        const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (parts.size() < 4 || parts[0] != QStringLiteral("repos")) {
            return json(404, QJsonObject{{"message", "Not Found"}});
        }
        const QString repository = parts[1] + QLatin1Char('/') + parts[2];
        if (!repositories.count(repository)) {
            return json(404, QJsonObject{{"message", "Not Found"}});
        }
        if (parts[3] == QStringLiteral("collaborators") && parts.size() == 5 &&
            request.method == "PUT") {
            collaborators[repository].insert(parts[4]);
            return json(201, QJsonObject{});
        }
        if (parts[3] != QStringLiteral("contents") || !collaborators[repository].count(user)) {
            return json(404, QJsonObject{{"message", "Not Found"}});
        }
        const QString file = parts.mid(4).join(QLatin1Char('/'));
        auto& files = repositories[repository];
        if (request.method == "GET") {
            if (const auto it = files.find(file); it != files.end()) {
                return json(200, QJsonObject{{"sha", it->second.second},
                                             {"encoding", "base64"},
                                             {"content",
                                              QString::fromLatin1(it->second.first.toBase64())}});
            }
            QJsonArray listing;
            for (const auto& [name, content] : files) {
                if (name.startsWith(file + QLatin1Char('/'))) {
                    listing.append(QJsonObject{{"type", "file"},
                                               {"name", name.mid(file.size() + 1)},
                                               {"path", name},
                                               {"sha", content.second}});
                }
            }
            if (listing.isEmpty()) {
                return json(404, QJsonObject{{"message", "Not Found"}});
            }
            return json(200, listing);
        }
        if (request.method == "PUT") {
            const QJsonObject body = QJsonDocument::fromJson(request.body).object();
            const QString sha = body.value("sha").toString();
            const auto it = files.find(file);
            if ((it == files.end() && !sha.isEmpty()) ||
                (it != files.end() && it->second.second != sha)) {
                return json(409, QJsonObject{{"message", "does not match"}});
            }
            const QByteArray bytes =
                QByteArray::fromBase64(body.value("content").toString().toLatin1());
            const QString newSha = QString::fromLatin1(
                QCryptographicHash::hash(bytes + QByteArray::number(++m_writes),
                                         QCryptographicHash::Sha1)
                    .toHex());
            files[file] = {bytes, newSha};
            return json(it == files.end() ? 201 : 200,
                        QJsonObject{{"content", QJsonObject{{"sha", newSha}}}});
        }
        return json(405, QJsonObject{{"message", "Method Not Allowed"}});
    }

    int m_writes = 0;
};

} // namespace ppucconfig::test
