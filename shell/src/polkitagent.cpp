// glass-polkit-agent: Vision OS administrator authentication.
//
// Dec 23 2026 (Pratik: "I tried to turn on the fre settings and
// the shell crashed"): the KDE polkit agent's Kirigami dialog
// took minutes to paint on the VM (QML load 46 s after the
// click in the sweep journal, dialog never visible in shots
// over ~6 min) while Settings sat input-dead behind the
// pending pkexec -- from the user's seat the shell had
// crashed. This agent is plain Qt Widgets: no QML, no
// Kirigami, the dialog paints on the first frame, stays on
// top, takes focus, and Esc/Cancel always answers the prompt
// so the waiting toggle reverts honestly. One prompt at a
// time; further requests queue here instead of stacking
// surprise dialogs. If registration fails (another agent
// already owns the session, or polkit is absent) it execs
// the KDE agent as fallback rather than leaving the session
// with no agent at all. The password is only ever handed to
// the polkit helper via Session::setResponse; never logged,
// never stored.
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QTimer>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QIcon>
#include <QPainter>
#include <QPaintEvent>
#include <PolkitQt1/Agent/Listener>
#include <PolkitQt1/Agent/Session>
#include <PolkitQt1/Identity>
#include <PolkitQt1/Subject>
#include <pwd.h>
#include <unistd.h>
#include "glassfont.h" // glassApplyVisionFont() in main()
#include "polkittext.h" // untrusted prompt text intake

using namespace PolkitQt1;

namespace {

QString identityName(const Identity& id) {
    const QString s = id.toString(); // unix-user:NAME / unix-group:NAME
    const int colon = s.indexOf(QLatin1Char(':'));
    return colon >= 0 ? s.mid(colon + 1) : s;
}

bool darkAppearance() {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    const QVariant v = s.value(QStringLiteral("appearance/dark"), true);
    return v.toBool();
}

class AuthDialog : public QDialog {
    Q_OBJECT
public:
    explicit AuthDialog(QWidget* parent = nullptr) : QDialog(parent) {
        setWindowTitle(tr("Authentication Required"));
        setWindowFlags(Qt::FramelessWindowHint
                       | Qt::WindowStaysOnTopHint | Qt::Dialog);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setModal(false);
        setFixedWidth(380);
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(28, 24, 28, 20);
        root->setSpacing(8);
        // macOS auth sheet grammar (Pratik Dec 23): app icon
        // centred on top, bold title, reason below, password
        // field, Cancel / OK split at the bottom.
        m_icon = new QLabel(this);
        m_icon->setAlignment(Qt::AlignCenter);
        root->addWidget(m_icon);
        m_title = new QLabel(tr("Vision OS"), this);
        m_title->setTextFormat(Qt::PlainText);
        m_title->setObjectName(QStringLiteral("title"));
        m_title->setAlignment(Qt::AlignCenter);
        root->addWidget(m_title);
        m_message = new QLabel(this);
        // Message/action/prompt/error are requester/PAM
        // supplied: PlainText, never markup (batch606).
        m_message->setTextFormat(Qt::PlainText);
        m_message->setWordWrap(true);
        m_message->setAlignment(Qt::AlignCenter);
        root->addWidget(m_message);
        m_action = new QLabel(this);
        m_action->setTextFormat(Qt::PlainText);
        m_action->setWordWrap(true);
        m_action->setAlignment(Qt::AlignCenter);
        m_action->setObjectName(QStringLiteral("action"));
        root->addWidget(m_action);
        m_userRow = new QWidget(this);
        auto* userLayout = new QHBoxLayout(m_userRow);
        userLayout->setContentsMargins(0, 0, 0, 0);
        auto* asLabel = new QLabel(tr("Authenticating as"), this);
        asLabel->setTextFormat(Qt::PlainText);
        userLayout->addWidget(asLabel);
        m_users = new QComboBox(this);
        userLayout->addWidget(m_users, 1);
        root->addWidget(m_userRow);
        m_prompt = new QLabel(tr("Password:"), this);
        m_prompt->setTextFormat(Qt::PlainText);
        root->addWidget(m_prompt);
        m_password = new QLineEdit(this);
        m_password->setEchoMode(QLineEdit::Password);
        m_password->setPlaceholderText(tr("Password"));
        root->addWidget(m_password);
        m_error = new QLabel(this);
        m_error->setTextFormat(Qt::PlainText);
        m_error->setWordWrap(true);
        m_error->setObjectName(QStringLiteral("error"));
        m_error->hide();
        root->addWidget(m_error);
        auto* buttons = new QHBoxLayout;
        buttons->setSpacing(10);
        m_cancel = new QPushButton(tr("Cancel"), this);
        m_ok = new QPushButton(tr("OK"), this);
        m_ok->setObjectName(QStringLiteral("ok"));
        m_ok->setDefault(true);
        buttons->addWidget(m_cancel, 1);
        buttons->addWidget(m_ok, 1);
        root->addLayout(buttons);
        connect(m_ok, &QPushButton::clicked, this,
                &AuthDialog::submitRequested);
        connect(m_password, &QLineEdit::returnPressed, this,
                &AuthDialog::submitRequested);
        connect(m_cancel, &QPushButton::clicked, this,
                &AuthDialog::cancelRequested);
        connect(m_users, &QComboBox::currentIndexChanged, this,
                &AuthDialog::userChanged);
        applyStyle();
    }

    void present(const QString& message,
                 const Identity::List& identities,
                 const QString& actionId = QString(),
                 const QString& iconName = QString()) {
        applyStyle();
        QIcon icon = QIcon::fromTheme(
            glassPolkitIconName(iconName));
        if (icon.isNull())
            icon = QIcon::fromTheme(
                QStringLiteral("dialog-password"));
        if (icon.isNull())
            icon = QIcon::fromTheme(
                QStringLiteral("preferences-system"));
        m_icon->setPixmap(icon.pixmap(64, 64));
        m_icon->setVisible(!icon.isNull());
        m_message->setText(glassPolkitText(message, 512));
        // Name what is asking (Pratik Dec 23: dialog appeared
        // with no idea why). Never show a bare prompt.
        m_action->setText(actionId.isEmpty()
            ? QString()
            : tr("Requested by: %1").arg(
                  glassPolkitText(actionId, 256)));
        m_action->setVisible(!actionId.isEmpty());
        m_users->blockSignals(true);
        m_users->clear();
        const QString me = QString::fromUtf8(
            getpwuid(getuid()) ? getpwuid(getuid())->pw_name : "");
        int select = 0;
        for (int i = 0; i < identities.size(); ++i) {
            m_users->addItem(glassPolkitText(
                identityName(identities.at(i)), 64));
            if (identityName(identities.at(i)) == me) select = i;
        }
        m_users->setCurrentIndex(select);
        m_users->blockSignals(false);
        m_userRow->setVisible(identities.size() > 1
                              || (identities.size() == 1
                                  && identityName(identities.first())
                                         != me));
        m_error->hide();
        m_password->clear();
        setBusy(false);
        show();
        raise();
        activateWindow();
        m_password->setFocus(Qt::OtherFocusReason);
    }
    int selectedUser() const { return m_users->currentIndex(); }
    QString takePassword() {
        const QString p = m_password->text();
        m_password->clear();
        return p;
    }
    void setPrompt(const QString& prompt, bool echo) {
        m_prompt->setText(prompt.trimmed().isEmpty()
                              ? tr("Password:")
                              : glassPolkitText(prompt.trimmed(),
                                                128));
        m_password->setEchoMode(echo ? QLineEdit::Normal
                                     : QLineEdit::Password);
        setBusy(false);
        m_password->setFocus(Qt::OtherFocusReason);
    }
    void setBusy(bool busy) {
        m_ok->setEnabled(!busy);
        m_password->setEnabled(!busy);
        m_users->setEnabled(!busy);
        // Cancel stays live while busy: the user must always
        // be able to answer the prompt and unfreeze the app
        // waiting on it.
    }
    void showError(const QString& text) {
        m_error->setText(glassPolkitText(text, 512));
        m_error->show();
        setBusy(false);
        m_password->setFocus(Qt::OtherFocusReason);
    }

signals:
    void submitRequested();
    void cancelRequested();
    void userChanged(int index);

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const bool dark = darkAppearance();
        painter.setBrush(dark ? QColor(30, 30, 32, 235)
                              : QColor(245, 245, 247, 235));
        painter.setPen(dark ? QColor(255, 255, 255, 46)
                            : QColor(0, 0, 0, 36));
        painter.drawRoundedRect(rect().adjusted(1, 1, -1, -1),
                                16, 16);
    }
    void closeEvent(QCloseEvent* event) override {
        event->ignore();
        emit cancelRequested();
    }
    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Escape) {
            emit cancelRequested();
            return;
        }
        QDialog::keyPressEvent(event);
    }

private:
    void applyStyle() {
        const bool dark = darkAppearance();
        setStyleSheet(dark
            ? QStringLiteral(
                  "QDialog{background:transparent;color:#f5f5f7;}"
                  "QLabel{color:#f5f5f7;font-size:13px;}"
                  "QLabel#title{font-size:16px;font-weight:700;}"
                  "QLabel#error{color:#ff6961;}"
                  "QLabel#action{color:#aeaeb2;font-size:11px;}"
                  "QLineEdit,QComboBox{background:#2c2c2e;color:#f5f5f7;"
                  "border:1px solid #48484a;border-radius:6px;"
                  "padding:6px 8px;font-size:13px;}"
                  "QPushButton{background:#3a3a3c;color:#f5f5f7;"
                  "border:1px solid #48484a;border-radius:6px;"
                  "padding:6px 16px;font-size:13px;}"
                  "QPushButton#ok{background:#0a84ff;border-color:#0a84ff;"
                  "color:white;font-weight:600;}"
                  "QPushButton:disabled{color:#8e8e93;}")
            : QStringLiteral(
                  "QDialog{background:transparent;color:#1d1d1f;}"
                  "QLabel{color:#1d1d1f;font-size:13px;}"
                  "QLabel#title{font-size:16px;font-weight:700;}"
                  "QLabel#error{color:#d70015;}"
                  "QLabel#action{color:#6e6e73;font-size:11px;}"
                  "QLineEdit,QComboBox{background:white;color:#1d1d1f;"
                  "border:1px solid #c7c7cc;border-radius:6px;"
                  "padding:6px 8px;font-size:13px;}"
                  "QPushButton{background:white;color:#1d1d1f;"
                  "border:1px solid #c7c7cc;border-radius:6px;"
                  "padding:6px 16px;font-size:13px;}"
                  "QPushButton#ok{background:#0071e3;border-color:#0071e3;"
                  "color:white;font-weight:600;}"
                  "QPushButton:disabled{color:#8e8e93;}"));
    }
    QLabel* m_icon = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_message = nullptr;
    QLabel* m_action = nullptr;
    QWidget* m_userRow = nullptr;
    QComboBox* m_users = nullptr;
    QLabel* m_prompt = nullptr;
    QLineEdit* m_password = nullptr;
    QLabel* m_error = nullptr;
    QPushButton* m_cancel = nullptr;
    QPushButton* m_ok = nullptr;
};

struct Request {
    QString message;
    QString actionId;
    QString iconName;
    qint64 arrivedMs = 0;
    QString cookie;
    Identity::List identities;
    Agent::AsyncResult* result = nullptr;
};

class GlassListener : public Agent::Listener {
    Q_OBJECT
public:
    explicit GlassListener(QObject* parent = nullptr)
        : Agent::Listener(parent), m_dialog(new AuthDialog) {
        connect(m_dialog, &AuthDialog::submitRequested, this,
                &GlassListener::submit);
        connect(m_dialog, &AuthDialog::cancelRequested, this,
                &GlassListener::cancelCurrent);
        connect(m_dialog, &AuthDialog::userChanged, this,
                [this](int) { restartSession(); });
        // Ignored dialog must not sit on top forever while a
        // queue grows behind it, then unleash stale prompts
        // minutes later (Pratik Dec 23 unprompted dialogs).
        m_idleTimer = new QTimer(this);
        m_idleTimer->setSingleShot(true);
        m_idleTimer->setInterval(120000);
        connect(m_idleTimer, &QTimer::timeout, this, [this] {
            qWarning() << "glass-polkit-agent: dialog timed out,"
                       << "cancelling" << m_current.actionId;
            cancelAll();
        });
        m_cancelFallback = new QTimer(this);
        m_cancelFallback->setSingleShot(true);
        m_cancelFallback->setInterval(5000);
        connect(m_cancelFallback, &QTimer::timeout, this, [this] {
            if (m_active && m_cancelled) finish();
        });
    }

    void initiateAuthentication(const QString& actionId,
                                const QString& message,
                                const QString& iconName,
                                const Details& details,
                                const QString& cookie,
                                const Identity::List& identities,
                                Agent::AsyncResult* result) override {
        Q_UNUSED(details);
        Request req;
        req.message = message;
        req.actionId = actionId;
        req.iconName = iconName;
        req.arrivedMs = QDateTime::currentMSecsSinceEpoch();
        req.cookie = cookie;
        req.identities = identities;
        req.result = result;
        qWarning() << "glass-polkit-agent: auth request"
                   << actionId << "queue" << m_queue.size()
                   << "active" << m_active;
        if (m_active) {
            // Dedupe identical queued requests and cap the
            // queue: a pile-up must never become a parade of
            // stale dialogs after the first is answered.
            for (int i = m_queue.size() - 1; i >= 0; --i) {
                if (m_queue.at(i).actionId == actionId
                        && m_queue.at(i).message == message) {
                    if (m_queue.at(i).result)
                        m_queue.at(i).result->setCompleted();
                    m_queue.removeAt(i);
                }
            }
            while (m_queue.size() >= 3) {
                Request old = m_queue.takeFirst();
                qWarning() << "glass-polkit-agent: dropping"
                           << "queued" << old.actionId;
                if (old.result) old.result->setCompleted();
            }
            m_queue.append(req);
            return;
        }
        start(req);
    }
    bool initiateAuthenticationFinish() override { return true; }
    void cancelAuthentication() override { cancelCurrent(); }

private:
    void start(const Request& req) {
        m_current = req;
        m_active = true;
        m_cancelled = false;
        m_attempts = 0;
        m_submitted = false;
        m_dialog->present(req.message, req.identities,
                          req.actionId, req.iconName);
        m_idleTimer->start();
        restartSession();
    }
    void restartSession() {
        if (!m_active) return;
        if (m_session) {
            disconnect(m_session, nullptr, this, nullptr);
            // Only cancel a live session (user switch). After
            // completed(false) a cancel tells the daemon the
            // whole authentication is cancelled, so the retry
            // session never prompts and pkexec fails at once
            // (Dec 23 VM: wrong password closed the dialog
            // instead of offering a retry).
            if (!m_sessionDone) m_session->cancel();
            m_session->deleteLater();
            m_session = nullptr;
        }
        m_sessionDone = false;
        const int idx = qBound(0, m_dialog->selectedUser(),
                               int(m_current.identities.size()) - 1);
        if (m_current.identities.isEmpty()) {
            m_dialog->showError(
                tr("No administrator identity is available."));
            finish();
            return;
        }
        m_session = new Agent::Session(m_current.identities.at(idx),
                                       m_current.cookie,
                                       m_current.result, this);
        connect(m_session, &Agent::Session::request, this,
                [this](const QString& prompt, bool echo) {
                    m_dialog->setPrompt(prompt, echo);
                });
        connect(m_session, &Agent::Session::showError, this,
                [this](const QString& text) {
                    m_lastError = text;
                });
        connect(m_session, &Agent::Session::showInfo, this,
                [this](const QString& text) {
                    if (!text.trimmed().isEmpty())
                        m_dialog->showError(text);
                });
        connect(m_session, &Agent::Session::completed, this,
                &GlassListener::sessionCompleted);
        m_session->initiate();
    }
    void submit() {
        if (!m_active || !m_session) return;
        m_submitted = true;
        m_idleTimer->start();
        m_dialog->setBusy(true);
        m_session->setResponse(m_dialog->takePassword());
    }
    void cancelCurrent() { cancelAll(); }
    void cancelAll() {
        // User said no: that answer applies to the whole
        // backlog, not one dialog at a time.
        for (const Request& q : m_queue)
            if (q.result) q.result->setCompleted();
        m_queue.clear();
        if (!m_active) return;
        m_cancelled = true;
        m_cancelFallback->start();
        if (m_session) m_session->cancel(); // completed() finishes
        else finish();
    }
    void sessionCompleted(bool gained) {
        m_sessionDone = true;
        if (gained || m_cancelled) {
            finish();
            return;
        }
        // Retry only a submitted password that failed. A bare
        // completed(false) with no submission means the
        // requester died or the daemon cancelled: re-prompting
        // would show a dialog nobody asked for.
        if (!m_submitted) { finish(); return; }
        m_submitted = false;
        ++m_attempts;
        if (m_attempts >= 3) {
            finish();
            return;
        }
        m_dialog->showError(m_lastError.isEmpty()
            ? tr("Sorry, that didn't work. Try again.")
            : m_lastError);
        m_lastError.clear();
        restartSession();
    }
    void finish() {
        m_idleTimer->stop();
        m_cancelFallback->stop();
        m_dialog->hide();
        if (m_session) {
            disconnect(m_session, nullptr, this, nullptr);
            m_session->deleteLater();
            m_session = nullptr;
        }
        if (m_current.result) m_current.result->setCompleted();
        m_current = Request();
        m_active = false;
        // Drop stale queued requests (>90 s old): presenting
        // them now looks exactly like an unprompted dialog.
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        while (!m_queue.isEmpty()
               && now - m_queue.first().arrivedMs > 90000) {
            Request old = m_queue.takeFirst();
            qWarning() << "glass-polkit-agent: dropping stale"
                       << old.actionId;
            if (old.result) old.result->setCompleted();
        }
        if (!m_queue.isEmpty()) start(m_queue.takeFirst());
    }

    AuthDialog* m_dialog = nullptr;
    Agent::Session* m_session = nullptr;
    Request m_current;
    QList<Request> m_queue;
    bool m_active = false;
    bool m_cancelled = false;
    bool m_sessionDone = false;
    bool m_submitted = false;
    QTimer* m_idleTimer = nullptr;
    QTimer* m_cancelFallback = nullptr;
    int m_attempts = 0;
    QString m_lastError;
};

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    glassApplyVisionFont(); // selected font default, never stock
    app.setApplicationName(QStringLiteral("glass-polkit-agent"));
    app.setQuitOnLastWindowClosed(false);
    GlassListener listener;
    QString sessionId = qEnvironmentVariable("XDG_SESSION_ID");
    if (sessionId.isEmpty()) {
        // Empty env registers a process subject and session
        // requests find no agent (silent hang / textual
        // fallback). Recover from logind via /proc session.
        QFile f(QStringLiteral("/proc/self/sessionid"));
        if (f.open(QIODevice::ReadOnly))
            sessionId = QString::fromUtf8(f.readAll()).trimmed();
        if (sessionId == QStringLiteral("4294967295"))
            sessionId.clear();
        qWarning() << "glass-polkit-agent: XDG_SESSION_ID empty,"
                   << "recovered" << sessionId;
    }
    const bool registered = !sessionId.isEmpty()
        ? listener.registerListener(
              UnixSessionSubject(sessionId),
              QStringLiteral("/org/glassos/Polkit1AuthAgent"))
        : listener.registerListener(
              UnixProcessSubject(QCoreApplication::applicationPid()),
              QStringLiteral("/org/glassos/Polkit1AuthAgent"));
    if (!registered) {
        // Another agent owns the session, or polkit is not
        // reachable: hand over to the KDE agent instead of
        // leaving admin prompts unanswered. If it also
        // cannot register it exits on its own.
        const char* kde = "/usr/lib/polkit-kde-authentication-agent-1";
        if (access(kde, X_OK) == 0) {
            char* const args[] = {const_cast<char*>(kde), nullptr};
            execv(kde, args);
        }
        return 1;
    }
    return app.exec();
}

#include "polkitagent.moc"
