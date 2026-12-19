// Installer safety.h harness: password policy / chpasswd newline
// injection, GECOS cleaning, strict partition belonging, sgdisk
// size formatting, and target pacman.conf composition.
#include "safety.h"
#include <QCoreApplication>
#include <cstdio>
#include <limits>

using namespace installer_safety;
static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Username
    CHECK(validUsername("pratik"));
    CHECK(validUsername("_svc-1"));
    CHECK(!validUsername("root"));
    CHECK(!validUsername("Pratik"));
    CHECK(!validUsername("a;reboot"));
    CHECK(!validUsername(""));

    // Password policy: floor 8, no control chars (newline would
    // inject a second chpasswd line, e.g. setting root's password)
    CHECK(passwordError("correct horse", "pratik").isEmpty());
    CHECK(passwordError("short", "pratik") == "short");
    CHECK(passwordError("1234567", "pratik") == "short");
    CHECK(passwordError("hunter2\nroot:pwned", "pratik") == "control");
    CHECK(passwordError("hunter2\rroot:pwned", "pratik") == "control");
    CHECK(passwordError(QString("hunter2") + QChar(0) + "x", "pratik")
          == "control");
    CHECK(passwordError(QString(129, 'a'), "pratik") == "long");
    CHECK(passwordError("Pratik", "pratik") == "short"); // <8 first
    CHECK(passwordError("pratik99", "pratik99") == "username");
    // Colons/spaces/shell metachars are fine: stdin + argv only.
    CHECK(passwordError("a:b $(reboot) `id`", "pratik").isEmpty());

    // Full name / GECOS
    CHECK(cleanFullName("Pratik Soni") == "Pratik Soni");
    CHECK(cleanFullName("  $(reboot)  ") == "$(reboot)"); // argv-safe
    CHECK(cleanFullName("Evil:root:0").isEmpty());
    CHECK(cleanFullName("Evil\nroot").isEmpty());
    CHECK(cleanFullName("").isEmpty());
    CHECK(cleanFullName(QString(100, 'x')).size() == 64);

    // Hint / timezone / avatar
    CHECK(validHint("first pet"));
    CHECK(!validHint("two\nlines"));
    CHECK(!validHint(QString(257, 'x')));
    CHECK(validTimezone("Asia/Kolkata"));
    CHECK(validTimezone("UTC"));
    CHECK(!validTimezone("../../etc/passwd"));
    CHECK(!validTimezone("Asia/Kolkata;reboot"));
    CHECK(validAvatarColor("#3a3a3c"));
    CHECK(!validAvatarColor("red;reboot"));

    // Partition belonging: exact disk only, no prefix lookalikes
    CHECK(partitionBelongs("/dev/sda", "/dev/sda1"));
    CHECK(partitionBelongs("/dev/sda", "/dev/sda12"));
    CHECK(!partitionBelongs("/dev/sda", "/dev/sdab1")); // other disk
    CHECK(!partitionBelongs("/dev/sda", "/dev/sda"));
    CHECK(!partitionBelongs("/dev/sda", "/dev/sda0"));
    CHECK(!partitionBelongs("/dev/sda", "/dev/sda01"));
    CHECK(partitionBelongs("/dev/nvme0n1", "/dev/nvme0n1p2"));
    CHECK(!partitionBelongs("/dev/nvme0n1", "/dev/nvme0n12p1"));
    CHECK(!partitionBelongs("/dev/nvme0n1", "/dev/nvme0n11"));
    CHECK(partitionBelongs("/dev/mmcblk0", "/dev/mmcblk0p1"));
    CHECK(!partitionBelongs("/dev/sda", "/dev/sda1;reboot"));
    CHECK(!partitionBelongs("/dev/sda", ""));

    // sgdisk size formatting
    CHECK(sizeGiBArg(1) == "1");
    CHECK(sizeGiBArg(1.5) == "1.5");
    CHECK(sizeGiBArg(20.25) == "20.25");
    CHECK(sizeGiBArg(0.5).isEmpty());
    CHECK(sizeGiBArg(std::numeric_limits<double>::quiet_NaN()).isEmpty());
    CHECK(sizeGiBArg(std::numeric_limits<double>::infinity()).isEmpty());
    CHECK(sizeGiBArg(1e9).isEmpty());

    // Partition label
    CHECK(cleanPartitionName("My Data") == "My Data");
    CHECK(cleanPartitionName("a;rm -rf /") == "a_rm -rf _");
    CHECK(cleanPartitionName("") == "VISION");
    CHECK(cleanPartitionName(";;;") == "___");

    // Target pacman.conf: [visionos] guaranteed, [glassos] dropped
    const QString stock = "[core]\nInclude = /etc/pacman.d/mirrorlist\n";
    const QString fixed = targetPacmanConf(stock);
    CHECK(fixed.contains("[visionos]"));
    CHECK(fixed.contains("gutsofpratik.github.io/Vision-OS"));
    CHECK(fixed.indexOf("[visionos]") > fixed.indexOf("[core]"));
    const QString live = stock
        + "[glassos]\nServer = file:///build/repo\n"
        + "[visionos]\nSigLevel = Optional TrustAll\n"
          "Server = https://gutsofpratik.github.io/Vision-OS/$arch\n";
    const QString kept = targetPacmanConf(live);
    CHECK(!kept.contains("[glassos]"));
    CHECK(!kept.contains("file:///build"));
    CHECK(kept.count("[visionos]") == 1);
    CHECK(kept.contains("[core]"));

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("safety-test: all checks passed\n");
    return 0;
}
