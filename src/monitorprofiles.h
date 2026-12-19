#pragma once
#include <QObject>
#include "displaybehavior.h"
#include <QVariantList>
#include <QVariantMap>
#include <QLocalSocket>
#include <QTimer>
#include <atomic>
#include <functional>
#include <memory>

class MonitorProfiles : public QObject {
    Q_OBJECT
    Q_PROPERTY(DisplayBehavior* behavior READ behavior CONSTANT)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY changed)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString review READ review NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(bool stale READ stale NOTIFY changed)
public:
    DisplayBehavior *behavior() { return &m_behavior; }
    struct Reply { bool ok; QString text; };
    using Runner = std::function<Reply(const QStringList &, const std::shared_ptr<std::atomic_bool> &)>;
    struct Snapshot { QVariantList monitors; QString error; };
    explicit MonitorProfiles(QObject *parent = nullptr);
    MonitorProfiles(QString store, QString drm, Runner runner, QString events = {}, QObject *parent = nullptr);
    QVariantList monitors() const { return m_monitors; }
    QVariantList profiles() const { return m_profiles; }
    QString message() const { return m_message; }
    QString review() const { return m_review; }
    bool busy() const { return m_busy; }
    bool dirty() const;
    bool stale() const { return m_stale; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void setTarget(int monitor, const QString &code, int value);
    Q_INVOKABLE void linkBrightness(int percent);
    Q_INVOKABLE void saveProfile(const QString &name);
    Q_INVOKABLE void loadProfile(const QString &file);
    Q_INVOKABLE bool preview();
    Q_INVOKABLE void apply();
    void invalidate();
    static Reply run(const QStringList &, const std::shared_ptr<std::atomic_bool> &);
    static Snapshot scan(const QString &drm, const Runner &, const std::shared_ptr<std::atomic_bool> &);
    static QVariantList parseDetection(const QString &text);
    static QVariantMap parseValue(const QString &text, const QString &code);
    static QString validateProfile(const QVariantMap &profile);
    static QString check(const QString &path);
    static QString featureName(const QString &code);
signals:
    void changed();
private:
    DisplayBehavior m_behavior;
    void listProfiles();
    QVariantMap profile(const QString &name, bool current = false) const;
    QString m_store, m_drm, m_message, m_review;
    Runner m_runner;
    QVariantList m_monitors, m_profiles, m_plan;
    bool m_busy = false, m_stale = true;
    quint64 m_generation = 0;
    std::shared_ptr<std::atomic_bool> m_cancel;
    QLocalSocket m_events;
    QTimer m_reconnect;
};
