#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QQuickItem>
#include "desktopsettings.h"
#include "profilebundle.h"
#include "desktoppreservation.h"
#include "launcherconfig.h"
#include "portalfilepicker.h"
#include "theme.h"
#include "translator.h"
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

class DesktopSettingsTests : public QObject {
    Q_OBJECT
    static QQuickItem *item(QQuickItem *parent, const QString &name) {
        if (parent->objectName() == name) return parent;
        for (auto *child : parent->childItems()) if (auto *found = item(child, name)) return found;
        return nullptr;
    }
    static void put(const QString &path, const QByteArray &bytes) {
        QDir().mkpath(QFileInfo(path).absolutePath()); QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); QCOMPARE(f.write(bytes), bytes.size());
    }
    static DesktopSettings::Paths paths(const QString &root) {
        return {root + "/stock", root + "/themes", root + "/current", root + "/config", root + "/state", root + "/store", root + "/apps", {root + "/system-apps"}};
    }
    static QJsonObject palette() {
        QJsonObject p{{"mode", "dark"}}; for (const auto &key : DesktopSettings::colorKeys()) p[key] = "#123456"; return p;
    }
    static QJsonObject settings() {
        return {{"font", "Test Mono"}, {"textSize",12}, {"corners","theme"}, {"barPosition","top"}, {"barBackground","none"},
            {"gapsIn",5}, {"gapsOut",10}, {"borderWidth",2}, {"noGaps",false}, {"filesShortcut",false},
            {"fileManager","folio.desktop"}, {"pdf","papers.desktop"}, {"video","mpv.desktop"}, {"image","omaview.desktop"},
            {"browser","chrome"}, {"terminal","foot"}, {"editor","code"}};
    }
    static DesktopSettings::Runner runner(const DesktopSettings::Paths &paths, QJsonObject &state, QStringList &writes, bool &failBar) {
        return [&, paths](const QString &program, const QStringList &args) -> DesktopSettings::Reply {
            auto reply = [](const QString &value) { return DesktopSettings::Reply{true, value.toUtf8(), {}}; };
            if (program == "omarchy") {
                if (args == QStringList{"font", "list"}) return reply("Test Mono\nOther Mono\n");
                if (args == QStringList{"font", "current"}) return reply(state["font"].toString());
                if (args.mid(0,2) == QStringList{"theme", "set"}) { writes << args.join(' '); put(paths.current + "/theme.name", args[2].toUtf8()); return reply(""); }
                QString key; int index = 2;
                if (args.mid(0,2) == QStringList{"font", "set"}) key = "font";
                if (args.mid(0,2) == QStringList{"bar", "position"}) key = "barPosition";
                if (args.mid(0,2) == QStringList{"bar", "background"}) key = "barBackground";
                if (args.mid(0,2) == QStringList{"hyprland", "corners"}) key = "corners";
                if (args.mid(0,3) == QStringList{"display", "text", "size"}) { key = "textSize"; index = 3; }
                if (args.value(0) == "default") key = args.value(1);
                if (key.isEmpty()) return {false, {}, "Unexpected command"};
                if (args.size() == index) return reply(key == "textSize" ? "text size: " + QString::number(state[key].toInt()) + " px" : state[key].toString());
                writes << args.join(' '); state[key] = key == "textSize" ? QJsonValue(args[index].toInt()) : QJsonValue(args[index]);
                if (key == "barBackground" && failBar) return {false, {}, "Simulated partial failure"};
                return reply("");
            }
            if (program == "xdg-mime") {
                const auto mime = args.last();
                const auto key = QMap<QString,QString>{{"inode/directory","fileManager"},{"application/pdf","pdf"},{"video/mp4","video"},{"image/png","image"}}.value(mime);
                if (args[0] == "query") return reply(state[key].toString());
                writes << args.join(' '); state[key] = args[1]; return reply("");
            }
            if (program == "hyprctl") {
                if (args.value(0) == "-j") {
                    const auto key = QMap<QString,QString>{{"general:gaps_in","gapsIn"},{"general:gaps_out","gapsOut"},{"general:border_size","borderWidth"}}.value(args.last());
                    return {true, QJsonDocument(QJsonObject{{"int",state[key]}}).toJson(), {}};
                }
                if (args.value(0) == "reload") {
                    writes << "reload";
                    QFile f(paths.config + "/hypr/looknfeel.lua"); const QString text = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
                    for (const auto &pair : QList<QPair<QString,QString>>{{"gaps_in","gapsIn"},{"gaps_out","gapsOut"},{"border_size","borderWidth"}}) {
                        const auto match = QRegularExpression(pair.first + " = ([0-9]+)").match(text);
                        state[pair.second] = match.hasMatch() ? match.captured(1).toInt() : settings()[pair.second].toInt();
                    }
                }
                return reply("");
            }
            return {false, {}, "Unexpected program"};
        };
    }
private slots:
    void paletteValidationAndRoundtrip() {
        auto p = palette(); QVERIFY(DesktopSettings::validatePalette(p).isEmpty());
        QTemporaryDir dir; put(dir.path() + "/colors.toml", DesktopSettings::paletteToml(p));
        QString error; QCOMPARE(DesktopSettings::readPalette(dir.path() + "/colors.toml", error), p); QVERIFY(error.isEmpty());
        p["accent"] = "#123456\n"; QVERIFY(!DesktopSettings::validatePalette(p).isEmpty());
        p = palette(); p.remove("green"); QVERIFY(!DesktopSettings::validatePalette(p).isEmpty());
        put(dir.path() + "/colors.toml", "mode = \"dark\"\nmode = \"light\"\n");
        error.clear(); DesktopSettings::readPalette(dir.path() + "/colors.toml", error); QVERIFY(!error.isEmpty());
    }
    void themeCopyApplyRestoreAndConflict() {
        QTemporaryDir dir; const auto p = paths(dir.path());
        put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette()));
        put(p.stockThemes + "/original/neovim.lua", "error('must not copy')");
        put(p.current + "/theme.name", "original\n");
        QStringList calls;
        DesktopSettings model(p, [&](const QString &program, const QStringList &args) {
            calls << program + " " + args.join(' ');
            if (args.mid(0,2) == QStringList{"theme", "set"}) put(p.current + "/theme.name", args[2].toUtf8());
            return DesktopSettings::Reply{true, {}, {}};
        });
        model.loadTheme("original"); QTRY_VERIFY(!model.busy()); QVERIFY(!model.dirty());
        model.setColor("accent", "#abcdef"); QVERIFY(model.dirty());
        model.previewApply(); QVERIFY(model.review().isEmpty());
        model.saveTheme("../bad"); QVERIFY(!model.busy());
        model.saveTheme("evening"); QTRY_VERIFY(!model.busy());
        QCOMPARE(model.themeName(), QString("bowerbird-evening")); QVERIFY(!model.dirty());
        QVERIFY(!QFileInfo::exists(p.userThemes + "/bowerbird-evening/neovim.lua"));
        QString error; QCOMPARE(DesktopSettings::readPalette(p.stockThemes + "/original/colors.toml", error), palette());
        model.saveTheme("evening"); QTRY_VERIFY(!model.busy()); QVERIFY(!model.message().isEmpty());
        model.previewApply(); QTRY_VERIFY(!model.busy()); QVERIFY(!model.review().isEmpty());
        QCOMPARE(calls.size(), 0); model.clearReview(); model.apply(); QVERIFY(!model.busy());
        model.previewApply(); QTRY_VERIFY(!model.busy()); model.apply(); QTRY_VERIFY(!model.busy());
        QCOMPARE(calls.size(), 1); QVERIFY(model.canRestore());
        model.previewRestore(); QTRY_VERIFY(!model.busy()); model.restore(); QTRY_VERIFY(!model.busy());
        QCOMPARE(calls.size(), 2); QVERIFY(!model.canRestore());
        model.previewApply(); QTRY_VERIFY(!model.busy()); put(p.current + "/theme.name", "external"); model.apply(); QTRY_VERIFY(!model.busy());
        QCOMPARE(calls.size(), 2); QVERIFY(model.message().contains("changed"));
    }
    void desktopTransactionAndPartialFailure() {
        QTemporaryDir dir; const auto p = paths(dir.path()); auto state = settings(); QStringList writes; bool failBar = false;
        put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette())); put(p.current + "/theme.name", "original");
        put(p.config + "/hypr/looknfeel.lua", "-- user settings remain\n");
        DesktopSettings model(p, runner(p, state, writes, failBar));
        model.loadTheme("original"); QTRY_VERIFY(!model.busy()); model.refreshSettings(); QTRY_VERIFY(!model.busy());
        QVERIFY2(model.settingsReady(), qPrintable(model.message()));
        model.setSetting("gapsIn", 8); model.setSetting("barPosition", "bottom");
        model.previewApply(); QTRY_VERIFY(!model.busy()); QVERIFY2(!model.review().isEmpty(), qPrintable(model.message()));
        QVERIFY(writes.isEmpty()); model.apply(); QTRY_VERIFY(!model.busy()); QCOMPARE(state["gapsIn"].toInt(), 8); QCOMPARE(state["barPosition"].toString(), QString("bottom"));
        QVERIFY(model.canRestore());
        // Simulate a process exit after applying but before recording verification.
        QFile journal(p.store + "/restore.json"); QVERIFY(journal.open(QIODevice::ReadOnly));
        auto interrupted = QJsonDocument::fromJson(journal.readAll()).object(); journal.close();
        interrupted["pending"] = true; interrupted.remove("expected"); put(journal.fileName(), QJsonDocument(interrupted).toJson());
        model.previewRestore(); QTRY_VERIFY(!model.busy()); QVERIFY2(!model.review().isEmpty(), qPrintable(model.message()));
        model.restore(); QTRY_VERIFY(!model.busy()); QCOMPARE(state["gapsIn"].toInt(), 5); QCOMPARE(state["barPosition"].toString(), QString("top"));
        QFile f(p.config + "/hypr/looknfeel.lua"); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(f.readAll(), QByteArray("-- user settings remain\n"));
        failBar = true; model.setSetting("barBackground", "opaque"); model.previewApply(); QTRY_VERIFY(!model.busy()); model.apply(); QTRY_VERIFY(!model.busy());
        QVERIFY(model.message().contains("failure")); QVERIFY(model.canRestore());
        failBar = false; model.previewRestore(); QTRY_VERIFY(!model.busy()); model.restore(); QTRY_VERIFY(!model.busy());
        QCOMPARE(state["barBackground"].toString(), QString("none")); QVERIFY(!model.canRestore());
    }
    void desktopValidationAndExternalEdit() {
        auto s = settings(); QString error;
        auto original = QByteArray("-- custom\n"); const auto edited = DesktopSettings::geometryConfig(original, s, error);
        QVERIFY(error.isEmpty()); QVERIFY(edited.startsWith(original));
        QCOMPARE(DesktopSettings::geometryConfig(edited, s, error), edited);
        s["textSize"] = 999; QVERIFY(!DesktopSettings::validateSettings(s).isEmpty());
        s = settings(); s["font"] = "bad\nfont"; QVERIFY(!DesktopSettings::validateSettings(s).isEmpty());
        s = settings(); s["surprise"] = "value"; QVERIFY(!DesktopSettings::validateSettings(s).isEmpty());
        DesktopSettings::geometryConfig("-- BEGIN WESTFARTHING BOWERBIRD\n", settings(), error); QVERIFY(!error.isEmpty());
    }
    void oversizedRestorePointCannotApply() {
        QTemporaryDir dir; const auto p = paths(dir.path()); auto state = settings(); QStringList writes; bool failBar = false;
        put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette())); put(p.current + "/theme.name", "original");
        put(p.config + "/hypr/looknfeel.lua", QByteArray("-- ") + QByteArray(800000, 'x') + "\n");
        DesktopSettings model(p, runner(p, state, writes, failBar));
        model.loadTheme("original"); QTRY_VERIFY(!model.busy()); model.refreshSettings(); QTRY_VERIFY(!model.busy());
        model.setSetting("gapsIn", 8); model.previewApply(); QTRY_VERIFY(!model.busy()); QVERIFY(!model.review().isEmpty());
        model.apply(); QTRY_VERIFY(!model.busy()); QVERIFY(model.message().contains("too large")); QVERIFY(writes.isEmpty()); QVERIFY(!model.canRestore());
    }
    void launcherVisibilityAndSafeCreation() {
        QTemporaryDir dir; const auto p = paths(dir.path());
        const QByteArray source("[Desktop Entry]\nType=Application\nName=Example\nExec=/bin/true\n");
        put(p.appRoots[0] + "/example.desktop", source);
        QString error; auto plan = LauncherConfig::plan(p.apps, p.appRoots, {{"example.desktop",false}}, error);
        QVERIFY(error.isEmpty()); QCOMPARE(plan.size(), 1); QVERIFY(!QFileInfo::exists(p.apps + "/example.desktop"));
        QVERIFY(LauncherConfig::apply(p.apps, plan, false, error)); QVERIFY(LauncherConfig::matches(p.apps, plan, true));
        QFile original(p.appRoots[0] + "/example.desktop"); QVERIFY(original.open(QIODevice::ReadOnly)); QCOMPARE(original.readAll(), source);
        QVERIFY(LauncherConfig::apply(p.apps, plan, true, error)); QVERIFY(!QFileInfo::exists(p.apps + "/example.desktop"));
        QVERIFY(LauncherConfig::apply(p.apps, plan, false, error)); put(p.apps + "/example.desktop", source + "Comment=external\n");
        QVERIFY(!LauncherConfig::apply(p.apps, plan, true, error));
        error.clear(); LauncherConfig::plan(p.apps, p.appRoots, {{"../bad.desktop",false}}, error); QVERIFY(!error.isEmpty());
        error.clear(); QVERIFY(LauncherConfig::create(p.apps, "Example shortcut", "/bin/true", "\"a b\" \"$(touch never)\"", false, error));
        QVERIFY(!QFileInfo::exists(dir.path() + "/never"));
        const auto files = QDir(p.apps).entryList({"westfarthing-custom-*.desktop"}, QDir::Files); QCOMPARE(files.size(), 1);
        QFile custom(p.apps + "/" + files[0]); QVERIFY(custom.open(QIODevice::ReadOnly)); QVERIFY(custom.readAll().contains("Terminal=false"));
        QVERIFY(!LauncherConfig::create(p.apps, "bad\nExec=evil", "/bin/true", "", false, error));
    }

    void profileRoundtripImportAndNoOverwrite() {
        QTemporaryDir dir; const auto p = paths(dir.path()); auto state = settings(); QStringList writes; bool failBar = false;
        put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette())); put(p.current + "/theme.name", "original");
        DesktopSettings model(p, runner(p, state, writes, failBar));
        model.loadTheme("original"); QTRY_VERIFY(!model.busy()); model.refreshSettings(); QTRY_VERIFY(!model.busy());
        model.setSetting("barPosition", "bottom"); model.saveProfile("work"); QTRY_VERIFY(!model.busy());
        QVERIFY2(model.profiles().contains("work"), qPrintable(model.message())); QVERIFY(writes.isEmpty());
        const auto source = QUrl::fromLocalFile(p.store + "/profiles/work.json");
        QVERIFY(DesktopSettings::checkProfile(source)["valid"].toBool());
        QProcess cli; auto environment = QProcessEnvironment::systemEnvironment(); environment.remove("DISPLAY"); environment.remove("WAYLAND_DISPLAY"); cli.setProcessEnvironment(environment);
        cli.start(QCoreApplication::applicationDirPath() + "/westfarthing", {"settings-check", "--json", "--", source.toLocalFile()});
        QVERIFY(cli.waitForFinished()); QCOMPARE(cli.exitCode(), 0); QVERIFY(QJsonDocument::fromJson(cli.readAllStandardOutput()).object()["valid"].toBool());
        model.setSetting("barPosition", "left"); model.saveProfile("work"); QTRY_VERIFY(!model.busy());
        QVERIFY(model.message().contains("exists"));
        model.duplicateProfile("work", "play"); QTRY_VERIFY(!model.busy()); QVERIFY(model.profiles().contains("play"));
        model.loadProfile("work"); QTRY_VERIFY(!model.busy()); QCOMPARE(model.settings()["barPosition"].toString(), QString("bottom")); QVERIFY(writes.isEmpty());
        QDir().mkpath(dir.path() + "/exports"); model.exportProfile("work", QUrl::fromLocalFile(dir.path() + "/exports")); QTRY_VERIFY(!model.busy());
        const auto files = QDir(dir.path() + "/exports").entryList({"*.json"}, QDir::Files); QCOMPARE(files.size(), 1);
        model.importProfile(QUrl::fromLocalFile(dir.path() + "/exports/" + files[0])); QTRY_VERIFY(!model.busy()); QCOMPARE(model.profiles().size(), 3);
        auto bad = DesktopSettings::checkProfile(source)["profile"].toObject(); bad["shellCommand"] = "touch /tmp/never";
        QVERIFY(!DesktopSettings::validateProfile(bad).isEmpty());
        bad.remove("shellCommand"); bad["visibility"] = QJsonObject{{"../evil.desktop",true}}; QVERIFY(!DesktopSettings::validateProfile(bad).isEmpty());
        model.removeProfile("play"); QTRY_VERIFY(!model.busy()); QVERIFY(!model.profiles().contains("play"));
    }
    void bundledProfileExportImportAndRestore() {
        QTemporaryDir dir; const auto p = paths(dir.path()); auto state = settings(); QStringList writes; bool failBar = false;
        put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette())); put(p.current + "/theme.name", "original");
        put(p.stockThemes + "/original/backgrounds/picture.png", "wallpaper bytes");
        put(p.config + "/hypr/bindings.lua", "-- user shortcuts\n");
        put(p.apps + "/westfarthing-custom-example.desktop", "[Desktop Entry]\nType=Application\nName=Example\nExec=/bin/true\n");
        const auto wow = dir.path() + "/wow/_retail_";
        put(wow + "/WTF/Config.wtf", "SET gxWindow 1\n"); put(wow + "/Interface/AddOns/Example/init.lua", "-- addon\n");
        DesktopSettings model(p, runner(p, state, writes, failBar));
        model.loadTheme("original"); QTRY_VERIFY(!model.busy()); model.refreshSettings(); QTRY_VERIFY(!model.busy());
        model.setWowFolder(QUrl::fromLocalFile(wow)); model.setProperty("bundleWow", true);
        model.saveProfile("portable"); QTRY_VERIFY(!model.busy()); QVERIFY2(model.profiles().contains("portable"), qPrintable(model.message()));
        const auto saved = p.store + "/profiles/portable.json";
        const auto checked = DesktopSettings::checkProfile(QUrl::fromLocalFile(saved));
        QVERIFY2(checked["valid"].toBool(), qPrintable(checked["error"].toString()));
        QCOMPARE(checked["profile"].toObject()["schema"].toInt(), 3);
        QCOMPARE(checked["profile"].toObject()["assets"].toArray().size(), 5);
        const auto exports = dir.path() + "/exports"; QDir().mkpath(exports);
        model.exportProfile("portable", QUrl::fromLocalFile(exports)); QTRY_VERIFY(!model.busy());
        const auto folders = QDir(exports).entryList(QDir::Dirs | QDir::NoDotAndDotDot); QCOMPARE(folders.size(), 1);
        const auto exported = exports + '/' + folders[0] + "/profile.json";
        QVERIFY(DesktopSettings::checkProfile(QUrl::fromLocalFile(exported))["valid"].toBool());
        model.duplicateProfile("portable", "second"); QTRY_VERIFY(!model.busy()); QVERIFY(model.profiles().contains("second"));
        model.removeProfile("portable"); QTRY_VERIFY(!model.busy()); QVERIFY(!QFileInfo::exists(ProfileBundle::filesPath(saved)));
        model.importProfile(QUrl::fromLocalFile(exported)); QTRY_VERIFY(!model.busy()); QVERIFY(model.profiles().contains("portable"));
        put(wow + "/WTF/Config.wtf", "old"); QFile::remove(wow + "/Interface/AddOns/Example/init.lua");
        model.previewProfileFiles("portable"); QTRY_VERIFY(!model.busy()); QVERIFY2(model.fileReviewReady(), qPrintable(model.message()));
        model.restoreProfileFiles(false); QVERIFY(!model.busy()); QVERIFY(!model.canUndoFiles());
        model.restoreProfileFiles(true); QTRY_VERIFY(!model.busy()); QVERIFY2(model.canUndoFiles(), qPrintable(model.message()));
        QFile config(wow + "/WTF/Config.wtf"); QVERIFY(config.open(QIODevice::ReadOnly)); QCOMPARE(config.readAll(), QByteArray("SET gxWindow 1\n")); config.close();
        model.undoProfileFiles(); QTRY_VERIFY(!model.busy()); QVERIFY2(!model.canUndoFiles(), qPrintable(model.message()));
        QVERIFY(config.open(QIODevice::ReadOnly)); QCOMPARE(config.readAll(), QByteArray("old")); config.close();
        QFile::remove(p.stockThemes + "/original/colors.toml");
        model.loadProfile("portable"); QTRY_VERIFY(!model.busy());
        QVERIFY2(model.themeName().startsWith("bowerbird-profile-"), qPrintable(model.message()));
        model.previewProfileFiles("portable"); QTRY_VERIFY(!model.busy());
        QVERIFY2(model.fileReviewReady(), qPrintable(model.message()));
        QVERIFY(model.fileReview().join('\n').contains("/backgrounds/" + model.themeName() + "/"));
        QVERIFY(writes.isEmpty());
    }

    void windowLoadsAndEditsWithoutApplying() {
        QTemporaryDir dir; const auto p = paths(dir.path()); auto state = settings(); QStringList writes; bool failBar = false;
        put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette())); put(p.current + "/theme.name", "original");
        put(p.appRoots[0] + "/claude-code-url-handler.desktop", "[Desktop Entry]\nType=Application\nName=Claude Code URL Handler\nExec=/bin/true\nNoDisplay=true\n");
        put(p.appRoots[0] + "/westfarthing-cuttlefish.desktop", "[Desktop Entry]\nType=Application\nName=Cuttlefish\nExec=/bin/true\n");
        put(dir.path() + "/language", "en");
        DesktopSettings model(p, runner(p, state, writes, failBar));
        Theme theme(dir.path() + "/empty", nullptr, "/bin/false", dir.path() + "/no-socket");
        Translator translator(dir.path() + "/language"); PortalFilePicker importPicker, exportPicker;
        QQmlApplicationEngine engine; QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) { for (const auto &e : errors) warnings.append(e.toString()); });
        engine.rootContext()->setContextProperty("desktopSettings", &model);
        engine.rootContext()->setContextProperty("theme", &theme); engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("settingsImportPicker", &importPicker); engine.rootContext()->setContextProperty("settingsExportPicker", &exportPicker);
        engine.load(QUrl("qrc:/DesktopSettings.qml")); QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects()[0]); QVERIFY(window); QTRY_VERIFY(!model.busy());
        QTRY_VERIFY(item(window->contentItem(), "palette_accent")); auto *hex = item(window->contentItem(), "palette_accent");
        hex->forceActiveFocus(); QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier); for (const char key : QByteArray("#abcdef")) QTest::keyClick(window, key);
        QCOMPARE(model.palette()["accent"].toString(), QString("#abcdef")); model.discardEdits();
        QTest::keyClick(window, Qt::Key_2, Qt::ControlModifier); QTRY_VERIFY(!model.busy());
        model.setSetting("barPosition", "bottom");
        auto click = [window](QObject *object) {
            auto *item = qobject_cast<QQuickItem *>(object); QVERIFY(item);
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, item->mapToScene(QPointF(item->width()/2, item->height()/2)).toPoint());
        };
        click(item(window->contentItem(), "reviewSettings")); QTRY_VERIFY(!model.busy());
        auto *dialog = window->findChild<QObject *>("settingsConfirmation"); QVERIFY(dialog); QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(writes.isEmpty()); QVERIFY(QMetaObject::invokeMethod(dialog, "reject")); QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(model.review().isEmpty()); QVERIFY(writes.isEmpty());
        click(item(window->contentItem(), "reviewSettings")); QTRY_VERIFY(!model.busy()); QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(dialog, "accept")); QTRY_VERIFY(!model.busy()); QCOMPARE(state["barPosition"].toString(), QString("bottom"));
        QTRY_VERIFY(!dialog->property("visible").toBool()); click(item(window->contentItem(), "restoreSettings"));
        QTRY_VERIFY(!model.busy()); QTRY_VERIFY(dialog->property("visible").toBool()); QVERIFY(QMetaObject::invokeMethod(dialog, "accept")); QTRY_VERIFY(!model.busy());
        QCOMPARE(state["barPosition"].toString(), QString("top")); writes.clear();
        QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier); QTRY_VERIFY(!model.busy());
        QTest::keyClick(window, Qt::Key_4, Qt::ControlModifier); QTRY_VERIFY(!model.busy());
        QTest::keyClick(window, Qt::Key_5, Qt::ControlModifier); QTRY_VERIFY(!model.busy());
        QVERIFY(!model.dirty());

        // Bundled files have a separate real dialog and explicit trust consent.
        put(p.config + "/hypr/bindings.lua", "-- saved shortcut\n");
        model.saveProfile("ui-bundle"); QTRY_VERIFY(!model.busy());
        put(p.config + "/hypr/bindings.lua", "-- old shortcut\n");
        model.previewProfileFiles("ui-bundle"); QTRY_VERIFY(!model.busy());
        auto *fileDialog = window->findChild<QObject *>("fileRestoreConfirmation"); QVERIFY(fileDialog);
        QTRY_VERIFY(fileDialog->property("visible").toBool());
        auto *trust = item(window->contentItem(), "trustProfileFiles"); QVERIFY(trust);
        QVERIFY(!trust->property("checked").toBool());
        QTest::qWait(150); window->grabWindow().save("/tmp/westfarthing-bundled-restore-test.png");
        click(trust); QVERIFY(trust->property("checked").toBool());
        QVERIFY(QMetaObject::invokeMethod(fileDialog, "accept")); QTRY_VERIFY(!model.busy());
        QTRY_VERIFY(!fileDialog->property("visible").toBool()); QVERIFY(model.canUndoFiles());
        model.undoProfileFiles(); QTRY_VERIFY(!model.busy()); QVERIFY(!model.canUndoFiles());
        QVERIFY(writes.isEmpty());

        // Case-only HEX input, invalid/no-op setting updates, and same-value launcher toggles stay clean.
        model.setColor("accent", "  #123456  ");
        QVERIFY(!model.dirty());
        model.setSetting("barPosition", QVariant());
        model.setSetting("barPosition", "top");
        QVERIFY(!model.dirty());
        model.setLauncherVisible("westfarthing-cuttlefish.desktop", true);
        QVERIFY(!model.dirty());

        // Closing without changes never opens the discard prompt.
        auto *discardDialog = window->findChild<QObject *>("settingsDiscard");
        QVERIFY(discardDialog);
        QVERIFY(!discardDialog->property("visible").toBool());

        // Making a real edit, attempting to close, and choosing Discard clears dirty state for future reopens.
        model.setLauncherVisible("westfarthing-cuttlefish.desktop", false);
        QVERIFY(model.dirty());
        window->close();
        QTRY_VERIFY(discardDialog->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(discardDialog, "discarded"));
        QVERIFY(!model.dirty());
        window->show();
        QVERIFY(!window->property("allowClose").toBool());
        QVERIFY(!model.dirty());

        QVERIFY(writes.isEmpty()); QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        window->close();
    }

    void preservationPolicyAndSchema2ProfileTests() {
        auto policy = DesktopPreservation::defaultPolicy();
        QVERIFY(DesktopPreservation::validatePolicy(policy).isEmpty());

        // Reject flag-injection package names, unknown fields, and non-repo protectedPackages.
        auto bad = policy;
        bad["protectedPackages"] = QJsonArray{QJsonObject{
            {"name", "-Syu"}, {"source", "repo"}, {"repository", "extra"},
            {"label", "Evil"}, {"desktopEntry", ""}, {"executable", ""}
        }};
        QVERIFY(!DesktopPreservation::validatePolicy(bad).isEmpty());

        bad = policy;
        bad["protectedPackages"] = QJsonArray{QJsonObject{
            {"name", "aur-app"}, {"source", "foreign"}, {"repository", ""},
            {"label", "AUR App"}, {"desktopEntry", ""}, {"executable", ""}
        }};
        QVERIFY(!DesktopPreservation::validatePolicy(bad).isEmpty());

        bad = policy;
        bad["shellHook"] = "touch /tmp/never";
        QVERIFY(!DesktopPreservation::validatePolicy(bad).isEmpty());

        // Verify package identity resolution ("repo" vs "foreign" vs "unmanaged") even when
        // a user visibility override exists in ~/.local/share/applications/.
        QTemporaryDir dir;
        const auto p = paths(dir.path());
        const auto pp = DesktopPreservation::fromSettingsPaths(p);
        QDir().mkpath(pp.binPaths.first());
        put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette()));
        put(p.current + "/theme.name", "original");
        put(p.appRoots[0] + "/org.gnome.Nautilus.desktop", "[Desktop Entry]\nType=Application\nName=Files\nExec=nautilus\nMimeType=inode/directory;\n");
        put(p.appRoots[0] + "/folio.desktop", "[Desktop Entry]\nType=Application\nName=Folio\nExec=folio\nMimeType=inode/directory;\n");
        put(p.appRoots[0] + "/aur-viewer.desktop", "[Desktop Entry]\nType=Application\nName=AUR Viewer\nExec=aur-viewer\nMimeType=image/png;\n");
        put(p.apps + "/org.gnome.Nautilus.desktop", "[Desktop Entry]\nNoDisplay=true\nType=Application\nName=Files\nExec=nautilus\n");
        put(pp.binPaths.first() + "/nautilus", "#!/bin/sh\nexit 0\n");
        QFile::setPermissions(pp.binPaths.first() + "/nautilus", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        put(pp.binPaths.first() + "/folio", "#!/bin/sh\nexit 0\n");
        QFile::setPermissions(pp.binPaths.first() + "/folio", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        put(pp.binPaths.first() + "/strata", "#!/bin/sh\nexit 0\n");
        QFile::setPermissions(pp.binPaths.first() + "/strata", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

        auto state = settings();
        state["fileManager"] = "org.gnome.Nautilus.desktop";
        QStringList writes;
        bool failBar = false;
        auto baseRun = runner(p, state, writes, failBar);
        auto fullRun = [&](const QString &program, const QStringList &args) -> DesktopSettings::Reply {
            if (program == "pacman") {
                if (args == QStringList{"-Sl"})
                    return {true, "omarchy folio 0.8.4-1 [installed]\nextra nautilus 51.2-1 [installed]\n", {}};
                if (args == QStringList{"-Qq"})
                    return {true, "folio\nnautilus\naur-viewer\n", {}};
                if (args.value(0) == "-Qo") {
                    QByteArray out;
                    for (const auto &arg : args) {
                        if (arg.endsWith("/org.gnome.Nautilus.desktop"))
                            out += arg.toUtf8() + " is owned by nautilus 51.2-1\n";
                        else if (arg.endsWith("/folio.desktop"))
                            out += arg.toUtf8() + " is owned by folio 0.8.4-1\n";
                        else if (arg.endsWith("/aur-viewer.desktop"))
                            out += arg.toUtf8() + " is owned by aur-viewer 1.0-1\n";
                    }
                    return {!out.isEmpty(), out, {}};
                }
                if (args.value(0) == "-Qlq")
                    return {true, "/usr/bin/" + args.value(1).toUtf8() + "\n", {}};
            }
            if (program == "systemctl")
                return {true, {}, {}};
            return baseRun(program, args);
        };

        const auto cat = DesktopPreservation::queryCatalog(pp, fullRun);
        QVERIFY(cat.pacmanAvailable);
        const auto nautPkg = DesktopPreservation::resolvePackageForApp(pp, cat, fullRun, "org.gnome.Nautilus.desktop", "nautilus", "nautilus");
        QCOMPARE(nautPkg["source"].toString(), QString("repo"));
        QCOMPARE(nautPkg["repository"].toString(), QString("extra"));
        QCOMPARE(nautPkg["name"].toString(), QString("nautilus"));

        const auto aurPkg = DesktopPreservation::resolvePackageForApp(pp, cat, fullRun, "aur-viewer.desktop", "", "aur-viewer");
        QCOMPARE(aurPkg["source"].toString(), QString("foreign"));
        QCOMPARE(aurPkg["repository"].toString(), QString(""));

        const auto strataPkg = DesktopPreservation::resolvePackageForApp(pp, cat, fullRun, "westfarthing-strata.desktop", "", "strata");
        QCOMPARE(strataPkg["source"].toString(), QString("unmanaged"));

        // Schema-2 profile save, CLI check, and load staging into draft.
        DesktopSettings model(p, fullRun);
        model.loadTheme("original"); QTRY_VERIFY(!model.busy());
        model.refreshSettings(); QTRY_VERIFY(!model.busy());
        model.setRoleProtected("fileManager", true);
        model.setFilesShortcutProtected(true);
        QVERIFY(model.dirty());
        QVERIFY(model.isRoleProtected("fileManager"));
        QVERIFY(model.isPackageProtected("nautilus"));
        QVERIFY(model.isFilesShortcutProtected());

        model.setProperty("bundleWallpapers", false); model.setProperty("bundleShortcuts", false); // Exercise legacy schema 2 explicitly.
        model.saveProfile("keep-nautilus"); QTRY_VERIFY(!model.busy());
        const auto profilePath = p.store + "/profiles/keep-nautilus.json";
        const auto checked = DesktopSettings::checkProfile(QUrl::fromLocalFile(profilePath));
        QVERIFY2(checked["valid"].toBool(), qPrintable(checked["error"].toString()));
        QCOMPARE(checked["profile"].toObject()["schema"].toInt(), 2);

        // Headless CLI validation for both settings-check (schema 2) and settings-preserve-check.
        const auto presFile = dir.path() + "/preservation-sample.json";
        put(presFile, QJsonDocument(checked["profile"].toObject()["preservation"].toObject()).toJson());
        for (const auto &cmd : {QStringList{"settings-check", "--json", "--", profilePath},
                                QStringList{"settings-preserve-check", "--json", "--", presFile}}) {
            QProcess cli;
            auto env = QProcessEnvironment::systemEnvironment();
            env.remove("DISPLAY"); env.remove("WAYLAND_DISPLAY");
            cli.setProcessEnvironment(env);
            cli.start(QCoreApplication::applicationDirPath() + "/westfarthing", cmd);
            QVERIFY(cli.waitForFinished());
            QCOMPARE(cli.exitCode(), 0);
            QVERIFY(QJsonDocument::fromJson(cli.readAllStandardOutput()).object()["valid"].toBool());
        }

        // Discard draft, then load schema-2 profile and confirm protection pins stage into draft.
        model.discardEdits();
        QVERIFY(!model.isRoleProtected("fileManager"));
        model.loadProfile("keep-nautilus"); QTRY_VERIFY(!model.busy());
        QVERIFY(model.isRoleProtected("fileManager"));
        QVERIFY(model.isPackageProtected("nautilus"));
        QVERIFY(model.isFilesShortcutProtected());
        QVERIFY(model.dirty());
    }

    void updateCompletionBarrierAndHookFdHygiene() {
        QTemporaryDir dir;
        const auto p = paths(dir.path());
        auto pp = DesktopPreservation::fromSettingsPaths(p);
        pp.executable = QCoreApplication::applicationDirPath() + "/westfarthing";
        QDir().mkpath(QFileInfo(pp.pacmanLockPath).absolutePath());
        QDir().mkpath(QFileInfo(pp.omarchyLockPath).absolutePath());
        QDir().mkpath(pp.procRoot + "/999999");

        // 1. pacman db.lck blocks reconciliation.
        put(pp.pacmanLockPath, "");
        QString reason;
        QVERIFY(DesktopPreservation::isUpdateInProgress(pp, &reason));
        QCOMPARE(reason, QString("pacman-db-lock"));
        QFile::remove(pp.pacmanLockPath);

        // 2. Active omarchy-update-aur-pkgs process in procRoot blocks reconciliation.
        put(pp.procRoot + "/999999/comm", "omarchy-update-aur-pkgs\n");
        QVERIFY(DesktopPreservation::isUpdateInProgress(pp, &reason));
        QVERIFY(reason.contains("omarchy-update-aur-pkgs"));
        QDir(pp.procRoot + "/999999").removeRecursively();

        // 3. Exclusive flock on omarchy-update.lock blocks waitForUpdateCompletion until unlocked.
        put(pp.omarchyLockPath, "");
        const int lockFd = ::open(QFile::encodeName(pp.omarchyLockPath).constData(), O_RDWR | O_CLOEXEC);
        QVERIFY(lockFd >= 0);
        QCOMPARE(::flock(lockFd, LOCK_EX | LOCK_NB), 0);
        QVERIFY(DesktopPreservation::isUpdateInProgress(pp, &reason));
        QCOMPARE(reason, QString("omarchy-update-lock"));

        DesktopPreservation::WaitOptions fastWait;
        fastWait.maxWaitMs = 90;
        fastWait.pollIntervalMs = 20;
        fastWait.quietWindowMs = 30;
        QVERIFY(!DesktopPreservation::waitForUpdateCompletion(pp, fastWait, &reason));

        // Release the lock asynchronously and verify waitForUpdateCompletion succeeds once clear.
        auto *releaser = QThread::create([lockFd] {
            QThread::msleep(60);
            ::flock(lockFd, LOCK_UN);
            ::close(lockFd);
        });
        releaser->start();
        fastWait.maxWaitMs = 1500;
        fastWait.quietWindowMs = 40;
        QVERIFY(DesktopPreservation::waitForUpdateCompletion(pp, fastWait, &reason));
        releaser->wait();
        delete releaser;

        // 4. Verify generated hook script closes inherited OMARCHY_UPDATE_LOCK_FD (> 2).
        const auto hookPath = dir.path() + "/hook.sh";
        // Write a minimal hook using a harmless sleeping command instead of systemctl so we can prove
        // the background child does not keep FD 9 locked when the parent closes FD 9.
        auto script = DesktopPreservation::hookScript("/bin/true", "post-update");
        QVERIFY(!script.isEmpty());
        script.replace("systemctl --user show-environment", "false");
        script.replace("setsid \"/bin/true\" settings-reconcile --wait --notify", "sleep 2");
        put(hookPath, script);
        QFile::setPermissions(hookPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

        QProcess bash;
        bash.start("bash", {"-c",
            QString("exec 9>\"%1\"; flock -n 9 || exit 11; export OMARCHY_UPDATE_LOCK_FD=9; \"%2\"; exec 9>&-; flock -n \"%1\" -c true")
                .arg(pp.omarchyLockPath, hookPath)});
        QVERIFY(bash.waitForFinished(4000));
        QCOMPARE(bash.exitCode(), 0);
    }

    void nautilusReconcileSelectiveScopeAndRecovery() {
        QTemporaryDir dir;
        const auto p = paths(dir.path());
        const auto pp = DesktopPreservation::fromSettingsPaths(p);
        QDir().mkpath(pp.binPaths.first());
        put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette()));
        put(p.current + "/theme.name", "original");
        put(p.config + "/hypr/looknfeel.lua",
            "-- custom user line\n"
            "-- BEGIN WESTFARTHING BOWERBIRD\n"
            "hl.config({ general = { gaps_in = 7, gaps_out = 10, border_size = 2 } })\n"
            "-- Bowerbird files shortcut\n"
            "o.rebind(\"SUPER + SHIFT + F\", \"File manager\", \"xdg-open ~\")\n"
            "-- END WESTFARTHING BOWERBIRD\n");
        put(p.appRoots[0] + "/org.gnome.Nautilus.desktop", "[Desktop Entry]\nType=Application\nName=Files (Nautilus)\nExec=nautilus\nMimeType=inode/directory;\n");
        put(p.appRoots[0] + "/thunar.desktop", "[Desktop Entry]\nType=Application\nName=Thunar\nExec=thunar\nMimeType=inode/directory;\n");
        put(pp.binPaths.first() + "/nautilus", "#!/bin/sh\nexit 0\n");
        QFile::setPermissions(pp.binPaths.first() + "/nautilus", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        put(pp.binPaths.first() + "/thunar", "#!/bin/sh\nexit 0\n");
        QFile::setPermissions(pp.binPaths.first() + "/thunar", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        put(pp.pacmanLogPath, "[2026-12-09T20:00:00-0500] [ALPM] transaction completed\n");

        auto state = settings();
        state["gapsIn"] = 7;
        state["filesShortcut"] = true;
        state["fileManager"] = "org.gnome.Nautilus.desktop";
        QSet<QString> installed{"nautilus", "thunar", "google-chrome", "foot", "visual-studio-code-bin"};
        QStringList writes;
        QStringList pacmanInstalls;
        QStringList notifications;
        bool failBar = false;
        auto baseRun = runner(p, state, writes, failBar);

        auto simRunner = [&](const QString &program, const QStringList &args) -> DesktopSettings::Reply {
            if (program == "pacman") {
                if (args == QStringList{"-Sl"})
                    return {true, "extra nautilus 51.2-1\nextra thunar 4.20.0-1\n", {}};
                if (args == QStringList{"-Qq"})
                    return {true, QStringList(installed.begin(), installed.end()).join('\n').toUtf8() + "\n", {}};
                if (args.value(0) == "-Si") {
                    const auto pkg = args.value(1);
                    if (pkg == "nautilus" || pkg == "thunar")
                        return {true, QString("Repository : extra\nName : %1\nConflicts With : None\nReplaces : None\nProvides : None\n").arg(pkg).toUtf8(), {}};
                    return {false, {}, "not found"};
                }
                if (args.value(0) == "-Sp")
                    return {true, args.last().toUtf8() + "\n", {}};
                if (args.value(0) == "-Qo") {
                    QByteArray out;
                    for (const auto &a : args) {
                        if (a.endsWith("/org.gnome.Nautilus.desktop") && installed.contains("nautilus"))
                            out += a.toUtf8() + " is owned by nautilus 51.2-1\n";
                        else if (a.endsWith("/thunar.desktop") && installed.contains("thunar"))
                            out += a.toUtf8() + " is owned by thunar 4.20.0-1\n";
                    }
                    return {!out.isEmpty(), out, {}};
                }
                if (args.value(0) == "-Qlq")
                    return {true, "/usr/bin/" + args.value(1).toUtf8() + "\n", {}};
            }
            if (program == "sudo" && args.mid(0, 4) == QStringList{"pacman", "-S", "--needed", "--"}) {
                for (int i = 4; i < args.size(); ++i) {
                    pacmanInstalls << args[i];
                    installed.insert(args[i]);
                    put(pp.binPaths.first() + "/" + args[i], "#!/bin/sh\nexit 0\n");
                    QFile::setPermissions(pp.binPaths.first() + "/" + args[i], QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
                }
                return {true, {}, {}};
            }
            if (program == "systemctl")
                return {true, {}, {}};
            if (program == "notify-send") {
                notifications << args.join(' ');
                return {true, {}, {}};
            }
            return baseRun(program, args);
        };

        // 1. User protects ONLY fileManager (Nautilus) and filesShortcut (Super+Shift+F) via Bowerbird.
        DesktopSettings model(p, simRunner);
        model.loadTheme("original"); QTRY_VERIFY(!model.busy());
        model.refreshSettings(); QTRY_VERIFY(!model.busy());
        model.setRoleProtected("fileManager", true);
        model.setFilesShortcutProtected(true);
        model.previewApply(); QTRY_VERIFY(!model.busy());
        QVERIFY(!model.review().isEmpty());
        model.apply(); QTRY_VERIFY(!model.busy());
        QVERIFY2(model.message().contains("applied"), qPrintable(model.message()));

        // Managed hooks and systemd user units were generated.
        QVERIFY(QFileInfo::exists(p.config + "/omarchy/hooks/post-update.d/westfarthing-preserve"));
        QVERIFY(QFileInfo::exists(p.config + "/omarchy/hooks/post-boot.d/westfarthing-preserve"));
        QVERIFY(QFileInfo::exists(p.config + "/systemd/user/westfarthing-preserve.path"));
        QVERIFY(QFileInfo::exists(p.config + "/systemd/user/westfarthing-preserve.service"));

        // 2. Simulate an Omarchy update that removes nautilus, switches fileManager -> thunar.desktop,
        // strips Super+Shift+F from looknfeel.lua, AND changes unpinned browser (chrome -> firefox)
        // and unpinned barPosition (top -> bottom).
        installed.remove("nautilus");
        QFile::remove(pp.binPaths.first() + "/nautilus");
        state["fileManager"] = "thunar.desktop";
        state["browser"] = "firefox";
        state["barPosition"] = "bottom";
        put(p.config + "/hypr/looknfeel.lua",
            "-- custom user line\n"
            "-- BEGIN WESTFARTHING BOWERBIRD\n"
            "hl.config({ general = { gaps_in = 7, gaps_out = 10, border_size = 2 } })\n"
            "-- END WESTFARTHING BOWERBIRD\n");
        put(pp.pacmanLogPath,
            "[2026-12-09T20:00:00-0500] [ALPM] transaction completed\n"
            "[2026-12-09T21:30:00-0500] [ALPM] transaction completed\n");
        put(p.state + "/migrations/1794330979.sh", "");
        writes.clear();

        // 3. Unattended post-update reconcile detects missing nautilus, does NOT apply missing default,
        // does NOT touch unpinned browser/barPosition, and sends notification / flags requiresInstall.
        DesktopPreservation::ReconcileOptions bgOpts;
        bgOpts.notify = true;
        bgOpts.trigger = "post-update";
        const auto bgResult = DesktopPreservation::reconcile(pp, simRunner, bgOpts);
        QVERIFY(bgResult["ok"].toBool());
        const auto bgReport = bgResult["report"].toObject();
        QVERIFY(bgReport["requiresInstall"].toBool());
        QCOMPARE(state["fileManager"].toString(), QString("thunar.desktop"));
        QCOMPARE(state["browser"].toString(), QString("firefox"));
        QCOMPARE(state["barPosition"].toString(), QString("bottom"));
        QCOMPARE(notifications.size(), 1);

        // Calling automatic reconcile again on the same cursor does not loop or re-notify.
        const auto secondBg = DesktopPreservation::reconcile(pp, simRunner, bgOpts);
        QCOMPARE(secondBg["skipped"].toString(), QString("up-to-date"));
        QCOMPARE(notifications.size(), 1);

        // 4. User clicks "Reinstall in terminal…" -> runInteractiveInstall installs nautilus (--needed),
        // keeps thunar installed, restores org.gnome.Nautilus.desktop and Super+Shift+F (keeping gaps_in = 7),
        // and leaves unpinned browser & barPosition untouched!
        QCOMPARE(DesktopPreservation::runInteractiveInstall(pp, simRunner), 0);
        QCOMPARE(pacmanInstalls, QStringList{"nautilus"});
        QVERIFY(installed.contains("thunar"));
        QVERIFY(installed.contains("nautilus"));
        QCOMPARE(state["fileManager"].toString(), QString("org.gnome.Nautilus.desktop"));
        QCOMPARE(state["browser"].toString(), QString("firefox"));
        QCOMPARE(state["barPosition"].toString(), QString("bottom"));

        QFile lookAfter(p.config + "/hypr/looknfeel.lua");
        QVERIFY(lookAfter.open(QIODevice::ReadOnly));
        const auto lookText = lookAfter.readAll();
        QVERIFY(lookText.contains("gaps_in = 7"));
        QVERIFY(lookText.contains("-- Bowerbird files shortcut\n"));

        // 5. Simulate interrupted recovery: package already reinstalled, pendingReconcile still true,
        // default drifted before Phase B finished. Next post-boot reconcile converges cleanly.
        state["fileManager"] = "thunar.desktop";
        QString enqErr;
        QVERIFY(DesktopPreservation::enqueuePending(pp, "post-boot", enqErr));
        pacmanInstalls.clear();
        const auto bootRec = DesktopPreservation::reconcile(pp, simRunner, {});
        QVERIFY(bootRec["ok"].toBool());
        QVERIFY(pacmanInstalls.isEmpty());
        QCOMPARE(state["fileManager"].toString(), QString("org.gnome.Nautilus.desktop"));
        QVERIFY(bootRec["report"].toObject()["attention"].toArray().isEmpty());
    }

    void nautilusFolioFileConflictAndIntentionalRemoval() {
        QTemporaryDir dir;
        const auto p = paths(dir.path());
        const auto pp = DesktopPreservation::fromSettingsPaths(p);
        QDir().mkpath(pp.binPaths.first());
        put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette()));
        put(p.current + "/theme.name", "original");
        put(p.appRoots[0] + "/org.gnome.Nautilus.desktop", "[Desktop Entry]\nType=Application\nName=Files (Nautilus)\nExec=nautilus\nMimeType=inode/directory;\n");
        put(p.appRoots[0] + "/folio.desktop", "[Desktop Entry]\nType=Application\nName=Folio\nExec=folio\nMimeType=inode/directory;\n");
        put(pp.binPaths.first() + "/folio", "#!/bin/sh\nexit 0\n");
        QFile::setPermissions(pp.binPaths.first() + "/folio", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

        // Simulate Folio owning /usr/share/dbus-1/services/org.freedesktop.FileManager1.service in sysroot.
        const auto dbusServiceHostPath = pp.rootPrefix + "/usr/share/dbus-1/services/org.freedesktop.FileManager1.service";
        put(dbusServiceHostPath, "[D-BUS Service]\nName=org.freedesktop.FileManager1\nExec=/usr/bin/folio --dbus\n");
        put(pp.pacmanLogPath, "[2026-12-09T21:45:00-0500] [ALPM] transaction completed\n");

        auto state = settings();
        state["fileManager"] = "folio.desktop";
        QSet<QString> installed{"folio"};
        QStringList writes;
        QStringList sudoCalls;
        QStringList terminalCalls;
        bool failBar = false;
        auto baseRun = runner(p, state, writes, failBar);

        auto conflictRunner = [&](const QString &program, const QStringList &args) -> DesktopSettings::Reply {
            if (program == "pacman") {
                if (args == QStringList{"-Sl"})
                    return {true, "omarchy folio 0.8.4-1 [installed]\nextra nautilus 51.2-1\n", {}};
                if (args == QStringList{"-Qq"})
                    return {true, QStringList(installed.begin(), installed.end()).join('\n').toUtf8() + "\n", {}};
                if (args.value(0) == "-Si")
                    return {true, QString("Repository : extra\nName : %1\nConflicts With : None\n").arg(args.value(1)).toUtf8(), {}};
                if (args.value(0) == "-Sp")
                    return {true, args.last().toUtf8() + "\n", {}};
                if (args.value(0) == "-Qo") {
                    QByteArray out;
                    for (const auto &a : args) {
                        if (a.endsWith("org.freedesktop.FileManager1.service") && installed.contains("folio"))
                            out += a.toUtf8() + " is owned by folio 0.8.4-1\n";
                        else if (a.endsWith("folio.desktop") && installed.contains("folio"))
                            out += a.toUtf8() + " is owned by folio 0.8.4-1\n";
                        else if (a.endsWith("org.gnome.Nautilus.desktop") && installed.contains("nautilus"))
                            out += a.toUtf8() + " is owned by nautilus 51.2-1\n";
                    }
                    return {!out.isEmpty(), out, {}};
                }
                if (args.value(0) == "-Qlq")
                    return {true, "/usr/share/dbus-1/services/org.freedesktop.FileManager1.service\n", {}};
            }
            if (program == "sudo") {
                sudoCalls << args.join(' ');
                if (args == QStringList{"pacman", "-R", "--", "folio"}) {
                    installed.remove("folio");
                    QFile::remove(dbusServiceHostPath);
                    return {true, {}, {}};
                }
                if (args == QStringList{"pacman", "-S", "--needed", "--", "nautilus"}) {
                    installed.insert("nautilus");
                    put(pp.binPaths.first() + "/nautilus", "#!/bin/sh\nexit 0\n");
                    QFile::setPermissions(pp.binPaths.first() + "/nautilus", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
                    return {true, {}, {}};
                }
                return {false, {}, "unexpected sudo"};
            }
            if (program == "xdg-terminal-exec") {
                terminalCalls << args.join(' ');
                return {true, {}, {}};
            }
            if (program == "systemctl")
                return {true, {}, {}};
            return baseRun(program, args);
        };

        // Write active policy protecting Nautilus.
        auto policy = DesktopPreservation::defaultPolicy();
        policy["enabled"] = true;
        policy["protectedDefaults"] = QJsonObject{
            {"fileManager", QJsonObject{
                {"id", "org.gnome.Nautilus.desktop"},
                {"label", "Files (Nautilus)"},
                {"executable", "nautilus"},
                {"desktopEntry", "org.gnome.Nautilus.desktop"},
                {"package", QJsonObject{{"name", "nautilus"}, {"source", "repo"}, {"repository", "extra"}}}
            }}
        };
        policy["protectedPackages"] = QJsonArray{QJsonObject{
            {"name", "nautilus"}, {"source", "repo"}, {"repository", "extra"},
            {"label", "Files (Nautilus)"}, {"desktopEntry", "org.gnome.Nautilus.desktop"}, {"executable", "nautilus"}
        }};
        QString err;
        QVERIFY(DesktopPreservation::writePolicy(pp, policy, err));

        // 1. Unattended reconciliation detects the undeclared FileManager1.service collision,
        // refuses --overwrite, keeps folio installed, and keeps fileManager = folio.desktop.
        const auto rec = DesktopPreservation::reconcile(pp, conflictRunner, {});
        QVERIFY(rec["ok"].toBool());
        QVERIFY(sudoCalls.isEmpty());
        QVERIFY(installed.contains("folio"));
        QCOMPARE(state["fileManager"].toString(), QString("folio.desktop"));
        const auto att = rec["report"].toObject()["attention"].toArray();
        QVERIFY(!att.isEmpty());
        QCOMPARE(att.first().toObject()["code"].toString(), QString("package-file-conflict"));
        QCOMPARE(att.first().toObject()["conflictingPackage"].toString(), QString("folio"));
        QVERIFY(att.first().toObject()["canReplaceInTerminal"].toBool());

        // 2. Unauthorized pair is rejected; user-confirmed pair replaces folio with nautilus and restores default.
        QCOMPARE(DesktopPreservation::runInteractiveConflictReplace(pp, conflictRunner, "nautilus", "systemd"), 1);
        QVERIFY(sudoCalls.isEmpty());

        QCOMPARE(DesktopPreservation::runInteractiveConflictReplace(pp, conflictRunner, "nautilus", "folio"), 0);
        QCOMPARE(sudoCalls.size(), 2);
        QCOMPARE(sudoCalls[0], QString("pacman -R -- folio"));
        QCOMPARE(sudoCalls[1], QString("pacman -S --needed -- nautilus"));
        QCOMPARE(state["fileManager"].toString(), QString("org.gnome.Nautilus.desktop"));

        // 3. Intentional "Remove and stop protecting": unpins policy on disk BEFORE opening omarchy pkg drop,
        // and subsequent updates do NOT reinstall nautilus.
        DesktopSettings model(p, conflictRunner);
        model.loadTheme("original"); QTRY_VERIFY(!model.busy());
        model.refreshSettings(); QTRY_VERIFY(!model.busy());
        QVERIFY(model.isPackageProtected("nautilus"));
        model.removeAndStopProtecting("nautilus", "folio.desktop");
        QTRY_VERIFY(!model.busy());
        QVERIFY(!model.isPackageProtected("nautilus"));
        QVERIFY(!model.isRoleProtected("fileManager"));
        QCOMPARE(terminalCalls, QStringList{"-- omarchy pkg drop nautilus"});

        installed.remove("nautilus");
        QFile::remove(pp.binPaths.first() + "/nautilus");
        put(pp.pacmanLogPath,
            "[2026-12-09T21:45:00-0500] [ALPM] transaction completed\n"
            "[2026-12-09T22:00:00-0500] [ALPM] transaction completed\n");
        const auto afterDrop = DesktopPreservation::reconcile(pp, conflictRunner, {});
        QVERIFY(afterDrop["ok"].toBool());
        QVERIFY(afterDrop["report"].toObject()["detected"].toArray().isEmpty());
    }

    void preservationQmlUiAndRtlFlow() {
        for (const QString &lang : {QString("en"), QString("ar")}) {
            QTemporaryDir dir;
            const auto p = paths(dir.path());
            const auto pp = DesktopPreservation::fromSettingsPaths(p);
            QDir().mkpath(pp.binPaths.first());
            put(p.stockThemes + "/original/colors.toml", DesktopSettings::paletteToml(palette()));
            put(p.current + "/theme.name", "original");
            put(p.appRoots[0] + "/org.gnome.Nautilus.desktop", "[Desktop Entry]\nType=Application\nName=Files (Nautilus)\nExec=nautilus\nMimeType=inode/directory;\n");
            put(p.appRoots[0] + "/folio.desktop", "[Desktop Entry]\nType=Application\nName=Folio\nExec=folio\nMimeType=inode/directory;\n");
            put(pp.binPaths.first() + "/nautilus", "#!/bin/sh\nexit 0\n");
            QFile::setPermissions(pp.binPaths.first() + "/nautilus", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
            put(pp.binPaths.first() + "/folio", "#!/bin/sh\nexit 0\n");
            QFile::setPermissions(pp.binPaths.first() + "/folio", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
            put(dir.path() + "/language", lang.toUtf8());

            // Pre-seed an unacknowledged conflict report to test banner & report dialog rendering.
            auto seededState = DesktopPreservation::defaultState();
            seededState["latestReport"] = QJsonObject{
                {"id", "rep1"},
                {"timestamp", "2026-12-09T22:00:00Z"},
                {"trigger", "post-update"},
                {"acknowledged", false},
                {"requiresInstall", false},
                {"detected", QJsonArray{QJsonObject{{"kind", "package-removed"}, {"target", "nautilus"}, {"detail", "Missing nautilus"}}}},
                {"restored", QJsonArray{}},
                {"attention", QJsonArray{QJsonObject{
                    {"code", "package-file-conflict"},
                    {"target", "nautilus"},
                    {"conflictingPackage", "folio"},
                    {"canReplaceInTerminal", true},
                    {"message", "Conflict on FileManager1.service"}
                }}}
            };
            QString sErr;
            QVERIFY(DesktopPreservation::writeState(pp, seededState, sErr));

            auto state = settings();
            state["fileManager"] = "org.gnome.Nautilus.desktop";
            QStringList writes;
            QStringList terminalCalls;
            bool failBar = false;
            auto baseRun = runner(p, state, writes, failBar);
            auto uiRunner = [&](const QString &program, const QStringList &args) -> DesktopSettings::Reply {
                if (program == "pacman") {
                    if (args == QStringList{"-Sl"})
                        return {true, "omarchy folio 0.8.4-1 [installed]\nextra nautilus 51.2-1 [installed]\n", {}};
                    if (args == QStringList{"-Qq"})
                        return {true, "folio\nnautilus\n", {}};
                    if (args.value(0) == "-Qo") {
                        QByteArray out;
                        for (const auto &a : args) {
                            if (a.endsWith("org.gnome.Nautilus.desktop")) out += a.toUtf8() + " is owned by nautilus 51.2-1\n";
                            else if (a.endsWith("folio.desktop")) out += a.toUtf8() + " is owned by folio 0.8.4-1\n";
                        }
                        return {!out.isEmpty(), out, {}};
                    }
                    if (args.value(0) == "-Qlq")
                        return {true, "/usr/bin/" + args.value(1).toUtf8() + "\n", {}};
                }
                if (program == "systemctl")
                    return {true, {}, {}};
                if (program == "xdg-terminal-exec") {
                    terminalCalls << args.join(' ');
                    return {true, {}, {}};
                }
                return baseRun(program, args);
            };

            DesktopSettings model(p, uiRunner);
            Theme theme(dir.path() + "/empty", nullptr, "/bin/false", dir.path() + "/no-socket");
            Translator translator(dir.path() + "/language");
            QCoreApplication::installTranslator(&translator);
            if (lang == "ar") QGuiApplication::setLayoutDirection(Qt::RightToLeft);
            else QGuiApplication::setLayoutDirection(Qt::LeftToRight);

            PortalFilePicker importPicker, exportPicker;
            QQmlApplicationEngine engine;
            QStringList warnings;
            connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
                for (const auto &e : errors) warnings.append(e.toString());
            });
            engine.rootContext()->setContextProperty("desktopSettings", &model);
            engine.rootContext()->setContextProperty("theme", &theme);
            engine.rootContext()->setContextProperty("translator", &translator);
            engine.rootContext()->setContextProperty("settingsImportPicker", &importPicker);
            engine.rootContext()->setContextProperty("settingsExportPicker", &exportPicker);
            engine.load(QUrl("qrc:/DesktopSettings.qml"));
            QVERIFY(!engine.rootObjects().isEmpty());
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects()[0]);
            QVERIFY(window);
            QTRY_VERIFY(!model.busy());

            // Attention banner is visible and opens the preservation report dialog.
            auto *banner = item(window->contentItem(), "preservationAttentionBanner");
            QVERIFY(banner);
            QVERIFY(banner->isVisible());

            auto *reportDlg = window->findChild<QObject *>("preservationReportDialog");
            QVERIFY(reportDlg);
            QVERIFY(QMetaObject::invokeMethod(reportDlg, "open"));
            QTRY_VERIFY(reportDlg->property("visible").toBool());
            auto *reportContent = qobject_cast<QQuickItem *>(reportDlg->property("contentItem").value<QObject *>());
            QVERIFY(reportContent);
            QTRY_VERIFY(item(reportContent, "replaceConflict_nautilus"));
            QVERIFY(item(reportContent, "stopProtecting_nautilus"));
            QVERIFY(QMetaObject::invokeMethod(reportDlg, "close"));
            QTRY_VERIFY(!reportDlg->property("visible").toBool());

            // Switch to Default apps tab (Ctrl+3), pin fileManager, Review & Apply.
            QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier);
            QTRY_VERIFY(!model.busy());
            QTRY_VERIFY(item(window->contentItem(), "preserveRole_fileManager"));
            model.setRoleProtected("fileManager", true);
            QVERIFY(model.dirty());
            model.previewApply();
            QTRY_VERIFY(!model.busy());
            auto *confirmDlg = window->findChild<QObject *>("settingsConfirmation");
            QVERIFY(confirmDlg);
            QTRY_VERIFY(confirmDlg->property("visible").toBool());
            QVERIFY(QMetaObject::invokeMethod(confirmDlg, "accept"));
            QTRY_VERIFY(!model.busy());
            QVERIFY(!model.dirty());
            QVERIFY(QFileInfo::exists(p.store + "/preservation.json"));

            // Switch to Applications tab (Ctrl+4) and verify launcher visibility vs package protection separation.
            QTest::keyClick(window, Qt::Key_4, Qt::ControlModifier);
            QTRY_VERIFY(!model.busy());
            model.setLauncherVisible("org.gnome.Nautilus.desktop", false);
            QVERIFY(model.isPackageProtected("nautilus"));
            model.discardEdits();

            QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
            window->close();
            QGuiApplication::setLayoutDirection(Qt::LeftToRight);
            QCoreApplication::removeTranslator(&translator);
        }
    }

};
QTEST_MAIN(DesktopSettingsTests)
#include "desktopsettings_tests.moc"
