#include "displaybehavior.h"
#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QStandardPaths>

namespace {
const QByteArray beginMarker = "\n-- Cuttlefish displays v1 ";
const QByteArray endMarker = "-- End Cuttlefish displays\n";
const QStringList positions{"auto-right", "auto-left", "auto-up", "auto-down"};
QByteArray execute(const QStringList &args) {
    QProcess p;
    p.start("hyprctl", args);
    if (!p.waitForFinished(1800)) {
        p.kill();
        p.waitForFinished(200);
        return {};
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
        return {};
    return QByteArray("") + p.readAllStandardOutput().trimmed();
}
QJsonArray outputs(const DisplayBehavior::Command &run) {
    return QJsonDocument::fromJson(run({"-j", "monitors", "all"})).array();
}
bool safeName(const QString &name) {
    return QRegularExpression("^[a-zA-Z0-9._-]+\\z").match(name).hasMatch();
}
bool validDescription(const QString &text) {
    return !text.trimmed().isEmpty() && text.size() <= 256 &&
           !text.contains(QRegularExpression("[\\x00-\\x1f\\x7f]"));
}
QByteArray quote(QString s) { return "\"" + s.replace("\\", "\\\\").replace("\"", "\\\"").toUtf8() + "\""; }
QByteArray render(const QJsonObject &settings, const QString &panel) {
    QFile lua(":/displaybehavior.lua");
    if (!lua.open(QIODevice::ReadOnly))
        return {};
    auto profiles = settings["profiles"].toObject();
    QByteArray result = beginMarker + QJsonDocument(settings).toJson(QJsonDocument::Compact).toBase64() +
                        "\ndo\nlocal panel = " + quote(panel) + "\nlocal profiles = {\n";
    for (auto it = profiles.begin(); it != profiles.end(); ++it) {
        auto p = it.value().toObject();
        int position = p["position"].toInt(-1), mode = p["mode"].toInt(-1), lid = p["lid"].toInt(-1);
        if (!validDescription(it.key()) || position < 0 || position >= positions.size() || mode < 0 ||
            mode > 2 || lid < 0 || lid > 2)
            return {};
        result += "  [" + quote(it.key()) + "] = { mode = " + QByteArray::number(mode) +
                  ", position = " + quote(positions[position]) + ", lid = " + QByteArray::number(lid) +
                  " },\n";
    }
    result += "}\nlocal fallback = " + QByteArray::number(settings["fallback"].toInt()) + "\n";
    return result + lua.readAll() + "end\n" + endMarker;
}
} // namespace

DisplayBehavior::DisplayBehavior(QString file, Command command)
    : checkWayland(!command && QGuiApplication::platformName().startsWith("wayland")),
      path(file.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                                "/hypr/monitors.lua"
                          : file),
      run(command ? command : execute) {
    timer.setInterval(1000);
    connect(&timer, &QTimer::timeout, this, [this] {
        if (seconds <= 1)
            finish(false);
        else {
            --seconds;
            emit changed();
        }
    });
}
DisplayBehavior::~DisplayBehavior() {
    if (seconds)
        reload();
}

QByteArray DisplayBehavior::read() const {
    QFile f(path);
    if (!QFileInfo(path).isFile() || QFileInfo(path).isSymLink() || !f.open(QIODevice::ReadOnly) ||
        f.size() > 512 * 1024)
        return {};
    return QByteArray("") + f.readAll();
}
bool DisplayBehavior::save(const QString &file, const QByteArray &bytes) const {
    QSaveFile f(file);
    return !QFileInfo(file).isSymLink() && f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() &&
           f.commit();
}
bool DisplayBehavior::reload() {
    if (run({"reload"}) != "ok")
        return false;
    auto errors = run({"configerrors"});
    return !errors.isNull() && errors.isEmpty();
}
void DisplayBehavior::scan() {
    if (seconds)
        return;
    displays.clear();
    settings = {};
    panel.clear();
    fallback = 0;
    original = read();
    base = original;
    status = tr("Check monitors.lua and Hyprland configuration errors.");
    auto errors = run({"configerrors"});
    if (original.isNull() || errors.isNull() || !errors.isEmpty()) {
        emit changed();
        return;
    }
    auto list = outputs(run);
    static const QRegularExpression internal("^(eDP|LVDS|DSI)-");
    for (auto value : list) {
        auto name = value.toObject()["name"].toString();
        if (internal.match(name).hasMatch() && safeName(name)) {
            if (!panel.isEmpty()) {
                panel.clear();
                break;
            }
            panel = name;
        }
    }
    if (panel.isEmpty()) {
        status = tr("Connect a laptop panel and an external display.");
        emit changed();
        return;
    }
    auto start = original.indexOf(beginMarker);
    if (start >= 0) {
        base = original.left(start);
        auto header = original.mid(start + beginMarker.size()).split('\n').first();
        settings = QJsonDocument::fromJson(QByteArray::fromBase64(header)).object();
        if (settings.isEmpty() || base + render(settings, panel) != original) {
            emit changed();
            return;
        }
        fallback = settings["fallback"].toInt();
    }
    for (auto value : list) {
        auto m = value.toObject();
        auto name = m["name"].toString(), desc = m["description"].toString();
        if (name == panel || name == "FALLBACK" || !safeName(name) || !validDescription(desc) ||
            m["disabled"].toBool())
            continue;
        int count = 0;
        for (auto other : list)
            if (other.toObject()["description"].toString().startsWith(desc))
                ++count;
        if (count != 1)
            continue;
        auto p = settings["profiles"].toObject()[desc].toObject().toVariantMap();
        p["description"] = desc;
        p["name"] = name;
        p["mirrored"] = m["mirrorOf"].toString("none") != "none";
        displays.append(p);
    }
    status = displays.isEmpty() ? tr("Connect a uniquely identified external display.") : QString();
    emit changed();
}
bool DisplayBehavior::visibleToApps(const QString &name) const {
    if (!checkWayland)
        return true;
    for (auto screen : QGuiApplication::screens())
        if (screen->name() == name)
            return true;
    return false;
}
bool DisplayBehavior::matches() const {
    bool found = false, enabled = false;
    for (auto value : outputs(run)) {
        auto m = value.toObject();
        if (m["name"] == panel)
            enabled = !m["disabled"].toBool();
        if (m["name"] == connector && m["description"] == target && !m["disabled"].toBool())
            found = (m["mirrorOf"].toString("none") != "none") == (mode == 1);
    }
    return found && (mode != 2 || !enabled) && visibleToApps(mode == 1 ? panel : connector);
}
void DisplayBehavior::test(int index, int nextMode, int position, int lid, int unknown, bool persist) {
    if (seconds || index < 0 || index >= displays.size() || nextMode < 0 || nextMode > 2 || position < 0 ||
        position >= positions.size() || lid < 0 || lid > 2 || unknown < 0 || unknown > 2)
        return;
    auto selected = displays[index].toMap();
    auto before = original;
    {
        QSignalBlocker guard(this);
        scan();
    }
    if (before != original || !displays.contains(selected)) {
        status = tr("Display or configuration changed. Refresh and try again.");
        emit changed();
        return;
    }
    mode = nextMode;
    remember = persist;
    target = selected["description"].toString();
    connector = selected["name"].toString();
    bool panelOn = false;
    for (auto v : outputs(run))
        if (v.toObject()["name"] == panel)
            panelOn = !v.toObject()["disabled"].toBool();
    if (!panelOn && mode == 1) {
        status = tr("Open the lid before mirroring the laptop panel.");
        emit changed();
        return;
    }
    auto profiles = settings["profiles"].toObject();
    profiles[target] = QJsonObject{{"mode", mode}, {"position", position}, {"lid", lid}};
    auto next = QJsonObject{{"profiles", profiles}, {"fallback", unknown}};
    auto block = render(next, panel);
    if (block.isEmpty()) {
        status = tr("Cannot prepare display rules.");
        emit changed();
        return;
    }
    candidate = base + block;
    // Trial rules live only in the compositor. Reloading discards them even after
    // a crash.
    auto rule = "hl.monitor({ output = " + quote(connector) +
                ", mode = \"preferred\", position = " + quote(mode == 0 ? positions[position] : "auto") +
                ", scale = 1, mirror = " + quote(mode == 1 ? panel : "") + " })";
    if (mode == 2) {
        for (auto v : outputs(run)) {
            auto m = v.toObject();
            if (m["name"] != connector && m["mirrorOf"].toString("none") != "none") {
                status = tr("Disconnect other mirrors before disabling the laptop panel.");
                emit changed();
                return;
            }
        }
    }
    // A live mirror can retain a stale Wayland output after becoming independent.
    // Reconnect only that output, with a confirmed working laptop screen.
    if (mode != 1 && selected["mirrored"].toBool()) {
        if (!panelOn || !visibleToApps(panel)) {
            status = tr("Open the lid and verify the laptop screen first.");
            emit changed();
            return;
        }
        if (run({"eval", "hl.monitor({output = \"" + connector + "\", disabled = true})"}) != "ok") {
            reload();
            status = tr("Hyprland rejected this layout.");
            emit changed();
            return;
        }
        rule.replace("mode =", "disabled = false, mode =");
    }
    auto reply = run({"eval", QString::fromUtf8(rule)});
    if (reply.isNull() || (!reply.isEmpty() && reply != "ok")) {
        reload();
        status = tr("Hyprland rejected this layout.");
        emit changed();
        return;
    }
    seconds = 20;
    ++generation;
    QTimer::singleShot(2500, this, [this, trial = generation] {
        if (trial == generation && seconds && !matches()) {
            finish(false);
            status = tr("Layout verification failed. Check that applications can see the display.");
            emit changed();
        }
    });
    if (mode == 2 && panelOn) {
        // Do not disable the only independent output while a mirror is detaching.
        QTimer::singleShot(1000, this, [this, trial = generation] {
            if (trial != generation || !seconds || mode != 2 || !visibleToApps(connector))
                return;
            for (auto v : outputs(run)) {
                auto m = v.toObject();
                if (m["name"] == connector && m["description"] == target && !m["disabled"].toBool() &&
                    m["mirrorOf"] == "none") {
                    run({"eval", "hl.monitor({ output = \"" + panel + "\", disabled = true })"});
                    return;
                }
            }
            finish(false);
        });
    }
    timer.start();
    status.clear();
    emit changed();
}
void DisplayBehavior::finish(bool keep) {
    if (!seconds)
        return;
    seconds = 0;
    timer.stop();
    bool accepted = keep && matches() && read() == original;
    if (accepted && remember) {
        auto backup = path + ".bak.cuttlefish." + QString::number(QDateTime::currentMSecsSinceEpoch());
        accepted = save(backup, original) && read() == original && save(path, candidate);
        if (accepted && !reload()) {
            if (read() != candidate || !save(path, original)) {
                status = tr("Restore monitors.lua from %1.").arg(backup);
                emit changed();
                return;
            }
            accepted = false;
        }
    }
    if (accepted && remember) {
        QSignalBlocker guard(this);
        scan();
    }
    if (!accepted) {
        status =
            reload() ? tr("Layout reverted.") : tr("Check monitors.lua and Hyprland configuration errors.");
    } else
        status = remember ? tr("Display behavior saved.") : tr("Layout active until Hyprland reloads.");
    emit changed();
}
