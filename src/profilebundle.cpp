#include "profilebundle.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QUuid>
#include <QObject>
#include <cmath>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
constexpr qint64 MaxFile = 256LL * 1024 * 1024;
constexpr qint64 MaxTotal = 2LL * 1024 * 1024 * 1024;
constexpr int MaxFiles = 20000;
QString problem(const QString &path) { return QObject::tr("Cannot safely read or write bundled file: %1.").arg(path); }
bool relative(const QString &path) {
    if (path.isEmpty() || path.size() > 1000 || path.contains('\\') || path.startsWith('/') || path.contains(QChar(0))) return false;
    for (const auto &part : path.split('/')) {
        if (part.isEmpty() || part == "." || part == ".." || part.size() > 240) return false;
        for (const auto ch : part) if (ch.category() == QChar::Other_Control) return false;
    }
    return true;
}
bool hashName(const QString &s) { return QRegularExpression("^[0-9a-f]{64}$").match(s).hasMatch(); }
bool safe(const QString &path) {
    if (!QDir::isAbsolutePath(path) || QDir::cleanPath(path) != path) return false;
    QString current;
    for (const auto &part : path.split('/', Qt::SkipEmptyParts)) {
        current += '/' + part;
        const QFileInfo info(current);
        if (info.isSymLink()) return false;
        if (current != path && info.exists() && !info.isDir()) return false;
    }
    return true;
}
QString at(const QString &root, const QString &name, QString &error) {
    if (root.isEmpty() || !relative(name)) { error = problem(name); return {}; }
    const auto result = QDir::cleanPath(root) + '/' + name;
    if (!safe(result)) { error = problem(result); return {}; }
    return result;
}
// O_NOFOLLOW/nonblocking plus fstat reject symlinks, FIFOs and devices even
// when the leaf changes between enumeration and opening. Size is bounded again
// while streaming, and a changed file invalidates the capture.
bool stream(const QString &source, const QString &destination, QString &hash, qint64 &size, QString &error, const QString &expected = {}) {
    if (!safe(source)) { error = problem(source); return false; }
    const int fd = ::open(QFile::encodeName(source).constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    struct stat before{};
    if (fd < 0) { error = problem(source); return false; }
    if (::fstat(fd, &before) || !S_ISREG(before.st_mode) || before.st_size > MaxFile) {
        ::close(fd); error = problem(source); return false;
    }
    QFile in;
    if (!in.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) { ::close(fd); error = problem(source); return false; }
    QSaveFile out(destination);
    out.setDirectWriteFallback(false);
    if (!destination.isEmpty() && (!safe(destination) || !QDir().mkpath(QFileInfo(destination).absolutePath()) || !out.open(QIODevice::WriteOnly))) {
        error = problem(destination); return false;
    }
    if (!destination.isEmpty()) out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    QCryptographicHash digest(QCryptographicHash::Sha256);
    size = 0;
    while (!in.atEnd()) {
        const auto chunk = in.read(1024 * 1024);
        if (chunk.isEmpty() && in.error() != QFile::NoError) { error = problem(source); return false; }
        size += chunk.size();
        if (size > MaxFile) { error = problem(source); return false; }
        digest.addData(chunk);
        if (!destination.isEmpty() && out.write(chunk) != chunk.size()) { error = problem(destination); return false; }
    }
    struct stat after{};
    if (::fstat(in.handle(), &after) || before.st_size != after.st_size || size != before.st_size ||
        before.st_mtim.tv_sec != after.st_mtim.tv_sec || before.st_mtim.tv_nsec != after.st_mtim.tv_nsec ||
        before.st_ctim.tv_sec != after.st_ctim.tv_sec || before.st_ctim.tv_nsec != after.st_ctim.tv_nsec) {
        error = QObject::tr("File changed while being saved: %1. Close the application and try again.").arg(source); return false;
    }
    hash = QString::fromLatin1(digest.result().toHex());
    if (!expected.isEmpty() && hash != expected) { error = problem(source); return false; }
    if (!destination.isEmpty() && !out.commit()) { error = problem(destination); return false; }
    return true;
}
QString fingerprint(const QString &file, QString &error) {
    if (!safe(file)) { error = problem(file); return {}; }
    if (!QFileInfo::exists(file)) return {};
    QString hash; qint64 size = 0; stream(file, {}, hash, size, error); return hash;
}
bool writeJson(const QString &file, const QJsonObject &object, QString &error) {
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    if (bytes.size() > ProfileBundle::MaxManifest || !safe(file) || !QDir().mkpath(QFileInfo(file).absolutePath())) { error = problem(file); return false; }
    QSaveFile out(file); out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly)) { error = problem(file); return false; }
    out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    if (out.write(bytes) != bytes.size() || !out.commit()) { error = problem(file); return false; }
    return true;
}
QJsonObject readJson(const QString &file, QString &error) {
    if (!safe(file)) { error = problem(file); return {}; }
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly)) { error = problem(file); return {}; }
    const auto data = in.read(ProfileBundle::MaxManifest + 1);
    QJsonParseError parse; const auto doc = QJsonDocument::fromJson(data, &parse);
    if (data.size() > ProfileBundle::MaxManifest || parse.error != QJsonParseError::NoError || !doc.isObject()) error = problem(file);
    return doc.object();
}
QString rootFor(const ProfileBundle::Roots &r, const QString &kind) {
    if (kind == "wallpaper") return r.wallpapers;
    if (kind == "launcher") return r.launchers;
    if (kind == "keyboard") return r.keyboard;
    if (kind == "wow") return r.wow;
    return {};
}
bool checkedCopy(const QString &from, const QString &to, const QString &expected, QString &error) {
    QString hash; qint64 size = 0;
    if (!stream(from, to, hash, size, error, expected)) return false;
    return true;
}
}

QString ProfileBundle::filesPath(const QString &profile) { return QFileInfo(profile).absolutePath() + '/' + QFileInfo(profile).completeBaseName() + ".files"; }
QString ProfileBundle::validate(const QJsonArray &assets) {
    if (assets.size() > MaxFiles || QJsonDocument(assets).toJson().size() > MaxManifest) return QObject::tr("Too many bundled files.");
    QSet<QString> names; qint64 total = 0;
    for (const auto &v : assets) {
        const auto a = v.toObject();
        if (!v.isObject() || a.size() != 4 || !a["kind"].isString() || !a["path"].isString() || !a["hash"].isString() || !a["size"].isDouble()) return QObject::tr("Invalid bundled file manifest.");
        const auto kind = a["kind"].toString(), path = a["path"].toString();
        const double size = a["size"].toDouble(-1);
        if (!relative(path) || !hashName(a["hash"].toString()) || size < 0 || size > MaxFile || std::floor(size) != size) return problem(path);
        if (kind == "wallpaper") {
            if (path.contains('/') || !QStringList{"jpg","jpeg","png","webp","bmp","avif","gif","mp4","webm"}.contains(QFileInfo(path).suffix().toLower())) return problem(path);
        } else if (kind == "launcher") {
            if (path.contains('/') || !path.endsWith(".desktop") || (path.startsWith("westfarthing") && !path.startsWith("westfarthing-custom-"))) return problem(path);
        } else if (kind == "keyboard") {
            if (path != "bindings.lua" && path != "bindings.conf") return problem(path);
        } else if (kind == "wow") {
            if (!path.startsWith("WTF/") && !path.startsWith("Interface/")) return problem(path);
        } else return problem(path);
        const auto key = kind + '/' + path;
        if (names.contains(key)) return problem(path);
        names.insert(key); total += qint64(size);
        if (total > MaxTotal) return QObject::tr("Bundled files exceed the 2 GiB limit.");
    }
    return {};
}
QJsonArray ProfileBundle::capture(const Roots &roots, const QString &active, const QString &destination, bool wallpapers, bool shortcuts, bool wow, QString &error, const QStringList &extraWallpapers) {
    QJsonArray assets; qint64 total = 0;
    if (!safe(destination) || QFileInfo::exists(destination) || !QDir().mkpath(destination)) { error = problem(destination); return {}; }
    QFile::setPermissions(destination, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    auto add = [&](const QString &kind, const QString &path, const QString &source) {
        if (!error.isEmpty()) return;
        if (assets.size() >= MaxFiles) { error = QObject::tr("Too many bundled files."); return; }
        const auto temporary = destination + "/incoming";
        QString hash; qint64 size = 0;
        if (!stream(source, temporary, hash, size, error)) return;
        total += size;
        if (total > MaxTotal) { error = QObject::tr("Bundled files exceed the 2 GiB limit."); return; }
        if (QFileInfo::exists(destination + '/' + hash)) QFile::remove(temporary);
        else if (!QFile::rename(temporary, destination + '/' + hash)) { error = problem(destination); return; }
        assets.append(QJsonObject{{"kind",kind},{"path",path},{"hash",hash},{"size",double(size)}});
    };
    if (wallpapers) {
        if (!active.isEmpty()) add("wallpaper", "000-current." + QFileInfo(active).suffix().toLower(), active);
        QStringList folders{roots.wallpapers}; folders.append(extraWallpapers);
        for (int index = 0; index < folders.size(); ++index) {
            if (folders[index].isEmpty()) continue;
            for (const auto &f : QDir(folders[index]).entryInfoList(QDir::Files | QDir::System, QDir::Name)) {
                if (QStringList{"jpg","jpeg","png","webp","bmp","avif","gif","mp4","webm"}.contains(f.suffix().toLower()))
                    add("wallpaper", QString::number(index) + "-" + f.fileName(), f.absoluteFilePath());
            }
        }
    }
    if (shortcuts) {
        for (const auto &f : QDir(roots.launchers).entryInfoList({"*.desktop"}, QDir::Files | QDir::System, QDir::Name)) {
            if (f.fileName().startsWith("westfarthing") && !f.fileName().startsWith("westfarthing-custom-")) continue;
            add("launcher", f.fileName(), f.absoluteFilePath());
        }
        for (const auto &name : {"bindings.lua", "bindings.conf"}) {
            const auto path = roots.keyboard + '/' + name;
            if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) add("keyboard", name, path);
        }
    }
    if (wow) {
        if (roots.wow.isEmpty() || !safe(roots.wow) || (!QDir(roots.wow + "/WTF").exists() && !QDir(roots.wow + "/Interface").exists())) error = QObject::tr("Choose a WoW version folder containing WTF or Interface. Close WoW before saving or restoring.");
        for (const auto &name : {"WTF", "Interface"}) {
            const auto base = roots.wow + '/' + name;
            if (!QFileInfo::exists(base)) continue;
            if (!safe(base)) { error = problem(base); break; }
            QDirIterator it(base, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
            int entries = 0;
            while (it.hasNext() && error.isEmpty()) {
                if (++entries > 100000) { error = QObject::tr("Too many bundled files."); break; }
                it.next(); const auto f = it.fileInfo();
                if (f.isSymLink()) { error = problem(f.absoluteFilePath()); break; }
                if (f.isDir()) continue;
                add("wow", QDir(roots.wow).relativeFilePath(f.absoluteFilePath()), f.absoluteFilePath());
            }
        }
    }
    if (error.isEmpty()) error = validate(assets);
    if (!error.isEmpty()) { QDir(destination).removeRecursively(); return {}; }
    return assets;
}
bool ProfileBundle::verify(const QJsonArray &assets, const QString &source, QString &error) {
    error = validate(assets); if (!error.isEmpty()) return false;
    for (const auto &v : assets) {
        const auto a = v.toObject(); QString hash; qint64 size = 0;
        const auto path = at(source, a["hash"].toString(), error);
        if (!error.isEmpty() || !stream(path, {}, hash, size, error)) return false;
        if (hash != a["hash"].toString() || size != qint64(a["size"].toDouble())) { error = QObject::tr("Bundled file is missing or damaged: %1.").arg(a["path"].toString()); return false; }
    }
    return true;
}
bool ProfileBundle::copy(const QJsonArray &assets, const QString &source, const QString &dest, QString &error) {
    if (!verify(assets, source, error)) return false;
    if (QFileInfo::exists(dest) || !safe(dest) || !QDir().mkpath(dest)) { error = problem(dest); return false; }
    QFile::setPermissions(dest, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    for (const auto &v : assets) {
        const auto hash = v.toObject()["hash"].toString();
        if (!checkedCopy(source + '/' + hash, dest + '/' + hash, hash, error)) { QDir(dest).removeRecursively(); return false; }
    }
    return true;
}
QJsonObject ProfileBundle::preview(const QJsonArray &assets, const QString &source, const Roots &targets, QString &error) {
    if (!verify(assets, source, error)) return {};
    for (const auto &v : assets) if (v.toObject()["kind"].toString() == "wow" && (targets.wow.isEmpty() || !QDir(targets.wow).exists())) {
        error = QObject::tr("Choose a local WoW version folder."); return {};
    }
    QJsonArray files; qint64 backupSize = 0;
    for (const auto &v : assets) {
        auto a = v.toObject(); const auto dest = at(rootFor(targets, a["kind"].toString()), a["path"].toString(), error);
        if (!error.isEmpty()) return {};
        const auto before = fingerprint(dest, error); if (!error.isEmpty()) return {};
        backupSize += QFileInfo(dest).size();
        if (backupSize > MaxTotal) { error = QObject::tr("Restore backups exceed the 2 GiB limit."); return {}; }
        if (before == a["hash"].toString()) continue;
        a["destination"] = dest; a["before"] = before;
        a["permissions"] = int(QFileInfo(dest).permissions()); files.append(a);
    }
    return {{"source",source},{"files",files}};
}
bool ProfileBundle::canUndo(const QString &store) { return QFileInfo::exists(store + "/file-restore.json"); }
bool ProfileBundle::apply(const QJsonObject &plan, const QString &store, QString &error) {
    if (!safe(store) || !QDir().mkpath(store)) { error = problem(store); return false; }
    QLockFile lock(store + "/apply.lock"); if (!lock.tryLock(0)) { error = QObject::tr("Another file restore is running."); return false; }
    if (canUndo(store)) {
        const auto old = readJson(store + "/file-restore.json", error);
        if (!error.isEmpty() || old["pending"].toBool()) { error = QObject::tr("Undo the unfinished file restore before restoring more files."); return false; }
    }
    auto files = plan["files"].toArray();
    if (files.isEmpty()) { error = QObject::tr("No bundled files need restoring."); return false; }
    const auto folder = store + "/file-backups/" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!QDir().mkpath(folder)) { error = problem(folder); return false; }
    QFile::setPermissions(QFileInfo(folder).absolutePath(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    for (const auto &v : files) {
        const auto a = v.toObject(); const auto dest = a["destination"].toString(), before = a["before"].toString();
        if (fingerprint(dest, error) != before || !error.isEmpty()) { error = QObject::tr("Files changed after the preview. Review again: %1.").arg(dest); return false; }
        if (!before.isEmpty() && !checkedCopy(dest, folder + '/' + before, before, error)) return false;
        QString hash; qint64 size = 0;
        if (!stream(plan["source"].toString() + '/' + a["hash"].toString(), {}, hash, size, error) || hash != a["hash"].toString()) { if (error.isEmpty()) error = problem(dest); return false; }
    }
    QJsonObject journal{{"pending",true},{"backup",folder},{"files",files}};
    if (!writeJson(store + "/file-restore.json", journal, error)) return false;
    // Keep each historical journal beside its backup, even after the next apply.
    if (!writeJson(folder + "/journal.json", journal, error)) return false;
    for (const auto &v : files) {
        const auto a = v.toObject(); const auto dest = a["destination"].toString();
        if (fingerprint(dest, error) != a["before"].toString() || !error.isEmpty()) { error = QObject::tr("Files changed during restoration: %1. Undo the file restore before continuing.").arg(dest); return false; }
        if (!checkedCopy(plan["source"].toString() + '/' + a["hash"].toString(), dest, a["hash"].toString(), error)) return false;
        QFile::setPermissions(dest, QFile::ReadOwner | QFile::WriteOwner);
    }
    journal["pending"] = false;
    return writeJson(store + "/file-restore.json", journal, error);
}
bool ProfileBundle::undo(const QString &store, QString &error) {
    QLockFile lock(store + "/apply.lock"); if (!lock.tryLock(0)) { error = QObject::tr("Another file restore is running."); return false; }
    const auto journal = readJson(store + "/file-restore.json", error); if (!error.isEmpty()) return false;
    const auto files = journal["files"].toArray(); const auto backup = journal["backup"].toString();
    if (files.isEmpty() || files.size() > MaxFiles || !backup.startsWith(store + "/file-backups/") || !safe(backup)) { error = QObject::tr("Invalid file restore journal."); return false; }
    for (const auto &v : files) {
        const auto a = v.toObject(); const auto before = a["before"].toString(), after = a["hash"].toString();
        const auto current = fingerprint(a["destination"].toString(), error);
        if (!hashName(after) || (!before.isEmpty() && !hashName(before)) || !error.isEmpty() || (current != before && current != after)) { error = QObject::tr("A restored file changed outside Bowerbird. Undo stopped: %1.").arg(a["destination"].toString()); return false; }
        if (!before.isEmpty()) {
            QString hash; qint64 size = 0;
            if (!stream(backup + '/' + before, {}, hash, size, error) || hash != before) { if (error.isEmpty()) error = problem(backup); return false; }
        }
    }
    for (const auto &v : files) {
        const auto a = v.toObject(); const auto dest = a["destination"].toString(), before = a["before"].toString();
        const auto current = fingerprint(dest, error);
        if (!error.isEmpty() || (current != before && current != a["hash"].toString())) { if (error.isEmpty()) error = problem(dest); return false; }
        if (current == before) continue;
        if (before.isEmpty()) { if (!QFile::remove(dest)) { error = problem(dest); return false; } }
        else {
            if (!checkedCopy(backup + '/' + before, dest, before, error)) return false;
            QFile::setPermissions(dest, QFile::Permissions(a["permissions"].toInt()));
        }
    }
    if (!QFile::remove(store + "/file-restore.json")) { error = problem(store); return false; }
    return true;
}
