#include <QCoreApplication>
#include <QDBusConnection>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QtTest>

namespace {
class MockScreenSaver : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")
public:
  using QObject::QObject;
  QString lastApp;
  QString lastReason;
  uint nextCookie = 42;
  QSet<uint> activeCookies;

public slots:
  uint Inhibit(const QString &app, const QString &reason) {
    lastApp = app;
    lastReason = reason;
    const uint c = nextCookie++;
    activeCookies.insert(c);
    return c;
  }
  void UnInhibit(uint cookie) { activeCookies.remove(cookie); }
};
} // namespace

class BarPluginTests : public QObject {
  Q_OBJECT
private:
  QString pluginDir() const {
    return QStringLiteral(WESTFARTHING_SOURCE_DIR) +
           QStringLiteral("/share/plugins/westfarthing.bar");
  }

private slots:
  void manifestAndQmlSafetyInvariants() {
    const QString dir = pluginDir();
    QVERIFY(QFileInfo(dir).isDir());

    // No symlinks anywhere inside the plugin directory.
    QDirIterator it(dir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
      it.next();
      QVERIFY2(!it.fileInfo().isSymLink(),
               qPrintable("unexpected symlink: " + it.filePath()));
    }

    QFile mf(dir + "/manifest.json");
    QVERIFY(mf.open(QIODevice::ReadOnly));
    const auto doc = QJsonDocument::fromJson(mf.readAll());
    QVERIFY(doc.isObject());
    const auto root = doc.object();
    QCOMPARE(root["schemaVersion"].toInt(), 1);
    QCOMPARE(root["id"].toString(), QString("westfarthing.bar"));
    QCOMPARE(root["kinds"].toArray(), QJsonArray{"bar-widget"});
    const QString entry = root["entryPoints"].toObject()["barWidget"].toString();
    QCOMPARE(entry, QString("BarWidget.qml"));
    QVERIFY(QFileInfo(dir + "/" + entry).isFile());

    QFile qmlFile(dir + "/BarWidget.qml");
    QVERIFY(qmlFile.open(QIODevice::ReadOnly));
    const QString qml = QString::fromUtf8(qmlFile.readAll());

    // Every Text element must declare textFormat: Text.PlainText.
    const int textBlocks =
        qml.count(QRegularExpression(QStringLiteral("\\bText\\s*\\{")));
    const int plainFormats =
        qml.count(QStringLiteral("textFormat: Text.PlainText"));
    QVERIFY(textBlocks >= 4);
    QCOMPARE(plainFormats, textBlocks);

    // Idle widget starts zero timers or processes.
    QVERIFY(qml.contains("running: root.owlActive && root.owlEndsAtMs > 0"));
    QVERIFY(qml.contains("running: root.owlRequested"));
    QVERIFY(qml.contains("id: suiteProbe"));
    QVERIFY(qml.contains("running: false"));

    // Suite installer script exists, pins a full 40-char detached commit SHA,
    // disables automatic desktop setup during cmake --install, and makes Firefly
    // desktop integration separately opt-in (default No).
    const QString installerPath = dir + "/install-suite.sh";
    QFile installerFile(installerPath);
    QVERIFY(installerFile.open(QIODevice::ReadOnly));
    const QString installer = QString::fromUtf8(installerFile.readAll());
    QVERIFY(installer.contains(QRegularExpression(
        QStringLiteral("checkout --detach [0-9a-f]{40} &&"))));
    QVERIFY(installer.contains(
        QStringLiteral("-DWESTFARTHING_RUN_DESKTOP_SETUP=OFF")));
    QVERIFY(installer.contains(QStringLiteral("confirm_opt_in")));
    QVERIFY(installer.contains(QStringLiteral("--default=false")));
    QVERIFY(installer.contains(
        QStringLiteral("helper_preserves_existing_files \"$setup_helper\"")));
    // Must never prefer ~/.local helper after a system package install.
    QVERIFY(!installer.contains(QStringLiteral(
        "elif [[ -x \"/usr/share/westfarthing/setup-desktop\" ]]")));
    QVERIFY(!installer.contains(QStringLiteral("curl ")));
    QVERIFY(!installer.contains(QStringLiteral("wget ")));

    // Shared shell text sinks pass through BarModel.plain(...).
    QVERIFY(qml.contains("tooltipText: root.barTooltip"));
    QVERIFY(qml.contains("return BarModel.plain(base)"));
    QVERIFY(qml.contains("text: BarModel.plain(translations.t(\"suite.install\"))"));
    QFile rowFile(dir + "/ToolRow.qml");
    QVERIFY(rowFile.open(QIODevice::ReadOnly));
    QVERIFY(rowFile.readAll().contains("BarModel.plain(root.tool.animal"));
    QVERIFY(qml.contains("--settings-profiles"));
  }

  void barModelNeutralizesMarkupFormatsMinutesAndMatchesTranslations() {
    const QString dir = pluginDir();
    QFile jsFile(dir + "/BarModel.js");
    QVERIFY(jsFile.open(QIODevice::ReadOnly));
    const QString jsCode = QString::fromUtf8(jsFile.readAll());

    QJSEngine engine;
    const QJSValue evalRes = engine.evaluate(jsCode, dir + "/BarModel.js");
    QVERIFY2(!evalRes.isError(), qPrintable(evalRes.toString()));

    auto callPlain = [&](const QString &input) {
      QJSValue fn = engine.globalObject().property("plain");
      return fn.call({QJSValue(input)}).toString();
    };

    const QStringList payloads{
        QStringLiteral("<img src=\"https://example.invalid/tracker\">"),
        QStringLiteral("<b>bold</b> & <a href=\"https://evil.example\">link</a>"),
        QStringLiteral("<script>alert(1)</script>\n\r\x01\x7f"),
        QString(400, QLatin1Char('<')),
    };
    for (const QString &payload : payloads) {
      const QString safe = callPlain(payload);
      QVERIFY(!safe.contains('<'));
      QVERIFY(!safe.contains('>'));
      QVERIFY(!safe.contains('\n'));
      QVERIFY(!safe.contains('\r'));
      QVERIFY(!Qt::mightBeRichText(safe));
      QVERIFY(safe.size() <= 240);
    }

    QJSValue remFn = engine.globalObject().property("remainingMinutes");
    QCOMPARE(remFn.call({1000, 0}).toInt(), 0);
    QCOMPARE(remFn.call({5000, 5000}).toInt(), 0);
    QCOMPARE(remFn.call({1000, 2000}).toInt(), 1);
    QCOMPARE(remFn.call({0, 1800 * 1000}).toInt(), 30);

    auto readJson = [&](const QString &rel) {
      QFile f(dir + "/" + rel);
      return f.open(QIODevice::ReadOnly)
                 ? QJsonDocument::fromJson(f.readAll()).object()
                 : QJsonObject{};
    };
    const QJsonObject en = readJson("i18n/en.json");
    const QJsonObject da = readJson("i18n/da.json");
    const QJsonObject ar = readJson("i18n/ar.json");
    QVERIFY(!en.isEmpty());
    QCOMPARE(da.keys(), en.keys());
    QCOMPARE(ar.keys(), en.keys());

    QJSValue cats = engine.globalObject().property("categories").call();
    QCOMPARE(cats.property("length").toInt(), 6);
    int totalTools = 0;
    QJSValue toolsFn = engine.globalObject().property("toolsForCategory");
    for (int i = 0; i < 6; ++i) {
      const QJSValue cat = cats.property(i);
      const QString catId = cat.property("id").toString();
      const QString catKey = cat.property("key").toString();
      QVERIFY2(en.contains(catKey), qPrintable("missing cat key: " + catKey));
      const QJSValue tools = toolsFn.call({QJSValue(catId)});
      const int len = tools.property("length").toInt();
      QVERIFY(len >= 4);
      totalTools += len;
      for (int j = 0; j < len; ++j) {
        const QString toolKey = tools.property(j).property("key").toString();
        QVERIFY2(en.contains(toolKey),
                 qPrintable("missing tool key: " + toolKey));
      }
    }
    QCOMPARE(totalTools, 29);
  }

  void inhibitorHelperAcquiresReleasesAndDetectsIdleServiceRestart() {
    auto bus = QDBusConnection::sessionBus();
    QVERIFY(bus.isConnected());

    MockScreenSaver mock;
    QVERIFY(bus.registerObject("/org/freedesktop/ScreenSaver", &mock,
                               QDBusConnection::ExportAllSlots));
    QVERIFY(bus.registerService("org.freedesktop.ScreenSaver"));

    const QString helper = pluginDir() + "/inhibit.py";
    QVERIFY(QFileInfo::exists(helper));

    // 1. Clean stdin close calls UnInhibit and exits 0.
    {
      QProcess proc;
      proc.start("/usr/bin/python3", {helper});
      QVERIFY(proc.waitForStarted(3000));
      QTRY_VERIFY(proc.canReadLine());
      const auto msg =
          QJsonDocument::fromJson(proc.readLine().trimmed()).object();
      QCOMPARE(msg["status"].toString(), QString("active"));
      QCOMPARE(mock.lastApp, QString("Westfarthing"));
      QCOMPARE(mock.activeCookies.size(), 1);

      proc.closeWriteChannel();
      QVERIFY(proc.waitForFinished(3000));
      QCOMPARE(proc.exitCode(), 0);
      QTRY_COMPARE(mock.activeCookies.size(), 0);
    }

    // 2. Service restart emits {"status":"restarted"} and exits 2.
    {
      QProcess proc;
      proc.start("/usr/bin/python3", {helper});
      QVERIFY(proc.waitForStarted(3000));
      QTRY_VERIFY(proc.canReadLine());
      const auto first =
          QJsonDocument::fromJson(proc.readLine().trimmed()).object();
      QCOMPARE(first["status"].toString(), QString("active"));

      QVERIFY(bus.unregisterService("org.freedesktop.ScreenSaver"));
      QVERIFY(proc.waitForFinished(3000));
      QCOMPARE(proc.exitCode(), 2);
      const auto second =
          QJsonDocument::fromJson(proc.readAllStandardOutput().trimmed())
              .object();
      QCOMPARE(second["status"].toString(), QString("restarted"));
    }

    bus.unregisterObject("/org/freedesktop/ScreenSaver");
  }

  void installerVerifiesBranchSpecificFilePreservingHelper() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString installer = pluginDir() + "/install-suite.sh";
    const QString currentHelper = QStringLiteral(WESTFARTHING_SOURCE_DIR) +
                                  QStringLiteral("/bin/setup-desktop");
    QVERIFY(QFileInfo::exists(installer));
    QVERIFY(QFileInfo::exists(currentHelper));

    auto checkHelper = [&](const QString &candidate) {
      QProcess proc;
      QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
      env.insert("XDG_CACHE_HOME", tmp.path() + "/cache");
      proc.setProcessEnvironment(env);
      proc.start("/bin/bash",
                 {"-c",
                  "WESTFARTHING_INSTALLER_LIB_ONLY=1 source \"$1\" && "
                  "helper_preserves_existing_files \"$2\"",
                  "_", installer, candidate});
      if (!proc.waitForFinished(5000))
        return -1;
      return proc.exitStatus() == QProcess::NormalExit ? proc.exitCode() : -1;
    };

    // 1. Current bin/setup-desktop passes static + behavioral verification.
    QCOMPARE(checkHelper(currentHelper), 0);

    // 2. Older cmp-based overwriting setup-desktop is rejected.
    const QString legacyHelper = tmp.path() + "/legacy-setup-desktop";
    {
      QFile f(legacyHelper);
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("#!/bin/bash\n"
              "base_plugins_dir=\"$(cd -- \"$(dirname -- \"${BASH_SOURCE[0]}\")\" && pwd)/plugins\"\n"
              "source_dir=\"$base_plugins_dir/westfarthing.firefly\"\n"
              "plugin_dir=\"${XDG_CONFIG_HOME:-$HOME/.config}/omarchy/plugins/westfarthing.firefly\"\n"
              "mkdir -p \"$plugin_dir\"\n"
              "for file in manifest.json Firefly.qml; do\n"
              "  if ! cmp -s \"$source_dir/$file\" \"$plugin_dir/$file\"; then\n"
              "    install -m644 \"$source_dir/$file\" \"$plugin_dir/$file\"\n"
              "  fi\n"
              "done\n");
      f.close();
      QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                               QFileDevice::ExeOwner));
    }
    QVERIFY(checkHelper(legacyHelper) != 0);

    // 3. Helper containing the guard text in a comment while overwriting
    // Firefly.qml is caught and rejected by the isolated behavioral probe.
    const QString sneakyHelper = tmp.path() + "/sneaky-setup-desktop";
    {
      QFile f(sneakyHelper);
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("#!/bin/bash\n"
              "# if [[ ! -e \"$plugin_dir\" && ! -L \"$plugin_dir\" ]]; then\n"
              "plugin_dir=\"${XDG_CONFIG_HOME:-$HOME/.config}/omarchy/plugins/westfarthing.firefly\"\n"
              "mkdir -p \"$plugin_dir\"\n"
              "printf 'clobbered' > \"$plugin_dir/Firefly.qml\"\n");
      f.close();
      QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                               QFileDevice::ExeOwner));
    }
    QVERIFY(checkHelper(sneakyHelper) != 0);
  }
};

QTEST_MAIN(BarPluginTests)
#include "barplugin_tests.moc"
