#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "edit/History.h"
#include "team/Claims.h"
#include "team/Team.h"

class QAction;
class QMenu;
class QMenuBar;
class QTimer;

namespace ppucconfig::app {

class GitHubClient;
class HttpTransport;
class MainWindow;
class TeamRemote;

// The window's Team menu and what it does, after ColorizingDMD's TeamController: start a team
// project, share my changes, merge the partners', the history, claims and reservations. The
// claims are kept in step in the background every 15 seconds and shortly after an edit; an edit
// of a component a partner claimed is refused. Every step saves the project first, since a merge
// judges saved revisions, and saves it after.
class TeamController : public QObject {
    Q_OBJECT

public:
    explicit TeamController(MainWindow& window);
    ~TeamController() override;

    void createMenu(QMenuBar* menuBar);
    // A game was opened or created: connect to its team, if it has one.
    void gameOpened();
    // Why the edit may not be made (a partner works on what it changes); empty when it may.
    [[nodiscard]] QString refusal(const edit::Command& command) const;
    // An edit was made: claims follow shortly.
    void edited();

    // The steps, as the menu runs them. Without interaction (the tests), nothing is asked: the
    // comment is empty and conflicts are decided by automaticChoice.
    bool startTeamInFolder(const QString& folder, const QString& me, const QStringList& partners);
    // A private repository for the team (owner empty: the signed-in user's own), the partners
    // invited to it.
    bool startTeamOnGitHub(const QString& owner, const QString& name, const QStringList& partners);
    bool shareChanges(const QString& comment);
    int mergeChanges();
    bool syncClaims();
    void reserveCurrent();
    void releaseReservations();
    void setInteractive(bool interactive) { m_interactive = interactive; }

    // GitHub: signed in with a token from the device flow (signIn()), kept in the settings.
    [[nodiscard]] bool signedIn() const { return !m_login.isEmpty(); }
    [[nodiscard]] const QString& login() const { return m_login; }
    // Signs in with a token: asks GitHub whose it is. False with a message when it is no good.
    bool signInWithToken(const QString& token);
    void signOut();
    // For the tests: GitHub reached through another transport and address.
    void useTransport(HttpTransport& transport, QUrl api, QUrl web);
    void setAutomaticChoice(team::MergeChoice choice) { m_automaticChoice = choice; }

    [[nodiscard]] const team::Claims& claims() const { return m_claims; }
    [[nodiscard]] int pendingCount() const { return m_pending; }

private:
    void startTeam();
    void signIn();
    // Runs a remote's call and waits for its answer, the window still responding.
    void await(const std::function<void(std::function<void()> finished)>& call);
    void share();
    void merge();
    void showHistory();
    void workAs();
    void updateMenu();
    void message(const QString& title, const QString& text);
    [[nodiscard]] std::string member() const;
    [[nodiscard]] std::vector<QString> pendingPackages(const std::vector<QString>& names) const;
    void countPending();

    MainWindow& m_window;
    std::unique_ptr<HttpTransport> m_ownTransport;
    std::unique_ptr<GitHubClient> m_client;
    QString m_login;
    // A step is waiting for an answer: the background sync waits for its turn.
    bool m_busy = false;
    std::unique_ptr<TeamRemote> m_remote;
    team::Claims m_claims;
    std::vector<std::string> m_reserved;
    int m_pending = 0;
    bool m_interactive = true;
    team::MergeChoice m_automaticChoice = team::MergeChoice::Mine;

    QMenu* m_menu = nullptr;
    QAction* m_start = nullptr;
    QAction* m_share = nullptr;
    QAction* m_merge = nullptr;
    QAction* m_history = nullptr;
    QAction* m_reserve = nullptr;
    QAction* m_release = nullptr;
    QAction* m_refresh = nullptr;
    QAction* m_workAs = nullptr;
    QAction* m_signIn = nullptr;
    QAction* m_signOut = nullptr;
    QTimer* m_syncTimer = nullptr;
    QTimer* m_soonTimer = nullptr;
};

} // namespace ppucconfig::app
