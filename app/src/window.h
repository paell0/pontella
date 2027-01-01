#pragma once
#include "session.h"
#include "updater.h"
#include <QElapsedTimer>
#include <QWidget>
#include <QHash>
#include <functional>
class Desk;
class Icon;
class Sheet;
class QAction;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QStackedWidget;
class QVBoxLayout;

class Window : public QWidget
{
    Q_OBJECT
public:
    struct StatusRow { QWidget *box; QLabel *text, *detail; QProgressBar *bar; QPushButton *button; };
    Window(Identity *self, Network *net, const Session::Parts &parts, Updater *updater = nullptr);

Q_SIGNALS:
    void languageChosen(); // already saved; whoever owns the window has to build it again

protected:
    void resizeEvent(QResizeEvent *) override;
#ifdef Q_OS_MACOS
    void closeEvent(QCloseEvent *) override;
#endif

private:
    enum Page { Home, Setup, Message, Connected };
    enum class Kind { Code, Request, Calling, Dropped, Failed, Forget };
    void buildMenu();
    void buildHome();
    void buildSetup();
    void buildMessage();
    void buildConnected();
    void applyTheme(bool dark);
    void updateTabOrder();
    void rebuildLists();
    void arrangeComputers();
    void selectComputer(const QString &key);
    void refreshAddresses();
    bool canRepeat(const Peer &peer) const;
    void showHome(const QString &banner = {}, bool isError = false);
    void showWaiting(const QString &title, const QString &text, const QString &system = {});
    void promptCode(const QString &n);
    void promptRequest();
    void onOpened();
    void refreshConnected();
    void refreshUpdate();
    void refreshMenu();
    void refreshFiles();
    void notifyFiles();
    QString fileStatusText() const;
    void onClosed(Link::CloseReason r);
    void openSetup(const QByteArray &fingerprint);
    void refreshDesk();
    Role chosenRole() const;
    Mode chosenMode() const;
    void dialPeer(const QByteArray &fingerprint, Role role, Mode mode = Mode::Extend);
    void pairManual();
    static QString reasonText(Link::CloseReason r, const QString &name);
    QString peerName() const;
    QString peerSystem() const;
    void showMessage(Kind kind, const QString &title, const QString &text, const QString &yes, const QString &no, const QString &system = {}, const QString &code = {});

    struct Card { QWidget *box; QLabel *label, *name, *detail; };
    static Card makeCard(const QString &label, const QString &name, const QString &detail);

    Identity *m_self;
    Network *m_net;
    QStackedWidget *m_pages;
    QList<Sheet *> m_sheets;
    QString m_dialingName, m_errorText;
    Session::Parts m_parts;
    std::unique_ptr<Session> m_session;
    QWidget *m_banner, *m_camBox, *m_pairedBox, *m_nearbyBox, *m_empty;
    QLabel *m_bannerText, *m_pairedCount, *m_nearbyCount;
    QVBoxLayout *m_pairedList, *m_nearbyList;
    QComboBox *m_camCombo;
    QLineEdit *m_addrEdit;
    QPushButton *m_pairBtn, *m_ipBtn, *m_homeAction, *m_changeMode, *m_forgetBtn, *m_askBtn;
    QString m_homeKey;
    QWidget *m_detail, *m_permission;
    QLabel *m_homeName, *m_homeInfo, *m_homeStatus, *m_previous, *m_permissionText, *m_addresses;
    Desk *m_homeDesk;
    Icon *m_homeIcon;
    QHash<QByteArray, int> m_lastDisplays; // observed in outgoing sessions in this window
    QTimer m_addressTimer;
#ifdef Q_OS_MACOS
    struct MacPermissions { bool screen, control; };
    std::function<MacPermissions()> m_queryPermissions;
    void showMacPermissions();
    bool checkMacPermissions(Role role);
    QPushButton *m_permissionsBtn = nullptr, *m_cameraBtn;
    QLabel *m_cameraWarning;
    QWidget *m_remoteDevices;
#endif
    Updater *m_updater;
    QAction *m_checkNow = nullptr, *m_autoCheck = nullptr;
    QMenu *m_languages;
    QTimer m_bannerTimer;
    QByteArray m_selected;
    QLabel *m_setupPeer, *m_lastUsed, *m_explain, *m_sharing;
    QRadioButton *m_dirRadio[2], *m_modeRadio[3];
    Desk *m_desk;
    QPushButton *m_connectBtn;
    Kind m_kind = Kind::Calling;
    Card m_statusCard, m_selfCard, m_peerCard, m_selfBottomCard;
    QWidget *m_whoBox, *m_codeBox;
    Icon *m_arrowIcon, *m_warnIcon;
    QLabel *m_whoName, *m_whoSystem, *m_pairedBadge, *m_kicker, *m_msgTitle, *m_msgText, *m_codeLabel, *m_hintLabel, *m_revokeHint;
    QProgressBar *m_retryBar;
    QTimer m_progressTimer;
    QCheckBox *m_rememberCheck;
    QPushButton *m_yesBtn, *m_noBtn;
    std::function<void()> m_onYes;
    QWidget *m_inUseBox, *m_camRow, *m_micRow, *m_layoutBox, *m_shortcutBox, *m_keysBox, *m_controlBox;
    QLabel *m_activeMode;
    QLabel *m_connectedPeer, *m_stateLabel, *m_camText, *m_micText, *m_camWhich, *m_summaryLabel, *m_controlLabel, *m_switchHint, *m_controlTitle, *m_controlNote;
    QCheckBox *m_mouseCheck, *m_keyboardCheck, *m_clipCheck;
    QLabel *m_clipNote;
    QWidget *m_filesBox;
    StatusRow m_updateRow, m_pendingRow, m_sendingRow, m_recvRow, m_noticeRow;
    // Disabled items stay disabled across unintentional reconnects
    struct { QByteArray peer; bool mouse, keyboard, clip; } m_disabled{};
    Desk *m_activeDesk;
    QPushButton *m_switchBtn, *m_disconnectBtn;
    // On unintentional drop, the caller retries for half a minute
    static constexpr int RetryMs = 30000;
    QByteArray m_lastPeer;
    Role m_lastRole = Role::Use;
    Mode m_lastMode = Mode::Extend;
    QElapsedTimer m_dropClock;
    bool m_wasRemote = false, m_forSession = false; // forSession: the last call wasn't for pairing
    QTimer m_retryTimer, m_acceptDelay;
    friend class Tests;
    friend class MacTests;
};
