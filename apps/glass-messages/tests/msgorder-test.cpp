// Backend harness (batch973, conversation recency order): the
// sidebar list was creation order -- a new conversation landed
// at the bottom of the list, sending a message never moved its
// conversation up, and a stored conversations.json in any order
// loaded as-is, so the conversation the user just used sank
// under older ones. Like macOS Messages, the list is
// most-recent-activity first: create/send move a conversation
// to the top, and load orders by last activity (stored
// "updated", falling back to the last message time for stores
// written before that field existed). XDG dirs are throwaway
// (runner).
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QStringList names(const QVariantList& convs) {
    QStringList out;
    for (const QVariant& v : convs)
        out << v.toMap().value(QStringLiteral("name")).toString();
    return out;
}
static void checkOrder(const QVariantList& convs,
                       const QStringList& want, const QString& what) {
    const QStringList got = names(convs);
    check(got == want,
          what + QStringLiteral(" (got [%1], want [%2])")
                     .arg(got.join(QStringLiteral(", ")),
                          want.join(QStringLiteral(", "))));
}
static QString idOf(const QVariantList& convs, const QString& name) {
    for (const QVariant& v : convs)
        if (v.toMap().value(QStringLiteral("name")).toString() == name)
            return v.toMap().value(QStringLiteral("id")).toString();
    return QString();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-messages-msgorder-test");

    // Seed a store in creation order, as older builds wrote it:
    // no "updated" field, last-message times out of order, one
    // empty conversation.
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    QFile seed(dir + QStringLiteral("/conversations.json"));
    if (!seed.open(QIODevice::WriteOnly)) return 2;
    seed.write(R"({"conversations":[
      {"id":"a1","name":"Alice","messages":[
        {"text":"hi","ts":"2026-12-20 09:00","local":true}]},
      {"id":"b2","name":"Bob","messages":[
        {"text":"yo","ts":"2026-12-25 09:00","local":true}]},
      {"id":"c3","name":"Carol","messages":[]},
      {"id":"d4","name":"Dave","messages":[
        {"text":"hey","ts":"2026-12-23 09:00","local":true}]}
    ]})");
    seed.close();

    QString aliceId;
    {
        MessagesBackend b;
        checkOrder(b.conversations(),
                   {"Bob", "Dave", "Alice", "Carol"},
                   "load is most-recent-activity first, empty last");
        aliceId = idOf(b.conversations(), QStringLiteral("Alice"));

        const QString eveId =
            b.createConversation(QStringLiteral("Eve"));
        check(!eveId.isEmpty(), "create Eve succeeds");
        checkOrder(b.conversations(),
                   {"Eve", "Bob", "Dave", "Alice", "Carol"},
                   "new conversation goes to the top");

        check(b.sendMessage(aliceId, QStringLiteral("back again")),
              "send to Alice succeeds");
        checkOrder(b.conversations(),
                   {"Alice", "Eve", "Bob", "Dave", "Carol"},
                   "sending moves the conversation to the top");
        checkOrder(b.search(QStringLiteral("e")),
                   {"Alice", "Eve", "Dave"},
                   "search keeps recency order");
        check(b.messagesFor(aliceId).size() == 2,
              "Alice kept both messages");
    }
    {
        // Restart: persisted order/activity survives, including
        // the still-empty Eve staying where it was created.
        MessagesBackend b;
        checkOrder(b.conversations(),
                   {"Alice", "Eve", "Bob", "Dave", "Carol"},
                   "order survives restart");
        check(b.sendMessage(idOf(b.conversations(),
                                 QStringLiteral("Carol")),
                            QStringLiteral("first")),
              "send to Carol succeeds");
        checkOrder(b.conversations(),
                   {"Carol", "Alice", "Eve", "Bob", "Dave"},
                   "empty conversation bubbles up on first message");
    }
    std::printf(failures ? "msgorder: %d FAILURES\n"
                         : "msgorder: ALL PASS\n", failures);
    return failures ? 1 : 0;
}
