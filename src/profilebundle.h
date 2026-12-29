#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

// Portable profile payloads. Blob names are hashes; manifest destinations are
// restricted to known roots. No archive extraction or command execution.
namespace ProfileBundle {
constexpr qint64 MaxManifest = 8 * 1024 * 1024;
struct Roots { QString wallpapers, launchers, keyboard, wow; };
QString filesPath(const QString &profilePath);
QString validate(const QJsonArray &assets);
QJsonArray capture(const Roots &roots, const QString &activeWallpaper,
                   const QString &destination, bool wallpapers, bool shortcuts,
                   bool wow, QString &error, const QStringList &extraWallpapers = {});
bool copy(const QJsonArray &assets, const QString &source, const QString &destination, QString &error);
bool verify(const QJsonArray &assets, const QString &source, QString &error);
QJsonObject preview(const QJsonArray &assets, const QString &source, const Roots &targets, QString &error);
bool apply(const QJsonObject &plan, const QString &store, QString &error);
bool undo(const QString &store, QString &error);
bool canUndo(const QString &store);
}
