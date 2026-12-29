#include "desktopsettings.h"
#include "profilebundle.h"
#include "desktoppreservation.h"
#include "launcherconfig.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QEventLoopLocker>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <unistd.h>
#include <signal.h>
#include <QUuid>
#include <memory>

namespace {
bool slugValid(const QString &s) {
    static const QRegularExpression re("^[a-z0-9][a-z0-9-]{0,63}\\z");
    return re.match(s).hasMatch();
}
QByteArray readSmall(const QString &path, QString &error, qint64 limit = 1024 * 1024) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { error = QObject::tr("Could not read %1.").arg(path); return {}; }
    auto data = f.read(limit + 1);
    if (data.size() > limit) { error = QObject::tr("File is too large: %1.").arg(path); return {}; }
    return data;
}
bool writeAtomic(const QString &path, const QByteArray &bytes, QString &error) {
    if (QFileInfo(path).isSymLink() || !QDir().mkpath(QFileInfo(path).absolutePath())) {
        error = QObject::tr("Cannot write this path: %1.").arg(path); return false;
    }
    QSaveFile f(path); f.setDirectWriteFallback(false);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        error = QObject::tr("Could not save %1.").arg(path); return false;
    }
    return true;
}
QJsonObject fail(const QString &text) { return {{"error", text}}; }
QString themeFile(const DesktopSettings::Paths &p, const QString &name) {
    const auto user = p.userThemes + "/" + name + "/colors.toml";
    return QFileInfo::exists(user) ? user : p.stockThemes + "/" + name + "/colors.toml";
}
QString currentTheme(const DesktopSettings::Paths &p) {
    QString error;
    return QString::fromUtf8(readSmall(p.current + "/theme.name", error)).trimmed();
}
QJsonObject readJson(const QString &path, QString &error, qint64 limit = 1024 * 1024) {
    const auto bytes = readSmall(path, error, limit);
    QJsonParseError parse;
    const auto doc = QJsonDocument::fromJson(bytes, &parse);
    if (error.isEmpty() && (parse.error != QJsonParseError::NoError || !doc.isObject()))
        error = QObject::tr("Invalid configuration file: %1.").arg(path);
    return doc.object();
}
bool storeJson(const QString &path, const QJsonObject &value, QString &error) {
    const auto bytes = QJsonDocument(value).toJson();
    if (bytes.size() > 1024 * 1024) { error = QObject::tr("File is too large: %1.").arg(path); return false; }
    return writeAtomic(path, bytes, error);
}
QString digest(const QByteArray &bytes) { return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()); }
}

DesktopSettings::Paths DesktopSettings::defaultPaths() {
    const auto home = QDir::homePath();
    QStringList appRoots;
    for (const auto &root : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) appRoots.append(root + "/applications");
    return {qEnvironmentVariable("OMARCHY_PATH", "/usr/share/omarchy") + "/themes",
        home + "/.config/omarchy/themes", home + "/.local/state/omarchy/current",
        home + "/.config", home + "/.local/state/omarchy",
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/westfarthing/bowerbird",
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/applications", appRoots};
}
DesktopSettings::DesktopSettings(QObject *parent) : DesktopSettings(defaultPaths(), run, parent) {
    m_useDetachedTerminal = true;
}
DesktopSettings::DesktopSettings(Paths paths, Runner runner, QObject *parent)
    : QObject(parent), m_paths(std::move(paths)), m_run(std::move(runner)), m_useDetachedTerminal(false),
      m_preservation(DesktopPreservation::defaultPolicy()), m_basePreservation(DesktopPreservation::defaultPolicy()) {}
DesktopSettings::~DesktopSettings() { if (m_thread) { m_thread->wait(); delete m_thread; } }

bool DesktopSettings::launchTerminal(const QStringList &command) {
    QStringList args{"--"};
    args.append(command);
    if (m_useDetachedTerminal)
        return QProcess::startDetached("xdg-terminal-exec", args);
    return m_run("xdg-terminal-exec", args).ok;
}

void DesktopSettings::work(std::function<QJsonObject()> task, std::function<void(const QJsonObject &)> done) {
    if (busy()) return;
    auto result = std::make_shared<QJsonObject>();
    auto locker = std::make_shared<QEventLoopLocker>();
    m_thread = QThread::create([task, result, locker] { *result = task(); });
    connect(m_thread, &QThread::finished, this, [this, result, done, locker] {
        auto *thread = m_thread; m_thread = nullptr; thread->deleteLater();
        m_message = result->value("error").toString();
        done(*result); emit changed();
    });
    m_message.clear(); emit changed(); m_thread->start();
}
DesktopSettings::Reply DesktopSettings::run(const QString &program, const QStringList &args) {
    // This function runs only on a worker thread. Bound subprocess output and time.
    QProcess p; p.setStandardInputFile(QProcess::nullDevice());
    if (program == "pacman") {
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("LC_ALL", "C");
        p.setProcessEnvironment(env);
    }
    p.setChildProcessModifier([] { ::setsid(); });
    p.start(program, args);
    if (!p.waitForStarted(3000)) return {false, {}, QObject::tr("Could not start %1.").arg(program)};
    QByteArray output, errors;
    QElapsedTimer timer; timer.start();
    while (p.state() != QProcess::NotRunning && timer.elapsed() < 60000) {
        p.waitForFinished(100);
        output += p.readAllStandardOutput(); errors += p.readAllStandardError();
        if (output.size() + errors.size() > 1024 * 1024) break;
    }
    if (p.state() != QProcess::NotRunning) { const auto pid = p.processId(); if (pid > 0) ::kill(-pid, SIGKILL); p.kill(); p.waitForFinished(3000); return {false, {}, QObject::tr("Command timed out or produced too much output: %1.").arg(program)}; }
    output += p.readAllStandardOutput(); errors += p.readAllStandardError();
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
        return {false, output, QObject::tr("Command failed: %1. %2").arg(program, QString::fromUtf8(errors).left(1000))};
    return {true, output, {}};
}
QStringList DesktopSettings::colorKeys() {
    return {"accent", "selection", "muted", "background", "dark_background", "darker_background", "lighter_background",
        "foreground", "dark_foreground", "light_foreground", "bright_foreground", "red", "yellow", "green", "cyan", "blue",
        "magenta", "orange", "brown", "bright_red", "bright_yellow", "bright_green", "bright_cyan", "bright_blue", "bright_magenta"};
}
QString DesktopSettings::validatePalette(const QJsonObject &palette) {
    static const QRegularExpression hex("^#[0-9a-fA-F]{6}\\z");
    if (palette["mode"] != "dark" && palette["mode"] != "light") return tr("Choose a light or dark palette.");
    for (const auto &key : colorKeys()) if (!hex.match(palette[key].toString()).hasMatch()) return tr("Use a six-digit HEX color for %1.").arg(key);
    for (auto i = palette.begin(); i != palette.end(); ++i)
        if (i.key() != "mode" && (!QRegularExpression("^[a-z_]+\\z").match(i.key()).hasMatch() || !hex.match(i.value().toString()).hasMatch()))
            return tr("Unsupported palette entry: %1.").arg(i.key());
    return {};
}
QJsonObject DesktopSettings::readPalette(const QString &path, QString &error) {
    const auto bytes = readSmall(path, error, 64 * 1024);
    QJsonObject palette;
    const QRegularExpression entry("^([a-z_]+)\\s*=\\s*[\"']?([^\"'\\s]+)[\"']?\\s*(?:#.*)?$");
    for (const auto &line : QString::fromUtf8(bytes).split('\n')) {
        if (line.trimmed().isEmpty() || line.trimmed().startsWith('#')) continue;
        const auto m = entry.match(line.trimmed());
        if (!m.hasMatch() || palette.contains(m.captured(1))) { error = tr("Unsupported or duplicate palette entry in %1.").arg(path); return {}; }
        palette.insert(m.captured(1), m.captured(2));
    }
    if (error.isEmpty()) error = validatePalette(palette);
    return palette;
}
QByteArray DesktopSettings::paletteToml(const QJsonObject &palette) {
    QByteArray data;
    for (auto it = palette.begin(); it != palette.end(); ++it) data += it.key().toUtf8() + " = \"" + it.value().toString().toUtf8() + "\"\n";
    return data;
}
QString DesktopSettings::palettePath(const QString &slug) const {
    const auto user = m_paths.userThemes + "/" + slug + "/colors.toml";
    return QFileInfo::exists(user) ? user : m_paths.stockThemes + "/" + slug + "/colors.toml";
}
bool DesktopSettings::dirty() const {
    if (m_palette.size() != m_savedPalette.size()) return true;
    for (auto it = m_palette.begin(); it != m_palette.end(); ++it) {
        if (!m_savedPalette.contains(it.key())) return true;
        if (it.value().toString().trimmed().compare(m_savedPalette.value(it.key()).toString().trimmed(), Qt::CaseInsensitive) != 0)
            return true;
    }
    if (!m_baseline.isEmpty()) {
        for (auto it = m_baseline.begin(); it != m_baseline.end(); ++it) {
            if (m_settings.value(it.key()) != it.value()) return true;
        }
    }
    if (!m_baseVisibility.isEmpty()) {
        for (auto it = m_baseVisibility.begin(); it != m_baseVisibility.end(); ++it) {
            if (m_visibility.contains(it.key()) && m_visibility.value(it.key()).toBool() != it.value().toBool())
                return true;
        }
    }
    if (m_preservation != m_basePreservation)
        return true;
    return false;
}
bool DesktopSettings::hasPreservationReport() const {
    return !m_preservationReport.isEmpty();
}
bool DesktopSettings::hasPreservationAttention() const {
    if (m_preservationReport.isEmpty()) return false;
    return !m_preservationReport["acknowledged"].toBool()
        || !m_preservationReport["attention"].toArray().isEmpty();
}
bool DesktopSettings::canRestore() const { return QFileInfo::exists(m_paths.store + "/restore.json"); }
void DesktopSettings::reportError(const QString &error) { m_message = error; emit changed(); }
void DesktopSettings::clearReview() { m_plan = {}; m_review.clear(); emit changed(); }

namespace {
QJsonObject loadPreservationSnapshot(const DesktopSettings::Paths &paths, const DesktopSettings::Runner &runner) {
    const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
    QString pErr;
    auto policy = DesktopPreservation::readPolicy(pPaths, pErr);
    if (!pErr.isEmpty()) policy = DesktopPreservation::defaultPolicy();

    QString sErr;
    auto state = DesktopPreservation::readState(pPaths, sErr);
    if (policy["enabled"].toBool() && !DesktopPreservation::isUpdateInProgress(pPaths)) {
        const auto cur = DesktopPreservation::systemCursor(pPaths);
        const auto last = state["lastCursor"].toString();
        if (state["pendingReconcile"].toBool() || (!last.isEmpty() && cur != last)) {
            DesktopPreservation::ReconcileOptions opts;
            opts.trigger = state["pendingReason"].toString().isEmpty() ? "on-open" : state["pendingReason"].toString();
            DesktopPreservation::reconcile(pPaths, runner, opts);
            state = DesktopPreservation::readState(pPaths, sErr);
        }
    }
    return {{"preservation", policy}, {"report", state["latestReport"].toObject()}};
}
} // namespace

void DesktopSettings::reload() {
    if (busy()) return;
    clearReview();
    const auto paths = m_paths;
    const auto runner = m_run;
    work([paths, runner] {
        QStringList themes;
        for (const auto &base : {paths.stockThemes, paths.userThemes})
            for (const auto &name : QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                if (slugValid(name)) themes.append(name);
        themes.removeDuplicates(); themes.sort();
        auto out = loadPreservationSnapshot(paths, runner);
        out["themes"] = QJsonArray::fromStringList(themes);
        return out;
    }, [this](const auto &result) {
        m_themes.clear(); for (const auto &v : result["themes"].toArray()) m_themes.append(v.toString());
        const bool hadPresDraft = (m_preservation != m_basePreservation);
        m_basePreservation = result["preservation"].toObject();
        if (!hadPresDraft) m_preservation = m_basePreservation;
        m_preservationReport = result["report"].toObject();
        if (m_palette.isEmpty()) loadTheme(currentTheme(m_paths));
    });
}
void DesktopSettings::loadTheme(const QString &slug) {
    if (busy()) return;
    if (!slugValid(slug)) { reportError(tr("Select an available theme.")); return; }
    clearReview(); const auto path = palettePath(slug);
    work([path] { QString error; const auto p = readPalette(path, error); return error.isEmpty() ? QJsonObject{{"palette", p}} : fail(error); },
        [this, slug](const auto &result) {
            if (result.contains("error")) return;
            m_theme = slug; m_palette = result["palette"].toObject(); m_savedPalette = m_palette;
        });
}
void DesktopSettings::setColor(const QString &key, const QString &value) {
    if (busy() || !m_palette.contains(key)) return;
    QString normalized = value;
    const QString saved = m_savedPalette.value(key).toString();
    if (!saved.isEmpty() && normalized.trimmed().compare(saved, Qt::CaseInsensitive) == 0)
        normalized = saved;
    if (m_palette.value(key).toString() == normalized) return;
    clearReview(); m_palette[key] = normalized; emit changed();
}
void DesktopSettings::saveTheme(const QString &name) {
    if (busy()) return;
    const auto slug = "bowerbird-" + name;
    if (!slugValid(name) || !slugValid(slug)) { reportError(tr("Use a short name with lowercase letters, numbers, and hyphens.")); return; }
    const auto error = validatePalette(m_palette);
    if (!error.isEmpty()) { reportError(error); return; }
    clearReview();
    const auto paths = m_paths; const auto palette = m_palette; const auto source = m_theme;
    work([paths, palette, slug, source] {
        QString error;
        if (!QDir().mkpath(paths.userThemes)) return fail(tr("Could not create the user theme folder."));
        QTemporaryDir staging(paths.userThemes + "/.bowerbird-XXXXXX");
        if (!staging.isValid()) return fail(tr("Could not stage the theme."));
        if (!writeAtomic(staging.path() + "/colors.toml", paletteToml(palette), error)) return fail(error);
        // Copy only palette assets, never executable/config overrides from source themes.
        qint64 total = 0; int count = 0;
        for (const auto &base : {paths.userThemes, paths.stockThemes}) {
            const QDir backgrounds(base + "/" + source + "/backgrounds");
            for (const auto &file : backgrounds.entryInfoList({"*.jpg", "*.jpeg", "*.png", "*.webp"}, QDir::Files)) {
                if (count >= 4 || file.isSymLink() || file.size() > 32 * 1024 * 1024 || total + file.size() > 64 * 1024 * 1024) continue;
                QDir().mkpath(staging.path() + "/backgrounds");
                if (!QFile::copy(file.filePath(), staging.path() + "/backgrounds/" + QString::number(count) + "-" + file.fileName())) return fail(tr("Could not copy the theme background."));
                total += file.size(); ++count;
            }
        }
        if (!QDir().rename(staging.path(), paths.userThemes + "/" + slug)) return fail(tr("That theme name already exists, or the folder is not writable."));
        return QJsonObject{{"theme", slug}};
    }, [this](const auto &result) {
        if (result.contains("error")) return;
        m_theme = result["theme"].toString(); m_savedPalette = m_palette;
        if (!m_themes.contains(m_theme)) { m_themes.append(m_theme); m_themes.sort(); }
        m_message = tr("Theme saved. Review changes before applying it to the desktop.");
    });
}

namespace {
struct AppChoice { QString role, id, label, executable, package; };
QList<AppChoice> knownApps() {
    return {
        {"fileManager", "westfarthing-strata.desktop", "Strata", "strata", ""},
        {"fileManager", "org.kde.dolphin.desktop", "Dolphin", "dolphin", "dolphin"},
        {"fileManager", "thunar.desktop", "Thunar", "thunar", "thunar"},
        {"fileManager", "org.gnome.Nautilus.desktop", "Files (Nautilus)", "nautilus", "nautilus"},
        {"fileManager", "folio.desktop", "Folio", "folio", "folio"},
        {"pdf", "org.gnome.Papers.desktop", "Papers", "papers", "papers"},
        {"pdf", "org.kde.okular.desktop", "Okular", "okular", "okular"},
        {"video", "mpv.desktop", "mpv", "mpv", "mpv"},
        {"video", "vlc.desktop", "VLC", "vlc", "vlc"},
        {"video", "omaview.desktop", "Omaview", "omaview", "omaview"},
        {"image", "org.gnome.Loupe.desktop", "Loupe", "loupe", "loupe"},
        {"image", "omaview.desktop", "Omaview", "omaview", "omaview"},
        {"browser", "firefox", "Firefox", "firefox", "firefox"},
        {"browser", "chromium", "Chromium", "chromium", "chromium"},
        {"browser", "chrome", "Google Chrome", "google-chrome-stable", "google-chrome"},
        {"terminal", "foot", "Foot", "foot", "foot"},
        {"terminal", "alacritty", "Alacritty", "alacritty", "alacritty"},
        {"terminal", "kitty", "Kitty", "kitty", "kitty"},
        {"terminal", "ghostty", "Ghostty", "ghostty", "ghostty"},
        {"editor", "plain", "Plain", "plain", "plain"},
        {"editor", "code", "Visual Studio Code", "code", "visual-studio-code-bin"},
        {"editor", "zed", "Zed", "zed", "zed"},
        {"editor", "nvim", "Neovim", "nvim", "neovim"}
    };
}
QString userApps(const DesktopSettings::Paths &p) { return p.apps.isEmpty() ? p.store + "/applications" : p.apps; }
QStringList roles() { return {"fileManager", "pdf", "video", "image", "browser", "terminal", "editor"}; }
QString mimeFor(const QString &role) {
    return QMap<QString, QString>{{"fileManager", "inode/directory"}, {"pdf", "application/pdf"},
        {"video", "video/mp4"}, {"image", "image/png"}}.value(role);
}

QString extractExecBinary(const QString &tryExec, const QString &execLine) {
    auto candidate = tryExec.trimmed();
    if (candidate.isEmpty()) {
        auto line = execLine.trimmed();
        if (line.startsWith('"')) {
            const auto end = line.indexOf('"', 1);
            candidate = end > 1 ? line.mid(1, end - 1) : line.mid(1);
        } else {
            candidate = line.section(' ', 0, 0);
        }
    }
    const auto base = QFileInfo(candidate).fileName();
    return QRegularExpression("^[A-Za-z0-9_.+-]{1,200}\\z").match(base).hasMatch() ? base : QString();
}

QVariantMap appCatalog(const DesktopPreservation::Paths &pPaths, const DesktopPreservation::Catalog &cat,
                       const DesktopSettings::Runner &runner) {
    QVariantMap result;
    for (const auto &a : knownApps()) {
        auto items = result.value(a.role).toList();
        const QString desktopEntry = !mimeFor(a.role).isEmpty() ? a.id : QString();
        const auto pkg = DesktopPreservation::resolvePackageForApp(pPaths, cat, runner, desktopEntry, a.package, a.executable);
        const bool isInstalled = cat.pacmanAvailable && pkg["source"].toString() == "repo"
            ? (cat.installedPackages.contains(pkg["name"].toString()) && !DesktopPreservation::findExecutable(pPaths, a.executable).isEmpty())
            : !DesktopPreservation::findExecutable(pPaths, a.executable).isEmpty();
        items.append(QVariantMap{
            {"id", a.id},
            {"label", a.label},
            {"installed", isInstalled},
            {"executable", a.executable},
            {"desktopEntry", desktopEntry},
            {"package", pkg["name"].toString().isEmpty() ? a.package : pkg["name"].toString()},
            {"packageSource", pkg["source"].toString()},
            {"repository", pkg["repository"].toString()},
            {"protectablePackage", pkg["source"].toString() == "repo" && !pkg["name"].toString().isEmpty()}
        });
        result[a.role] = items;
    }

    QStringList scanDirs = pPaths.appRoots;
    if (scanDirs.isEmpty()) {
        for (const auto &root : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
            scanDirs.append(root + "/applications");
    }
    for (const auto &appDir : scanDirs) {
        for (const auto &file : QDir(appDir).entryInfoList({"*.desktop"}, QDir::Files)) {
            QSettings entry(file.filePath(), QSettings::IniFormat); entry.beginGroup("Desktop Entry");
            if (entry.value("Hidden", false).toBool() || entry.value("Type").toString() != "Application") continue;
            auto mimes = entry.value("MimeType").toString().split(';');
            const auto tryExec = entry.value("TryExec").toString();
            if (!tryExec.isEmpty() && DesktopPreservation::findExecutable(pPaths, tryExec).isEmpty()) continue;
            const auto execName = extractExecBinary(tryExec, entry.value("Exec").toString());
            const auto pkg = DesktopPreservation::resolvePackageForApp(pPaths, cat, runner, file.fileName(), {}, execName);
            for (const auto &role : roles()) {
                if (mimeFor(role).isEmpty() || !mimes.contains(mimeFor(role))) continue;
                auto items = result.value(role).toList(); bool found = false;
                for (const auto &item : items) if (item.toMap()["id"].toString() == file.fileName()) found = true;
                if (!found) {
                    items.append(QVariantMap{
                        {"id", file.fileName()},
                        {"label", entry.value("Name", file.baseName()).toString()},
                        {"installed", true},
                        {"executable", execName},
                        {"desktopEntry", file.fileName()},
                        {"package", pkg["name"].toString()},
                        {"packageSource", pkg["source"].toString()},
                        {"repository", pkg["repository"].toString()},
                        {"protectablePackage", pkg["source"].toString() == "repo" && !pkg["name"].toString().isEmpty()}
                    });
                }
                result[role] = items;
            }
        }
    }
    return result;
}

QJsonArray enrichLaunchers(const QJsonArray &raw, const DesktopPreservation::Paths &pPaths,
                           const DesktopPreservation::Catalog &cat, const DesktopSettings::Runner &runner) {
    QJsonArray out;
    QHash<QString, QString> knownPkgByDesktop;
    QHash<QString, QString> knownExecByDesktop;
    for (const auto &a : knownApps()) {
        if (a.id.endsWith(".desktop")) {
            if (!a.package.isEmpty()) knownPkgByDesktop.insert(a.id, a.package);
            if (!a.executable.isEmpty()) knownExecByDesktop.insert(a.id, a.executable);
        }
    }
    for (const auto &v : raw) {
        auto o = v.toObject();
        const auto id = o["id"].toString();
        QString execName = knownExecByDesktop.value(id);
        if (execName.isEmpty() && QFileInfo::exists(o["path"].toString())) {
            QSettings entry(o["path"].toString(), QSettings::IniFormat);
            entry.beginGroup("Desktop Entry");
            execName = extractExecBinary(entry.value("TryExec").toString(), entry.value("Exec").toString());
        }
        const auto pkg = DesktopPreservation::resolvePackageForApp(
            pPaths, cat, runner, id, knownPkgByDesktop.value(id), execName);
        o["executable"] = execName;
        o["package"] = pkg["name"].toString();
        o["packageSource"] = pkg["source"].toString();
        o["repository"] = pkg["repository"].toString();
        o["protectablePackage"] = !o["protected"].toBool()
            && pkg["source"].toString() == "repo" && !pkg["name"].toString().isEmpty();
        out.append(o);
    }
    return out;
}

QString ensureApps(const DesktopPreservation::Paths &pPaths, const DesktopPreservation::Catalog &cat,
                   const DesktopSettings::Runner &runner, const QJsonObject &settings, const QJsonObject &before) {
    const auto catalog = appCatalog(pPaths, cat, runner);
    for (const auto &role : roles()) {
        const auto value = settings[role].toString();
        if (value == before[role].toString()) continue;
        bool found = false;
        for (const auto &v : catalog.value(role).toList()) {
            const auto item = v.toMap();
            if (item["id"].toString() == value && item["installed"].toBool()) found = true;
        }
        if (!found) return QObject::tr("Install the selected application for %1 before applying this profile.").arg(role);
    }
    return {};
}
const QByteArray blockStart = "-- BEGIN WESTFARTHING BOWERBIRD\n";
const QByteArray blockEnd = "-- END WESTFARTHING BOWERBIRD\n";
QString lookPath(const DesktopSettings::Paths &p) { return p.config + "/hypr/looknfeel.lua"; }
QString lookFingerprint(const DesktopSettings::Paths &p, QString &error) {
    if (!QFileInfo::exists(lookPath(p))) return "absent";
    if (QFileInfo(lookPath(p)).isSymLink()) { error = QObject::tr("Bowerbird cannot edit a symlinked looknfeel.lua."); return {}; }
    return digest(readSmall(lookPath(p), error));
}
QString settingLabel(const QString &key) {
    const QMap<QString,QString> names{{"font", QObject::tr("Monospace font")}, {"textSize", QObject::tr("Text size")},
        {"corners", QObject::tr("Window corners")}, {"gapsIn", QObject::tr("Inner gaps")}, {"gapsOut", QObject::tr("Outer gaps")},
        {"borderWidth", QObject::tr("Border width")}, {"noGaps", QObject::tr("Remove gaps")}, {"barPosition", QObject::tr("Bar position")},
        {"barBackground", QObject::tr("Bar background")}, {"fileManager", QObject::tr("Folder explorer")}, {"browser", QObject::tr("Web browser")},
        {"terminal", QObject::tr("Terminal")}, {"editor", QObject::tr("Editor")}, {"pdf", QObject::tr("PDF documents")},
        {"video", QObject::tr("MP4 video")}, {"image", QObject::tr("PNG images")}, {"filesShortcut", QObject::tr("Use the folder explorer for Super+Shift+F")}};
    return names.value(key, key);
}
QStringList settingKeys() {
    auto keys = roles(); keys += {"font", "textSize", "corners", "barPosition", "barBackground", "gapsIn", "gapsOut", "borderWidth", "noGaps", "filesShortcut"}; return keys;
}
}

QString DesktopSettings::validateSettings(const QJsonObject &s) {
    for (auto i = s.begin(); i != s.end(); ++i) if (!settingKeys().contains(i.key())) return tr("Unknown desktop setting: %1.").arg(i.key());
    const QMap<QString, QPair<int,int>> ranges{{"textSize", {9,20}}, {"gapsIn", {0,100}}, {"gapsOut", {0,100}}, {"borderWidth", {0,10}}};
    for (auto i = ranges.begin(); i != ranges.end(); ++i) {
        const auto v = s[i.key()]; if (!v.isDouble() || v.toDouble() != v.toInt(-1) || v.toInt() < i.value().first || v.toInt() > i.value().second)
            return tr("Invalid value for %1.").arg(i.key());
    }
    const QMap<QString, QStringList> enums{{"corners", {"theme", "sharp", "rounded"}}, {"barPosition", {"top", "bottom", "left", "right"}}, {"barBackground", {"opaque", "glassy", "none"}}};
    for (auto i = enums.begin(); i != enums.end(); ++i) if (!i.value().contains(s[i.key()].toString())) return tr("Invalid value for %1.").arg(i.key());
    if (!s["noGaps"].isBool() || !s["filesShortcut"].isBool()) return tr("Invalid desktop toggle.");
    for (const auto &key : roles() + QStringList{"font"}) {
        const auto value = s[key].toString();
        if (!s[key].isString() || value.size() > 200 || value.contains(QRegularExpression("[\\x00-\\x1f\\x7f]"))) return tr("Invalid value for %1.").arg(key);
        if (key != "font" && !value.isEmpty() && !QRegularExpression("^[A-Za-z0-9_.-]+\\z").match(value).hasMatch()) return tr("Invalid application identifier.");
    }
    if (s["font"].toString().isEmpty()) return tr("Choose an installed font.");
    return {};
}
QJsonObject DesktopSettings::readSettings(const Paths &paths, const Runner &runner, QString &error) {
    QJsonObject s;
    auto query = [&](const QString &key, const QString &program, const QStringList &args) {
        const auto r = runner(program, args);
        if (!r.ok && error.isEmpty()) error = r.error;
        s[key] = QString::fromUtf8(r.output).trimmed();
    };
    query("font", "omarchy", {"font", "current"});
    query("corners", "omarchy", {"hyprland", "corners"});
    query("barPosition", "omarchy", {"bar", "position"});
    query("barBackground", "omarchy", {"bar", "background"});
    query("textSize", "omarchy", {"display", "text", "size"});
    const auto size = QRegularExpression("text size: ([0-9]+)").match(s["textSize"].toString());
    s["textSize"] = size.hasMatch() ? size.captured(1).toInt() : -1;
    for (const auto &key : roles()) {
        if (!mimeFor(key).isEmpty()) query(key, "xdg-mime", {"query", "default", mimeFor(key)});
        else query(key, "omarchy", {"default", key});
    }
    for (const auto &entry : QList<QPair<QString,QString>>{{"gapsIn", "general:gaps_in"}, {"gapsOut", "general:gaps_out"}, {"borderWidth", "general:border_size"}}) {
        const auto r = runner("hyprctl", {"-j", "getoption", entry.second});
        const auto o = QJsonDocument::fromJson(r.output).object(); int value = -1;
        if (o["int"].isDouble()) value = o["int"].toInt();
        else {
            const auto parts = o["css"].toString().split(' ', Qt::SkipEmptyParts);
            bool ok = false; if (!parts.isEmpty()) value = parts[0].toInt(&ok);
            if (!ok) value = -1;
            for (const auto &part : parts) if (part != parts.value(0)) value = -1;
        }
        if (!r.ok && error.isEmpty()) error = r.error;
        s[entry.first] = value;
    }
    s["noGaps"] = QFileInfo::exists(paths.state + "/toggles/hypr/window-no-gaps.lua");
    QString readError;
    const auto look = QFileInfo::exists(lookPath(paths)) ? readSmall(lookPath(paths), readError) : QByteArray();
    s["filesShortcut"] = look.contains("-- Bowerbird files shortcut\n");
    if (error.isEmpty()) error = readError;
    if (error.isEmpty()) error = validateSettings(s);
    return s;
}
QByteArray DesktopSettings::geometryConfig(const QByteArray &original, const QJsonObject &s, QString &error) {
    if (!validateSettings(s).isEmpty()) { error = validateSettings(s); return {}; }
    const auto start = original.indexOf(blockStart), end = original.indexOf(blockEnd);
    if ((start < 0) != (end < 0) || (start >= 0 && (end < start || original.indexOf(blockStart, start + 1) >= 0 || original.indexOf(blockEnd, end + 1) >= 0))) {
        error = tr("The Bowerbird section in looknfeel.lua was edited. Resolve it before applying."); return {};
    }
    auto text = original;
    if (start >= 0) text.remove(start, end + blockEnd.size() - start);
    if (!text.isEmpty() && !text.endsWith('\n')) text += '\n';
    text += blockStart;
    text += QString("hl.config({ general = { gaps_in = %1, gaps_out = %2, border_size = %3 } })\n")
        .arg(s["gapsIn"].toInt()).arg(s["gapsOut"].toInt()).arg(s["borderWidth"].toInt()).toUtf8();
    if (s["filesShortcut"].toBool()) {
        // A fixed command delegates to the MIME default; imported data never becomes Lua.
        text += "-- Bowerbird files shortcut\no.rebind(\"SUPER + SHIFT + F\", \"File manager\", \"xdg-open ~\")\n";
    }
    text += blockEnd;
    return text;
}

void DesktopSettings::updateRoleProtectionTarget(const QString &role, const QString &appId) {
    if (!roles().contains(role) || appId.isEmpty()) return;
    QVariantMap foundItem;
    for (const auto &v : m_appChoices.value(role).toList()) {
        const auto m = v.toMap();
        if (m["id"].toString() == appId) { foundItem = m; break; }
    }
    const QString label = foundItem.value("label", appId).toString();
    const QString executable = foundItem.value("executable").toString();
    const QString desktopEntry = !mimeFor(role).isEmpty() ? appId : foundItem.value("desktopEntry").toString();
    const QString pkgName = foundItem.value("package").toString();
    QString pkgSource = foundItem.value("packageSource").toString();
    const QString pkgRepo = foundItem.value("repository").toString();
    if (pkgSource.isEmpty())
        pkgSource = (!pkgName.isEmpty() && DesktopPreservation::validPackageName(pkgName)) ? "repo" : "unmanaged";

    QJsonObject pkgObj{
        {"name", pkgSource == "unmanaged" ? "" : pkgName},
        {"source", pkgSource},
        {"repository", pkgSource == "repo" ? pkgRepo : ""}
    };

    auto defs = m_preservation["protectedDefaults"].toObject();
    const auto oldPkgName = defs.value(role).toObject()["package"].toObject()["name"].toString();
    defs[role] = QJsonObject{
        {"id", appId},
        {"label", label},
        {"executable", executable},
        {"desktopEntry", desktopEntry},
        {"package", pkgObj}
    };
    m_preservation["protectedDefaults"] = defs;

    auto pkgs = m_preservation["protectedPackages"].toArray();
    if (!oldPkgName.isEmpty() && oldPkgName != pkgName) {
        bool usedElsewhere = false;
        for (auto it = defs.begin(); it != defs.end(); ++it)
            if (it.value().toObject()["package"].toObject()["name"].toString() == oldPkgName) usedElsewhere = true;
        if (!usedElsewhere) {
            QJsonArray filtered;
            for (const auto &v : pkgs) if (v.toObject()["name"].toString() != oldPkgName) filtered.append(v);
            pkgs = filtered;
        }
    }
    if (pkgSource == "repo" && !pkgName.isEmpty()) {
        bool exists = false;
        for (const auto &v : pkgs) if (v.toObject()["name"].toString() == pkgName) exists = true;
        if (!exists) {
            pkgs.append(QJsonObject{
                {"name", pkgName},
                {"source", "repo"},
                {"repository", pkgRepo},
                {"label", label},
                {"desktopEntry", desktopEntry},
                {"executable", executable}
            });
        }
    }
    m_preservation["protectedPackages"] = pkgs;
}

void DesktopSettings::setSetting(const QString &key, const QVariant &value) {
    if (busy() || !m_settings.contains(key) || !value.isValid() || value.isNull()) return;
    const QJsonValue next = QJsonValue::fromVariant(value);
    if (next.isNull() || next.isUndefined() || m_settings.value(key) == next) return;
    clearReview();
    m_settings[key] = next;
    if (roles().contains(key) && isRoleProtected(key))
        updateRoleProtectionTarget(key, next.toString());
    if (key == "filesShortcut" && !next.toBool() && isFilesShortcutProtected()) {
        auto ps = m_preservation["protectedSettings"].toObject();
        ps["filesShortcut"] = false;
        m_preservation["protectedSettings"] = ps;
    }
    emit changed();
}
void DesktopSettings::refreshSettings() {
    if (busy()) return;
    clearReview(); const auto paths = m_paths; const auto runner = m_run;
    work([paths, runner] {
        QString error; const auto settings = readSettings(paths, runner, error);
        const auto fonts = runner("omarchy", {"font", "list"});
        if (error.isEmpty() && !fonts.ok) error = fonts.error;
        if (!error.isEmpty()) return fail(error);
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        const auto cat = DesktopPreservation::queryCatalog(pPaths, runner);
        const auto rawLaunchers = LauncherConfig::list(userApps(paths), paths.appRoots);
        auto out = loadPreservationSnapshot(paths, runner);
        out["settings"] = settings;
        out["fonts"] = QString::fromUtf8(fonts.output);
        out["apps"] = QJsonObject::fromVariantMap(appCatalog(pPaths, cat, runner));
        out["launchers"] = enrichLaunchers(rawLaunchers, pPaths, cat, runner);
        return out;
    }, [this](const auto &r) {
        if (r.contains("error")) return;
        m_settings = r["settings"].toObject(); m_baseline = m_settings;
        m_launchers = r["launchers"].toArray().toVariantList(); emit launchersChanged();
        m_baseVisibility = {};
        for (const auto &v : r["launchers"].toArray()) { const auto o = v.toObject(); if (!o["protected"].toBool()) m_baseVisibility[o["id"].toString()] = o["shown"]; }
        m_visibility = m_baseVisibility;
        m_fonts = r["fonts"].toString().split('\n', Qt::SkipEmptyParts);
        if (!m_fonts.contains(m_settings["font"].toString())) m_fonts.prepend(m_settings["font"].toString());
        m_appChoices = r["apps"].toObject().toVariantMap();
        for (const auto &role : roles()) {
            const auto selected = m_settings[role].toString(); auto choices = m_appChoices[role].toList(); bool found = false;
            for (const auto &v : choices) if (v.toMap()["id"].toString() == selected) found = true;
            if (!found) {
                choices.prepend(QVariantMap{
                    {"id", selected},
                    {"label", selected.isEmpty() ? tr("Not configured") : selected},
                    {"installed", true},
                    {"executable", ""},
                    {"desktopEntry", !mimeFor(role).isEmpty() ? selected : ""},
                    {"package", ""},
                    {"packageSource", "unmanaged"},
                    {"repository", ""},
                    {"protectablePackage", false}
                });
            }
            m_appChoices[role] = choices;
        }
        const bool hadPresDraft = (m_preservation != m_basePreservation);
        m_basePreservation = r["preservation"].toObject();
        if (!hadPresDraft) m_preservation = m_basePreservation;
        m_preservationReport = r["report"].toObject();
    });
}
void DesktopSettings::installApp(const QString &role, const QString &id) {
    if (busy()) return;
    for (const auto &app : knownApps()) if (app.role == role && app.id == id && !app.package.isEmpty()) {
        if (!QStandardPaths::findExecutable(app.executable).isEmpty()) { reportError(tr("This application is already installed. Refresh to update the list.")); return; }
        // The terminal owns any package-manager authentication and installation progress.
        if (!launchTerminal({"omarchy", "pkg", "add", app.package}))
            reportError(tr("Could not open a terminal for installation."));
        else reportError(tr("Installation opened in a terminal. Refresh applications when it finishes; defaults have not changed."));
        return;
    }
    reportError(tr("No supported package installer is available for this application."));
}

void DesktopSettings::setPreservationEnabled(bool enabled) {
    if (busy() || m_preservation["enabled"].toBool() == enabled) return;
    clearReview();
    m_preservation["enabled"] = enabled;
    emit changed();
}

bool DesktopSettings::isRoleProtected(const QString &role) const {
    return m_preservation["protectedDefaults"].toObject().contains(role);
}

void DesktopSettings::setRoleProtected(const QString &role, bool enabled) {
    if (busy() || !roles().contains(role) || isRoleProtected(role) == enabled) return;
    if (enabled && m_settings[role].toString().isEmpty()) {
        reportError(tr("Choose a default application before preserving this role across updates."));
        return;
    }
    clearReview();
    if (enabled) {
        m_preservation["enabled"] = true;
        updateRoleProtectionTarget(role, m_settings[role].toString());
    } else {
        auto defs = m_preservation["protectedDefaults"].toObject();
        const auto removedPkg = defs.value(role).toObject()["package"].toObject()["name"].toString();
        defs.remove(role);
        m_preservation["protectedDefaults"] = defs;
        if (!removedPkg.isEmpty()) {
            bool usedElsewhere = false;
            for (auto it = defs.begin(); it != defs.end(); ++it)
                if (it.value().toObject()["package"].toObject()["name"].toString() == removedPkg) usedElsewhere = true;
            if (!usedElsewhere) {
                QJsonArray filtered;
                for (const auto &v : m_preservation["protectedPackages"].toArray())
                    if (v.toObject()["name"].toString() != removedPkg) filtered.append(v);
                m_preservation["protectedPackages"] = filtered;
            }
        }
    }
    emit changed();
}

bool DesktopSettings::isFilesShortcutProtected() const {
    return m_preservation["protectedSettings"].toObject()["filesShortcut"].toBool();
}

void DesktopSettings::setFilesShortcutProtected(bool enabled) {
    if (busy() || isFilesShortcutProtected() == enabled) return;
    if (enabled && !m_settings["filesShortcut"].toBool()) {
        m_settings["filesShortcut"] = true;
    }
    clearReview();
    if (enabled) m_preservation["enabled"] = true;
    auto ps = m_preservation["protectedSettings"].toObject();
    ps["filesShortcut"] = enabled;
    m_preservation["protectedSettings"] = ps;
    emit changed();
}

bool DesktopSettings::isPackageProtected(const QString &packageName) const {
    if (packageName.isEmpty()) return false;
    for (const auto &v : m_preservation["protectedPackages"].toArray())
        if (v.toObject()["name"].toString() == packageName) return true;
    const auto defs = m_preservation["protectedDefaults"].toObject();
    for (auto it = defs.begin(); it != defs.end(); ++it) {
        const auto pkg = it.value().toObject()["package"].toObject();
        if (pkg["source"].toString() == "repo" && pkg["name"].toString() == packageName) return true;
    }
    return false;
}

void DesktopSettings::setPackageProtected(const QString &packageName, const QString &desktopId, const QString &label,
                                          const QString &executable, const QString &repository, bool enabled) {
    if (busy() || !DesktopPreservation::validPackageName(packageName)) return;
    if (isPackageProtected(packageName) == enabled) return;
    clearReview();
    auto pkgs = m_preservation["protectedPackages"].toArray();
    if (enabled) {
        m_preservation["enabled"] = true;
        pkgs.append(QJsonObject{
            {"name", packageName},
            {"source", "repo"},
            {"repository", repository},
            {"label", label.isEmpty() ? packageName : label},
            {"desktopEntry", DesktopPreservation::validDesktopId(desktopId) ? desktopId : ""},
            {"executable", executable}
        });
        m_preservation["protectedPackages"] = pkgs;
    } else {
        QJsonArray filtered;
        for (const auto &v : pkgs)
            if (v.toObject()["name"].toString() != packageName) filtered.append(v);
        m_preservation["protectedPackages"] = filtered;

        auto defs = m_preservation["protectedDefaults"].toObject();
        for (const auto &role : defs.keys()) {
            if (defs[role].toObject()["package"].toObject()["name"].toString() == packageName)
                defs.remove(role);
        }
        m_preservation["protectedDefaults"] = defs;
    }
    emit changed();
}

namespace {
QJsonObject removePackageFromPolicyObject(QJsonObject policy, const QString &packageName) {
    QJsonArray filtered;
    for (const auto &v : policy["protectedPackages"].toArray())
        if (v.toObject()["name"].toString() != packageName) filtered.append(v);
    policy["protectedPackages"] = filtered;

    auto defs = policy["protectedDefaults"].toObject();
    for (const auto &role : defs.keys()) {
        if (defs[role].toObject()["package"].toObject()["name"].toString() == packageName)
            defs.remove(role);
    }
    policy["protectedDefaults"] = defs;
    return policy;
}

void pruneReportForPackage(const DesktopPreservation::Paths &pPaths, const QString &packageName, QJsonObject &reportOut) {
    QString err;
    auto state = DesktopPreservation::readState(pPaths, err);
    auto report = state["latestReport"].toObject();
    if (!report.isEmpty()) {
        QJsonArray att;
        bool needInstall = false;
        for (const auto &v : report["attention"].toArray()) {
            const auto o = v.toObject();
            if (o["target"].toString() == packageName) continue;
            if (o["requiresInstall"].toBool()) needInstall = true;
            att.append(o);
        }
        report["attention"] = att;
        report["requiresInstall"] = needInstall;
        if (att.isEmpty()) report["acknowledged"] = true;
        state["latestReport"] = report;
    }
    state["lastCursor"] = DesktopPreservation::systemCursor(pPaths);
    DesktopPreservation::writeState(pPaths, state, err);
    reportOut = report;
}
} // namespace

void DesktopSettings::removeAndStopProtecting(const QString &packageName, const QString &fallbackAppId) {
    if (busy()) return;
    if (!DesktopPreservation::validPackageName(packageName)) {
        reportError(tr("Invalid package name: %1.").arg(packageName));
        return;
    }
    clearReview();
    const auto paths = m_paths;
    const auto runner = m_run;
    work([paths, runner, packageName, fallbackAppId] {
        QDir().mkpath(paths.store);
        QLockFile lock(paths.store + "/apply.lock");
        if (!lock.tryLock(0)) return fail(tr("Another Bowerbird operation is running."));
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        QString error;
        auto policy = DesktopPreservation::readPolicy(pPaths, error);
        if (!error.isEmpty()) return fail(error);

        const auto oldDefs = policy["protectedDefaults"].toObject();
        if (!fallbackAppId.isEmpty()) {
            for (auto it = oldDefs.begin(); it != oldDefs.end(); ++it) {
                if (it.value().toObject()["package"].toObject()["name"].toString() == packageName) {
                    const auto role = it.key();
                    const auto mime = DesktopPreservation::mimeForRole(role);
                    if (mime.isEmpty()) runner("omarchy", {"default", role, fallbackAppId});
                    else runner("xdg-mime", {"default", fallbackAppId, mime});
                }
            }
        }

        policy = removePackageFromPolicyObject(policy, packageName);
        if (!DesktopPreservation::writePolicy(pPaths, policy, error)) return fail(error);
        const auto trigErr = DesktopPreservation::syncTriggers(pPaths, runner, policy["enabled"].toBool());
        if (!trigErr.isEmpty()) return fail(trigErr);
        QJsonObject report;
        pruneReportForPackage(pPaths, packageName, report);
        return QJsonObject{{"policy", policy}, {"report", report}};
    }, [this, packageName](const auto &r) {
        if (r.contains("error")) return;
        m_basePreservation = r["policy"].toObject();
        m_preservation = removePackageFromPolicyObject(m_preservation, packageName);
        m_preservationReport = r["report"].toObject();
        if (!launchTerminal({"omarchy", "pkg", "drop", packageName}))
            m_message = tr("Stopped protecting %1, but could not open a terminal to remove it.").arg(packageName);
        else
            m_message = tr("Stopped protecting %1 and opened package removal in a terminal.").arg(packageName);
    });
}

void DesktopSettings::stopProtectingPackageNow(const QString &packageName) {
    if (busy() || !DesktopPreservation::validPackageName(packageName)) return;
    clearReview();
    const auto paths = m_paths;
    const auto runner = m_run;
    work([paths, runner, packageName] {
        QDir().mkpath(paths.store);
        QLockFile lock(paths.store + "/apply.lock");
        if (!lock.tryLock(0)) return fail(tr("Another Bowerbird operation is running."));
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        QString error;
        auto policy = DesktopPreservation::readPolicy(pPaths, error);
        if (!error.isEmpty()) return fail(error);
        policy = removePackageFromPolicyObject(policy, packageName);
        if (!DesktopPreservation::writePolicy(pPaths, policy, error)) return fail(error);
        const auto trigErr = DesktopPreservation::syncTriggers(pPaths, runner, policy["enabled"].toBool());
        if (!trigErr.isEmpty()) return fail(trigErr);
        QJsonObject report;
        pruneReportForPackage(pPaths, packageName, report);
        return QJsonObject{{"policy", policy}, {"report", report}};
    }, [this, packageName](const auto &r) {
        if (r.contains("error")) return;
        m_basePreservation = r["policy"].toObject();
        m_preservation = removePackageFromPolicyObject(m_preservation, packageName);
        m_preservationReport = r["report"].toObject();
        m_message = tr("Stopped protecting %1 across updates.").arg(packageName);
    });
}

void DesktopSettings::acceptCurrentDefaultForRole(const QString &role) {
    if (busy() || !roles().contains(role)) return;
    clearReview();
    const auto paths = m_paths;
    const auto runner = m_run;
    work([paths, runner, role] {
        QDir().mkpath(paths.store);
        QLockFile lock(paths.store + "/apply.lock");
        if (!lock.tryLock(0)) return fail(tr("Another Bowerbird operation is running."));
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        QString error;
        auto policy = DesktopPreservation::readPolicy(pPaths, error);
        if (!error.isEmpty()) return fail(error);

        const auto mime = DesktopPreservation::mimeForRole(role);
        const auto query = mime.isEmpty() ? runner("omarchy", {"default", role}) : runner("xdg-mime", {"query", "default", mime});
        if (!query.ok) return fail(query.error);
        const auto currentId = QString::fromUtf8(query.output).trimmed();
        if (currentId.isEmpty()) return fail(tr("No current default application is set for %1.").arg(DesktopPreservation::roleLabel(role)));

        const auto cat = DesktopPreservation::queryCatalog(pPaths, runner);
        const auto catalogMap = appCatalog(pPaths, cat, runner);
        QVariantMap match;
        for (const auto &v : catalogMap.value(role).toList()) {
            if (v.toMap()["id"].toString() == currentId) { match = v.toMap(); break; }
        }
        const auto oldPkg = policy["protectedDefaults"].toObject().value(role).toObject()["package"].toObject()["name"].toString();
        if (!oldPkg.isEmpty()) policy = removePackageFromPolicyObject(policy, oldPkg);

        const auto pkgName = match.value("package").toString();
        const auto pkgSource = match.value("packageSource", "unmanaged").toString();
        const auto pkgRepo = match.value("repository").toString();
        const auto label = match.value("label", currentId).toString();
        const auto exec = match.value("executable").toString();
        const auto desktop = !mime.isEmpty() ? currentId : match.value("desktopEntry").toString();

        auto defs = policy["protectedDefaults"].toObject();
        defs[role] = QJsonObject{
            {"id", currentId},
            {"label", label},
            {"executable", exec},
            {"desktopEntry", desktop},
            {"package", QJsonObject{
                {"name", pkgSource == "unmanaged" ? "" : pkgName},
                {"source", pkgSource},
                {"repository", pkgSource == "repo" ? pkgRepo : ""}
            }}
        };
        policy["protectedDefaults"] = defs;

        if (pkgSource == "repo" && !pkgName.isEmpty()) {
            auto pkgs = policy["protectedPackages"].toArray();
            bool exists = false;
            for (const auto &v : pkgs) if (v.toObject()["name"].toString() == pkgName) exists = true;
            if (!exists) {
                pkgs.append(QJsonObject{
                    {"name", pkgName},
                    {"source", "repo"},
                    {"repository", pkgRepo},
                    {"label", label},
                    {"desktopEntry", desktop},
                    {"executable", exec}
                });
            }
            policy["protectedPackages"] = pkgs;
        }
        if (!DesktopPreservation::writePolicy(pPaths, policy, error)) return fail(error);
        lock.unlock();

        DesktopPreservation::ReconcileOptions opts;
        opts.force = true;
        opts.trigger = "accepted-current";
        const auto rec = DesktopPreservation::reconcile(pPaths, runner, opts);
        return QJsonObject{{"policy", policy}, {"report", rec["report"].toObject()}, {"currentId", currentId}, {"label", label}};
    }, [this, role](const auto &r) {
        if (r.contains("error")) return;
        m_basePreservation = m_preservation = r["policy"].toObject();
        m_preservationReport = r["report"].toObject();
        if (m_settings.contains(role)) m_baseline[role] = m_settings[role] = r["currentId"].toString();
        m_message = tr("Updated protection for %1 to %2.").arg(DesktopPreservation::roleLabel(role), r["label"].toString());
    });
}

void DesktopSettings::checkPreservationNow() {
    if (busy()) return;
    clearReview();
    const auto paths = m_paths;
    const auto runner = m_run;
    work([paths, runner] {
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        DesktopPreservation::ReconcileOptions opts;
        opts.force = true;
        opts.trigger = "manual";
        const auto rec = DesktopPreservation::reconcile(pPaths, runner, opts);
        if (!rec["ok"].toBool()) return fail(rec["error"].toString());
        QString err;
        const auto liveSettings = readSettings(paths, runner, err);
        return QJsonObject{{"report", rec["report"].toObject()}, {"settings", err.isEmpty() ? liveSettings : QJsonObject{}}};
    }, [this](const auto &r) {
        if (r.contains("error")) return;
        m_preservationReport = r["report"].toObject();
        if (!r["settings"].toObject().isEmpty() && m_settings == m_baseline)
            m_baseline = m_settings = r["settings"].toObject();
        const auto restoredCount = m_preservationReport["restored"].toArray().size();
        const auto attentionCount = m_preservationReport["attention"].toArray().size();
        if (attentionCount > 0)
            m_message = tr("Preservation check complete: %1 item(s) need attention.").arg(attentionCount);
        else if (restoredCount > 0)
            m_message = tr("Restored %1 protected desktop choice(s).").arg(restoredCount);
        else
            m_message = tr("All protected desktop choices match your policy.");
    });
}

void DesktopSettings::reinstallMissingProtected() {
    if (busy()) return;
    const auto pPaths = DesktopPreservation::fromSettingsPaths(m_paths);
    const auto exe = pPaths.executable.isEmpty() ? QString("westfarthing") : pPaths.executable;
    if (!launchTerminal({exe, "settings-reconcile", "--install-missing"}))
        reportError(tr("Could not open a terminal for package restoration."));
    else
        reportError(tr("Package restoration opened in a terminal. Click Check & restore now or Refresh when it finishes."));
}

void DesktopSettings::resolveProtectedConflict(const QString &protectedPackage, const QString &conflictingPackage) {
    if (busy()) return;
    if (!DesktopPreservation::validPackageName(protectedPackage) || !DesktopPreservation::validPackageName(conflictingPackage)) {
        reportError(tr("Invalid package conflict parameters."));
        return;
    }
    const auto pPaths = DesktopPreservation::fromSettingsPaths(m_paths);
    const auto exe = pPaths.executable.isEmpty() ? QString("westfarthing") : pPaths.executable;
    if (!launchTerminal({exe, "settings-reconcile", "--resolve-conflict", protectedPackage + ":" + conflictingPackage}))
        reportError(tr("Could not open a terminal for conflict resolution."));
    else
        reportError(tr("Conflict resolution opened in a terminal. Confirm pacman's prompt there, then refresh Bowerbird."));
}

void DesktopSettings::dismissPreservationReport() {
    if (busy() || m_preservationReport.isEmpty()) return;
    const auto paths = m_paths;
    work([paths] {
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        QString err;
        auto state = DesktopPreservation::readState(pPaths, err);
        auto report = state["latestReport"].toObject();
        if (!report.isEmpty()) {
            report["acknowledged"] = true;
            state["latestReport"] = report;
            if (!DesktopPreservation::writeState(pPaths, state, err)) return fail(err);
        }
        return QJsonObject{{"report", report}};
    }, [this](const auto &r) {
        if (!r.contains("error"))
            m_preservationReport = r["report"].toObject();
    });
}

namespace {
bool geometryChanged(const QJsonObject &a, const QJsonObject &b) {
    for (const auto &key : {"gapsIn", "gapsOut", "borderWidth", "filesShortcut"}) if (a[key] != b[key]) return true;
    return false;
}
QString applySettings(const DesktopSettings::Paths &paths, const DesktopSettings::Runner &runner,
                      const QJsonObject &from, const QJsonObject &to, const QByteArray *restoreLook = nullptr,
                      bool removeLook = false) {
    QString error;
    auto invoke = [&](const QString &program, const QStringList &args) {
        if (!error.isEmpty()) return;
        const auto r = runner(program, args); if (!r.ok) error = r.error;
    };
    if (from["font"] != to["font"]) invoke("omarchy", {"font", "set", to["font"].toString()});
    if (from["textSize"] != to["textSize"]) invoke("omarchy", {"display", "text", "size", QString::number(to["textSize"].toInt())});
    if (from["corners"] != to["corners"]) invoke("omarchy", {"hyprland", "corners", to["corners"].toString()});
    if (from["noGaps"] != to["noGaps"]) invoke("omarchy", {"hyprland", "toggle", "window-no-gaps", to["noGaps"].toBool() ? "on" : "off"});
    for (const auto &entry : QList<QPair<QString, QString>>{{"barPosition", "position"}, {"barBackground", "background"}})
        if (from[entry.first] != to[entry.first]) invoke("omarchy", {"bar", entry.second, to[entry.first].toString()});
    for (const auto &role : roles()) {
        if (from[role] == to[role]) continue;
        if (to[role].toString().isEmpty()) {
            error = QObject::tr("Cannot restore an unset default for %1 automatically. Use the saved restore point for manual recovery.").arg(role); break;
        }
        if (mimeFor(role).isEmpty()) invoke("omarchy", {"default", role, to[role].toString()});
        else invoke("xdg-mime", {"default", to[role].toString(), mimeFor(role)});
    }
    if (error.isEmpty() && (geometryChanged(from, to) || restoreLook)) {
        const auto path = lookPath(paths);
        if (QFileInfo(path).isSymLink()) return QObject::tr("Bowerbird cannot edit a symlinked looknfeel.lua.");
        const auto original = QFileInfo::exists(path) ? readSmall(path, error) : QByteArray();
        const auto bytes = restoreLook ? *restoreLook : DesktopSettings::geometryConfig(original, to, error);
        if (!error.isEmpty()) return error;
        if (restoreLook && removeLook) {
            if (QFileInfo::exists(path) && !QFile::remove(path)) return QObject::tr("Could not restore the Hyprland file.");
        } else if (!writeAtomic(path, bytes, error)) return error;
        invoke("hyprctl", {"reload"});
        if (error.isEmpty()) {
            const auto r = runner("hyprctl", {"configerrors"});
            if (!r.ok || !r.output.trimmed().isEmpty()) error = QObject::tr("Hyprland reported configuration errors. Restore the previous settings.");
        }
    }
    return error;
}
QJsonObject currentForPlan(const DesktopSettings::Paths &p, const DesktopSettings::Runner &runner, const QJsonObject &plan, QString &error) {
    QJsonObject current{{"theme", currentTheme(p)}};
    if (!plan["beforeSettings"].toObject().isEmpty()) {
        current["settings"] = DesktopSettings::readSettings(p, runner, error);
        current["lookHash"] = lookFingerprint(p, error);
    }
    if (plan.contains("beforePreservation")) {
        QString presErr;
        current["preservation"] = DesktopPreservation::readPolicy(DesktopPreservation::fromSettingsPaths(p), presErr);
        if (error.isEmpty()) error = presErr;
    }
    return current;
}
bool sameTouched(const QJsonObject &current, const QJsonObject &reference, const QJsonObject &plan) {
    if (plan["before"].toString() != plan["after"].toString() && current["theme"] != reference["theme"]) return false;
    const auto before = plan["beforeSettings"].toObject(), after = plan["afterSettings"].toObject();
    for (const auto &key : before.keys()) if (before[key] != after[key] && current["settings"].toObject()[key] != reference["settings"].toObject()[key]) return false;
    if (geometryChanged(before, after) && current["lookHash"] != reference["lookHash"]) return false;
    if (plan.contains("beforePreservation") && current["preservation"] != reference["preservation"]) return false;
    return true;
}
}
void DesktopSettings::previewApply() {
    if (busy()) return;
    clearReview();
    if (m_palette != m_savedPalette || !slugValid(m_theme)) { reportError(tr("Save the edited palette as a new theme first.")); return; }
    const auto paths = m_paths; const auto runner = m_run; const auto theme = m_theme;
    const auto saved = m_savedPalette, desired = m_settings, baseline = m_baseline;
    const auto desiredPres = m_preservation, basePres = m_basePreservation;
    const auto path = palettePath(theme);
    QJsonObject visibility;
    for (auto i = m_visibility.begin(); i != m_visibility.end(); ++i) if (i.value() != m_baseVisibility[i.key()]) visibility[i.key()] = i.value();
    work([paths, runner, theme, saved, desired, baseline, desiredPres, basePres, path, visibility] {
        QString error; const auto palette = readPalette(path, error);
        if (!error.isEmpty() || palette != saved) return fail(tr("The saved theme changed. Load it again before applying."));
        const auto current = currentTheme(paths);
        if (!slugValid(current)) return fail(tr("Could not identify the current Omarchy theme."));
        QJsonObject plan{{"before", current}, {"after", theme}, {"paletteHash", digest(paletteToml(palette))}};
        QStringList review;
        if (current != theme) {
            const auto oldPalette = readPalette(themeFile(paths, current), error);
            if (!error.isEmpty()) return fail(error);
            plan["previousPaletteHash"] = digest(paletteToml(oldPalette));
            review.append(tr("Theme: %1 → %2").arg(current, theme));
        }
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        if (!baseline.isEmpty() && desired != baseline) {
            error = validateSettings(desired); if (!error.isEmpty()) return fail(error);
            const auto before = readSettings(paths, runner, error); if (!error.isEmpty()) return fail(error);
            auto after = before;
            for (auto it = desired.begin(); it != desired.end(); ++it) if (it.value() != baseline[it.key()]) after[it.key()] = it.value();
            const auto cat = DesktopPreservation::queryCatalog(pPaths, runner);
            error = ensureApps(pPaths, cat, runner, after, before); if (!error.isEmpty()) return fail(error);
            error = ensureApps(pPaths, cat, runner, before, after); if (!error.isEmpty()) return fail(tr("The current default application cannot be restored automatically. Resolve it before changing defaults."));
            if (after["font"] != before["font"]) {
                const auto fonts = runner("omarchy", {"font", "list"});
                if (!fonts.ok || !QString::fromUtf8(fonts.output).split('\n').contains(after["font"].toString())) return fail(tr("Choose an installed font."));
            }
            // An absent MIME association needs a raw MIME-file backup to undo; keep this
            // initial adapter reversible by requiring an existing role selection.
            for (const auto &role : roles()) if (before[role] != after[role] && before[role].toString().isEmpty()) return fail(tr("Configure an initial default for %1 before managing it in Bowerbird.").arg(role));
            plan["beforeSettings"] = before; plan["afterSettings"] = after;
            plan["lookHash"] = lookFingerprint(paths, error); if (!error.isEmpty()) return fail(error);
            plan["lookExisted"] = QFileInfo::exists(lookPath(paths));
            plan["lookBefore"] = QString::fromLatin1((plan["lookExisted"].toBool() ? readSmall(lookPath(paths), error) : QByteArray()).toBase64());
            if (!error.isEmpty()) return fail(error);
            if (geometryChanged(before, after)) {
                if (after["noGaps"].toBool()) return fail(tr("Disable Remove gaps before changing geometry or the Files shortcut."));
                const auto errors = runner("hyprctl", {"configerrors"});
                if (!errors.ok || !errors.output.trimmed().isEmpty()) return fail(tr("Resolve existing Hyprland configuration errors before applying."));
                geometryConfig(QByteArray::fromBase64(plan["lookBefore"].toString().toLatin1()), after, error);
                if (!error.isEmpty()) return fail(error);
            }
            for (auto it = after.begin(); it != after.end(); ++it) if (it.value() != before[it.key()]) {
                auto display = [](const QJsonValue &v) { return v.isString() ? v.toString() : QString::fromUtf8(QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact)).mid(1).chopped(1); };
                review.append(tr("%1: %2 → %3").arg(settingLabel(it.key()), display(before[it.key()]), display(it.value())));
            }
            if (after["filesShortcut"] != before["filesShortcut"]) review.append(tr("The Files shortcut replaces the current Super+Shift+F binding while enabled."));
        }
        if (desiredPres != basePres) {
            error = DesktopPreservation::validatePolicy(desiredPres);
            if (!error.isEmpty()) return fail(error);
            const auto diskPres = DesktopPreservation::readPolicy(pPaths, error);
            if (!error.isEmpty()) return fail(error);
            if (diskPres != basePres) return fail(tr("Preservation rules changed on disk. Reload before applying."));
            plan["beforePreservation"] = diskPres;
            plan["afterPreservation"] = desiredPres;
            review.append(DesktopPreservation::reviewDiff(diskPres, desiredPres));
        }
        const auto launchers = LauncherConfig::plan(userApps(paths), paths.appRoots, visibility, error);
        if (!error.isEmpty()) return fail(error);
        plan["launchers"] = launchers;
        for (const auto &v : launchers) { const auto o = v.toObject(); review.append(o["shown"].toBool() ? tr("Show in launcher: %1").arg(o["id"].toString()) : tr("Hide from launcher: %1").arg(o["id"].toString())); }
        if (review.isEmpty()) return fail(tr("There are no desktop changes to apply."));
        return QJsonObject{{"plan", plan}, {"review", QJsonArray::fromStringList(review)}};
    }, [this](const auto &r) {
        if (r.contains("error")) return;
        m_plan = r["plan"].toObject(); for (const auto &line : r["review"].toArray()) m_review.append(line.toString());
    });
}
void DesktopSettings::apply() {
    if (busy() || m_plan.isEmpty() || m_plan["restore"].toBool()) return;
    const auto paths = m_paths; auto plan = m_plan; const auto runner = m_run; clearReview();
    work([paths, plan, runner]() mutable {
        const bool existed = QFileInfo::exists(paths.store);
        if (!QDir().mkpath(paths.store)) return fail(tr("Could not create the configuration folder."));
        if (!existed) QFile::setPermissions(paths.store, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QLockFile lock(paths.store + "/apply.lock");
        if (!lock.tryLock(0)) return fail(tr("Another Bowerbird operation is running."));
        QString error;
        if (QFileInfo::exists(paths.store + "/restore.json")) {
            const auto previous = readJson(paths.store + "/restore.json", error);
            if (!error.isEmpty() || previous["pending"].toBool() || previous["failed"].toBool()) return fail(tr("Restore the unfinished operation before applying more changes."));
        }
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        const auto current = currentForPlan(paths, runner, plan, error);
        QJsonObject before{{"theme", plan["before"]}, {"settings", plan["beforeSettings"]}, {"lookHash", plan["lookHash"]}};
        if (plan.contains("beforePreservation")) before["preservation"] = plan["beforePreservation"];
        if (!error.isEmpty() || !sameTouched(current, before, plan)) return fail(tr("Desktop settings changed after the preview. Review again."));
        const auto name = plan["after"].toString(); const auto user = paths.userThemes + "/" + name + "/colors.toml";
        const auto palette = readPalette(QFileInfo::exists(user) ? user : paths.stockThemes + "/" + name + "/colors.toml", error);
        if (!error.isEmpty() || digest(paletteToml(palette)) != plan["paletteHash"].toString()) return fail(tr("The saved theme changed. Load it again before applying."));
        if (!plan["beforeSettings"].toObject().isEmpty()) {
            const auto cat = DesktopPreservation::queryCatalog(pPaths, runner);
            error = ensureApps(pPaths, cat, runner, plan["afterSettings"].toObject(), plan["beforeSettings"].toObject());
            if (!error.isEmpty()) return fail(error);
        }
        if (!LauncherConfig::matches(userApps(paths), plan["launchers"].toArray(), false)) return fail(tr("Launcher entries changed after the preview."));
        plan["pending"] = true; plan["created"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        if (!storeJson(paths.store + "/restore.json", plan, error)) return fail(error);
        if (plan["before"] != plan["after"]) {
            const auto r = runner("omarchy", {"theme", "set", name}); if (!r.ok) error = r.error;
        }
        if (error.isEmpty() && !plan["beforeSettings"].toObject().isEmpty()) error = applySettings(paths, runner, plan["beforeSettings"].toObject(), plan["afterSettings"].toObject());
        if (error.isEmpty()) LauncherConfig::apply(userApps(paths), plan["launchers"].toArray(), false, error);
        if (error.isEmpty() && plan.contains("afterPreservation")) {
            const auto afterPres = plan["afterPreservation"].toObject();
            if (DesktopPreservation::writePolicy(pPaths, afterPres, error)) {
                error = DesktopPreservation::syncTriggers(pPaths, runner, afterPres["enabled"].toBool());
                if (error.isEmpty()) {
                    QString sErr;
                    auto state = DesktopPreservation::readState(pPaths, sErr);
                    const auto cat = DesktopPreservation::queryCatalog(pPaths, runner);
                    DesktopPreservation::refreshOwnedPaths(pPaths, runner, afterPres, cat, state);
                    state["lastCursor"] = DesktopPreservation::systemCursor(pPaths);
                    DesktopPreservation::writeState(pPaths, state, sErr);
                }
            }
        }
        QString snapshotError; const auto actual = currentForPlan(paths, runner, plan, snapshotError);
        QJsonObject wanted{{"theme", plan["after"]}, {"settings", plan["afterSettings"]}, {"lookHash", actual["lookHash"]}};
        if (plan.contains("afterPreservation")) wanted["preservation"] = plan["afterPreservation"];
        if (error.isEmpty() && (!snapshotError.isEmpty() || !sameTouched(actual, wanted, plan))) error = tr("Some requested settings were not applied. A restore point is available.");
        plan["expected"] = actual; plan["pending"] = !snapshotError.isEmpty(); plan["failed"] = !error.isEmpty();
        QString saveError;
        if (!storeJson(paths.store + "/restore.json", plan, saveError)) return fail(saveError + " " + tr("A restore point is available."));
        QJsonObject reply{{"settings", actual["settings"]}};
        if (actual.contains("preservation")) reply["preservation"] = actual["preservation"];
        return error.isEmpty() ? reply : fail(error + " " + tr("A restore point is available."));
    }, [this](const auto &r) {
        if (!r.contains("error")) {
            if (!r["settings"].toObject().isEmpty()) m_baseline = m_settings = r["settings"].toObject();
            if (r.contains("preservation")) m_basePreservation = m_preservation = r["preservation"].toObject();
            m_baseVisibility = m_visibility;
            m_message = tr("Desktop settings applied. The previous configuration can be restored.");
        }
    });
}
void DesktopSettings::previewRestore() {
    if (busy()) return;
    clearReview(); const auto paths = m_paths; const auto runner = m_run;
    work([paths, runner] {
        QString error; const auto backup = readJson(paths.store + "/restore.json", error);
        if (!error.isEmpty() || !slugValid(backup["before"].toString()) || !slugValid(backup["after"].toString())) return fail(tr("No valid restore point is available."));
        const auto current = currentForPlan(paths, runner, backup, error); if (!error.isEmpty()) return fail(error);
        if (backup["before"] != backup["after"]) {
            const auto previous = readPalette(themeFile(paths, backup["before"].toString()), error);
            const auto applied = readPalette(themeFile(paths, backup["after"].toString()), error);
            if (!error.isEmpty() || digest(paletteToml(previous)) != backup["previousPaletteHash"].toString() || digest(paletteToml(applied)) != backup["paletteHash"].toString()) return fail(tr("The desktop changed outside Bowerbird. Restore was not applied."));
        }
        auto expected = backup["expected"].toObject();
        if (backup["pending"].toBool()) {
            // After a crash, restore only a state explainable by the recorded before
            // and requested values. Never guess over a third-party modification.
            if (current["theme"] != backup["before"] && current["theme"] != backup["after"]) return fail(tr("Interrupted operation has unexpected changes. The restore file is preserved for manual recovery."));
            const auto before = backup["beforeSettings"].toObject(), after = backup["afterSettings"].toObject();
            for (const auto &key : before.keys()) if (before[key] != after[key] && current["settings"].toObject()[key] != before[key] && current["settings"].toObject()[key] != after[key])
                return fail(tr("Interrupted operation has unexpected changes. The restore file is preserved for manual recovery."));
            if (geometryChanged(before, after)) {
                QString geometryError;
                const auto proposed = geometryConfig(QByteArray::fromBase64(backup["lookBefore"].toString().toLatin1()), after, geometryError);
                if (!geometryError.isEmpty() || (current["lookHash"] != backup["lookHash"] && current["lookHash"].toString() != digest(proposed))) return fail(tr("The desktop changed outside Bowerbird. Restore was not applied."));
            }
            if (backup.contains("beforePreservation")
                && current["preservation"] != backup["beforePreservation"]
                && current["preservation"] != backup["afterPreservation"])
                return fail(tr("Interrupted operation has unexpected changes. The restore file is preserved for manual recovery."));
            expected = current;
        }
        for (const auto &entry : backup["launchers"].toArray())
            if (!LauncherConfig::matches(userApps(paths), QJsonArray{entry}, true) && !LauncherConfig::matches(userApps(paths), QJsonArray{entry}, false)) return fail(tr("Launcher entries changed after the preview."));
        if (!sameTouched(current, expected, backup)) return fail(tr("The desktop changed outside Bowerbird. Restore was not applied."));
        auto plan = backup; plan["restore"] = true; plan["expected"] = expected;
        plan["journalHash"] = digest(readSmall(paths.store + "/restore.json", error));
        return QJsonObject{{"plan", plan}, {"review", QJsonArray{tr("Restore the settings changed by the last apply (%1).").arg(backup["created"].toString()), tr("Theme: %1 → %2").arg(backup["after"].toString(), backup["before"].toString()), tr("Installed packages and saved themes will be kept.")}}};
    }, [this](const auto &r) {
        if (r.contains("error")) return;
        m_plan = r["plan"].toObject(); for (const auto &line : r["review"].toArray()) m_review.append(line.toString());
    });
}
void DesktopSettings::restore() {
    if (busy() || !m_plan["restore"].toBool()) return;
    const auto paths = m_paths; auto plan = m_plan; const auto runner = m_run; clearReview();
    work([paths, plan, runner]() mutable {
        QLockFile lock(paths.store + "/apply.lock"); if (!lock.tryLock(0)) return fail(tr("Another Bowerbird operation is running."));
        QString error;
        if (digest(readSmall(paths.store + "/restore.json", error)) != plan["journalHash"].toString()) return fail(tr("The restore point changed. Review it again."));
        const auto current = currentForPlan(paths, runner, plan, error);
        if (!error.isEmpty() || !sameTouched(current, plan["expected"].toObject(), plan)) return fail(tr("The desktop changed outside Bowerbird. Restore was not applied."));
        plan["pending"] = true;
        if (!storeJson(paths.store + "/restore.json", plan, error)) return fail(error);
        if (!LauncherConfig::apply(userApps(paths), plan["launchers"].toArray(), true, error)) return fail(error);
        if (plan.contains("beforePreservation")) {
            const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
            const auto beforePres = plan["beforePreservation"].toObject();
            if (!DesktopPreservation::writePolicy(pPaths, beforePres, error)) return fail(error);
            error = DesktopPreservation::syncTriggers(pPaths, runner, beforePres["enabled"].toBool());
            if (!error.isEmpty()) return fail(error);
        }
        if (!plan["beforeSettings"].toObject().isEmpty()) {
            auto target = current["settings"].toObject();
            const auto before = plan["beforeSettings"].toObject(), after = plan["afterSettings"].toObject();
            for (const auto &key : before.keys()) if (before[key] != after[key]) target[key] = before[key];
            const auto bytes = QByteArray::fromBase64(plan["lookBefore"].toString().toLatin1());
            error = applySettings(paths, runner, current["settings"].toObject(), target,
                geometryChanged(before, after) ? &bytes : nullptr, !plan["lookExisted"].toBool());
        }
        if (error.isEmpty() && plan["before"] != plan["after"]) {
            const auto r = runner("omarchy", {"theme", "set", plan["before"].toString()}); if (!r.ok) error = r.error;
        }
        QString verifyError; const auto actual = currentForPlan(paths, runner, plan, verifyError);
        QJsonObject desired{{"theme", plan["before"]}, {"settings", plan["beforeSettings"]}, {"lookHash", plan["lookHash"]}};
        if (plan.contains("beforePreservation")) desired["preservation"] = plan["beforePreservation"];
        if (error.isEmpty() && (!verifyError.isEmpty() || !sameTouched(actual, desired, plan))) error = tr("Restore could not verify all previous settings.");
        if (!error.isEmpty()) {
            plan["expected"] = actual; plan["failed"] = true; plan["pending"] = !verifyError.isEmpty(); QString saved;
            storeJson(paths.store + "/restore.json", plan, saved); return fail(error);
        }
        if (!QFile::remove(paths.store + "/restore.json")) return fail(tr("Restored, but could not remove the restore point."));
        QJsonObject reply{{"settings", actual["settings"]}};
        if (actual.contains("preservation")) reply["preservation"] = actual["preservation"];
        return reply;
    }, [this](const auto &r) {
        if (!r.contains("error")) {
            if (!r["settings"].toObject().isEmpty()) m_baseline = m_settings = r["settings"].toObject();
            if (r.contains("preservation")) m_basePreservation = m_preservation = r["preservation"].toObject();
            m_visibility = m_baseVisibility;
            if (!m_baseVisibility.isEmpty() || !m_launchers.isEmpty()) refreshApps();
            m_message = tr("Previous desktop settings restored.");
        }
    });
}

void DesktopSettings::refreshApps() {
    if (busy()) return;
    const auto paths = m_paths;
    const auto runner = m_run;
    work([paths, runner] {
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        const auto cat = DesktopPreservation::queryCatalog(pPaths, runner);
        const auto rawLaunchers = LauncherConfig::list(userApps(paths), paths.appRoots);
        return QJsonObject{
            {"apps", QJsonObject::fromVariantMap(appCatalog(pPaths, cat, runner))},
            {"launchers", enrichLaunchers(rawLaunchers, pPaths, cat, runner)}
        };
    }, [this](const auto &r) {
        m_appChoices = r["apps"].toObject().toVariantMap();
        for (const auto &role : roles()) {
            const auto id = m_settings[role].toString(); auto choices = m_appChoices[role].toList(); bool found = false;
            for (const auto &v : choices) if (v.toMap()["id"].toString() == id) found = true;
            if (!found && !id.isEmpty()) {
                choices.prepend(QVariantMap{
                    {"id", id},
                    {"label", id},
                    {"installed", id == m_baseline[role].toString()},
                    {"executable", ""},
                    {"desktopEntry", !mimeFor(role).isEmpty() ? id : ""},
                    {"package", ""},
                    {"packageSource", "unmanaged"},
                    {"repository", ""},
                    {"protectablePackage", false}
                });
            }
            m_appChoices[role] = choices;
        }
        m_launchers = r["launchers"].toArray().toVariantList(); emit launchersChanged();
        QJsonObject visibility;
        for (const auto &item : r["launchers"].toArray()) { const auto o = item.toObject(); if (!o["protected"].toBool()) visibility[o["id"].toString()] = o["shown"]; }
        const QJsonObject previousBase = m_baseVisibility;
        const QJsonObject previousDraft = m_visibility;
        m_baseVisibility = visibility;
        m_visibility = visibility;
        for (auto it = visibility.begin(); it != visibility.end(); ++it) {
            const QString id = it.key();
            if (previousBase.contains(id) && previousDraft.contains(id) && previousDraft.value(id) != previousBase.value(id))
                m_visibility[id] = previousDraft.value(id);
        }
    });
}
void DesktopSettings::setLauncherVisible(const QString &id, bool shown) {
    if (busy() || !m_visibility.contains(id)) return;
    if (m_visibility.value(id).toBool() == shown) return;
    clearReview(); m_visibility[id] = shown; emit changed();
}
void DesktopSettings::addLauncher(const QString &name, const QString &program, const QString &arguments, bool terminal) {
    if (busy()) return;
    const auto paths = m_paths;
    work([paths, name, program, arguments, terminal] {
        QString error;
        if (!LauncherConfig::create(userApps(paths), name, program, arguments, terminal, error)) return fail(error);
        return QJsonObject();
    }, [this](const auto &r) { if (!r.contains("error")) { refreshApps(); m_message = tr("Shortcut added. Reopen the launcher to see it."); } });
}

namespace {
bool createJson(const QString &path, const QJsonObject &object, QString &error) {
    const auto parent = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(parent)) { error = QObject::tr("Could not create the configuration folder."); return false; }
    QTemporaryFile temp(parent + "/.bowerbird-XXXXXX");
    const auto bytes = QJsonDocument(object).toJson();
    if (!temp.open() || temp.write(bytes) != bytes.size() || !temp.flush() || ::link(QFile::encodeName(temp.fileName()).constData(), QFile::encodeName(path).constData()) != 0) {
        error = QObject::tr("That name already exists, or the destination is not writable."); return false;
    }
    return true;
}
}
QString DesktopSettings::validateProfile(const QJsonObject &p) {
    if (QJsonDocument(p).toJson().size() > (p["schema"].toInt() == 3 ? ProfileBundle::MaxManifest : 1024 * 1024)) return tr("File is too large: %1.").arg(p["name"].toString());
    const auto schemaVal = p["schema"];
    const int schema = (schemaVal.isDouble() && !schemaVal.isBool()) ? schemaVal.toInt(-1) : -1;
    if ((schema != 1 && schema != 2 && schema != 3) || schemaVal.toDouble() != double(schema)
        || !slugValid(p["name"].toString()) || !slugValid(p["theme"].toString()))
        return tr("Unsupported profile format or name.");
    QStringList keys{"schema", "name", "theme", "palette", "settings", "visibility"};
    if (schema >= 2) keys.append("preservation");
    if (schema == 3) keys.append("assets");
    for (const auto &key : p.keys()) if (!keys.contains(key)) return tr("Unknown profile field: %1.").arg(key);
    if (schema == 3) {
        if (!p["assets"].isArray()) return tr("Invalid bundled file manifest.");
        const auto assetsError = ProfileBundle::validate(p["assets"].toArray());
        if (!assetsError.isEmpty()) return assetsError;
    }
    auto error = validatePalette(p["palette"].toObject()); if (!error.isEmpty()) return error;
    error = validateSettings(p["settings"].toObject()); if (!error.isEmpty()) return error;
    if (!p["visibility"].isObject() || p["visibility"].toObject().size() > 10000) return tr("Invalid launcher visibility map.");
    const auto visibility = p["visibility"].toObject();
    for (auto it = visibility.begin(); it != visibility.end(); ++it)
        if (!it.value().isBool() || !QRegularExpression("^[A-Za-z0-9_.-]{1,240}\\.desktop\\z").match(it.key()).hasMatch() ||
            QStringList{"westfarthing.desktop", "westfarthing-ost-in-edhil.desktop", "westfarthing-strata.desktop"}.contains(it.key()))
            return tr("Invalid or protected launcher: %1.").arg(it.key());
    if (p.contains("preservation")) {
        if (!p["preservation"].isObject()) return tr("Invalid profile preservation rules.");
        error = DesktopPreservation::validatePolicy(p["preservation"].toObject());
        if (!error.isEmpty()) return error;
    }
    return {};
}
QJsonObject DesktopSettings::checkProfile(const QUrl &file) {
    if (!file.isLocalFile()) return fail(tr("Choose a local profile file."));
    QString error; const auto profile = readJson(file.toLocalFile(), error, ProfileBundle::MaxManifest);
    if (error.isEmpty()) error = validateProfile(profile);
    if (error.isEmpty() && profile["schema"].toInt() == 3) ProfileBundle::verify(profile["assets"].toArray(), ProfileBundle::filesPath(file.toLocalFile()), error);
    return error.isEmpty() ? QJsonObject{{"valid", true}, {"profile", profile}} : fail(error);
}
void DesktopSettings::discardEdits() {
    if (busy()) return;
    m_palette = m_savedPalette; m_settings = m_baseline; m_visibility = m_baseVisibility;
    m_preservation = m_basePreservation;
    clearReview(); emit changed();
}
void DesktopSettings::refreshProfiles() {
    if (busy()) return;
    const auto folder = m_paths.store + "/profiles";
    work([folder] {
        QStringList profiles;
        for (const auto &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) if (slugValid(file.completeBaseName())) profiles.append(file.completeBaseName());
        return QJsonObject{{"profiles", QJsonArray::fromStringList(profiles)}};
    }, [this](const auto &r) { m_profiles.clear(); for (const auto &v : r["profiles"].toArray()) m_profiles.append(v.toString()); if (!settingsReady()) refreshSettings(); });
}
void DesktopSettings::saveProfile(const QString &name) {
    if (busy()) return;
    if (!settingsReady()) { reportError(tr("Read desktop settings before saving a configuration profile.")); return; }
    const bool hasPreservation = (m_preservation != DesktopPreservation::defaultPolicy());
    QJsonObject profile{
        {"schema", hasPreservation ? 2 : 1},
        {"name", name},
        {"theme", m_theme},
        {"palette", m_palette},
        {"settings", m_settings},
        {"visibility", m_visibility}
    };
    if (hasPreservation) profile["preservation"] = m_preservation;
    const auto error = validateProfile(profile); if (!error.isEmpty()) { reportError(error); return; }
    const auto path = m_paths.store + "/profiles/" + name + ".json";
    const auto paths = m_paths;
    const auto themeBackgrounds = QFileInfo(palettePath(m_theme)).absolutePath() + "/backgrounds";
    const bool wallpapers = m_bundleWallpapers, shortcuts = m_bundleShortcuts, wow = m_bundleWow;
    const auto wowRoot = m_wowFolder.isLocalFile() ? m_wowFolder.toLocalFile() : QString();
    work([path, profile, paths, themeBackgrounds, wallpapers, shortcuts, wow, wowRoot]() mutable {
        QString error;
        QDir().mkpath(paths.store + "/profiles");
        QLockFile lock(paths.store + "/profiles.lock");
        if (!lock.tryLock(0)) return fail(tr("Another Bowerbird operation is running."));
        if (QFileInfo::exists(path) || QFileInfo::exists(ProfileBundle::filesPath(path))) return fail(tr("That name already exists, or the destination is not writable."));
        QTemporaryDir staging(paths.store + "/profiles/.capture-XXXXXX");
        if (!staging.isValid()) return fail(tr("Could not create the configuration folder."));
        QString active;
        if (profile["theme"].toString() == currentTheme(paths)) active = QFileInfo(paths.current + "/background").canonicalFilePath();
        const auto assets = ProfileBundle::capture({themeBackgrounds, userApps(paths), paths.config + "/hypr", wowRoot}, active,
            staging.path() + "/files", wallpapers, shortcuts, wow, error, {paths.config + "/omarchy/backgrounds/" + profile["theme"].toString()});
        if (!error.isEmpty()) return fail(error);
        if (!assets.isEmpty()) { profile["schema"] = 3; profile["assets"] = assets; }
        error = validateProfile(profile); if (!error.isEmpty()) return fail(error);
        if (!assets.isEmpty() && !QDir().rename(staging.path() + "/files", ProfileBundle::filesPath(path))) return fail(tr("Could not save bundled files."));
        if (!createJson(path, profile, error)) { QDir(ProfileBundle::filesPath(path)).removeRecursively(); return fail(error); }
        return QJsonObject();
    }, [this, name](const auto &r) { if (!r.contains("error")) { if (!m_profiles.contains(name)) { m_profiles.append(name); m_profiles.sort(); } m_message = tr("Profile saved. Saving does not apply desktop changes."); } });
}
void DesktopSettings::loadProfile(const QString &name) {
    if (busy()) return;
    if (!slugValid(name)) { reportError(tr("Choose a profile.")); return; }
    const auto paths = m_paths; const auto runner = m_run;
    clearReview();
    work([paths, runner, name] {
        auto result = checkProfile(QUrl::fromLocalFile(paths.store + "/profiles/" + name + ".json"));
        if (result.contains("error")) return result;
        auto profile = result["profile"].toObject(); QString error;
        const auto before = readSettings(paths, runner, error); if (!error.isEmpty()) return fail(error);
        auto theme = profile["theme"].toString(); const auto user = paths.userThemes + "/" + theme + "/colors.toml";
        const auto saved = readPalette(QFileInfo::exists(user) ? user : paths.stockThemes + "/" + theme + "/colors.toml", error);
        if (!error.isEmpty() || saved != profile["palette"].toObject()) {
            // A profile's palette is immutable data. Materialize a fresh theme rather
            // than overwriting a theme that may have changed since the profile was saved.
            error.clear(); theme = "bowerbird-profile-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
            if (!writeAtomic(paths.userThemes + "/" + theme + "/colors.toml", paletteToml(profile["palette"].toObject()), error)) return fail(error);
            profile["theme"] = theme;
        }
        const auto pPaths = DesktopPreservation::fromSettingsPaths(paths);
        const auto cat = DesktopPreservation::queryCatalog(pPaths, runner);
        QString presErr;
        auto diskPres = DesktopPreservation::readPolicy(pPaths, presErr);
        if (!presErr.isEmpty()) diskPres = DesktopPreservation::defaultPolicy();
        result["profile"] = profile; result["before"] = before;
        result["diskPreservation"] = diskPres;
        result["launchers"] = enrichLaunchers(LauncherConfig::list(userApps(paths), paths.appRoots), pPaths, cat, runner);
        result["apps"] = QJsonObject::fromVariantMap(appCatalog(pPaths, cat, runner));
        const auto fonts = runner("omarchy", {"font", "list"}); result["fonts"] = QString::fromUtf8(fonts.output);
        return result;
    }, [this, name](const auto &r) {
        if (r.contains("error")) return;
        const auto profile = r["profile"].toObject();
        m_loadedProfileName = name; m_loadedProfileTheme = profile["theme"].toString();
        m_palette = m_savedPalette = profile["palette"].toObject(); m_theme = profile["theme"].toString();
        if (!m_themes.contains(m_theme)) { m_themes.append(m_theme); m_themes.sort(); }
        m_baseline = r["before"].toObject(); m_settings = profile["settings"].toObject();
        m_basePreservation = r["diskPreservation"].toObject();
        m_preservation = profile.contains("preservation") ? profile["preservation"].toObject() : m_basePreservation;
        m_launchers = r["launchers"].toArray().toVariantList(); emit launchersChanged(); m_baseVisibility = {};
        for (const auto &v : r["launchers"].toArray()) { const auto o = v.toObject(); if (!o["protected"].toBool()) m_baseVisibility[o["id"].toString()] = o["shown"]; }
        m_visibility = m_baseVisibility;
        const auto requested = profile["visibility"].toObject();
        for (auto it = requested.begin(); it != requested.end(); ++it) {
            if (m_baseVisibility.contains(it.key())) m_visibility[it.key()] = it.value();
        }
        m_appChoices = r["apps"].toObject().toVariantMap(); m_fonts = r["fonts"].toString().split('\n', Qt::SkipEmptyParts);
        m_message = tr("Profile loaded as a draft. Review changes before applying. Missing apps must be installed separately.");
    });
}
void DesktopSettings::removeProfile(const QString &name) {
    if (busy() || !slugValid(name)) return;
    const auto path = m_paths.store + "/profiles/" + name + ".json";
    work([path] { if (!QFile::remove(path)) return fail(tr("Could not remove the profile.")); QDir(ProfileBundle::filesPath(path)).removeRecursively(); return QJsonObject(); },
        [this, name](const auto &r) { if (!r.contains("error")) { m_profiles.removeAll(name); m_message = tr("Profile removed. Desktop settings were not changed."); } });
}
void DesktopSettings::importProfile(const QUrl &file) {
    if (busy()) return;
    const auto folder = m_paths.store + "/profiles";
    work([folder, file] {
        const auto result = checkProfile(file); if (result.contains("error")) return result;
        auto profile = result["profile"].toObject(); auto name = profile["name"].toString();
        if (QFileInfo::exists(folder + "/" + name + ".json")) name = name.left(40) + "-import-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
        profile["name"] = name; QString error;
        const auto destination = folder + "/" + name + ".json";
        if (profile["schema"].toInt() == 3 && !ProfileBundle::copy(profile["assets"].toArray(), ProfileBundle::filesPath(file.toLocalFile()), ProfileBundle::filesPath(destination), error)) return fail(error);
        if (!createJson(destination, profile, error)) { if (profile["schema"].toInt() == 3) QDir(ProfileBundle::filesPath(destination)).removeRecursively(); return fail(error); }
        return QJsonObject{{"name", name}};
    }, [this](const auto &r) { if (!r.contains("error")) { m_profiles.append(r["name"].toString()); m_profiles.sort(); m_message = tr("Profile imported. Load it to review its settings."); } });
}
void DesktopSettings::exportProfile(const QString &name, const QUrl &folder) {
    if (busy() || !slugValid(name)) return;
    if (!folder.isLocalFile() || !QFileInfo(folder.toLocalFile()).isDir()) { reportError(tr("Choose a local destination folder.")); return; }
    const auto source = m_paths.store + "/profiles/" + name + ".json";
    work([source, folder, name] {
        const auto result = checkProfile(QUrl::fromLocalFile(source)); if (result.contains("error")) return result;
        const auto base = folder.toLocalFile() + "/" + name + "-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
        const auto profile = result["profile"].toObject();
        const bool bundled = profile["schema"].toInt() == 3;
        const auto destination = bundled ? base + "/profile.json" : base + ".json";
        QString error;
        if (bundled && !ProfileBundle::copy(profile["assets"].toArray(), ProfileBundle::filesPath(source), ProfileBundle::filesPath(destination), error)) { QDir(base).removeRecursively(); return fail(error); }
        if (!createJson(destination, profile, error)) { if (bundled) QDir(base).removeRecursively(); return fail(error); }
        return QJsonObject{{"path", destination}};
    }, [this](const auto &r) { if (!r.contains("error")) m_message = tr("Profile exported to %1.").arg(r["path"].toString()); });
}
void DesktopSettings::duplicateProfile(const QString &source, const QString &name) {
    if (busy()) return;
    if (!slugValid(source) || !slugValid(name)) { reportError(tr("Use a short name with lowercase letters, numbers, and hyphens.")); return; }
    const auto folder = m_paths.store + "/profiles";
    work([folder, source, name] {
        const auto result = checkProfile(QUrl::fromLocalFile(folder + "/" + source + ".json")); if (result.contains("error")) return result;
        auto profile = result["profile"].toObject(); profile["name"] = name; QString error;
        const auto destination = folder + "/" + name + ".json";
        if (profile["schema"].toInt() == 3 && !ProfileBundle::copy(profile["assets"].toArray(), ProfileBundle::filesPath(folder + "/" + source + ".json"), ProfileBundle::filesPath(destination), error)) return fail(error);
        if (!createJson(destination, profile, error)) { if (profile["schema"].toInt() == 3) QDir(ProfileBundle::filesPath(destination)).removeRecursively(); return fail(error); }
        return QJsonObject();
    }, [this, name](const auto &r) { if (!r.contains("error")) { m_profiles.append(name); m_profiles.sort(); m_message = tr("Profile duplicated."); } });
}

void DesktopSettings::setWowFolder(const QUrl &folder) {
    if (busy()) return;
    if (!folder.isEmpty() && (!folder.isLocalFile() || !QFileInfo(folder.toLocalFile()).isDir())) { reportError(tr("Choose a local WoW version folder.")); return; }
    m_wowFolder = folder; clearFileReview(); emit changed();
}
bool DesktopSettings::canUndoFiles() const { return ProfileBundle::canUndo(m_paths.store); }
void DesktopSettings::clearFileReview() { m_filePlan = {}; m_fileReview.clear(); emit changed(); }
void DesktopSettings::previewProfileFiles(const QString &name) {
    if (busy() || !slugValid(name)) return;
    clearFileReview();
    const auto paths = m_paths; const auto wow = m_wowFolder.toLocalFile();
    const auto file = paths.store + "/profiles/" + name + ".json";
    const auto loadedTheme = m_loadedProfileName == name ? m_loadedProfileTheme : QString();
    work([paths, wow, file, loadedTheme] {
        const auto result = checkProfile(QUrl::fromLocalFile(file)); if (result.contains("error")) return result;
        const auto profile = result["profile"].toObject();
        QString error;
        const auto wallpaperTheme = loadedTheme.isEmpty() ? profile["theme"].toString() : loadedTheme;
        bool hasWallpaper = false;
        for (const auto &v : profile["assets"].toArray()) if (v.toObject()["kind"].toString() == "wallpaper") hasWallpaper = true;
        if (hasWallpaper && !QFileInfo::exists(themeFile(paths, wallpaperTheme))) return fail(tr("Load this profile before restoring its wallpaper files."));
        const auto wallpaperRoot = paths.config + "/omarchy/backgrounds/" + wallpaperTheme;
        const auto plan = ProfileBundle::preview(profile["assets"].toArray(), ProfileBundle::filesPath(file),
            {wallpaperRoot, userApps(paths), paths.config + "/hypr", wow}, error);
        if (!error.isEmpty()) return fail(error);
        if (plan["files"].toArray().isEmpty()) return fail(tr("No bundled files need restoring."));
        QStringList review{tr("Close WoW before restoring. Shortcuts and addons may contain executable code. Restore only profiles you trust."),
            tr("Existing files are backed up. Extra destination files are kept. Wallpaper files are restored to the saved theme's background folder; select that theme to display them.")};
        for (const auto &v : plan["files"].toArray()) {
            const auto a = v.toObject(); review.append((a["before"].toString().isEmpty() ? tr("Create: %1") : tr("Replace: %1")).arg(a["destination"].toString()));
        }
        return QJsonObject{{"plan",plan},{"review",QJsonArray::fromStringList(review)}};
    }, [this](const QJsonObject &r) {
        if (r.contains("error")) return;
        m_filePlan = r["plan"].toObject();
        for (const auto &v : r["review"].toArray()) m_fileReview.append(v.toString());
    });
}
void DesktopSettings::restoreProfileFiles(bool trusted) {
    if (busy() || m_filePlan.isEmpty()) return;
    if (!trusted) { reportError(tr("Confirm that you trust the bundled shortcuts and addons.")); return; }
    const auto plan = m_filePlan; const auto store = m_paths.store; clearFileReview();
    work([plan, store] { QString error; if (!ProfileBundle::apply(plan, store, error)) return fail(error); return QJsonObject(); },
        [this](const QJsonObject &r) { if (!r.contains("error")) m_message = tr("Bundled files restored. Restart WoW, reload Hyprland shortcuts, or select the saved theme when ready. Undo files is available."); });
}
void DesktopSettings::undoProfileFiles() {
    if (busy()) return;
    const auto store = m_paths.store; clearFileReview();
    work([store] { QString error; if (!ProfileBundle::undo(store, error)) return fail(error); return QJsonObject(); },
        [this](const QJsonObject &r) { if (!r.contains("error")) m_message = tr("Previous bundled files restored. Restart affected applications when ready."); });
}
