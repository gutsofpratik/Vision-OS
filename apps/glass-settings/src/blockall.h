#pragma once
// Security batch1075: ufw "Block all incoming connections"
// settled ON from the DEFAULT_INPUT_POLICY in
// /etc/default/ufw alone, even while ufw itself was inactive
// -- a policy in a config file nothing enforces, so incoming
// connections were not blocked at all while the toggle said
// they were. The PersonalInputBackend block-all setter
// already enables ufw and verifies Status: active for
// exactly this reason; SettingsBackend::setBlockAllIncoming
// did neither, and its readback ignored whether ufw was
// running. Pure helpers so the semantics are testable
// without root or a live firewall (tests/blockall-test.cpp).
#include <QString>
#include <QStringList>

namespace GlassBlockAll {

// Parse DEFAULT_INPUT_POLICY out of /etc/default/ufw text.
// known=false when no such line exists (absent file, foreign
// content): unknown must never read as blocking.
inline bool ufwPolicyBlocks(const QString& defaultsText,
                            bool* known = nullptr) {
    if (known) *known = false;
    for (const QString& line : defaultsText.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (!t.startsWith(QStringLiteral("DEFAULT_INPUT_POLICY=")))
            continue;
        const QString v = t.mid(21).trimmed()
            .remove(QLatin1Char('"'))
            .remove(QLatin1Char('\'')).toUpper();
        if (known) *known = true;
        return v == QStringLiteral("DROP")
            || v == QStringLiteral("REJECT");
    }
    return false;
}

// Block-all is only in effect while ufw is actually running;
// a DROP policy with ufw inactive blocks nothing and must
// read as off, never as protection the user does not have.
inline bool ufwBlockAllEffective(bool policyBlocks, bool ufwActive) {
    return policyBlocks && ufwActive;
}

// One pkexec root shell; "$1" is the trusted absolute ufw
// path passed as argv, never a bare name the root shell
// resolves. Turning block-all on also enables ufw and
// verifies it reports active, or the deny policy would sit
// unenforced. Turning it off only restores the default
// policy -- it must not switch the firewall itself off.
inline QString ufwBlockAllScript(bool on) {
    if (!on)
        return QStringLiteral("\"$1\" default allow incoming");
    return QStringLiteral(
        "\"$1\" default deny incoming && "
        "\"$1\" --force enable && "
        "s=$(\"$1\" status); "
        "case \"$s\" in *\"Status: active\"*) ;; "
        "*) echo vision-ufw-inactive; exit 3;; esac");
}

} // namespace GlassBlockAll
