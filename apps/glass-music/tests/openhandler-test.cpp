// Security batch66: openExternally/revealInFolder via trusted
// xdg-open scrubbed, never QDesktopServices::openUrl full env.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>
static int failures=0;
static void check(bool ok,const QString& what){std::printf("%s %s\n",ok?"PASS":"FAIL",qPrintable(what));if(!ok)++failures;}
static bool writeExe(const QString& path,const QString& text){QFile f(path);if(!f.open(QIODevice::WriteOnly))return false;f.write(text.toUtf8());f.close();::chmod(QFile::encodeName(path).constData(),0755);return true;}
static QString readAll(const QString& path){QFile f(path);return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString();}
// Security batch68 (testing67 race): the fake redirection
// creates record.txt before printf flushes, so existence alone
// read an empty receipt under load. Wait for the complete
// record: trailing BASH_ENV line present and newline-ended.
static bool recordComplete(const QString& path){const QString c=readAll(path);return c.contains("BASH_ENV=")&&c.endsWith("\n");}
static bool waitForRecord(const QString& path){for(int i=0;i<300&&!recordComplete(path);++i){QCoreApplication::processEvents();QThread::msleep(10);}return recordComplete(path);}
static QString setupFake(QTemporaryDir& tmp,const char* harness){
    const QString fakeDir=tmp.path()+"/fakebin"; QDir().mkpath(fakeDir);
    qputenv("HOME",(tmp.path()+"/home").toLocal8Bit()); QDir().mkpath(tmp.path()+"/home");
    qputenv("XDG_DATA_HOME",(tmp.path()+"/data").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME",(tmp.path()+"/config").toLocal8Bit());
    const QString record=fakeDir+"/record.txt";
    writeExe(fakeDir+"/xdg-open","#!/bin/sh\n{\nprintf 'args:%s\\n' \"$*\"\nprintf 'PATH=%s\\n' \"$PATH\"\nprintf 'LD_PRELOAD=%s\\n' \"${LD_PRELOAD-}\"\nprintf 'BASH_ENV=%s\\n' \"${BASH_ENV-}\"\n} > \""+record+"\"\n");
    qputenv("PATH",(fakeDir+":/usr/bin:/bin").toLocal8Bit());
    qputenv("LD_PRELOAD","/tmp/evil.so"); qputenv("BASH_ENV","/tmp/evil.sh");
    qputenv(harness,"1");
    return record;
}
static void checkRecord(const QString& record,const QString& needle,const QString& label){
    check(waitForRecord(record),label+" trusted xdg-open actually ran");
    const QString rec=readAll(record);
    check(rec.contains(needle),label+" xdg-open received "+needle+" ("+rec.left(120)+")");
    check(rec.contains("PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin\n"),label+" handler PATH is fixed trusted PATH");
    check(rec.contains("LD_PRELOAD=\n")&&rec.contains("BASH_ENV=\n"),label+" LD_PRELOAD/BASH_ENV stripped from handler env");
}

int main(int argc,char* argv[]){QCoreApplication app(argc,argv);app.setOrganizationName("GlassOS");app.setApplicationName("glass-music-test");
QTemporaryDir tmp;if(!tmp.isValid())return 1;
const QString record=setupFake(tmp,"GLASS_MUSIC_TEST_HARNESS");
const QString track=tmp.path()+"/song.mp3"; QFile f(track); f.open(QIODevice::WriteOnly); f.write("x"); f.close();
MusicBackend m; check(m.openExternally(track),"openExternally reports ok");
checkRecord(record,"song.mp3","music handler");
QFile::remove(record); check(m.revealInFolder(track),"revealInFolder reports ok");
checkRecord(record,"file://"+tmp.path(),"music reveal handler");
std::printf(failures?"\n%d failure(s)\n":"\nALL PASS\n",failures);return failures?1:0;}
