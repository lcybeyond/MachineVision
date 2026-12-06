#ifndef PLUGINMANAGER_H
#define PLUGINMANAGER_H

#include <QObject>
#include <QHash>
#include <QList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class ICameraProvider;
class QPluginLoader;

class PluginManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList plugins READ plugins NOTIFY pluginsChanged)
    Q_PROPERTY(QVariantList cameraProviders READ cameraProviders NOTIFY pluginsChanged)
    Q_PROPERTY(QStringList searchPaths READ searchPaths NOTIFY searchPathsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    QML_ELEMENT

public:
    explicit PluginManager(QObject *parent = nullptr);
    ~PluginManager() override;

    QVariantList plugins() const;
    QVariantList cameraProviders() const;
    QStringList searchPaths() const;
    QString lastError() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap providerInfo(const QString &providerId);
    Q_INVOKABLE QVariantList enumerateDevices(const QString &providerId);
    QVariantMap createCamera(const QString &providerId,
                             const QString &instanceName,
                             const QString &deviceId,
                             const QVariantMap &config);
    void destroyCamera(const QString &providerId, QObject *camera);

signals:
    void pluginsChanged();
    void searchPathsChanged();
    void lastErrorChanged();

private:
    struct PluginEntry;

    void rebuildSearchPaths();
    void scanPluginDirectory(const QString &directory,
                             QHash<QString, QString> &manifestIds);
    ICameraProvider *loadProvider(const QString &providerId);
    QString findLibraryPath(const PluginEntry *entry) const;
    PluginEntry *entryById(const QString &providerId) const;
    QVariantMap entryInfo(const PluginEntry *entry) const;
    void setLastError(const QString &message);

    QList<PluginEntry *> m_entries;
    QStringList m_searchPaths;
    QString m_lastError;
};

#endif // PLUGINMANAGER_H
