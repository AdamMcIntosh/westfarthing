#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include "monitorprofiles.h"
#include "theme.h"
#include "translator.h"

class MonitorTests : public QObject {
    Q_OBJECT
    struct Fixture {
        QTemporaryDir dir;
        int brightness=50, contrast=70, writes=0, bus=7;
        bool reject=false, disconnected=false;
        Fixture() {
            QDir().mkpath(dir.filePath("card0-DP-1")); QFile f(dir.filePath("card0-DP-1/edid")); if (!f.open(QIODevice::WriteOnly)) qFatal("Cannot create EDID fixture");
            QByteArray edid(128,0); edid.replace(0,8,QByteArray::fromHex("00ffffffffffff00")); unsigned sum=0; for (auto b:edid) sum+=static_cast<unsigned char>(b); edid[127]=char((256-sum%256)%256); f.write(edid);
        }
        MonitorProfiles::Runner runner() { return [this](const QStringList &args,const std::shared_ptr<std::atomic_bool>&cancel) -> MonitorProfiles::Reply {
            if (cancel->load()) return {false,"cancelled"};
            if (args.contains("detect")) return {true,disconnected?QString():QString("Display 1\n I2C bus: /dev/i2c-%1\n DRM connector: card0-DP-1\n Monitor: DEMO:Studio:001\n").arg(bus)};
            int pos=args.indexOf("getvcp"); if (pos>=0) { auto code=args[pos+1]; if (code=="62") return {false,"unsupported"}; return {true,QString("VCP %1 C %2 100").arg(code).arg(code=="10"?brightness:contrast)}; }
            pos=args.indexOf("setvcp"); if (pos>=0) { ++writes; if (reject && args[pos+1]=="12") return {false,"monitor rejected contrast"}; if (args[pos+1]=="10") brightness=args[pos+2].toInt(); else contrast=args[pos+2].toInt(); return {true,{}}; }
            return {false,"unexpected command"};
        }; }
    };
private slots:
    void displayBehavior() {
        QTemporaryDir dir;
        QFile file(dir.filePath("monitors.lua"));
        QByteArray original = "-- custom projector rule\n";
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(original); file.close();
        auto contents = [&] { QFile f(file.fileName()); if(!f.open(QIODevice::ReadOnly)) return QByteArray(); return f.readAll(); };
        QJsonObject internal{{"name","eDP-1"},{"disabled",false},{"mirrorOf","none"}};
        QJsonObject lg{{"name","DP-1"},{"description","LG \"Ultra\" 123"},{"mirrorOf","none"},{"disabled",false}};
        bool fail=false, duplicate=false;
        int reloads=0;
        QStringList eval;
        DisplayBehavior b(file.fileName(), [&](const QStringList &args) -> QByteArray {
            if (args.first()=="configerrors") return QByteArray("");
            if (args.first()=="reload") { ++reloads; if (fail) {fail=false;return "error";} return "ok"; }
            if (args.first()=="eval") {eval<<args.last();return "ok";}
            QJsonArray a{internal,lg}; if (duplicate) a.append(lg);
            return QJsonDocument(a).toJson();
        });
        b.scan(); QCOMPARE(b.displays.size(),1);
        b.test(0,0,1,1,1,true); QCOMPARE(b.seconds,20);
        QVERIFY(eval.last().contains("auto-left")); QCOMPARE(contents(),original);
        b.finish(false); QCOMPARE(contents(),original); QCOMPARE(reloads,1);
        b.test(0,0,1,1,1,true); b.seconds=1;
        QTRY_COMPARE(b.seconds,0); QCOMPARE(contents(),original); QCOMPARE(reloads,2);
        lg["mirrorOf"]="0"; b.scan(); b.test(0,0,1,1,1,true);
        QVERIFY(eval.at(eval.size()-2).contains("disabled = true"));
        QVERIFY(eval.last().contains("disabled = false"));
        lg["mirrorOf"]="none"; b.finish(false); b.scan();
        b.test(0,0,1,1,1,true); fail=true; b.finish(true); QCOMPARE(contents(),original);
        b.scan(); b.test(0,0,1,1,1,true); b.finish(true);
        auto saved=contents(); QVERIFY(saved.startsWith(original)); QVERIFY(saved.contains("auto-left"));
        QVERIFY(saved.contains("LG \\\"Ultra\\\" 123")); QVERIFY(saved.contains("local fallback = 1"));
        if (!QStandardPaths::findExecutable("luac").isEmpty())
            QCOMPARE(QProcess::execute("luac", {"-p",file.fileName()}),0);
        if (!QStandardPaths::findExecutable("lua").isEmpty()) {
            QProcess lua;
            lua.start("lua", {"-",file.fileName(),dir.path()});
            lua.write(R"LUA(
package.loaded["default.hypr.paths"] = {state_home=arg[2]}
local rules,events,closed = {},{},false
local name = 'LG "Ultra" 123'
o = {shell_succeeds=function() return closed end}
hl = {
  monitor=function(r) rules[r.output]=r end,
  get_monitors=function() return {{description=name,name="DP-7",is_mirror=false}} end,
  get_monitor=function() return true end,
  on=function(event,fn) events[event]=fn end,
  timer=function(fn) fn() end
}
dofile(arg[1])
assert(rules[""].mirror=="eDP-1")
assert(rules["desc:"..name].mirror=="" and rules["desc:"..name].position=="auto-left")
closed=true
dofile(arg[1])
events["config.reloaded"]()
assert(rules[""].mirror=="" and rules["eDP-1"].disabled)
)LUA");
            lua.closeWriteChannel(); QVERIFY(lua.waitForFinished(3000));
            QVERIFY2(lua.exitCode()==0, lua.readAllStandardError().constData());
        }
        lg["name"]="DP-4"; b.scan(); QCOMPARE(b.displays.first().toMap()["position"].toInt(),1);
        b.test(0,0,0,0,0,false); b.finish(true); QCOMPARE(contents(),saved);
        b.test(0,0,0,0,0,true); lg["description"]="Other"; b.finish(true); QCOMPARE(contents(),saved);
        duplicate=true; b.scan(); QVERIFY(b.displays.isEmpty());
        duplicate=false; internal["disabled"]=true; b.scan(); b.test(0,1,0,0,0,true); QCOMPARE(b.seconds,0);
        b.test(0,0,0,0,0,true); QCOMPARE(b.seconds,20);
        QVERIFY(file.open(QIODevice::Append)); file.write("-- unrelated edit"); file.close();
        b.finish(true); QCOMPARE(contents(),saved+"-- unrelated edit");
        b.scan(); QVERIFY(b.displays.isEmpty());
    }
    void parsersAndProfiles() {
        QCOMPARE(MonitorProfiles::parseDetection("Display 1\n I2C bus: /dev/i2c-7\n DRM connector: card0-DP-1\nMonitor: Demo\nInvalid display\nI2C bus: /dev/i2c-8\n").size(),2);
        QVERIFY(MonitorProfiles::parseValue("VCP 10 C 50 100","10")["current"].toInt()==50);
        for (const auto &s:{"VCP 10 C 200 100","VCP 10 C 1 0","VCP 10 C 1 99999","VCP 10 ERR","VCP 10 SNC x01"}) QVERIFY(MonitorProfiles::parseValue(s,"10").isEmpty());
        QVERIFY(!MonitorProfiles::validateProfile({}).isEmpty());
        Fixture f; MonitorProfiles backend(f.dir.filePath("store"),f.dir.path(),f.runner()); backend.refresh(); QTRY_VERIFY(!backend.busy()); QCOMPARE(backend.monitors().size(),1); QCOMPARE(backend.monitors()[0].toMap()["features"].toList().size(),2);
        backend.setTarget(0,"10",150); QVERIFY(!backend.dirty()); backend.linkBrightness(30); QVERIFY(backend.dirty()); backend.saveProfile("Reading"); QCOMPARE(f.writes,0); QCOMPARE(backend.profiles().size(),1);
        const auto path=f.dir.filePath("store/"+backend.profiles()[0].toMap()["file"].toString()); QVERIFY(MonitorProfiles::check(path).isEmpty());
        QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly)); auto p=QJsonDocument::fromJson(file.readAll()).object().toVariantMap(); p["schema"]="1"; QVERIFY(!MonitorProfiles::validateProfile(p).isEmpty());
        backend.refresh(); QTRY_VERIFY(!backend.busy()); QVERIFY(!backend.dirty()); backend.loadProfile(backend.profiles()[0].toMap()["file"].toString()); QVERIFY(backend.dirty()); QCOMPARE(f.writes,0);
    }
    void guardedApplyAndRecovery() {
        Fixture f; MonitorProfiles b(f.dir.filePath("store"),f.dir.path(),f.runner()); b.refresh(); QTRY_VERIFY(!b.busy()); b.setTarget(0,"10",25); b.apply(); QCOMPARE(f.writes,0); QVERIFY(b.preview());
        f.brightness=55; b.apply(); QTRY_VERIFY(!b.busy()); QCOMPARE(f.writes,0); QVERIFY(b.message().contains("nothing was applied"));
        b.refresh(); QTRY_VERIFY(!b.busy()); b.setTarget(0,"10",25); b.setTarget(0,"12",40); QVERIFY(b.preview()); f.reject=true; b.apply(); QTRY_VERIFY(!b.busy()); QCOMPARE(f.brightness,25); QCOMPARE(f.contrast,70); QVERIFY(b.message().contains("1 verified")); QVERIFY(b.stale());
        b.refresh(); QTRY_VERIFY(!b.busy()); b.loadProfile("previous.json"); QVERIFY(b.preview()); f.reject=false; b.apply(); QTRY_VERIFY(!b.busy()); QCOMPARE(f.brightness,55); QCOMPARE(f.contrast,70);
    }
    void hotplugAndMissingProfile() {
        Fixture f; MonitorProfiles b(f.dir.filePath("store"),f.dir.path(),f.runner()); b.refresh(); QTRY_VERIFY(!b.busy()); b.setTarget(0,"10",20); b.saveProfile("Dock"); auto file=b.profiles()[0].toMap()["file"].toString(); QVERIFY(b.preview()); b.invalidate(); b.apply(); QCOMPARE(f.writes,0); QVERIFY(b.stale());
        f.disconnected=true; b.refresh(); QTRY_VERIFY(!b.busy()); QVERIFY(b.monitors().isEmpty()); b.loadProfile(file); QVERIFY(b.message().contains("missing")); QCOMPARE(f.writes,0);
        f.disconnected=false; f.bus=9; b.refresh(); QTRY_VERIFY(!b.busy()); b.loadProfile(file); QVERIFY(b.preview()); b.apply(); QTRY_VERIFY(!b.busy()); QCOMPARE(f.brightness,20);
    }
    void cancelledScanAndIdentity() {
        Fixture f; auto token=std::make_shared<std::atomic_bool>(true); QVERIFY(!MonitorProfiles::scan(f.dir.path(),f.runner(),token).error.isEmpty());
        QFile::remove(f.dir.filePath("card0-DP-1/edid")); auto s=MonitorProfiles::scan(f.dir.path(),f.runner(),std::make_shared<std::atomic_bool>(false)); QVERIFY(s.monitors[0].toMap()["features"].toList().isEmpty());
    }
    void realWindow() {
        Fixture f; MonitorProfiles b(f.dir.filePath("store"),f.dir.path(),f.runner()); Theme theme(f.dir.path(),nullptr,"/bin/true",f.dir.filePath("socket")); Translator translator(f.dir.filePath("language")); QQmlApplicationEngine engine; QStringList warnings;
        connect(&engine,&QQmlEngine::warnings,this,[&](const QList<QQmlError>& errors){for(const auto &e:errors) warnings<<e.toString();});
        engine.rootContext()->setContextProperty("theme",&theme); engine.rootContext()->setContextProperty("translator",&translator); engine.rootContext()->setContextProperty("monitorProfiles",&b); engine.load(QUrl("qrc:/MonitorProfiles.qml"));
        QVERIFY(!engine.rootObjects().isEmpty()); auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first()); QVERIFY(QTest::qWaitForWindowExposed(window)); QTRY_VERIFY(!b.busy()); b.setTarget(0,"10",35);
        QTest::keyClick(window,Qt::Key_Return,Qt::ControlModifier); auto *dialog=window->findChild<QObject*>("monitorReviewDialog"); QVERIFY(dialog); QTRY_VERIFY(dialog->property("opened").toBool()); QCOMPARE(f.writes,0);
        QVERIFY(window->findChild<QObject*>("displayBehaviorDialog"));
        if(qEnvironmentVariableIsSet("CUTTLEFISH_TEST_CAPTURE")) { QTest::qWait(200); QVERIFY(window->grabWindow().save(qEnvironmentVariable("CUTTLEFISH_TEST_CAPTURE"))); }
        QTest::keyClick(window,Qt::Key_Escape); QTRY_VERIFY(!dialog->property("visible").toBool()); QCOMPARE(f.writes,0); auto *behavior=window->findChild<QObject*>("displayBehaviorDialog");
        QVERIFY(QMetaObject::invokeMethod(behavior,"open")); QTRY_VERIFY(behavior->property("opened").toBool());
        QTest::keyClick(window,Qt::Key_Escape); QTRY_VERIFY(!behavior->property("visible").toBool());
        QVERIFY2(warnings.isEmpty(),qPrintable(warnings.join('\n')));
    }
};
QTEST_MAIN(MonitorTests)
#include "monitorprofiles_tests.moc"
