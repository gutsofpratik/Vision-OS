// Security batch1075: ufw block-all must not read/settle ON
// while ufw itself is inactive (policy in a config file
// nothing enforces). Pure-logic harness for blockall.h;
// harness is NOT VM proof.
#include "../src/blockall.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(const char* name, bool ok) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace GlassBlockAll;

    bool known = false;
    check("DROP policy blocks",
          ufwPolicyBlocks(QStringLiteral(
              "DEFAULT_INPUT_POLICY=\"DROP\"\n"), &known) && known);
    check("REJECT policy blocks",
          ufwPolicyBlocks(QStringLiteral(
              "DEFAULT_INPUT_POLICY=\"REJECT\"\n"), &known) && known);
    check("ACCEPT policy does not block",
          !ufwPolicyBlocks(QStringLiteral(
              "DEFAULT_INPUT_POLICY=\"ACCEPT\"\n"), &known) && known);
    check("unquoted lowercase drop blocks",
          ufwPolicyBlocks(QStringLiteral(
              "DEFAULT_INPUT_POLICY=drop\n"), &known) && known);
    check("absent policy unknown, not blocking",
          !ufwPolicyBlocks(QStringLiteral("# nothing\n"), &known)
              && !known);
    check("lookalike key is not the policy",
          !ufwPolicyBlocks(QStringLiteral(
              "DEFAULT_INPUT_POLICY_EXTRA=\"DROP\"\n"), &known)
              && !known);
    check("commented policy is not the policy",
          !ufwPolicyBlocks(QStringLiteral(
              "#DEFAULT_INPUT_POLICY=\"DROP\"\n"), &known) && !known);

    // The defect: DROP in /etc/default/ufw with ufw inactive
    // blocked nothing, yet the toggle settled ON.
    check("DROP + ufw inactive is NOT effective block-all",
          !ufwBlockAllEffective(true, false));
    check("DROP + ufw active is effective block-all",
          ufwBlockAllEffective(true, true));
    check("ACCEPT + ufw active is not block-all",
          !ufwBlockAllEffective(false, true));

    const QString on = ufwBlockAllScript(true);
    check("on script sets default deny",
          on.contains(QStringLiteral("default deny incoming")));
    check("on script also enables ufw",
          on.contains(QStringLiteral("--force enable")));
    check("on script verifies Status: active",
          on.contains(QStringLiteral("Status: active"))
              && on.contains(QStringLiteral("vision-ufw-inactive")));
    check("on script uses trusted argv, never bare ufw",
          on.contains(QStringLiteral("\"$1\""))
              && !on.contains(QStringLiteral(" ufw ")));
    const QString off = ufwBlockAllScript(false);
    check("off script restores default allow",
          off.contains(QStringLiteral("default allow incoming")));
    check("off script does not disable the firewall itself",
          !off.contains(QStringLiteral("disable"))
              && !off.contains(QStringLiteral("--force enable")));

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
