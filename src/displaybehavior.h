#pragma once
#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <functional>

class DisplayBehavior : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList displays MEMBER displays NOTIFY changed)
    Q_PROPERTY(QString status MEMBER status NOTIFY changed)
    Q_PROPERTY(int seconds MEMBER seconds NOTIFY changed)
    Q_PROPERTY(int fallback MEMBER fallback NOTIFY changed)
  public:
    using Command = std::function<QByteArray(const QStringList &)>;
    explicit DisplayBehavior(QString file = {}, Command command = {});
    ~DisplayBehavior() override;
    Q_INVOKABLE void scan();
    Q_INVOKABLE void test(int index, int mode, int position, int lid, int unknown, bool remember);
    Q_INVOKABLE void finish(bool keep);
    QVariantList displays;
    QString status;
    int seconds = 0, fallback = 0;
  signals:
    void changed();

  private:
    QByteArray read() const;
    bool save(const QString &, const QByteArray &) const;
    bool reload();
    bool matches() const;
    bool visibleToApps(const QString &name) const;
    bool checkWayland;
    int generation = 0;
    QString path, panel, target, connector;
    Command run;
    QTimer timer;
    QByteArray original, base, candidate;
    QJsonObject settings;
    int mode = 0;
    bool remember = true;
};
