#include "TeamController.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QEventLoop>
#include <QGuiApplication>
#include <QRadioButton>
#include <QRegularExpression>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

#include <chrono>
#include <set>

#include "../ComponentEditor.h"
#include "../MainWindow.h"
#include "GitHub.h"
#include "TeamDialogs.h"
#include "TeamRemote.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"

namespace ppucconfig::app {

using model::Component;

namespace {

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

// The package ID at the end of "<created>-<author>-<id>.ppucchanges".
std::string packageIdOf(const QString& name)
{
    const QString stem = name.left(name.size() - QString::fromLatin1(team::kChangePackageExtension)
                                                     .size());
    return toUtf8(stem.right(36));
}

// A package's bytes as a package: through a file, as the core reads packages.
std::optional<team::ChangePackage> packageOf(const QByteArray& bytes, std::string* error)
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("package.ppucchanges"));
    QFile file(path);
    if (!dir.isValid() || !file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) {
        *error = "cannot write a temporary file";
        return std::nullopt;
    }
    file.close();
    return team::readChangePackage(io::pathFromUtf8(toUtf8(path)), error);
}

} // namespace

namespace {

const QString kTokenKey = QStringLiteral("github/token");
const QString kLoginKey = QStringLiteral("github/login");

} // namespace

TeamController::TeamController(MainWindow& window)
    : QObject(&window),
      m_window(window)
{
    m_ownTransport = std::make_unique<NetworkTransport>();
    m_client = std::make_unique<GitHubClient>(*m_ownTransport, gitHubClientId());
    // Signed in in an earlier session: the token is in the settings, as in ColorizingDMD.
    QSettings settings;
    m_client->setToken(settings.value(kTokenKey).toString());
    m_login = m_client->token().isEmpty() ? QString() : settings.value(kLoginKey).toString();
    m_syncTimer = new QTimer(this);
    m_syncTimer->setInterval(15000);
    // In the background, not while a step waits for an answer.
    connect(m_syncTimer, &QTimer::timeout, this, [this] {
        if (!m_busy) {
            syncClaims();
        }
    });
    m_soonTimer = new QTimer(this);
    m_soonTimer->setSingleShot(true);
    m_soonTimer->setInterval(2000);
    connect(m_soonTimer, &QTimer::timeout, this, [this] {
        if (m_busy) {
            m_soonTimer->start();
        } else {
            syncClaims();
        }
    });
}

TeamController::~TeamController() = default;

void TeamController::useTransport(HttpTransport& transport, QUrl api, QUrl web)
{
    m_client = std::make_unique<GitHubClient>(transport, QStringLiteral("test-client"));
    m_client->setApiBase(std::move(api), std::move(web));
    m_login.clear();
}

void TeamController::await(const std::function<void(std::function<void()> finished)>& call)
{
    bool done = false;
    QEventLoop loop;
    const bool wasBusy = m_busy;
    m_busy = true;
    call([&] {
        done = true;
        loop.quit();
    });
    if (!done) {
        loop.exec();
    }
    m_busy = wasBusy;
}

bool TeamController::signInWithToken(const QString& token)
{
    m_client->setToken(token);
    QString login;
    QString failure;
    await([&](std::function<void()> finished) {
        m_client->currentUser([&, finished](QString user, QString error) {
            login = std::move(user);
            failure = std::move(error);
            finished();
        });
    });
    if (login.isEmpty()) {
        m_client->setToken(QString());
        message(tr("Sign In To GitHub"), failure);
        return false;
    }
    m_login = login;
    QSettings settings;
    settings.setValue(kTokenKey, token);
    settings.setValue(kLoginKey, login);
    gameOpened();
    return true;
}

void TeamController::signOut()
{
    m_client->setToken(QString());
    m_login.clear();
    QSettings settings;
    settings.remove(kTokenKey);
    settings.remove(kLoginKey);
    gameOpened();
}

void TeamController::signIn()
{
    if (m_client->clientId().isEmpty()) {
        message(tr("Sign In To GitHub"),
                tr("This build of the config tool has no GitHub app to sign in through. Set "
                   "PPUC_CONFIG_GITHUB_CLIENT_ID when building it, or in the environment."));
        return;
    }
    std::optional<GitHubClient::DeviceCode> code;
    QString failure;
    await([&](std::function<void()> finished) {
        m_client->requestDeviceCode([&, finished](std::optional<GitHubClient::DeviceCode> answer,
                                                  QString error) {
            code = std::move(answer);
            failure = std::move(error);
            finished();
        });
    });
    if (!code) {
        message(tr("Sign In To GitHub"), failure);
        return;
    }
    QGuiApplication::clipboard()->setText(code->userCode);
    QDesktopServices::openUrl(QUrl(code->verificationUri));

    // Waits for the code to be entered in the browser, asking GitHub at its interval.
    QDialog dialog(&m_window);
    dialog.setWindowTitle(tr("Sign In To GitHub"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* text = new QLabel(
        tr("Enter this code on GitHub's page, which opened in your browser (the code is on the "
           "clipboard too), and allow the PPUC Config Tool access:<br><br><b>%1</b><br><br>%2")
            .arg(code->userCode.toHtmlEscaped(), code->verificationUri.toHtmlEscaped()),
        &dialog);
    text->setTextInteractionFlags(Qt::TextBrowserInteraction);
    text->setOpenExternalLinks(true);
    layout->addWidget(text);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    QTimer poll;
    int interval = code->intervalSeconds;
    poll.setSingleShot(true);
    QString token;
    connect(&poll, &QTimer::timeout, &dialog, [&] {
        m_client->pollAccessToken(*code, [&](GitHubClient::TokenPoll state, QString error) {
            switch (state) {
            case GitHubClient::TokenPoll::Granted:
                token = m_client->token();
                dialog.accept();
                return;
            case GitHubClient::TokenPoll::SlowDown:
                interval += 5;
                [[fallthrough]];
            case GitHubClient::TokenPoll::Pending:
                poll.start(interval * 1000);
                return;
            case GitHubClient::TokenPoll::Denied:
                failure = tr("Access was denied on GitHub.");
                break;
            case GitHubClient::TokenPoll::Expired:
                failure = tr("The code expired. Sign in again.");
                break;
            case GitHubClient::TokenPoll::Failed:
                failure = error;
                break;
            }
            dialog.reject();
        });
    });
    poll.start(interval * 1000);
    if (dialog.exec() == QDialog::Accepted && !token.isEmpty()) {
        signInWithToken(token);
    } else if (!failure.isEmpty()) {
        message(tr("Sign In To GitHub"), failure);
    }
}

void TeamController::createMenu(QMenuBar* menuBar)
{
    m_menu = menuBar->addMenu(tr("&Team"));
    m_signIn = m_menu->addAction(tr("Sign In To GitHub..."), this, &TeamController::signIn);
    m_signOut = m_menu->addAction(tr("Sign Out"), this, &TeamController::signOut);
    m_menu->addSeparator();
    m_start = m_menu->addAction(tr("Start Team Project..."), this, &TeamController::startTeam);
    m_menu->addSeparator();
    m_share = m_menu->addAction(tr("Share My Changes..."), this, &TeamController::share);
    m_merge = m_menu->addAction(tr("Merge Changes..."), this, &TeamController::merge);
    m_history = m_menu->addAction(tr("History..."), this, &TeamController::showHistory);
    m_menu->addSeparator();
    m_reserve = m_menu->addAction(tr("Reserve Selected"), this, &TeamController::reserveCurrent);
    m_release = m_menu->addAction(tr("Release My Reservations"), this,
                                  &TeamController::releaseReservations);
    m_refresh = m_menu->addAction(tr("Refresh Claims"), this, [this] {
        if (syncClaims()) {
            m_window.statusBar()->showMessage(tr("Claims are up to date."), 3000);
        }
    });
    m_menu->addSeparator();
    m_workAs = m_menu->addAction(tr("Work As..."), this, &TeamController::workAs);
    updateMenu();
}

std::string TeamController::member() const
{
    const model::Game* game = m_window.game();
    return game && game->team() ? game->team()->member : std::string();
}

void TeamController::updateMenu()
{
    if (!m_menu) {
        return;
    }
    const model::Game* game = m_window.game();
    const bool team = game && game->team();
    m_start->setEnabled(game && !team);
    for (QAction* action : {m_share, m_merge, m_history, m_reserve, m_release, m_refresh,
                            m_workAs}) {
        action->setEnabled(team && m_remote);
    }
    m_workAs->setEnabled(team);
    m_history->setEnabled(team);
    m_signIn->setText(signedIn() ? tr("Signed In As %1").arg(m_login)
                                 : tr("Sign In To GitHub..."));
    m_signIn->setEnabled(!signedIn());
    m_signOut->setEnabled(signedIn());
    m_merge->setText(m_pending > 0 ? tr("Merge Changes (%1)...").arg(m_pending)
                                   : tr("Merge Changes..."));
}

void TeamController::message(const QString& title, const QString& text)
{
    if (m_interactive) {
        QMessageBox::information(&m_window, title, text);
    } else {
        m_window.statusBar()->showMessage(text);
    }
}

void TeamController::gameOpened()
{
    m_remote.reset();
    m_claims = {};
    m_reserved.clear();
    m_pending = 0;
    m_syncTimer->stop();
    model::Game* game = m_window.mutableGame();
    if (game && game->team()) {
        const QString remote = fromUtf8(game->team()->remote);
        const bool gitHub = remote.startsWith(QLatin1String("github:"));
        if (gitHub && !signedIn()) {
            m_window.statusBar()->showMessage(
                tr("Sign in to GitHub (Team menu) to share and merge in this team project."));
        } else {
            m_remote = remoteFor(remote, m_client.get());
        }
        if (!m_remote && !gitHub) {
            m_window.statusBar()->showMessage(
                tr("This team project's remote (%1) cannot be reached by this build.")
                    .arg(remote));
        }
        if (m_remote && gitHub && toUtf8(m_login) != game->team()->member) {
            // On GitHub a member is who is signed in: the copy becomes theirs.
            if (std::find(game->team()->members.begin(), game->team()->members.end(),
                          toUtf8(m_login)) != game->team()->members.end()) {
                team::joinTeam(*game, toUtf8(m_login));
                m_window.saveProject();
            } else {
                m_window.statusBar()->showMessage(
                    tr("%1 is not a member of this team project.").arg(m_login));
                m_remote.reset();
            }
        } else if (m_remote && !gitHub) {
            // Opened as somebody else's copy: say who this copy is.
            const QString me = QSettings().value(QStringLiteral("team/name")).toString();
            if (m_interactive && !me.isEmpty() && toUtf8(me) != game->team()->member) {
                workAs();
            }
        }
        if (m_remote) {
            syncClaims();
            m_syncTimer->start();
        }
    }
    updateMenu();
}

void TeamController::workAs()
{
    model::Game* game = m_window.mutableGame();
    if (!game || !game->team()) {
        return;
    }
    QStringList members;
    for (const std::string& name : game->team()->members) {
        members << fromUtf8(name);
    }
    bool ok = false;
    const QString chosen = QInputDialog::getItem(
        &m_window, tr("Work As"),
        tr("This copy of the team project is %1's. Work in it as:")
            .arg(fromUtf8(game->team()->member)),
        members, std::max<qsizetype>(0, members.indexOf(fromUtf8(game->team()->member))), false,
        &ok);
    if (!ok || toUtf8(chosen) == game->team()->member) {
        return;
    }
    team::joinTeam(*game, toUtf8(chosen));
    QSettings().setValue(QStringLiteral("team/name"), chosen);
    m_window.saveProject();
    syncClaims();
}

void TeamController::startTeam()
{
    model::Game* game = m_window.mutableGame();
    if (!game) {
        return;
    }
    QDialog dialog(&m_window);
    dialog.setWindowTitle(tr("Start Team Project"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* intro = new QLabel(
        tr("The team shares its changes and claims through a private GitHub repository, or "
           "through a folder all of you can reach (a network drive, a synced cloud folder). The "
           "project itself goes to the partners once: give them the saved project file after "
           "this."),
        &dialog);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto* viaGitHub = new QRadioButton(
        signedIn() ? tr("A GitHub repository, as %1").arg(m_login)
                   : tr("A GitHub repository (sign in first, Team menu)"),
        &dialog);
    auto* viaFolder = new QRadioButton(tr("A shared folder"), &dialog);
    viaGitHub->setEnabled(signedIn());
    (signedIn() ? viaGitHub : viaFolder)->setChecked(true);
    layout->addWidget(viaGitHub);
    layout->addWidget(viaFolder);
    layout->addWidget(new QLabel(tr("GitHub organization (empty: your own account):"), &dialog));
    auto* owner = new QLineEdit(&dialog);
    layout->addWidget(owner);
    layout->addWidget(new QLabel(tr("Repository:"), &dialog));
    auto* repository = new QLineEdit(
        QStringLiteral("%1-ppuc-team").arg(fromUtf8(game->title()).toLower().replace(
            QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"))),
        &dialog);
    layout->addWidget(repository);
    layout->addWidget(new QLabel(tr("Your name in the team (on a shared folder):"), &dialog));
    auto* name = new QLineEdit(QSettings().value(QStringLiteral("team/name"),
                                                 qEnvironmentVariable("USER")).toString(),
                               &dialog);
    layout->addWidget(name);
    layout->addWidget(
        new QLabel(tr("Partners, separated by commas (their GitHub logins on GitHub):"), &dialog));
    auto* partners = new QLineEdit(&dialog);
    layout->addWidget(partners);
    auto updateFields = [=] {
        owner->setEnabled(viaGitHub->isChecked());
        repository->setEnabled(viaGitHub->isChecked());
        name->setEnabled(viaFolder->isChecked());
    };
    connect(viaGitHub, &QRadioButton::toggled, &dialog, updateFields);
    updateFields();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QStringList others;
    for (const QString& partner : partners->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        others << partner.trimmed();
    }
    bool started = false;
    if (viaGitHub->isChecked()) {
        started = startTeamOnGitHub(owner->text().trimmed(), repository->text().trimmed(), others);
    } else {
        if (name->text().trimmed().isEmpty()) {
            return;
        }
        const QString folder =
            QFileDialog::getExistingDirectory(&m_window, tr("The Team's Shared Folder"));
        if (folder.isEmpty()) {
            return;
        }
        started = startTeamInFolder(folder, name->text().trimmed(), others);
    }
    if (started) {
        message(tr("Team Project"),
                tr("This is a team project now. Give your partners the project file once; they "
                   "open it and work in it as themselves."));
    }
}

bool TeamController::startTeamOnGitHub(const QString& owner, const QString& name,
                                       const QStringList& partners)
{
    model::Game* game = m_window.mutableGame();
    if (!game || game->team() || !signedIn() || name.isEmpty() || !m_window.saveProject()) {
        return false;
    }
    QString repository;
    QString failure;
    await([&](std::function<void()> finished) {
        m_client->createRepository(
            owner, name, tr("PPUC team project %1").arg(fromUtf8(game->title())),
            [&, finished](QString fullName, QString error) {
                repository = std::move(fullName);
                failure = std::move(error);
                finished();
            });
    });
    if (repository.isEmpty()) {
        message(tr("Start Team Project"), failure);
        return false;
    }
    std::vector<std::string> members = {toUtf8(m_login)};
    QStringList notInvited;
    for (const QString& partner : partners) {
        if (partner.isEmpty() || partner == m_login) {
            continue;
        }
        members.push_back(toUtf8(partner));
        await([&](std::function<void()> finished) {
            m_client->inviteCollaborator(repository, partner,
                                         [&, finished, partner](QString error) {
                                             if (!error.isEmpty()) {
                                                 notInvited << QStringLiteral("%1 (%2)").arg(
                                                     partner, error);
                                             }
                                             finished();
                                         });
        });
    }
    game->team() = team::startTeam(*game, "github:" + toUtf8(repository), toUtf8(m_login),
                                   members, toUtf8(m_login));
    if (!m_window.saveProject()) {
        game->team().reset();
        return false;
    }
    gameOpened();
    if (!notInvited.isEmpty()) {
        message(tr("Start Team Project"),
                tr("These partners could not be invited to %1; invite them on GitHub: %2")
                    .arg(repository, notInvited.join(QStringLiteral(", "))));
    }
    return true;
}

bool TeamController::startTeamInFolder(const QString& folder, const QString& me,
                                       const QStringList& partners)
{
    model::Game* game = m_window.mutableGame();
    if (!game || game->team() || !m_window.saveProject()) {
        return false;
    }
    std::vector<std::string> members = {toUtf8(me)};
    for (const QString& partner : partners) {
        if (!partner.isEmpty() && partner != me) {
            members.push_back(toUtf8(partner));
        }
    }
    game->team() = team::startTeam(*game, "folder:" + toUtf8(QDir(folder).absolutePath()),
                                   toUtf8(me), members, toUtf8(me));
    QSettings().setValue(QStringLiteral("team/name"), me);
    if (!m_window.saveProject()) {
        game->team().reset();
        return false;
    }
    gameOpened();
    return true;
}

void TeamController::share()
{
    const model::Game* game = m_window.game();
    if (!game || !game->team() || !m_window.saveProject()) {
        return;
    }
    if (team::changesSinceCommon(*game).empty()) {
        message(tr("Share My Changes"), tr("You have changed nothing since the last merge."));
        return;
    }
    bool ok = false;
    const QString comment = QInputDialog::getMultiLineText(
        &m_window, tr("Share My Changes"),
        tr("A short note for your partners: what you changed, what is still open."), QString(),
        &ok);
    if (ok) {
        shareChanges(comment);
    }
}

bool TeamController::shareChanges(const QString& comment)
{
    model::Game* game = m_window.mutableGame();
    if (!game || !game->team() || !m_remote || !m_window.saveProject()) {
        return false;
    }
    team::ChangePackage package;
    try {
        package = team::makeChangePackage(*game, member(), nowMs(), toUtf8(comment));
    } catch (const std::exception& error) {
        message(tr("Share My Changes"), fromUtf8(error.what()));
        return false;
    }
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("package.ppucchanges"));
    std::string error;
    if (!team::writeChangePackage(io::pathFromUtf8(toUtf8(path)), package, PPUC_CONFIG_VERSION,
                                  &error)) {
        message(tr("Share My Changes"), fromUtf8(error));
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        message(tr("Share My Changes"), file.errorString());
        return false;
    }
    bool shared = false;
    QString failure;
    const QByteArray bytes = file.readAll();
    await([&](std::function<void()> finished) {
        m_remote->writePackage(fromUtf8(team::packageFileName(package)), bytes,
                               [&, finished](const QString& error) {
                                   failure = error;
                                   finished();
                               });
    });
    if (!failure.isEmpty()) {
        message(tr("Share My Changes"), failure);
        return false;
    }
    team::recordShared(*game, package);
    shared = m_window.saveProject();
    if (shared) {
        syncClaims();
        m_window.statusBar()->showMessage(
            tr("Shared %n change(s) through %1.", nullptr,
               static_cast<int>(package.components.size() + package.deleted.size()))
                .arg(m_remote->description()),
            5000);
    }
    return shared;
}

std::vector<QString> TeamController::pendingPackages(const std::vector<QString>& names) const
{
    std::vector<QString> pending;
    const model::Game* game = m_window.game();
    if (!game || !game->team()) {
        return pending;
    }
    const model::TeamState& state = *game->team();
    for (const QString& name : names) {
        const std::string id = packageIdOf(name);
        const bool merged = std::find(state.mergedPackages.begin(), state.mergedPackages.end(),
                                      id) != state.mergedPackages.end();
        const bool mine = std::any_of(state.sent.begin(), state.sent.end(),
                                      [&](const model::SentPackage& sent) { return sent.id == id; }) ||
                          name.contains(QStringLiteral("-%1-").arg(fromUtf8(state.member)));
        bool shared = false;
        for (const model::TeamHistoryEntry& entry : state.history) {
            shared = shared || entry.packageId == id;
        }
        if (!merged && !mine && !shared) {
            pending.push_back(name);
        }
    }
    return pending;
}

void TeamController::countPending()
{
    if (!m_remote) {
        return;
    }
    m_remote->listPackages([this](std::vector<QString> names, const QString& error) {
        if (error.isEmpty()) {
            m_pending = static_cast<int>(pendingPackages(names).size());
            updateMenu();
        }
    });
}

void TeamController::merge()
{
    const int merged = mergeChanges();
    if (merged == 0 && m_interactive) {
        QMessageBox::information(&m_window, tr("Merge Changes"),
                                 tr("There are no changes of your partners to merge."));
    }
}

int TeamController::mergeChanges()
{
    if (!m_remote || !m_window.game() || !m_window.game()->team() || !m_window.saveProject()) {
        return 0;
    }
    std::vector<QString> names;
    QString failure;
    await([&](std::function<void()> finished) {
        m_remote->listPackages([&, finished](std::vector<QString> list, const QString& error) {
            names = std::move(list);
            failure = error;
            finished();
        });
    });
    if (!failure.isEmpty()) {
        message(tr("Merge Changes"), failure);
        return 0;
    }
    int merged = 0;
    // In the order they were shared: their names begin with the time.
    for (const QString& name : pendingPackages(names)) {
        std::optional<QByteArray> bytes;
        await([&](std::function<void()> finished) {
            m_remote->readPackage(name, [&, finished](std::optional<QByteArray> read,
                                                      const QString& error) {
                bytes = std::move(read);
                failure = error;
                finished();
            });
        });
        if (!bytes) {
            message(tr("Merge Changes"), failure);
            break;
        }
        std::string error;
        std::optional<team::ChangePackage> package = packageOf(*bytes, &error);
        if (!package) {
            message(tr("Merge Changes"), tr("%1: %2").arg(name, fromUtf8(error)));
            break;
        }
        model::Game* game = m_window.mutableGame();
        const team::MergePlan plan = team::planMerge(*game, *package);
        if (!plan.problem.empty()) {
            continue;
        }
        team::MergeChoices choices;
        if (m_interactive) {
            MergeDialog dialog(*game, *package, plan, &m_window);
            if (dialog.exec() != QDialog::Accepted) {
                break;
            }
            choices = dialog.choices();
        } else {
            for (const team::MergeItem& item : plan.items) {
                choices[item.id] = m_automaticChoice;
            }
        }
        team::mergeChangePackage(*game, *package, choices);
        if (!m_window.saveProject()) {
            break;
        }
        m_window.reloadAfterMerge();
        ++merged;
    }
    countPending();
    syncClaims();
    if (merged > 0) {
        m_window.statusBar()->showMessage(tr("Merged %n package(s) of your partners.", nullptr,
                                             merged),
                                          5000);
    }
    return merged;
}

void TeamController::showHistory()
{
    const model::Game* game = m_window.game();
    if (!game || !game->team()) {
        return;
    }
    QDialog dialog(&m_window);
    dialog.setWindowTitle(tr("Team History"));
    dialog.resize(700, 500);
    auto* layout = new QVBoxLayout(&dialog);
    auto* text = new QTextBrowser(&dialog);
    text->setPlainText(teamHistoryText(*game));
    layout->addWidget(text);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void TeamController::reserveCurrent()
{
    const model::Game* game = m_window.game();
    const std::string id = m_window.currentComponentId();
    if (!game || id.empty()) {
        return;
    }
    for (const std::string& reserved : team::withDescendants(*game, id)) {
        if (std::find(m_reserved.begin(), m_reserved.end(), reserved) == m_reserved.end()) {
            m_reserved.push_back(reserved);
        }
    }
    syncClaims();
}

void TeamController::releaseReservations()
{
    m_reserved.clear();
    syncClaims();
}

void TeamController::edited()
{
    if (m_remote) {
        m_soonTimer->start();
    }
}

bool TeamController::syncClaims()
{
    const model::Game* game = m_window.game();
    if (!m_remote || !game || !game->team()) {
        return false;
    }
    // What this copy changed: since the common state (saved), and what is not saved yet.
    const team::ChangeSet changes = team::changesSinceCommon(*game);
    std::vector<std::string> unsaved;
    auto unsavedIn = [&](const Component& component) {
        if (component.change.revision.empty() ||
            model::contentHash(component) != component.change.hash) {
            unsaved.push_back(component.id);
        }
    };
    unsavedIn(game->game());
    for (const Component& component : game->components()) {
        unsavedIn(component);
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        std::optional<QByteArray> text;
        QString version;
        QString failure;
        await([&](std::function<void()> finished) {
            m_remote->readClaims([&, finished](std::optional<QByteArray> read,
                                               QString readVersion, QString error) {
                text = std::move(read);
                version = std::move(readVersion);
                failure = std::move(error);
                finished();
            });
        });
        if (!failure.isEmpty()) {
            m_window.statusBar()->showMessage(failure, 5000);
            return false;
        }
        std::string error;
        std::optional<team::Claims> current =
            team::parseClaims(text ? toUtf8(QString::fromUtf8(*text)) : std::string(), &error);
        if (!current) {
            m_window.statusBar()->showMessage(fromUtf8(error), 5000);
            return false;
        }
        const team::Claims mine =
            team::withMyClaims(*current, member(), changes, unsaved, m_reserved, nowMs());
        if (mine == *current) {
            m_claims = mine;
            countPending();
            return true;
        }
        bool conflict = false;
        await([&](std::function<void()> finished) {
            m_remote->writeClaims(QByteArray::fromStdString(team::writeClaims(mine)), version,
                                  [&, finished](const QString& writeError, bool changed) {
                                      failure = writeError;
                                      conflict = changed;
                                      finished();
                                  });
        });
        if (!failure.isEmpty()) {
            m_window.statusBar()->showMessage(failure, 5000);
            return false;
        }
        if (!conflict) {
            m_claims = mine;
            countPending();
            return true;
        }
        // Somebody else wrote meanwhile: read their claims and add mine again.
    }
    return false;
}

QString TeamController::refusal(const edit::Command& command) const
{
    const model::Game* game = m_window.game();
    if (!game || !game->team()) {
        return {};
    }
    for (const edit::Change& change : command.changes) {
        if (change.type == edit::Change::Type::Insert) {
            continue;
        }
        const std::string& id = change.before.id;
        const auto common = game->team()->common.find(id);
        const team::Claim* claim = team::blockingClaim(
            m_claims, id, member(), common == game->team()->common.end() ? std::string()
                                                                          : common->second);
        if (!claim) {
            continue;
        }
        const QString what = change.before.kind == model::ComponentKind::Game
                                 ? tr("the game's settings")
                                 : ComponentEditor::componentLabel(change.before);
        return tr("%1 works on %2 since %3. Merge their changes first, or ask them.")
            .arg(fromUtf8(claim->login), what,
                 QDateTime::fromMSecsSinceEpoch(claim->sinceMs).toString(
                     QStringLiteral("yyyy-MM-dd HH:mm")));
    }
    return {};
}

} // namespace ppucconfig::app
