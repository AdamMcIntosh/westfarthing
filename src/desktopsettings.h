#pragma once
#include <QObject>
#include <QJsonObject>
#include <QThread>
#include <QVariantMap>
#include <QUrl>
#include <functional>

class DesktopSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool bundleWallpapers MEMBER m_bundleWallpapers NOTIFY changed)
    Q_PROPERTY(bool bundleShortcuts MEMBER m_bundleShortcuts NOTIFY changed)
    Q_PROPERTY(bool bundleWow MEMBER m_bundleWow NOTIFY changed)
    Q_PROPERTY(QUrl wowFolder READ wowFolder WRITE setWowFolder NOTIFY changed)
    Q_PROPERTY(QStringList fileReview READ fileReview NOTIFY changed)
    Q_PROPERTY(bool canUndoFiles READ canUndoFiles NOTIFY changed)
    Q_PROPERTY(bool fileReviewReady READ fileReviewReady NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QStringList themes READ themes NOTIFY changed)
    Q_PROPERTY(QStringList colorNames READ colorKeys CONSTANT)
    Q_PROPERTY(QVariantMap palette READ palette NOTIFY changed)
    Q_PROPERTY(QString themeName READ themeName NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(bool canRestore READ canRestore NOTIFY changed)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY changed)
    Q_PROPERTY(QStringList fonts READ fonts NOTIFY changed)
    Q_PROPERTY(QVariantMap appChoices READ appChoices NOTIFY changed)
    Q_PROPERTY(QStringList profiles READ profiles NOTIFY changed)
    Q_PROPERTY(QVariantList launchers READ launchers NOTIFY launchersChanged)
    Q_PROPERTY(QVariantMap visibility READ visibility NOTIFY changed)
    Q_PROPERTY(bool settingsReady READ settingsReady NOTIFY changed)
    Q_PROPERTY(QStringList review READ review NOTIFY changed)
    Q_PROPERTY(QVariantMap preservation READ preservation NOTIFY changed)
    Q_PROPERTY(QVariantMap preservationReport READ preservationReport NOTIFY changed)
    Q_PROPERTY(bool hasPreservationReport READ hasPreservationReport NOTIFY changed)
    Q_PROPERTY(bool hasPreservationAttention READ hasPreservationAttention NOTIFY changed)
public:
    struct Paths { QString stockThemes, userThemes, current, config, state, store, apps; QStringList appRoots; };
    struct Reply { bool ok = false; QByteArray output; QString error; };
    using Runner = std::function<Reply(const QString &, const QStringList &)>;
    explicit DesktopSettings(QObject *parent = nullptr);
    DesktopSettings(Paths paths, Runner runner, QObject *parent = nullptr);
    ~DesktopSettings() override;
    static Paths defaultPaths();
    static Reply run(const QString &program, const QStringList &args);
    static QStringList colorKeys();
    static QJsonObject readPalette(const QString &path, QString &error);
    static QString validatePalette(const QJsonObject &palette);
    static QByteArray paletteToml(const QJsonObject &palette);
    bool busy() const { return m_thread != nullptr; }
    QString message() const { return m_message; }
    QStringList themes() const { return m_themes; }
    QStringList profiles() const { return m_profiles; }
    QVariantList launchers() const { return m_launchers; }
    QVariantMap visibility() const { return m_visibility.toVariantMap(); }
    QVariantMap settings() const { return m_settings.toVariantMap(); }
    QStringList fonts() const { return m_fonts; }
    QVariantMap appChoices() const { return m_appChoices; }
    bool settingsReady() const { return !m_baseline.isEmpty(); }
    QVariantMap palette() const { return m_palette.toVariantMap(); }
    QString themeName() const { return m_theme; }
    bool dirty() const;
    bool canRestore() const;
    QStringList review() const { return m_review; }
    QVariantMap preservation() const { return m_preservation.toVariantMap(); }
    QVariantMap preservationReport() const { return m_preservationReport.toVariantMap(); }
    bool hasPreservationReport() const;
    bool hasPreservationAttention() const;
    Q_INVOKABLE void reload();
    QUrl wowFolder() const { return m_wowFolder; }
    void setWowFolder(const QUrl &folder);
    QStringList fileReview() const { return m_fileReview; }
    bool canUndoFiles() const;
    bool fileReviewReady() const { return !m_filePlan.isEmpty(); }
    Q_INVOKABLE void previewProfileFiles(const QString &name);
    Q_INVOKABLE void restoreProfileFiles(bool trusted);
    Q_INVOKABLE void undoProfileFiles();
    Q_INVOKABLE void clearFileReview();
    Q_INVOKABLE void refreshProfiles();
    Q_INVOKABLE void saveProfile(const QString &name);
    Q_INVOKABLE void loadProfile(const QString &name);
    Q_INVOKABLE void duplicateProfile(const QString &source, const QString &name);
    Q_INVOKABLE void removeProfile(const QString &name);
    Q_INVOKABLE void importProfile(const QUrl &file);
    Q_INVOKABLE void exportProfile(const QString &name, const QUrl &folder);
    Q_INVOKABLE void discardEdits();
    static QString validateProfile(const QJsonObject &profile);
    static QJsonObject checkProfile(const QUrl &file);
    Q_INVOKABLE void refreshSettings();
    Q_INVOKABLE void refreshApps();
    Q_INVOKABLE void setLauncherVisible(const QString &id, bool shown);
    Q_INVOKABLE void addLauncher(const QString &name, const QString &program, const QString &arguments, bool terminal);
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
    Q_INVOKABLE void installApp(const QString &role, const QString &id);
    Q_INVOKABLE void setPreservationEnabled(bool enabled);
    Q_INVOKABLE bool isRoleProtected(const QString &role) const;
    Q_INVOKABLE void setRoleProtected(const QString &role, bool enabled);
    Q_INVOKABLE bool isFilesShortcutProtected() const;
    Q_INVOKABLE void setFilesShortcutProtected(bool enabled);
    Q_INVOKABLE bool isPackageProtected(const QString &packageName) const;
    Q_INVOKABLE void setPackageProtected(const QString &packageName, const QString &desktopId, const QString &label,
                                         const QString &executable, const QString &repository, bool enabled);
    Q_INVOKABLE void removeAndStopProtecting(const QString &packageName, const QString &fallbackAppId = QString());
    Q_INVOKABLE void stopProtectingPackageNow(const QString &packageName);
    Q_INVOKABLE void acceptCurrentDefaultForRole(const QString &role);
    Q_INVOKABLE void checkPreservationNow();
    Q_INVOKABLE void reinstallMissingProtected();
    Q_INVOKABLE void resolveProtectedConflict(const QString &protectedPackage, const QString &conflictingPackage);
    Q_INVOKABLE void dismissPreservationReport();
    static QString validateSettings(const QJsonObject &settings);
    static QJsonObject readSettings(const Paths &paths, const Runner &runner, QString &error);
    static QByteArray geometryConfig(const QByteArray &original, const QJsonObject &settings, QString &error);
    Q_INVOKABLE void loadTheme(const QString &slug);
    Q_INVOKABLE void setColor(const QString &key, const QString &value);
    Q_INVOKABLE void saveTheme(const QString &slug);
    Q_INVOKABLE void previewApply();
    Q_INVOKABLE void apply();
    Q_INVOKABLE void previewRestore();
    Q_INVOKABLE void restore();
    Q_INVOKABLE void clearReview();
    Q_INVOKABLE void reportError(const QString &error);
signals:
    void changed();
    void launchersChanged();
private:
    void work(std::function<QJsonObject()> task, std::function<void(const QJsonObject &)> done);
    bool launchTerminal(const QStringList &command);
    void updateRoleProtectionTarget(const QString &role, const QString &appId);
    QString palettePath(const QString &slug) const;
    bool m_bundleWallpapers = true, m_bundleShortcuts = true, m_bundleWow = false;
    QUrl m_wowFolder;
    QString m_loadedProfileName, m_loadedProfileTheme;
    QJsonObject m_filePlan;
    QStringList m_fileReview;
    Paths m_paths;
    Runner m_run;
    bool m_useDetachedTerminal = true;
    QThread *m_thread = nullptr;
    QString m_message, m_theme;
    QStringList m_themes, m_review;
    QJsonObject m_palette, m_savedPalette, m_plan, m_settings, m_baseline;
    QStringList m_fonts, m_profiles;
    QVariantMap m_appChoices;
    QVariantList m_launchers;
    QJsonObject m_visibility, m_baseVisibility;
    QJsonObject m_preservation, m_basePreservation, m_preservationReport;
};
