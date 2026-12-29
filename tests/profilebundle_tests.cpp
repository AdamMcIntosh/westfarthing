#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <sys/stat.h>
#include "profilebundle.h"

class BundleTests : public QObject {
    Q_OBJECT
    static void put(const QString &p, const QByteArray &bytes) { QDir().mkpath(QFileInfo(p).absolutePath()); QFile f(p); QVERIFY(f.open(QIODevice::WriteOnly)); QCOMPARE(f.write(bytes), bytes.size()); }
    static QByteArray get(const QString &p) { QFile f(p); if (!f.open(QIODevice::ReadOnly)) return {}; return f.readAll(); }
    static ProfileBundle::Roots roots(const QString &p) { return {p+"/wallpapers",p+"/apps",p+"/hypr",p+"/wow"}; }
private slots:
    void roundtripAndUndo() {
        QTemporaryDir d; const auto r = roots(d.path()+"/source"), target = roots(d.path()+"/target");
        put(r.wallpapers+"/sun.png","wallpaper"); put(r.launchers+"/custom.desktop","[Desktop Entry]\nExec=example\n");
        put(r.keyboard+"/bindings.lua","local custom = true\n"); put(r.wow+"/WTF/Account/Test/config.wtf","settings");
        put(r.wow+"/Interface/AddOns/Example/main.lua","addon");
        put(r.launchers+"/westfarthing.desktop","excluded");
        QString error; const auto assets = ProfileBundle::capture(r,{},d.path()+"/files",true,true,true,error);
        QVERIFY2(error.isEmpty(),qPrintable(error)); QCOMPARE(assets.size(),5);
        QVERIFY(ProfileBundle::copy(assets,d.path()+"/files",d.path()+"/export/profile.files",error));
        QDir(d.path()+"/source").removeRecursively(); QDir(d.path()+"/files").removeRecursively();
        put(target.wow+"/WTF/Account/Test/config.wtf","before");
        put(target.wow+"/Interface/AddOns/Unrelated/keep.lua","keep");
        const auto plan = ProfileBundle::preview(assets,d.path()+"/export/profile.files",target,error);
        QVERIFY2(error.isEmpty(),qPrintable(error)); QCOMPARE(plan["files"].toArray().size(),5);
        QVERIFY2(ProfileBundle::apply(plan,d.path()+"/store",error),qPrintable(error));
        QCOMPARE(get(target.wow+"/WTF/Account/Test/config.wtf"),QByteArray("settings"));
        QCOMPARE(get(target.wow+"/Interface/AddOns/Example/main.lua"),QByteArray("addon"));
        QVERIFY(ProfileBundle::canUndo(d.path()+"/store"));
        QVERIFY2(ProfileBundle::undo(d.path()+"/store",error),qPrintable(error));
        QCOMPARE(get(target.wow+"/WTF/Account/Test/config.wtf"),QByteArray("before"));
        QVERIFY(!QFileInfo::exists(target.wow+"/Interface/AddOns/Example/main.lua"));
        QCOMPARE(get(target.wow+"/Interface/AddOns/Unrelated/keep.lua"),QByteArray("keep"));
        QVERIFY(!ProfileBundle::canUndo(d.path()+"/store"));
    }
    void traversalSymlinksAndSpecialFilesRejected() {
        QTemporaryDir d; const auto r=roots(d.path()); put(r.wow+"/WTF/test","x");
        QString error; auto assets=ProfileBundle::capture(r,{},d.path()+"/files",false,false,true,error); QVERIFY(error.isEmpty());
        for (const auto &path : {"WTF/../outside","/etc/passwd","Interface/../../bad","WTF//bad","WTF/./bad"}) {
            auto a=assets[0].toObject(); a["path"]=path; QVERIFY(!ProfileBundle::validate({a}).isEmpty());
        }
        auto a=assets[0].toObject(); a["kind"]="keyboard"; a["path"]="look.lua"; QVERIFY(!ProfileBundle::validate({a}).isEmpty());
        a["kind"]="launcher"; a["path"]="westfarthing.desktop"; QVERIFY(!ProfileBundle::validate({a}).isEmpty());
        QVERIFY(!ProfileBundle::validate({assets[0],assets[0]}).isEmpty());
        QVERIFY(QFile::link(r.wow+"/WTF/test",r.wow+"/WTF/link"));
        ProfileBundle::capture(r,{},d.path()+"/bad",false,false,true,error); QVERIFY(!error.isEmpty()); QVERIFY(!QFileInfo::exists(d.path()+"/bad"));
        QFile::remove(r.wow+"/WTF/link"); error.clear();
        QVERIFY(::mkfifo(QFile::encodeName(r.wow+"/WTF/pipe").constData(),0600)==0);
        ProfileBundle::capture(r,{},d.path()+"/bad",false,false,true,error); QVERIFY(!error.isEmpty());
    }
    void damagedPayloadAndStalePreviewDoNotOverwrite() {
        QTemporaryDir d; const auto r=roots(d.path()+"/source"), target=roots(d.path()+"/target");
        put(r.keyboard+"/bindings.lua","new"); put(target.keyboard+"/bindings.lua","before");
        QString error; const auto assets=ProfileBundle::capture(r,{},d.path()+"/files",false,true,false,error); QVERIFY(error.isEmpty());
        auto plan=ProfileBundle::preview(assets,d.path()+"/files",target,error); QVERIFY(error.isEmpty());
        put(target.keyboard+"/bindings.lua","external");
        QVERIFY(!ProfileBundle::apply(plan,d.path()+"/store",error)); QCOMPARE(get(target.keyboard+"/bindings.lua"),QByteArray("external"));
        error.clear(); plan=ProfileBundle::preview(assets,d.path()+"/files",target,error); QVERIFY(error.isEmpty());
        const auto blob=d.path()+"/files/"+assets[0].toObject()["hash"].toString(); put(blob,"corrupt");
        QVERIFY(!ProfileBundle::apply(plan,d.path()+"/store",error)); QCOMPARE(get(target.keyboard+"/bindings.lua"),QByteArray("external"));
        error.clear(); QVERIFY(!ProfileBundle::verify(assets,d.path()+"/files",error));
    }
    void undoConflictAndSymlinkDestination() {
        QTemporaryDir d; const auto r=roots(d.path()+"/source"), target=roots(d.path()+"/target");
        put(r.keyboard+"/bindings.conf","new"); QString error;
        const auto assets=ProfileBundle::capture(r,{},d.path()+"/files",false,true,false,error); QVERIFY(error.isEmpty());
        QDir().mkpath(d.path()+"/elsewhere"); QDir().mkpath(d.path()+"/target");
        QVERIFY(QFile::link(d.path()+"/elsewhere",target.keyboard));
        ProfileBundle::preview(assets,d.path()+"/files",target,error); QVERIFY(!error.isEmpty());
        QFile::remove(target.keyboard); error.clear();
        const auto plan=ProfileBundle::preview(assets,d.path()+"/files",target,error); QVERIFY(error.isEmpty());
        QVERIFY(ProfileBundle::apply(plan,d.path()+"/store",error));
        put(target.keyboard+"/bindings.conf","external");
        QVERIFY(!ProfileBundle::undo(d.path()+"/store",error)); QCOMPARE(get(target.keyboard+"/bindings.conf"),QByteArray("external"));
        QVERIFY(ProfileBundle::canUndo(d.path()+"/store"));
    }
};
QTEST_GUILESS_MAIN(BundleTests)
#include "profilebundle_tests.moc"
