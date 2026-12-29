#include "crosscomputerinput.h"
#include "mouseutilities.h"
#include "commandpalette.h"
#include "textextractor.h"
#include "shortcutguide.h"
#include "suiteregistry.h"
#include "presentationtools.h"
#include "croppreview.h"
#include "screencapture.h"
#include "screenruler.h"
// Westfarthing — small desktop tools, starting with Awake.

#include <QApplication>
#include <QDBusConnection>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <QJsonDocument>
#include <QTextStream>
#include <QPalette>
#include <QCommandLineParser>
#include <QPointer>
#include <QProcess>
#include <QFileInfo>
#include <QJsonObject>
#include "desktopsettings.h"
#include "desktoppreservation.h"
#include "environmentprofiles.h"
#include "hostseditor.h"
#include "themescheduler.h"
#include "registrypreview.h"
#include "monitorprofiles.h"
#include "workspaceprofiles.h"
#include "workspacescene.h"
#include "windowlayouts.h"
#include "windowswitcher.h"
#include "windowpinning.h"
#include "keyboardmanager.h"
#include "accentpicker.h"
#include "accentcatalog.h"
#include "layoutgeometry.h"
#include "commandhelper.h"
#include "rename.h"
#include "imageresizer.h"
#include "filetemplates.h"
#include "fileinspector.h"
#include "clipboardtools.h"
#include "quickpreview.h"
#include <QDir>
#include "colortools.h"
#include <QFile>
#include <QStringDecoder>
#include "portalfilepicker.h"

#include "backend.h"
#include "theme.h"
#include "translator.h"
#include "tray.h"

int main(int argc, char *argv[]) {
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "accents") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "Print JSON (the default)"});
        parser.addOption({"query", "Search characters", "query"}); parser.addPositionalArgument("command", "accents"); parser.process(app);
        if (parser.positionalArguments().size() != 1) return 2;
        QTextStream(stdout) << QJsonDocument(QJsonArray::fromVariantList(AccentCatalog::search(AccentCatalog::entries(), parser.value("query")))).toJson();
        return 0;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "keyboard-check") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "Print JSON (the default)"});
        parser.addPositionalArgument("command", "keyboard-check"); parser.addPositionalArgument("file", "Wren profile JSON"); parser.process(app);
        if (parser.positionalArguments().size() != 2) return 2;
        QFile file(parser.positionalArguments()[1]); QString error;
        if (!QFileInfo(file).isFile() || !file.open(QIODevice::ReadOnly)) error = "Cannot read keyboard profile.";
        else {
            const auto bytes = file.read(262145);
            if (bytes.size() > 262144) error = "Keyboard profile exceeds 256 KiB.";
            else error = KeyboardProfile::compile(QJsonDocument::fromJson(bytes).object()["settings"].toObject().toVariantMap(), WorkspaceProfiles::run, std::make_shared<std::atomic_bool>(false));
        }
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid", error.isEmpty()}, {"error", error}}).toJson();
        if (!error.isEmpty()) QTextStream(stderr) << error << '\n';
        return error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "window-cycle") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption();
        parser.addOptions({{"previous", "Cycle backwards"}, {"scope", "all, workspace, or monitor", "scope", "all"}});
        parser.addPositionalArgument("command", "window-cycle"); parser.process(app);
        const QStringList scopes{"all", "workspace", "monitor"};
        if (parser.positionalArguments().size() != 1 || !scopes.contains(parser.value("scope"))) return 2;
        const auto result = WindowSwitcher::cycle(WorkspaceProfiles::run, parser.isSet("previous") ? -1 : 1, scopes.indexOf(parser.value("scope")));
        QTextStream(stdout) << QJsonDocument(QJsonObject::fromVariantMap(result)).toJson();
        return result.contains("error") ? 1 : 0;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "layout-check") {
        QCoreApplication app(argc, argv); QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "JSON output"});
        parser.addPositionalArgument("command", "layout-check"); parser.addPositionalArgument("file", "Layout file"); parser.process(app);
        if (parser.positionalArguments().size() != 2) return 2;
        const auto error = LayoutGeometry::check(parser.positionalArguments()[1]);
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid",error.isEmpty()},{"error",error}}).toJson(); return error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "workspace-profile-check") {
        QCoreApplication app(argc, argv); QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "JSON output"});
        parser.addPositionalArgument("command", "workspace-profile-check"); parser.addPositionalArgument("file", "Profile file"); parser.process(app);
        if (parser.positionalArguments().size() != 2) return 2;
        const auto error = WorkspaceScene::check(parser.positionalArguments()[1]);
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid",error.isEmpty()},{"error",error}}).toJson(); return error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "monitor-profile-check") {
        QCoreApplication app(argc, argv); QCommandLineParser parser; parser.addOption({"json", "JSON output"});
        parser.addPositionalArgument("command", "monitor-profile-check"); parser.addPositionalArgument("file", "Profile file"); parser.process(app);
        if (parser.positionalArguments().size() != 2) return 2;
        const auto error = MonitorProfiles::check(parser.positionalArguments()[1]);
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid",error.isEmpty()},{"error",error}}).toJson(); return error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "registry-check") {
        QCoreApplication app(argc, argv); QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "Print JSON"});
        parser.addPositionalArgument("command", "registry-check"); parser.addPositionalArgument("file", "Registry file"); parser.process(app);
        if (parser.positionalArguments().size() != 2) return 2;
        QString error; const auto bytes = RegistryFile::read(parser.positionalArguments()[1], &error);
        auto document = RegistryFile::parse(bytes); if (!error.isEmpty()) document.error = error;
        QTextStream(stdout) << QJsonDocument(document.json()).toJson(); return document.error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "theme-tick") {
        QCoreApplication app(argc, argv);
        if (argc != 2) { QTextStream(stderr) << "Usage: westfarthing theme-tick\n"; return 2; }
        Translator translator; app.installTranslator(&translator);
        const auto result = ThemeScheduler::tick(ThemeScheduler::paths(), ThemeScheduler::run);
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"ok",result.ok},{"message",result.text}}).toJson(); return result.ok ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "theme-schedule-check") {
        QCoreApplication app(argc, argv); QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "Print JSON"});
        parser.addPositionalArgument("command", "theme-schedule-check"); parser.addPositionalArgument("file", "Moth schedule JSON"); parser.process(app);
        if (parser.positionalArguments().size() != 2) return 2;
        const auto error = ThemeScheduler::check(parser.positionalArguments()[1]);
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid",error.isEmpty()},{"error",error}}).toJson(); return error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "hosts-check") {
        QCoreApplication app(argc, argv); QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "Print JSON"});
        parser.addPositionalArgument("command", "hosts-check"); parser.addPositionalArgument("file", "Hosts file"); parser.process(app);
        if (parser.positionalArguments().size() != 2) { QTextStream(stderr) << "Usage: westfarthing hosts-check [--json] -- file\n"; return 2; }
        const auto error = HostsEditor::check(parser.positionalArguments()[1]);
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid", error.isEmpty()}, {"error", error}}).toJson(); return error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "environment-check") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "Print JSON"});
        parser.addPositionalArgument("command", "environment-check"); parser.addPositionalArgument("file", "Gecko profile JSON"); parser.process(app);
        if (parser.positionalArguments().size() != 2) { QTextStream(stderr) << "Usage: westfarthing environment-check [--json] -- profile.json\n"; return 2; }
        const auto error = EnvironmentProfiles::checkFile(parser.positionalArguments()[1]);
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid", error.isEmpty()}, {"error", error}}).toJson();
        if (!error.isEmpty()) QTextStream(stderr) << error << '\n';
        return error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "settings-check") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "Print JSON (the default)"});
        parser.addPositionalArgument("command", "settings-check"); parser.addPositionalArgument("file", "Local Bowerbird profile JSON"); parser.process(app);
        if (parser.positionalArguments().size() != 2) { QTextStream(stderr) << "Usage: westfarthing settings-check [--json] -- profile.json\n"; return 2; }
        const auto result = DesktopSettings::checkProfile(QUrl::fromLocalFile(QFileInfo(parser.positionalArguments()[1]).absoluteFilePath()));
        QTextStream(stdout) << QJsonDocument(result).toJson();
        if (result.contains("error")) QTextStream(stderr) << result["error"].toString() << '\n';
        return result.contains("error") ? 1 : 0;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "settings-preserve-check") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption(); parser.addOption({"json", "Print JSON (the default)"});
        parser.addPositionalArgument("command", "settings-preserve-check"); parser.addPositionalArgument("file", "Local Bowerbird preservation policy JSON"); parser.process(app);
        if (parser.positionalArguments().size() != 2) { QTextStream(stderr) << "Usage: westfarthing settings-preserve-check [--json] -- preservation.json\n"; return 2; }
        const auto filePath = QFileInfo(parser.positionalArguments()[1]).absoluteFilePath();
        QString error;
        if (QFileInfo(filePath).isSymLink()) error = "Refusing to read a symlinked preservation file.";
        else {
            QFile f(filePath);
            if (!f.open(QIODevice::ReadOnly)) error = "Cannot read preservation policy file.";
            else {
                const auto bytes = f.read(262145);
                QJsonParseError pe;
                const auto doc = QJsonDocument::fromJson(bytes, &pe);
                if (bytes.size() > 262144) error = "Preservation policy exceeds 256 KiB.";
                else if (pe.error != QJsonParseError::NoError || !doc.isObject()) error = "Invalid JSON object.";
                else error = DesktopPreservation::validatePolicy(doc.object());
            }
        }
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid", error.isEmpty()}, {"error", error}}).toJson();
        if (!error.isEmpty()) QTextStream(stderr) << error << '\n';
        return error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "settings-reconcile") {
        QCoreApplication app(argc, argv);
        Translator translator; app.installTranslator(&translator);
        QCommandLineParser parser; parser.addHelpOption();
        parser.addOptions({
            {"json", "Print JSON (the default)"},
            {"wait", "Wait until active Omarchy and pacman updates finish"},
            {"dry-run", "Inspect drift without changing packages or desktop settings"},
            {"force", "Reconcile even if package and migration cursors have not changed"},
            {"notify", "Send a desktop notification when settings are restored or need attention"},
            {"enqueue", "Record a pending post-update or post-boot reconciliation", "trigger"},
            {"install-missing", "Interactively reinstall missing protected repository packages in this terminal"},
            {"resolve-conflict", "Interactively replace a conflicting package (protected:conflicting) in this terminal", "pair"},
            {"prompt-notification", "Show an interactive desktop notification for pending attention items"}
        });
        parser.addPositionalArgument("command", "settings-reconcile");
        parser.process(app);
        if (parser.positionalArguments().size() != 1) {
            QTextStream(stderr) << "Usage: westfarthing settings-reconcile [--wait] [--dry-run] [--force] [--notify] [--install-missing]\n";
            return 2;
        }
        const auto paths = DesktopPreservation::defaultPaths();
        if (parser.isSet("enqueue")) {
            QString error;
            const bool ok = DesktopPreservation::enqueuePending(paths, parser.value("enqueue"), error);
            QTextStream(stdout) << QJsonDocument(QJsonObject{{"ok", ok}, {"error", error}}).toJson();
            if (!ok) QTextStream(stderr) << error << '\n';
            return ok ? 0 : 1;
        }
        if (parser.isSet("install-missing"))
            return DesktopPreservation::runInteractiveInstall(paths, DesktopSettings::run);
        if (parser.isSet("resolve-conflict")) {
            const auto parts = parser.value("resolve-conflict").split(':');
            if (parts.size() != 2) { QTextStream(stderr) << "Expected protectedPkg:conflictingPkg\n"; return 2; }
            return DesktopPreservation::runInteractiveConflictReplace(paths, DesktopSettings::run, parts[0], parts[1]);
        }
        if (parser.isSet("prompt-notification"))
            return DesktopPreservation::runNotificationPrompt(paths, DesktopSettings::run);

        DesktopPreservation::ReconcileOptions opts;
        opts.wait = parser.isSet("wait");
        opts.dryRun = parser.isSet("dry-run");
        opts.force = parser.isSet("force");
        opts.notify = parser.isSet("notify");
        opts.trigger = opts.wait ? "hook" : "cli";
        const auto result = DesktopPreservation::reconcile(paths, DesktopSettings::run, opts);
        QTextStream(stdout) << QJsonDocument(result).toJson();
        if (!result["ok"].toBool()) {
            QTextStream(stderr) << result["error"].toString() << '\n';
            return 1;
        }
        return 0;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "command-not-found")
        return commandHelperMain(argc, argv);
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "colors") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption();
        parser.addOptions({{"json", "Print JSON (the default)"}, {"hex", "Describe one six-digit HEX color instead of reading saved colors", "color"}});
        parser.addPositionalArgument("command", "colors"); parser.process(app);
        if (parser.positionalArguments().size() != 1) return 1;
        QJsonObject result;
        if (parser.isSet("hex")) {
            const auto formats = ColorTools::describe(parser.value("hex"));
            result = formats.isEmpty() ? QJsonObject{{"error", "invalid-color"}} : QJsonObject::fromVariantMap(formats);
        } else result = ColorTools::readStore(ColorTools::defaultPath());
        QTextStream(stdout) << QJsonDocument(result).toJson();
        if (result.contains("error")) QTextStream(stderr) << result["error"].toString() << '\n';
        return result.contains("error") ? 1 : 0;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "transform") {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        QGuiApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption();
        parser.addOptions({{"mode", "Conversion identifier", "mode", "plain-text"}, {"json", "Print a JSON result envelope"}});
        parser.addPositionalArgument("command", "transform"); parser.process(app);
        if (parser.positionalArguments().size() != 1) return 1;
        QFile input; if (!input.open(stdin, QIODevice::ReadOnly)) return 1;
        const auto bytes = input.read(ClipboardTools::InputLimit + 1);
        QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
        const auto text = decoder.decode(bytes);
        auto result = ClipboardTools::transform(text, parser.value("mode"));
        if (bytes.size() > ClipboardTools::InputLimit || decoder.hasError())
            result = {{"valid", false}, {"error", "Input must be UTF-8 text, up to 256 KiB."}, {"result", ""}};
        if (parser.isSet("json")) QTextStream(stdout) << QJsonDocument(result).toJson();
        else if (result["valid"].toBool()) QTextStream(stdout) << result["result"].toString();
        if (!result["valid"].toBool()) QTextStream(stderr) << result["error"].toString() << '\n';
        return result["valid"].toBool() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "input-share-check") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser;
        parser.addHelpOption();
        parser.addOptions({{"json", "Print JSON (the default)"},
                           {"config", "Optional Albatross profile JSON path", "file"}});
        parser.addPositionalArgument("command", "input-share-check");
        parser.process(app);
        if (parser.positionalArguments().size() != 1) return 2;
        Translator translator;
        app.installTranslator(&translator);
        CrossComputerInput checker(nullptr, parser.value("config"));
        const auto rep = checker.headlessReport();
        QTextStream(stdout) << QJsonDocument(rep).toJson();
        if (!rep["valid"].toBool() && !rep["error"].toString().isEmpty())
            QTextStream(stderr) << rep["error"].toString() << '\n';
        return rep["valid"].toBool() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "mouse-status") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser;
        parser.addHelpOption();
        parser.addOption({"json", "Print JSON (the default)"});
        parser.addPositionalArgument("command", "mouse-status");
        parser.process(app);
        if (parser.positionalArguments().size() != 1) return 2;
        Translator translator;
        app.installTranslator(&translator);
        const auto snap = MouseUtilities::statusSnapshot(WorkspaceProfiles::run);
        QTextStream(stdout) << QJsonDocument(snap).toJson();
        return 0;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "mouse-jump") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser;
        parser.addHelpOption();
        parser.addOptions({{"json", "Print JSON (the default)"},
                           {"monitor", "Jump to named monitor center", "name"},
                           {"edge", "Opposite-edge wrap: left, right, up, or down", "direction"},
                           {"x", "Target logical X coordinate", "x"},
                           {"y", "Target logical Y coordinate", "y"}});
        parser.addPositionalArgument("command", "mouse-jump");
        parser.process(app);
        const QStringList edges{"left", "right", "up", "down"};
        if (parser.positionalArguments().size() != 1 ||
            (parser.isSet("edge") && !edges.contains(parser.value("edge"))) ||
            (parser.isSet("x") != parser.isSet("y"))) {
            QTextStream(stderr) << "Usage: westfarthing mouse-jump [--monitor NAME | --edge left|right|up|down | --x X --y Y]\n";
            return 2;
        }
        Translator translator;
        app.installTranslator(&translator);
        bool xOk = true, yOk = true;
        const int x = parser.isSet("x") ? parser.value("x").toInt(&xOk) : 0;
        const int y = parser.isSet("y") ? parser.value("y").toInt(&yOk) : 0;
        if (!xOk || !yOk) return 2;
        const auto res = MouseUtilities::jumpCommand(WorkspaceProfiles::run, parser.value("monitor"), parser.value("edge"), parser.isSet("x"), x, y);
        QTextStream(stdout) << QJsonDocument(res).toJson();
        if (!res["ok"].toBool()) QTextStream(stderr) << res["error"].toString() << '\n';
        return res["ok"].toBool() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "commands") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser;
        parser.addHelpOption();
        parser.addOptions({{"json", "Print JSON (the default)"},
                           {"query", "Search or evaluate expression", "query"}});
        parser.addPositionalArgument("command", "commands");
        parser.process(app);
        if (parser.positionalArguments().size() != 1) return 2;
        Translator translator;
        app.installTranslator(&translator);
        const auto arr = CommandPalette::queryJson(SuiteEnvironment::live(), parser.value("query"));
        QTextStream(stdout) << QJsonDocument(arr).toJson();
        return 0;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "ocr-check") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser;
        parser.addHelpOption();
        parser.addOptions({{"json", "Print JSON (the default)"},
                           {"lang", "Tesseract language spec (e.g. eng or eng+dan)", "lang"}});
        parser.addPositionalArgument("command", "ocr-check");
        parser.process(app);
        if (parser.positionalArguments().size() != 1) return 2;
        const auto res = TextExtractor::inspectEnvironment(nullptr, parser.value("lang"));
        QTextStream(stdout) << QJsonDocument(res).toJson();
        if (!res["valid"].toBool()) QTextStream(stderr) << res["error"].toString() << '\n';
        return res["valid"].toBool() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "ocr") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser;
        parser.addHelpOption();
        parser.addOptions({{"json", "Print JSON result envelope"},
                           {"lang", "Tesseract language spec (default OMARCHY_OCR_LANGS or eng)", "lang"}});
        parser.addPositionalArgument("command", "ocr");
        parser.addPositionalArgument("file", "Local PNG, JPEG, or BMP file");
        parser.process(app);
        if (parser.positionalArguments().size() != 2) {
            QTextStream(stderr) << "Usage: westfarthing ocr [--lang eng] [--json] -- image.png\n";
            return 2;
        }
        Translator translator;
        app.installTranslator(&translator);
        std::atomic_bool cancel{false};
        const QString lang = parser.isSet("lang") ? parser.value("lang") : qEnvironmentVariable("OMARCHY_OCR_LANGS");
        const auto res = TextExtractor::extractFile(parser.positionalArguments()[1], lang, nullptr, cancel);
        if (parser.isSet("json")) QTextStream(stdout) << QJsonDocument(res).toJson();
        else if (res["valid"].toBool()) QTextStream(stdout) << res["text"].toString() << '\n';
        if (!res["valid"].toBool()) QTextStream(stderr) << res["error"].toString() << '\n';
        return res["valid"].toBool() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "shortcuts") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser;
        parser.addHelpOption();
        parser.addOptions({{"json", "Print JSON (the default)"},
                           {"query", "Filter shortcuts by keyword", "query"}});
        parser.addPositionalArgument("command", "shortcuts");
        parser.process(app);
        if (parser.positionalArguments().size() != 1) return 2;
        Translator translator;
        app.installTranslator(&translator);
        const auto snap = ShortcutGuide::collectSnapshot(nullptr, QString(), parser.value("query"));
        QTextStream(stdout) << QJsonDocument(snap).toJson();
        return 0;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "tools") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser;
        parser.addHelpOption();
        parser.addOption({"json", "Print JSON capability report"});
        parser.addPositionalArgument("command", "tools");
        parser.process(app);
        if (parser.positionalArguments().size() != 1) {
            QTextStream(stderr) << "Usage: westfarthing tools [--json]\n";
            return 2;
        }
        Translator translator;
        app.installTranslator(&translator);
        const auto env = SuiteEnvironment::live();
        if (parser.isSet("json")) {
            QTextStream(stdout) << QJsonDocument(SuiteRegistry::report(env)).toJson();
        } else {
            const auto tools = SuiteRegistry::catalog(env);
            for (const auto &value : tools) {
                const auto obj = value.toObject();
                QString status = obj["ready"].toBool() ? QStringLiteral("ready") : QStringLiteral("not-ready");
                QStringList reasons;
                for (const auto &m : obj["missingExecutables"].toArray())
                    reasons.append("missing:" + m.toString());
                for (const auto &s : obj["sessionIssues"].toArray())
                    reasons.append(s.toString());
                if (!reasons.isEmpty())
                    status += " (" + reasons.join(", ") + ")";
                QTextStream(stdout) << obj["id"].toString() << '\t'
                                    << obj["category"].toString() << '\t'
                                    << status << '\t'
                                    << obj["name"].toString() << '\n';
            }
        }
        return 0;
    }
    // Listing capabilities must work over SSH without constructing a GUI app.
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "list") {
        QCoreApplication app(argc, argv);
        if (argc > 3 || (argc == 3 && QString::fromLocal8Bit(argv[2]) != "--json")) {
            QTextStream(stderr) << "Usage: westfarthing list [--json]\n";
            return 1;
        }
        Utilities utilities;
        if (argc == 3) QTextStream(stdout) << QJsonDocument(utilities.catalog()).toJson();
        else for (const auto &entry : utilities.entries()) {
            const auto absent = utilities.missing(entry);
            QTextStream(stdout) << entry.id << "\t" << (absent.isEmpty() ? "available" : "missing: " + absent.join(", ")) << '\n';
        }
        return 0;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "inspect") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption();
        parser.addOption({"json", "Print a JSON snapshot (the default)"});
        parser.addPositionalArgument("command", "inspect");
        parser.addPositionalArgument("path", "One local file or folder"); parser.process(app);
        if (parser.positionalArguments().size() != 2) {
            QTextStream(stderr) << "Usage: westfarthing inspect [--json] -- path\n"; return 1;
        }
        std::atomic_bool cancel{false};
        const auto result = FileInspector::scan(QUrl::fromLocalFile(QFileInfo(parser.positionalArguments()[1]).absoluteFilePath()), cancel);
        QTextStream(stdout) << QJsonDocument(result).toJson();
        return result["error"].toString().isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "rename-preview") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser;
        parser.addHelpOption();
        parser.addOptions({{{"f", "find"}, "Text or regular expression to find", "text"},
            {{"r", "replace"}, "Replacement text (regex captures: \\1)", "text"},
            {"regex", "Use a regular expression"}, {"ignore-case", "Ignore case"},
            {"include-extension", "Rename the full filename including its extension"}});
        parser.addPositionalArgument("command", "rename-preview");
        parser.addPositionalArgument("files", "Local files", "files...");
        parser.process(app);
        QList<QUrl> urls;
        for (const auto &path : parser.positionalArguments().mid(1)) urls.append(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()));
        QString error;
        const auto entries = Rename::plan(urls, parser.value("find"), parser.value("replace"),
            parser.isSet("regex"), !parser.isSet("ignore-case"), parser.isSet("include-extension"), error);
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid", error.isEmpty()}, {"error", error}, {"files", entries}}).toJson();
        if (!error.isEmpty()) QTextStream(stderr) << error << '\n';
        return error.isEmpty() ? 0 : 1;
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "resize-preview") {
        QCoreApplication app(argc, argv);
        QCommandLineParser parser; parser.addHelpOption();
        parser.addOptions({{"width", "Target width", "pixels", "1280"}, {"height", "Target height", "pixels", "720"},
            {"output", "Existing output folder", "folder"}, {"format", "png or jpeg", "format", "png"},
            {"fill", "Center crop instead of fit"}, {"quality", "JPEG quality", "quality", "90"}});
        parser.addPositionalArgument("command", "resize-preview");
        parser.addPositionalArgument("files", "Local image files", "files..."); parser.process(app);
        QList<QUrl> urls;
        for (const auto &path : parser.positionalArguments().mid(1)) urls.append(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()));
        const auto folder = parser.isSet("output") ? QUrl::fromLocalFile(QFileInfo(parser.value("output")).absoluteFilePath()) : QUrl();
        ImageResizer::Options options{parser.value("width").toInt(), parser.value("height").toInt(), parser.isSet("fill"), parser.value("format"), parser.value("quality").toInt()};
        QString error; std::atomic_bool cancel{false};
        auto rows = ImageResizer::plan(urls, folder, options, error, cancel);
        for (int i = 0; i < rows.size(); ++i) { auto row = rows[i].toObject(); row.remove("thumbnail"); rows[i] = row; }
        QTextStream(stdout) << QJsonDocument(QJsonObject{{"valid", error.isEmpty()}, {"error", error}, {"files", rows}}).toJson();
        if (!error.isEmpty()) QTextStream(stderr) << error << '\n';
        return error.isEmpty() ? 0 : 1;
    }
    // Offscreen captures have no GPU context. Avoid aborting before the
    // harness can capture the window; normal desktop rendering is unchanged.
    if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT") || qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen")
        qputenv("QT_QUICK_BACKEND", "software");
    QApplication app(argc, argv);
    app.setApplicationName("westfarthing");
    app.setApplicationVersion("1.0.0");

    // Matches the window to westfarthing.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName(app.arguments().contains("--input-share") ? "westfarthing-albatross"
                            : app.arguments().contains("--mouse") ? "westfarthing-jerboa"
                            : app.arguments().contains("--palette") ? "westfarthing-magpie"
                            : app.arguments().contains("--ocr") ? "westfarthing-angerthas"
                            : app.arguments().contains("--shortcuts") ? "westfarthing-pengolodh"
                            : app.arguments().contains("--present") ? "westfarthing-dragonfly"
                            : app.arguments().contains("--crop") ? "westfarthing-hummingbird"
                            : app.arguments().contains("--ruler") ? "westfarthing-mantis"
                            : app.arguments().contains("--accents") ? "westfarthing-lark"
        : app.arguments().contains("--keyboard") ? "westfarthing-wren"
        : app.arguments().contains("--pinning") ? "westfarthing-porcupine"
        : app.arguments().contains("--switcher") ? "westfarthing-swift"
        : app.arguments().contains("--layouts") ? "westfarthing-hermit-crab"
        : app.arguments().contains("--workspaces") ? "westfarthing-squirrel"
        : app.arguments().contains("--monitors") ? "westfarthing-cuttlefish"
        : app.arguments().contains("--registry") ? "westfarthing-woodpecker"
        : app.arguments().contains("--theme-scheduler") ? "westfarthing-moth"
        : app.arguments().contains("--hosts") ? "westfarthing-badger"
        : app.arguments().contains("--environment") ? "westfarthing-gecko"
        : app.arguments().contains("--settings") ? "westfarthing-bowerbird"
        : app.arguments().contains("--preview") ? "westfarthing-lynx"
        : app.arguments().contains("--colors") ? "westfarthing-niphredil"
        : app.arguments().contains("--clipboard") ? "westfarthing-raccoon"
        : app.arguments().contains("--inspect") ? "westfarthing-mablung"
        : app.arguments().contains("--templates") ? "westfarthing-enerdhil"
        : app.arguments().contains("--resize") ? "westfarthing-hirilorn"
        : app.arguments().contains("--rename") ? "westfarthing-dirhaval"
        : app.arguments().contains("--window") ? "westfarthing-dunhere" : "westfarthing");
    const QString deskIcon = app.desktopFileName();
    const QString fallbackRes = QFile::exists(":/icons/" + deskIcon + ".svg")
        ? (":/icons/" + deskIcon + ".svg")
        : QStringLiteral(":/westfarthing.svg");
    app.setWindowIcon(QIcon::fromTheme(deskIcon, QIcon(fallbackRes)));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    auto updatePalette = [&] {
        QPalette palette = app.palette();
        palette.setColor(QPalette::Window, theme.background());
        palette.setColor(QPalette::Base, theme.background());
        palette.setColor(QPalette::WindowText, theme.foreground());
        palette.setColor(QPalette::Text, theme.foreground());
        palette.setColor(QPalette::Button, theme.background());
        palette.setColor(QPalette::ButtonText, theme.foreground());
        palette.setColor(QPalette::Highlight, theme.accent());
        palette.setColor(QPalette::HighlightedText, theme.accentForeground());
        app.setPalette(palette);
    };
    updatePalette();
    QObject::connect(&theme, &Theme::changed, &app, updatePalette);
    Backend backend;

    // An offscreen preview of the actual tray menu for visual verification.
    if (app.arguments().size() == 3 && app.arguments()[1] == "--tray-preview") {
        Tray tray(backend, translator);
        tray.menu().popup(QPoint(0, 0));
        QTimer::singleShot(300, &app, [&] {
            app.exit(tray.menu().grab().save(app.arguments()[2]) ? 0 : 1);
        });
        return app.exec();
    }

    WindowLayouts windowLayouts;
    WindowSwitcher windowSwitcher;
    WindowPinning windowPinning;
    KeyboardManager keyboardManager;
    CrossComputerInput crossComputerInput;
    QObject::connect(&translator, &Translator::changed, &crossComputerInput, &CrossComputerInput::retranslate);
    MouseUtilities mouseUtilities;
    QObject::connect(&translator, &Translator::changed, &mouseUtilities, &MouseUtilities::retranslate);
    CommandPalette commandPalette;
    TextExtractor textExtractor;
    ScreenCapture ocrCapture;
    PortalFilePicker ocrPicker;
    QObject::connect(&ocrCapture, &ScreenCapture::captured, &textExtractor, &TextExtractor::extractFromUrl);
    QObject::connect(&ocrCapture, &ScreenCapture::failed, &textExtractor, &TextExtractor::reportError);
    QObject::connect(&ocrPicker, &FilePicker::failed, &textExtractor, &TextExtractor::reportError);
    QObject::connect(&ocrPicker, &FilePicker::selected, &textExtractor, [&](const QList<QUrl> &urls){if(urls.size()==1)textExtractor.extractFromUrl(urls.first());});
    ShortcutGuide shortcutGuide;
    PresentationTools presentationTools;
    ScreenCapture presentationCapture;
    PortalFilePicker presentationPicker;
    QObject::connect(&presentationCapture, &ScreenCapture::captured, presentationTools.loader(), &ScreenRuler::load);
    QObject::connect(&presentationCapture, &ScreenCapture::failed, &presentationTools, &PresentationTools::reportError);
    QObject::connect(&presentationPicker, &FilePicker::failed, &presentationTools, &PresentationTools::reportError);
    QObject::connect(&presentationPicker, &FilePicker::selected, &presentationTools, [&](const QList<QUrl> &urls){if(urls.size()==1)presentationTools.loader()->load(urls.first());});
    CropPreview cropPreview;
    ScreenCapture cropCapture;
    PortalFilePicker cropPicker;
    QObject::connect(&cropCapture, &ScreenCapture::captured, cropPreview.loader(), &ScreenRuler::load);
    QObject::connect(&cropCapture, &ScreenCapture::failed, &cropPreview, &CropPreview::reportError);
    QObject::connect(&cropPicker, &FilePicker::failed, &cropPreview, &CropPreview::reportError);
    QObject::connect(&cropPicker, &FilePicker::selected, &cropPreview, [&](const QList<QUrl> &urls){if(urls.size()==1)cropPreview.loader()->load(urls.first());});
    ScreenCapture screenCapture;
    ScreenRuler screenRuler;
    PortalFilePicker rulerPicker;
    QObject::connect(&screenCapture, &ScreenCapture::captured, &screenRuler, &ScreenRuler::load);
    QObject::connect(&screenCapture, &ScreenCapture::failed, &screenRuler, &ScreenRuler::reportError);
    QObject::connect(&rulerPicker, &FilePicker::failed, &screenRuler, &ScreenRuler::reportError);
    QObject::connect(&rulerPicker, &FilePicker::selected, &screenRuler, [&](const QList<QUrl> &urls){if(urls.size()==1)screenRuler.load(urls.first());});
    AccentPicker accentPicker;
    QObject::connect(&translator, &Translator::changed, &accentPicker, &AccentPicker::retranslate);
    WorkspaceProfiles workspaceProfiles;
    MonitorProfiles monitorProfiles;
    RegistryPreview registryPreview;
    PortalFilePicker registryPicker, registryExportPicker;
    for (auto *picker : {&registryPicker, &registryExportPicker}) QObject::connect(picker, &FilePicker::failed, &registryPreview, &RegistryPreview::reportError);
    ThemeScheduler themeScheduler;
    HostsEditor hostsEditor;
    EnvironmentProfiles environmentProfiles;
    PortalFilePicker environmentImportPicker, environmentExportPicker, environmentFolderPicker;
    for (auto *picker : {&environmentImportPicker, &environmentExportPicker, &environmentFolderPicker})
        QObject::connect(picker, &FilePicker::failed, &environmentProfiles, &EnvironmentProfiles::reportError);
    DesktopSettings desktopSettings;
    PortalFilePicker settingsImportPicker, settingsExportPicker;
    QObject::connect(&settingsImportPicker, &FilePicker::failed, &desktopSettings, &DesktopSettings::reportError);
    QObject::connect(&settingsExportPicker, &FilePicker::failed, &desktopSettings, &DesktopSettings::reportError);
    QuickPreview quickPreview;
    QObject::connect(&translator, &Translator::changed, &quickPreview, &QuickPreview::retranslate);
    ColorTools colorTools;
    QObject::connect(&translator, &Translator::changed, &colorTools, &ColorTools::retranslate);
    ClipboardTools clipboardTools;
    QObject::connect(&translator, &Translator::changed, &clipboardTools, &ClipboardTools::retranslate);
    FileInspector inspector;
    PortalFilePicker inspectorPicker;
    QObject::connect(&inspectorPicker, &FilePicker::failed, &inspector, &FileInspector::reportError);
    FileTemplates templates;
    QObject::connect(&translator, &Translator::changed, &templates, &FileTemplates::retranslateCatalog);
    PortalFilePicker templatePicker;
    QObject::connect(&templatePicker, &FilePicker::failed, &templates, &FileTemplates::reportError);
    ImageResizer resizer;
    PortalFilePicker imagePicker, outputPicker;
    QObject::connect(&imagePicker, &FilePicker::failed, &resizer, &ImageResizer::reportError);
    QObject::connect(&outputPicker, &FilePicker::failed, &resizer, &ImageResizer::reportError);
    Rename renamer;
    PortalFilePicker filePicker;
    QObject::connect(&filePicker, &FilePicker::failed, &renamer, &Rename::reportError);
    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("windowLayouts", &windowLayouts);
    engine.rootContext()->setContextProperty("windowSwitcher", &windowSwitcher);
    engine.rootContext()->setContextProperty("windowPinning", &windowPinning);
    engine.rootContext()->setContextProperty("keyboardManager", &keyboardManager);
    engine.rootContext()->setContextProperty("crossComputerInput", &crossComputerInput);
    engine.rootContext()->setContextProperty("mouseUtilities", &mouseUtilities);
    engine.rootContext()->setContextProperty("commandPalette", &commandPalette);
    engine.rootContext()->setContextProperty("textExtractor", &textExtractor);
    engine.rootContext()->setContextProperty("ocrCapture", &ocrCapture);
    engine.rootContext()->setContextProperty("ocrPicker", &ocrPicker);
    const int ocrArgument = app.arguments().indexOf("--ocr");
    auto ocrPaths = ocrArgument >= 0 ? app.arguments().mid(ocrArgument + 1) : QStringList();
    if (!ocrPaths.isEmpty() && ocrPaths.first() == "--") ocrPaths.removeFirst();
    engine.rootContext()->setContextProperty("initialOcrFile", ocrPaths.size() == 1 ? QUrl::fromLocalFile(QFileInfo(ocrPaths.first()).absoluteFilePath()) : QUrl());
    engine.rootContext()->setContextProperty("shortcutGuide", &shortcutGuide);
    engine.addImageProvider("dragonfly", new RulerImageProvider(presentationTools.fullData()));
    engine.addImageProvider("dragonfly-ink", new PresentationInkProvider(&presentationTools));
    engine.rootContext()->setContextProperty("presentationTools", &presentationTools);
    engine.rootContext()->setContextProperty("presentationLoader", presentationTools.loader());
    engine.rootContext()->setContextProperty("presentationCapture", &presentationCapture);
    engine.rootContext()->setContextProperty("presentationPicker", &presentationPicker);
    const int presentArgument = app.arguments().indexOf("--present");
    auto presentPaths = presentArgument >= 0 ? app.arguments().mid(presentArgument + 1) : QStringList();
    if (!presentPaths.isEmpty() && presentPaths.first() == "--") presentPaths.removeFirst();
    if (presentPaths.size() == 1)
        presentationTools.loader()->load(QUrl::fromLocalFile(QFileInfo(presentPaths.first()).absoluteFilePath()));
    engine.addImageProvider("hummingbird", new RulerImageProvider(cropPreview.fullData()));
    engine.rootContext()->setContextProperty("cropPreview", &cropPreview);
    engine.rootContext()->setContextProperty("cropLoader", cropPreview.loader());
    engine.rootContext()->setContextProperty("cropCapture", &cropCapture);
    engine.rootContext()->setContextProperty("cropPicker", &cropPicker);
    engine.addImageProvider("ruler", new RulerImageProvider(screenRuler.imageData()));
    engine.rootContext()->setContextProperty("screenCapture", &screenCapture);
    engine.rootContext()->setContextProperty("screenRuler", &screenRuler);
    engine.rootContext()->setContextProperty("rulerPicker", &rulerPicker);
    engine.rootContext()->setContextProperty("accentPicker", &accentPicker);
    engine.rootContext()->setContextProperty("workspaceProfiles", &workspaceProfiles);
    engine.rootContext()->setContextProperty("monitorProfiles", &monitorProfiles);
    engine.rootContext()->setContextProperty("registryPreview", &registryPreview);
    engine.rootContext()->setContextProperty("registryPicker", &registryPicker);
    engine.rootContext()->setContextProperty("registryExportPicker", &registryExportPicker);
    const int registryArgument = app.arguments().indexOf("--registry");
    auto registryPaths = registryArgument >= 0 ? app.arguments().mid(registryArgument + 1) : QStringList();
    if (!registryPaths.isEmpty() && registryPaths.first() == "--") registryPaths.removeFirst();
    engine.rootContext()->setContextProperty("initialRegistryFile", registryPaths.size() == 1 ? QUrl::fromLocalFile(QFileInfo(registryPaths.first()).absoluteFilePath()) : QUrl());
    engine.rootContext()->setContextProperty("themeScheduler", &themeScheduler);
    engine.rootContext()->setContextProperty("hostsEditor", &hostsEditor);
    engine.rootContext()->setContextProperty("environmentProfiles", &environmentProfiles);
    engine.rootContext()->setContextProperty("environmentImportPicker", &environmentImportPicker);
    engine.rootContext()->setContextProperty("environmentExportPicker", &environmentExportPicker);
    engine.rootContext()->setContextProperty("environmentFolderPicker", &environmentFolderPicker);
    engine.rootContext()->setContextProperty("desktopSettings", &desktopSettings);
    engine.rootContext()->setContextProperty("settingsImportPicker", &settingsImportPicker);
    engine.rootContext()->setContextProperty("settingsExportPicker", &settingsExportPicker);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("renamer", &renamer);
    engine.rootContext()->setContextProperty("filePicker", &filePicker);
    engine.rootContext()->setContextProperty("resizer", &resizer);
    engine.rootContext()->setContextProperty("imagePicker", &imagePicker);
    engine.rootContext()->setContextProperty("outputPicker", &outputPicker);
    engine.rootContext()->setContextProperty("templates", &templates);
    engine.rootContext()->setContextProperty("templatePicker", &templatePicker);
    const int templatesArgument = app.arguments().indexOf("--templates");
    auto templatePaths = templatesArgument >= 0 ? app.arguments().mid(templatesArgument + 1) : QStringList();
    if (!templatePaths.isEmpty() && templatePaths.first() == "--") templatePaths.removeFirst();
    const QUrl templateFolder = templatePaths.size() == 1
        ? QUrl::fromLocalFile(QDir::current().absoluteFilePath(templatePaths.first())) : QUrl();
    engine.rootContext()->setContextProperty("initialTemplateFolder", templateFolder);
    engine.rootContext()->setContextProperty("colorTools", &colorTools);
    engine.rootContext()->setContextProperty("clipboardTools", &clipboardTools);
    engine.rootContext()->setContextProperty("inspector", &inspector);
    engine.rootContext()->setContextProperty("inspectorPicker", &inspectorPicker);
    engine.rootContext()->setContextProperty("quickPreview", &quickPreview);
    QList<QUrl> previewFiles;
    const int previewArgument = app.arguments().indexOf("--preview");
    if (previewArgument >= 0) {
        auto paths = app.arguments().mid(previewArgument + 1);
        if (!paths.isEmpty() && paths.first() == "--") paths.removeFirst();
        for (const auto &path : paths) previewFiles.append(QUrl::fromLocalFile(QDir::current().absoluteFilePath(path)));
    }
    engine.rootContext()->setContextProperty("initialPreviewFiles", QVariant::fromValue(previewFiles));
    const int inspectArgument = app.arguments().indexOf("--inspect");
    const QUrl inspectTarget = inspectArgument >= 0 && app.arguments().size() > inspectArgument + 1
        ? QUrl::fromLocalFile(QFileInfo(app.arguments()[inspectArgument + 1]).absoluteFilePath()) : QUrl();
    engine.rootContext()->setContextProperty("initialInspectTarget", inspectTarget);
    QList<QUrl> resizeFiles;
    const int resizeArgument = app.arguments().indexOf("--resize");
    if (resizeArgument >= 0)
        for (const auto &path : app.arguments().mid(resizeArgument + 1)) resizeFiles.append(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()));
    engine.rootContext()->setContextProperty("initialResizeFiles", QVariant::fromValue(resizeFiles));
    QList<QUrl> renameFiles;
    const int renameArgument = app.arguments().indexOf("--rename");
    if (renameArgument >= 0)
        for (const auto &path : app.arguments().mid(renameArgument + 1)) renameFiles.append(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()));
    engine.rootContext()->setContextProperty("initialRenameFiles", QVariant::fromValue(renameFiles));
    QPointer<QQuickWindow> renameWindow;
    QAction renameAction;
    auto showRename = [&] {
        if (!renameWindow) {
            const auto before = engine.rootObjects().size();
            engine.load(QUrl("qrc:/Rename.qml"));
            if (engine.rootObjects().size() > before)
                renameWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (renameWindow) { renameWindow->show(); renameWindow->raise(); renameWindow->requestActivate(); }
    };
    QObject::connect(&renameAction, &QAction::triggered, &app, showRename);
    engine.rootContext()->setContextProperty("renameAction", &renameAction);
    QPointer<QQuickWindow> resizeWindow;
    QAction resizeAction;
    auto showResize = [&] {
        if (!resizeWindow) {
            const auto before = engine.rootObjects().size();
            engine.load(QUrl("qrc:/Resize.qml"));
            if (engine.rootObjects().size() > before)
                resizeWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (resizeWindow) { resizeWindow->show(); resizeWindow->raise(); resizeWindow->requestActivate(); }
    };
    QObject::connect(&resizeAction, &QAction::triggered, &app, showResize);
    engine.rootContext()->setContextProperty("resizeAction", &resizeAction);
    QPointer<QQuickWindow> templatesWindow;
    QAction templatesAction;
    auto showTemplates = [&] {
        if (!templatesWindow) {
            const auto before = engine.rootObjects().size();
            engine.load(QUrl("qrc:/Templates.qml"));
            if (engine.rootObjects().size() > before)
                templatesWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (templatesWindow) { templatesWindow->show(); templatesWindow->raise(); templatesWindow->requestActivate(); }
    };
    QObject::connect(&templatesAction, &QAction::triggered, &app, showTemplates);
    engine.rootContext()->setContextProperty("templatesAction", &templatesAction);
    QPointer<QQuickWindow> inspectorWindow;
    QAction inspectorAction;
    auto showInspector = [&] {
        if (!inspectorWindow) {
            const auto before = engine.rootObjects().size();
            engine.load(QUrl("qrc:/Inspector.qml"));
            if (engine.rootObjects().size() > before)
                inspectorWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (inspectorWindow) { inspectorWindow->show(); inspectorWindow->raise(); inspectorWindow->requestActivate(); }
    };
    QObject::connect(&inspectorAction, &QAction::triggered, &app, showInspector);
    engine.rootContext()->setContextProperty("inspectorAction", &inspectorAction);
    QPointer<QQuickWindow> clipboardWindow;
    QAction clipboardAction;
    auto showClipboard = [&] {
        if (!clipboardWindow) {
            const auto before = engine.rootObjects().size();
            engine.load(QUrl("qrc:/Clipboard.qml"));
            if (engine.rootObjects().size() > before)
                clipboardWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (clipboardWindow) { clipboardWindow->show(); clipboardWindow->raise(); clipboardWindow->requestActivate(); }
    };
    QObject::connect(&clipboardAction, &QAction::triggered, &app, showClipboard);
    engine.rootContext()->setContextProperty("clipboardAction", &clipboardAction);
    QPointer<QQuickWindow> colorsWindow;
    QAction colorsAction;
    auto showColors = [&] {
        if (!colorsWindow) {
            const auto before = engine.rootObjects().size();
            engine.load(QUrl("qrc:/Colors.qml"));
            if (engine.rootObjects().size() > before)
                colorsWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else colorTools.reload();
        if (colorsWindow && !colorTools.picking()) { colorsWindow->show(); colorsWindow->raise(); colorsWindow->requestActivate(); }
    };
    QObject::connect(&colorsAction, &QAction::triggered, &app, showColors);
    engine.rootContext()->setContextProperty("colorsAction", &colorsAction);
    QPointer<QQuickWindow> previewWindow;
    QAction previewAction;
    auto showPreview = [&] {
        if (!previewWindow) {
            const auto before = engine.rootObjects().size();
            engine.load(QUrl("qrc:/Preview.qml"));
            if (engine.rootObjects().size() > before)
                previewWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (previewWindow) { previewWindow->show(); previewWindow->raise(); previewWindow->requestActivate(); }
    };
    QObject::connect(&previewAction, &QAction::triggered, &app, showPreview);
    engine.rootContext()->setContextProperty("previewAction", &previewAction);
    QPointer<QQuickWindow> settingsWindow;
    auto showSettings = [&] {
        if (!settingsWindow) {
            const auto before = engine.rootObjects().size();
            engine.load(QUrl("qrc:/DesktopSettings.qml"));
            if (engine.rootObjects().size() > before)
                settingsWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else if (!settingsWindow->isVisible()) {
            settingsWindow->setProperty("allowClose", false);
        }
        if (settingsWindow) { if (app.arguments().contains("--settings-profiles")) settingsWindow->setProperty("tabIndex", 4); settingsWindow->show(); settingsWindow->raise(); settingsWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> environmentWindow;
    auto showEnvironment = [&] {
        if (!environmentWindow) {
            const auto before = engine.rootObjects().size();
            engine.load(QUrl("qrc:/EnvironmentProfiles.qml"));
            if (engine.rootObjects().size() > before)
                environmentWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (environmentWindow) { environmentWindow->show(); environmentWindow->raise(); environmentWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> hostsWindow;
    auto showHosts = [&] {
        if (!hostsWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/HostsEditor.qml"));
            if (engine.rootObjects().size() > before) hostsWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (hostsWindow) { hostsWindow->show(); hostsWindow->raise(); hostsWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> schedulerWindow;
    auto showScheduler = [&] {
        if (!schedulerWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/ThemeScheduler.qml"));
            if (engine.rootObjects().size() > before) schedulerWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (schedulerWindow) { schedulerWindow->show(); schedulerWindow->raise(); schedulerWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> inputShareWindow;
    auto showInputShare = [&]() {
        if (!inputShareWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/CrossComputerInput.qml"));
            if (engine.rootObjects().size() > before) inputShareWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else {
            crossComputerInput.refreshEnvironment();
        }
        if (inputShareWindow) { inputShareWindow->show(); inputShareWindow->raise(); inputShareWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> mouseWindow;
    auto showMouse = [&]() {
        if (!mouseWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/MouseUtilities.qml"));
            if (engine.rootObjects().size() > before) mouseWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else {
            mouseUtilities.refresh();
        }
        if (mouseWindow) { mouseWindow->show(); mouseWindow->raise(); mouseWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> paletteWindow;
    auto showPalette = [&]() {
        if (!paletteWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/CommandPalette.qml"));
            if (engine.rootObjects().size() > before) paletteWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else {
            commandPalette.refresh();
        }
        if (paletteWindow) { paletteWindow->show(); paletteWindow->raise(); paletteWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> ocrWindow;
    auto showOcr = [&]() {
        if (!ocrWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/TextExtractor.qml"));
            if (engine.rootObjects().size() > before) ocrWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else if (textExtractor.installedLanguages().isEmpty() && !textExtractor.busy()) {
            textExtractor.refreshLanguages();
        }
        if (ocrWindow) { ocrWindow->show(); ocrWindow->raise(); ocrWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> shortcutsWindow;
    auto showShortcuts = [&]() {
        if (!shortcutsWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/ShortcutGuide.qml"));
            if (engine.rootObjects().size() > before) shortcutsWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else {
            shortcutGuide.refresh();
        }
        if (shortcutsWindow) { shortcutsWindow->show(); shortcutsWindow->raise(); shortcutsWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> presentWindow;
    auto showPresent = [&]() {
        if (!presentWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/PresentationTools.qml"));
            if (engine.rootObjects().size() > before) presentWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (presentWindow) { presentWindow->show(); presentWindow->raise(); presentWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> cropWindow;
    auto showCrop = [&]() {
        if (!cropWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/CropPreview.qml"));
            if (engine.rootObjects().size() > before) cropWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (cropWindow) { cropWindow->show(); cropWindow->raise(); cropWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> rulerWindow;
    auto showRuler = [&]() {
        if (!rulerWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/ScreenRuler.qml"));
            if (engine.rootObjects().size() > before) rulerWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (rulerWindow) { rulerWindow->show(); rulerWindow->raise(); rulerWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> accentsWindow;
    auto showAccents = [&]() {
        if (!accentsWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/AccentPicker.qml"));
            if (engine.rootObjects().size() > before) accentsWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else accentPicker.reload();
        if (accentsWindow) { accentsWindow->show(); accentsWindow->raise(); accentsWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> keyboardWindow;
    auto showKeyboard = [&]() {
        if (!keyboardWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/KeyboardManager.qml"));
            if (engine.rootObjects().size() > before) keyboardWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (keyboardWindow) { keyboardWindow->show(); keyboardWindow->raise(); keyboardWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> pinningWindow;
    auto showPinning = [&]() {
        if (!pinningWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/WindowPinning.qml"));
            if (engine.rootObjects().size() > before) pinningWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else windowPinning.refresh();
        if (pinningWindow) { pinningWindow->show(); pinningWindow->raise(); pinningWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> switcherWindow;
    auto showSwitcher = [&]() {
        windowSwitcher.beginSession();
        if (!switcherWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/WindowSwitcher.qml"));
            if (engine.rootObjects().size() > before) switcherWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        } else windowSwitcher.refresh();
        if (switcherWindow) { switcherWindow->show(); switcherWindow->raise(); switcherWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> layoutsWindow;
    auto showLayouts = [&] {
        if (!layoutsWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/WindowLayouts.qml"));
            if (engine.rootObjects().size() > before) layoutsWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (layoutsWindow) { layoutsWindow->show(); layoutsWindow->raise(); layoutsWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> workspacesWindow;
    auto showWorkspaces = [&] {
        if (!workspacesWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/WorkspaceProfiles.qml"));
            if (engine.rootObjects().size() > before) workspacesWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (workspacesWindow) { workspacesWindow->show(); workspacesWindow->raise(); workspacesWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> monitorsWindow;
    auto showMonitors = [&] {
        if (!monitorsWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/MonitorProfiles.qml"));
            if (engine.rootObjects().size() > before) monitorsWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (monitorsWindow) { monitorsWindow->show(); monitorsWindow->raise(); monitorsWindow->requestActivate(); }
    };
    QPointer<QQuickWindow> registryWindow;
    auto showRegistry = [&] {
        if (!registryWindow) {
            const auto before = engine.rootObjects().size(); engine.load(QUrl("qrc:/RegistryPreview.qml"));
            if (engine.rootObjects().size() > before) registryWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().last());
        }
        if (registryWindow) { registryWindow->show(); registryWindow->raise(); registryWindow->requestActivate(); }
    };
    QObject::connect(&commandPalette, &CommandPalette::toolWindowRequested, &app, [&](const QString &toolId) {
        if (toolId == "presentation-tools") showPresent();
        else if (toolId == "crop-preview") showCrop();
        else if (toolId == "screen-ruler") showRuler();
        else if (toolId == "accent-picker") showAccents();
        else if (toolId == "keyboard-manager") showKeyboard();
        else if (toolId == "window-pinning") showPinning();
        else if (toolId == "window-switcher") showSwitcher();
        else if (toolId == "window-layouts") showLayouts();
        else if (toolId == "workspace-profiles") showWorkspaces();
        else if (toolId == "monitor-profiles") showMonitors();
        else if (toolId == "registry-preview") showRegistry();
        else if (toolId == "theme-scheduler") showScheduler();
        else if (toolId == "hosts-editor") showHosts();
        else if (toolId == "environment-profiles") showEnvironment();
        else if (toolId == "desktop-settings") showSettings();
        else if (toolId == "quick-preview") showPreview();
        else if (toolId == "color-picker") showColors();
        else if (toolId == "clipboard-tools") showClipboard();
        else if (toolId == "file-inspector") showInspector();
        else if (toolId == "file-templates") showTemplates();
        else if (toolId == "image-resizer") showResize();
        else if (toolId == "bulk-rename") showRename();
        else if (toolId == "text-extractor") showOcr();
        else if (toolId == "shortcut-guide") showShortcuts();
        else if (toolId == "mouse-utilities") showMouse();
        else if (toolId == "cross-computer-input") showInputShare();
        else QProcess::startDetached(QCoreApplication::applicationFilePath(), {"--window"});
    });
    // Closing a tool window never releases the tray's awake session.
    const bool windowMode = !app.arguments().contains("--tray") && (app.arguments().contains("--input-share") || app.arguments().contains("--mouse") || app.arguments().contains("--palette") || ocrArgument >= 0 || app.arguments().contains("--shortcuts") || app.arguments().contains("--present") || app.arguments().contains("--crop") || app.arguments().contains("--ruler") || app.arguments().contains("--accents") || app.arguments().contains("--keyboard") || app.arguments().contains("--pinning") || app.arguments().contains("--switcher") || app.arguments().contains("--layouts") || app.arguments().contains("--workspaces") || app.arguments().contains("--monitors") || app.arguments().contains("--registry") || app.arguments().contains("--theme-scheduler") || app.arguments().contains("--hosts") || app.arguments().contains("--environment") || app.arguments().contains("--settings") || app.arguments().contains("--window") || previewArgument >= 0 || renameArgument >= 0 || resizeArgument >= 0 || app.arguments().contains("--templates") || inspectArgument >= 0 || app.arguments().contains("--clipboard") || app.arguments().contains("--colors")
        || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")
        || !QSystemTrayIcon::isSystemTrayAvailable());
    if (!windowMode) {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerService("org.westfarthing.Awake")) return 0;
        app.setQuitOnLastWindowClosed(false);
        Tray tray(backend, translator);
        QObject::connect(&tray, &Tray::inputShareRequested, &app, showInputShare);
        QObject::connect(&tray, &Tray::mouseRequested, &app, showMouse);
        QObject::connect(&tray, &Tray::paletteRequested, &app, showPalette);
        QObject::connect(&tray, &Tray::ocrRequested, &app, showOcr);
        QObject::connect(&tray, &Tray::shortcutsRequested, &app, showShortcuts);
        QObject::connect(&tray, &Tray::presentRequested, &app, showPresent);
        QObject::connect(&tray, &Tray::cropRequested, &app, showCrop);
        QObject::connect(&tray, &Tray::rulerRequested, &app, showRuler);
        QObject::connect(&tray, &Tray::accentsRequested, &app, showAccents);
        QObject::connect(&tray, &Tray::keyboardRequested, &app, showKeyboard);
        QObject::connect(&tray, &Tray::pinningRequested, &app, showPinning);
        QObject::connect(&tray, &Tray::switcherRequested, &app, showSwitcher);
        QObject::connect(&tray, &Tray::layoutsRequested, &app, showLayouts);
        QObject::connect(&tray, &Tray::workspacesRequested, &app, showWorkspaces);
        QObject::connect(&tray, &Tray::monitorsRequested, &app, showMonitors);
        QObject::connect(&tray, &Tray::registryRequested, &app, showRegistry);
        QObject::connect(&tray, &Tray::schedulerRequested, &app, showScheduler);
        QObject::connect(&tray, &Tray::hostsRequested, &app, showHosts);
        QObject::connect(&tray, &Tray::environmentRequested, &app, showEnvironment);
        QObject::connect(&tray, &Tray::settingsRequested, &app, showSettings);
        QObject::connect(&tray, &Tray::renameRequested, &app, showRename);
        QObject::connect(&tray, &Tray::resizeRequested, &app, showResize);
        QObject::connect(&tray, &Tray::templatesRequested, &app, showTemplates);
        QObject::connect(&tray, &Tray::inspectRequested, &app, showInspector);
        QObject::connect(&tray, &Tray::clipboardRequested, &app, showClipboard);
        QObject::connect(&tray, &Tray::colorsRequested, &app, showColors);
        QObject::connect(&tray, &Tray::previewRequested, &app, showPreview);
        tray.show();
        return app.exec();
    }
    if (app.arguments().contains("--input-share")) showInputShare();
    else if (app.arguments().contains("--mouse")) showMouse();
    else if (app.arguments().contains("--palette")) showPalette();
    else if (ocrArgument >= 0) showOcr();
    else if (app.arguments().contains("--shortcuts")) showShortcuts();
    else if (app.arguments().contains("--present")) showPresent();
    else if (app.arguments().contains("--crop")) showCrop();
    else if (app.arguments().contains("--ruler")) showRuler();
    else if (app.arguments().contains("--accents")) showAccents();
    else if (app.arguments().contains("--keyboard")) showKeyboard();
    else if (app.arguments().contains("--pinning")) showPinning();
    else if (app.arguments().contains("--switcher")) showSwitcher();
    else if (app.arguments().contains("--layouts")) showLayouts();
    else if (app.arguments().contains("--workspaces")) showWorkspaces();
    else if (app.arguments().contains("--monitors")) showMonitors();
    else if (app.arguments().contains("--registry")) showRegistry();
    else if (app.arguments().contains("--theme-scheduler")) showScheduler();
    else if (app.arguments().contains("--hosts")) showHosts();
    else if (app.arguments().contains("--environment")) showEnvironment();
    else if (app.arguments().contains("--settings")) showSettings();
    else if (previewArgument >= 0) showPreview();
    else if (app.arguments().contains("--colors")) showColors();
    else if (app.arguments().contains("--clipboard")) showClipboard();
    else if (inspectArgument >= 0) showInspector();
    else if (app.arguments().contains("--templates")) showTemplates();
    else if (resizeArgument >= 0) showResize();
    else if (renameArgument >= 0) showRename();
    else engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty()) return 1;

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
