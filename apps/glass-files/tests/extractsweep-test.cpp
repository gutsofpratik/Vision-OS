// Unit harness for the fd-relative extraction sweep
// (security batch22 P2-5): a subfolder swapped for a
// symlink, and the destination itself swapped for a symlink
// or another folder, must never redirect judge/chmod/delete
// outside the created tree. The same race end to end (fake
// extraction tool) lives in archive-model-test.cpp.
#include "extractsweep.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("no temp dir\n"); return 1; }
    const QDir root(tmp.path());
    root.mkpath("home");
// Security batch22 P2-5: the extract sweep is fd-relative
// with the destination identity pinned. A subfolder
// swapped for a symlink, and the destination itself
// swapped for a symlink or another folder, must never
// redirect judge/chmod/delete outside the created tree.
{
    const auto modeOf = [](const QString& path) {
        struct stat st {};
        return ::stat(QFile::encodeName(path).constData(),
                      &st) == 0
            ? int(st.st_mode & 07777) : -1;
    };
    root.mkpath("sweep-outside");
    const QString evil = root.filePath("sweep-outside/evil");
    QFile ef(evil);
    ef.open(QIODevice::WriteOnly); ef.write("#!/bin/sh\n");
    ef.close();
    ::chmod(QFile::encodeName(evil).constData(), 04755);

    // Subfolder swapped for a symlink to outside.
    const QString dst = root.filePath("home/sweep-dst");
    QString identity;
    check(ExtractSweep::createFreshDir(dst, &identity)
              && !identity.isEmpty(),
          "sweep destination created with identity");
    QFile ok(dst + "/ok.txt");
    ok.open(QIODevice::WriteOnly); ok.write("ok"); ok.close();
    check(QFile::link(root.filePath("sweep-outside"),
                      dst + "/sub"),
          "swapped subfolder symlink planted");
    QString bad, why;
    check(!ExtractSweep::sanitise(dst, identity, &bad),
          "sanitise refuses symlink subfolder");
    check(modeOf(evil) == 04755,
          "sanitise did not chmod through symlink");
    check(!ExtractSweep::withinLimits(
              dst, identity, ExtractSweep::Limits{}, &why),
          "limits refuse symlink subfolder");
    check(ExtractSweep::removeTree(dst, identity),
          "removal removes tree with symlink subfolder");
    check(!QFileInfo(dst).exists()
              && QFileInfo(evil).isFile()
              && modeOf(evil) == 04755,
          "removal unlinked link itself, outside intact");

    // Destination swapped for a symlink.
    const QString dst2 = root.filePath("home/sweep-dst2");
    QString identity2;
    check(ExtractSweep::createFreshDir(dst2, &identity2),
          "second sweep destination created");
    check(QDir().rename(dst2, dst2 + "-moved")
              && QFile::link(root.filePath("sweep-outside"),
                             dst2),
          "destination swapped for symlink");
    check(!ExtractSweep::sanitise(dst2, identity2, &bad)
              && !ExtractSweep::withinLimits(
                     dst2, identity2,
                     ExtractSweep::Limits{}, &why)
              && !ExtractSweep::removeTree(dst2, identity2),
          "swapped destination refused by every sweep");
    check(QFileInfo(evil).isFile() && modeOf(evil) == 04755,
          "outside intact after destination swap");
    QFile::remove(dst2); // the planted link itself
    check(ExtractSweep::removeTree(dst2 + "-moved",
                                   identity2),
          "moved original still removable by identity");

    // Destination swapped for another real folder.
    const QString dst3 = root.filePath("home/sweep-dst3");
    QString identity3;
    check(ExtractSweep::createFreshDir(dst3, &identity3),
          "third sweep destination created");
    check(QDir().rename(dst3, dst3 + "-moved")
              && QDir().mkpath(dst3),
          "destination swapped for real folder");
    QFile foreign(dst3 + "/foreign");
    foreign.open(QIODevice::WriteOnly);
    foreign.write("#!/bin/sh\n"); foreign.close();
    ::chmod(QFile::encodeName(dst3 + "/foreign").constData(),
            04755);
    check(!ExtractSweep::sanitise(dst3, identity3, &bad)
              && modeOf(dst3 + "/foreign") == 04755
              && !ExtractSweep::removeTree(dst3, identity3)
              && QFileInfo(dst3 + "/foreign").isFile(),
          "foreign folder neither chmodded nor deleted");
    QDir(dst3).removeRecursively();
    check(ExtractSweep::removeTree(dst3 + "-moved",
                                   identity3),
          "third moved original removable by identity");

    // Planted name: exclusive creation refuses it.
    const QString plant = root.filePath("home/sweep-plant");
    check(QFile::link(root.filePath("sweep-outside"), plant),
          "planted destination symlink");
    QString plantIdentity;
    errno = 0;
    check(!ExtractSweep::createFreshDir(plant,
                                        &plantIdentity)
              && errno == EEXIST
              && QFileInfo(evil).isFile(),
          "exclusive creation refuses planted symlink");
    QFile::remove(plant);

    // Normal tree: nested setuid/setgid stripped,
    // including a setuid file its owner cannot read.
    const QString dst4 = root.filePath("home/sweep-dst4");
    QString identity4;
    check(ExtractSweep::createFreshDir(dst4, &identity4),
          "fourth sweep destination created");
    QDir().mkpath(dst4 + "/sub");
    QFile tool(dst4 + "/sub/tool");
    tool.open(QIODevice::WriteOnly);
    tool.write("#!/bin/sh\n"); tool.close();
    ::chmod(QFile::encodeName(dst4 + "/sub/tool").constData(),
            04755);
    ::chmod(QFile::encodeName(dst4 + "/sub").constData(),
            02755);
    QFile locked(dst4 + "/locked");
    locked.open(QIODevice::WriteOnly);
    locked.write("#!/bin/sh\n"); locked.close();
    ::chmod(QFile::encodeName(dst4 + "/locked").constData(),
            04000);
    check(ExtractSweep::sanitise(dst4, identity4, &bad)
              && (modeOf(dst4 + "/sub/tool") & 07000) == 0
              && (modeOf(dst4 + "/sub") & 07000) == 0
              && (modeOf(dst4 + "/locked") & 07000) == 0,
          "nested dangerous bits stripped fd-relative");
    check(ExtractSweep::removeTree(dst4, identity4)
              && !QFileInfo(dst4).exists(),
          "normal tree removed fd-relative");
}

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures,
                checks);
    return failures ? 1 : 0;
}
