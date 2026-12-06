#include "PluginManager.h"

#include "plugin_api/CameraPluginApi.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QPluginLoader>
#include <QSet>
#include <QtDebug>

#include <utility>

struct PluginManager::PluginEntry
{
    QString manifestPath;
    QString libraryPath;
    QString id;
    QString name;
    QString kind;
    QString version;
    QString libraryStem;
    int apiVersion{0};
    bool loadAttempted{false};
    QPluginLoader *loader{nullptr};
    ICameraProvider *provider{nullptr};
    QVariantMap providerMetadata;
    QString error;
};

PluginManager::PluginManager(QObject *parent)
    : QObject(parent)
{
    rebuildSearchPaths();
    refresh();
}

PluginManager::~PluginManager()
{
    qDeleteAll(m_entries);
}

QVariantList PluginManager::plugins() const
{
    QVariantList result;
    for (const auto *entry : m_entries)
        result.append(entryInfo(entry));
    return result;
}

QVariantList PluginManager::cameraProviders() const
{
    QVariantList result;
    for (const auto *entry : m_entries) {
        if (entry->kind == QStringLiteral("camera"))
            result.append(entryInfo(entry));
    }
    return result;
}

QStringList PluginManager::searchPaths() const
{
    return m_searchPaths;
}

QString PluginManager::lastError() const
{
    return m_lastError;
}

void PluginManager::refresh()
{
    for (const auto *entry : m_entries) {
        if (entry->provider) {
            setLastError(QStringLiteral("Camera plugins are already loaded; restart the application to refresh them."));
            return;
        }
    }

    qDeleteAll(m_entries);
    m_entries.clear();
    rebuildSearchPaths();

    QHash<QString, QString> manifestIds;
    for (const QString &path : std::as_const(m_searchPaths))
        scanPluginDirectory(path, manifestIds);

    emit pluginsChanged();
}

QVariantMap PluginManager::providerInfo(const QString &providerId)
{
    auto *entry = entryById(providerId);
    if (!entry) {
        setLastError(QStringLiteral("Camera provider not found: %1").arg(providerId));
        return {};
    }

    if (!entry->provider && !loadProvider(providerId))
        return entryInfo(entry);

    QVariantMap info = entryInfo(entry);
    info.insert(QStringLiteral("providerMetadata"), entry->providerMetadata);
    return info;
}

QVariantList PluginManager::enumerateDevices(const QString &providerId)
{
    auto *entry = entryById(providerId);
    auto *provider = loadProvider(providerId);
    if (!provider) {
        if (entry && !entry->error.isEmpty())
            setLastError(entry->error);
        return {};
    }

    QVariantList devices = provider->enumerateDevices();
    if (!provider->lastError().isEmpty())
        setLastError(provider->lastError());
    return devices;
}

QVariantMap PluginManager::createCamera(const QString &providerId,
                                        const QString &instanceName,
                                        const QString &deviceId,
                                        const QVariantMap &config)
{
    auto *provider = loadProvider(providerId);
    if (!provider) {
        auto *entry = entryById(providerId);
        const QString error = entry && !entry->error.isEmpty()
            ? entry->error
            : QStringLiteral("Camera provider could not be loaded: %1").arg(providerId);
        setLastError(error);
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), error}};
    }

    QVariantMap result = provider->createCamera(instanceName, deviceId, config);
    if (!result.value(QStringLiteral("ok")).toBool()) {
        QString error = result.value(QStringLiteral("error")).toString();
        if (error.isEmpty())
            error = provider->lastError();
        if (error.isEmpty())
            error = QStringLiteral("Camera provider failed to create %1").arg(instanceName);
        result.insert(QStringLiteral("error"), error);
        setLastError(error);
    }
    return result;
}

void PluginManager::destroyCamera(const QString &providerId, QObject *camera)
{
    auto *entry = entryById(providerId);
    if (!entry || !entry->provider) {
        if (camera)
            camera->deleteLater();
        return;
    }
    entry->provider->destroyCamera(camera);
}

void PluginManager::rebuildSearchPaths()
{
    QStringList paths;
    const QString envPath = qEnvironmentVariable("MACHINEVISION_PLUGIN_PATH");
    if (!envPath.isEmpty()) {
        const auto values = envPath.split(QDir::listSeparator(), Qt::SkipEmptyParts);
        for (const QString &value : values)
            paths.append(QDir::cleanPath(value));
    }

    const QString appDir = QCoreApplication::applicationDirPath();
#ifdef Q_OS_MACOS
    paths.append(QDir::cleanPath(appDir + QStringLiteral("/../PlugIns/MachineVision")));
#endif
    paths.append(QDir::cleanPath(appDir + QStringLiteral("/plugins")));
    paths.append(QDir::cleanPath(appDir + QStringLiteral("/../../../plugins")));

    QStringList uniquePaths;
    QSet<QString> seen;
    for (const QString &path : paths) {
        const QString absolutePath = QDir(path).absolutePath();
        if (seen.contains(absolutePath) || !QDir(absolutePath).exists())
            continue;
        seen.insert(absolutePath);
        uniquePaths.append(absolutePath);
    }

    if (m_searchPaths != uniquePaths) {
        m_searchPaths = uniquePaths;
        emit searchPathsChanged();
    }
}

void PluginManager::scanPluginDirectory(const QString &directory,
                                        QHash<QString, QString> &manifestIds)
{
    QDirIterator it(directory, {QStringLiteral("*.json")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;

        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject())
            continue;

        const QJsonObject object = document.object();
        const QString id = object.value(QStringLiteral("id")).toString();
        if (!object.value(QStringLiteral("plugin")).toBool()
            || id.isEmpty()
            || object.value(QStringLiteral("kind")).toString() != QStringLiteral("camera")) {
            continue;
        }

        if (manifestIds.contains(id)) {
            qWarning() << "PluginManager: duplicate plugin id" << id << "at" << path;
            continue;
        }

        auto *entry = new PluginEntry;
        entry->manifestPath = QFileInfo(path).absoluteFilePath();
        entry->id = id;
        entry->name = object.value(QStringLiteral("name")).toString(id);
        entry->kind = object.value(QStringLiteral("kind")).toString();
        entry->version = object.value(QStringLiteral("version")).toString();
        entry->apiVersion = object.value(QStringLiteral("apiVersion")).toInt();
        entry->libraryStem = object.value(QStringLiteral("libraryStem")).toString();

        if (entry->apiVersion != 1 || entry->libraryStem.isEmpty()) {
            entry->error = QStringLiteral("Unsupported or incomplete plugin manifest: %1").arg(path);
        } else {
            entry->libraryPath = findLibraryPath(entry);
            if (entry->libraryPath.isEmpty())
                entry->error = QStringLiteral("Plugin library not found for %1").arg(entry->libraryStem);
        }

        manifestIds.insert(id, entry->manifestPath);
        m_entries.append(entry);
    }
}

ICameraProvider *PluginManager::loadProvider(const QString &providerId)
{
    auto *entry = entryById(providerId);
    if (!entry)
        return nullptr;
    if (entry->provider)
        return entry->provider;
    if (entry->loadAttempted)
        return nullptr;

    entry->loadAttempted = true;
    if (!entry->error.isEmpty())
        return nullptr;

    auto *loader = new QPluginLoader(entry->libraryPath, this);
    loader->setLoadHints(QLibrary::PreventUnloadHint);
    QObject *instance = loader->instance();
    if (!instance) {
        entry->error = loader->errorString();
        delete loader;
        emit pluginsChanged();
        return nullptr;
    }

    auto *provider = qobject_cast<ICameraProvider *>(instance);
    if (!provider) {
        entry->error = QStringLiteral("Plugin does not implement ICameraProvider");
        loader->unload();
        delete loader;
        emit pluginsChanged();
        return nullptr;
    }

    const QJsonObject metadata = loader->metaData()
        .value(QStringLiteral("MetaData")).toObject();
    const int embeddedApiVersion = metadata.value(QStringLiteral("apiVersion")).toInt();
    if (embeddedApiVersion > 0 && embeddedApiVersion != entry->apiVersion) {
        entry->error = QStringLiteral("Plugin API version mismatch: manifest=%1, library=%2")
                           .arg(entry->apiVersion)
                           .arg(embeddedApiVersion);
        loader->unload();
        delete loader;
        emit pluginsChanged();
        return nullptr;
    }

    entry->loader = loader;
    entry->provider = provider;
    entry->providerMetadata = provider->metadata();
    entry->error.clear();
    setLastError(QString());
    emit pluginsChanged();
    return provider;
}

QString PluginManager::findLibraryPath(const PluginEntry *entry) const
{
    const QDir directory = QFileInfo(entry->manifestPath).absoluteDir();
    const auto files = directory.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &file : files) {
        if (!QLibrary::isLibrary(file.absoluteFilePath()))
            continue;
        if (file.fileName().contains(entry->libraryStem, Qt::CaseInsensitive))
            return file.absoluteFilePath();
    }
    return {};
}

PluginManager::PluginEntry *PluginManager::entryById(const QString &providerId) const
{
    for (auto *entry : m_entries) {
        if (entry->id == providerId)
            return entry;
    }
    return nullptr;
}

QVariantMap PluginManager::entryInfo(const PluginEntry *entry) const
{
    QString status = QStringLiteral("discovered");
    if (entry->provider)
        status = QStringLiteral("loaded");
    else if (entry->loadAttempted || !entry->error.isEmpty())
        status = QStringLiteral("failed");

    return {
        {QStringLiteral("id"), entry->id},
        {QStringLiteral("name"), entry->name},
        {QStringLiteral("kind"), entry->kind},
        {QStringLiteral("version"), entry->version},
        {QStringLiteral("apiVersion"), entry->apiVersion},
        {QStringLiteral("status"), status},
        {QStringLiteral("error"), entry->error},
        {QStringLiteral("manifestPath"), entry->manifestPath},
        {QStringLiteral("libraryPath"), entry->libraryPath}
    };
}

void PluginManager::setLastError(const QString &message)
{
    if (m_lastError == message)
        return;
    m_lastError = message;
    emit lastErrorChanged();
}
