#include "ApplicationRecipeManager.h"

#include "auth/AuthManager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

namespace {
constexpr int kRecipeSchemaVersion = 1;
const QString kRecipeType = QStringLiteral("MachineVisionApplicationRecipe");

QString defaultStorageDirectory()
{
    const QString overridePath = qEnvironmentVariable("MACHINEVISION_APP_RECIPE_DIR");
    if (!overridePath.trimmed().isEmpty())
        return QDir(overridePath).absolutePath();

    const QString base = QDir::cleanPath(
        QCoreApplication::applicationDirPath() + QStringLiteral("/../../.."));
    return base + QStringLiteral("/Recipes/Applications");
}

QString normalizedId(const QString &id)
{
    QString value = id.trimmed();
    value.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")),
                  QStringLiteral("_"));
    return value;
}

QJsonObject readObject(const QString &path)
{
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    const QJsonDocument document = QJsonDocument::fromJson(input.readAll());
    return document.isObject() ? document.object() : QJsonObject{};
}
}

ApplicationRecipeManager::ApplicationRecipeManager(QObject *parent)
    : QObject(parent)
    , m_storageDirectory(defaultStorageDirectory())
{
    refresh();
}

QString ApplicationRecipeManager::storageDirectory() const
{
    return m_storageDirectory;
}

void ApplicationRecipeManager::refresh()
{
    QDir().mkpath(m_storageDirectory);
    const QFileInfoList files = QDir(m_storageDirectory).entryInfoList(
        {QStringLiteral("*.json")}, QDir::Files, QDir::Time);

    QVariantList recipes;
    for (const QFileInfo &file : files) {
        const QJsonObject object = readObject(file.absoluteFilePath());
        if (object.isEmpty()
            || object.value(QStringLiteral("recipeType")).toString() != kRecipeType) {
            continue;
        }

        const QString id = object.value(QStringLiteral("id"))
                               .toString(file.completeBaseName());
        const QVariantMap configuration = object.value(QStringLiteral("configuration"))
                                              .toObject().toVariantMap();
        const QString status = object.value(QStringLiteral("status"))
                                   .toString(QStringLiteral("draft"));
        AuthManager *auth = AuthManager::instance();
        if ((!auth || !auth->can(QStringLiteral("recipe.edit")))
                && status != QStringLiteral("published")) {
            continue;
        }

        recipes.append(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"),
             object.value(QStringLiteral("name")).toString(id)},
            {QStringLiteral("productCode"),
             object.value(QStringLiteral("productCode")).toString()},
            {QStringLiteral("description"),
             object.value(QStringLiteral("description")).toString()},
            {QStringLiteral("updatedAt"),
             object.value(QStringLiteral("updatedAt")).toString()},
            {QStringLiteral("status"), status},
            {QStringLiteral("version"), object.value(QStringLiteral("version")).toInt()},
            {QStringLiteral("publishedAt"),
             object.value(QStringLiteral("publishedAt")).toString()},
            {QStringLiteral("publishedBy"),
             object.value(QStringLiteral("publishedBy")).toString()},
            {QStringLiteral("createdAt"),
             object.value(QStringLiteral("createdAt")).toString()},
            {QStringLiteral("fileName"), file.fileName()},
            {QStringLiteral("cameraCount"),
             configuration.value(QStringLiteral("cameras")).toList().size()},
            {QStringLiteral("connectionCount"),
             configuration.value(QStringLiteral("connections")).toList().size()},
            {QStringLiteral("algorithmCount"),
             configuration.value(QStringLiteral("algorithms")).toList().size()},
            {QStringLiteral("variableCount"),
             configuration.value(QStringLiteral("variables")).toList().size()}
        });
    }

    m_recipes = recipes;
    emit recipesChanged();
}

QString ApplicationRecipeManager::saveRecipe(const QString &id,
                                             const QString &name,
                                             const QString &productCode,
                                             const QString &description,
                                             const QVariantMap &configuration)
{
    if (!AuthManager::permit(QStringLiteral("recipe.edit"),
                             QStringLiteral("保存整机配方"))) {
        setLastError(QStringLiteral("当前用户无权编辑整机配方"));
        return {};
    }
    const QString recipeName = name.trimmed();
    if (recipeName.isEmpty()) {
        setLastError(QStringLiteral("配方名称不能为空"));
        return {};
    }
    if (configuration.isEmpty()) {
        setLastError(QStringLiteral("当前配置为空，无法保存配方"));
        return {};
    }

    QString recipeId = normalizedId(id);
    if (recipeId.isEmpty())
        recipeId = QUuid::createUuid().toString(QUuid::WithoutBraces);

    const QString path = filePathForId(recipeId);
    QJsonObject object;
    if (QFile::exists(path)) {
        object = readObject(path);
        if (object.value(QStringLiteral("recipeType")).toString() != kRecipeType)
            object = QJsonObject{};
    }

    // 编辑已发布配方不能静默把它退回草稿（生产端会立刻拒绝该配方）
    const QString previousStatus =
            object.value(QStringLiteral("status")).toString(QStringLiteral("draft"));

    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    if (!object.contains(QStringLiteral("createdAt")))
        object.insert(QStringLiteral("createdAt"), now);
    object.insert(QStringLiteral("schemaVersion"), kRecipeSchemaVersion);
    object.insert(QStringLiteral("recipeType"), kRecipeType);
    object.insert(QStringLiteral("id"), recipeId);
    object.insert(QStringLiteral("name"), recipeName);
    object.insert(QStringLiteral("productCode"), productCode.trimmed());
    object.insert(QStringLiteral("description"), description.trimmed());
    object.insert(QStringLiteral("updatedAt"), now);
    object.insert(QStringLiteral("status"),
                  previousStatus == QLatin1String("published")
                          ? QStringLiteral("published") : QStringLiteral("draft"));
    if (!object.contains(QStringLiteral("version")))
        object.insert(QStringLiteral("version"), 0);
    object.insert(QStringLiteral("configuration"),
                  QJsonObject::fromVariantMap(configuration));

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setLastError(QStringLiteral("无法写入配方：%1").arg(file.errorString()));
        return {};
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setLastError(QStringLiteral("保存配方失败：%1").arg(file.errorString()));
        return {};
    }

    setLastError(QString());
    refresh();
    return recipeId;
}

QVariantMap ApplicationRecipeManager::loadRecipe(const QString &id)
{
    AuthManager *auth = AuthManager::instance();
    if (!auth || !auth->authenticated()) {
        setLastError(QStringLiteral("请先登录"));
        return {};
    }
    const QString normalized = normalizedId(id);
    if (normalized.isEmpty()) {
        setLastError(QStringLiteral("配方编号无效"));
        return {};
    }

    const QJsonObject object = readObject(filePathForId(normalized));
    if (object.isEmpty()) {
        setLastError(QStringLiteral("配方不存在或无法读取：%1").arg(id));
        return {};
    }
    if (object.value(QStringLiteral("recipeType")).toString() != kRecipeType) {
        setLastError(QStringLiteral("配方格式无效：%1").arg(id));
        return {};
    }

    const int schemaVersion = object.value(QStringLiteral("schemaVersion")).toInt();
    if (schemaVersion <= 0 || schemaVersion > kRecipeSchemaVersion) {
        setLastError(QStringLiteral("配方版本不受支持：%1").arg(schemaVersion));
        return {};
    }
    const QString status = object.value(QStringLiteral("status"))
                               .toString(QStringLiteral("draft"));
    if (!auth->can(QStringLiteral("recipe.edit"))
            && status != QStringLiteral("published")) {
        setLastError(QStringLiteral("操作员只能使用已发布的配方"));
        return {};
    }

    setLastError(QString());
    return object.toVariantMap();
}

QVariantMap ApplicationRecipeManager::loadRecipeForRun(const QString &id)
{
    if (!AuthManager::permit(QStringLiteral("recipe.select"),
                             QStringLiteral("应用整机配方"))) {
        setLastError(QStringLiteral("当前用户无权应用配方"));
        return {};
    }
    const QJsonObject object = readObject(filePathForId(normalizedId(id)));
    if (object.value(QStringLiteral("recipeType")).toString() != kRecipeType) {
        setLastError(QStringLiteral("配方不存在或格式无效"));
        return {};
    }
    if (object.value(QStringLiteral("status")).toString() != QStringLiteral("published")) {
        setLastError(QStringLiteral("该配方尚未发布，不能投入生产"));
        return {};
    }
    setLastError(QString());
    return object.toVariantMap();
}

bool ApplicationRecipeManager::canApplyRecipe(const QString &id) const
{
    AuthManager *auth = AuthManager::instance();
    if (!auth || !auth->can(QStringLiteral("recipe.select")))
        return false;
    const QJsonObject object = readObject(filePathForId(normalizedId(id)));
    if (object.value(QStringLiteral("recipeType")).toString() != kRecipeType)
        return false;
    if (auth->can(QStringLiteral("recipe.edit")))
        return true;
    return object.value(QStringLiteral("status")).toString() == QStringLiteral("published");
}

bool ApplicationRecipeManager::publishRecipe(const QString &id)
{
    if (!AuthManager::permit(QStringLiteral("recipe.publish"),
                             QStringLiteral("发布整机配方"))) {
        setLastError(QStringLiteral("当前用户无权发布配方"));
        return false;
    }
    const QString normalized = normalizedId(id);
    const QString path = filePathForId(normalized);
    QJsonObject object = readObject(path);
    if (object.value(QStringLiteral("recipeType")).toString() != kRecipeType) {
        setLastError(QStringLiteral("配方不存在或格式无效"));
        return false;
    }

    AuthManager *auth = AuthManager::instance();
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    object.insert(QStringLiteral("status"), QStringLiteral("published"));
    object.insert(QStringLiteral("version"), object.value(QStringLiteral("version")).toInt() + 1);
    object.insert(QStringLiteral("publishedAt"), now);
    object.insert(QStringLiteral("publishedBy"),
                  auth ? auth->currentDisplayName() : QString());
    object.insert(QStringLiteral("updatedAt"), now);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setLastError(QStringLiteral("无法发布配方：%1").arg(file.errorString()));
        return false;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setLastError(QStringLiteral("发布配方失败：%1").arg(file.errorString()));
        return false;
    }
    setLastError(QString());
    refresh();
    return true;
}

bool ApplicationRecipeManager::deleteRecipe(const QString &id)
{
    if (!AuthManager::permit(QStringLiteral("recipe.edit"),
                             QStringLiteral("删除整机配方"))) {
        setLastError(QStringLiteral("当前用户无权删除配方"));
        return false;
    }
    const QString normalized = normalizedId(id);
    const QString path = filePathForId(normalized);
    if (normalized.isEmpty() || !QFile::exists(path)) {
        setLastError(QStringLiteral("配方不存在：%1").arg(id));
        return false;
    }
    if (!QFile::remove(path)) {
        setLastError(QStringLiteral("删除配方失败：%1").arg(id));
        return false;
    }
    setLastError(QString());
    refresh();
    return true;
}

QString ApplicationRecipeManager::duplicateRecipe(const QString &id,
                                                  const QString &newName)
{
    const QVariantMap source = loadRecipe(id);
    if (source.isEmpty())
        return {};
    const QVariantMap configuration = source.value(QStringLiteral("configuration")).toMap();
    return saveRecipe(QString(), newName,
                      source.value(QStringLiteral("productCode")).toString(),
                      source.value(QStringLiteral("description")).toString(),
                      configuration);
}

bool ApplicationRecipeManager::exportRecipe(const QString &id, const QString &path)
{
    AuthManager *auth = AuthManager::instance();
    if (!auth || !auth->can(QStringLiteral("recipe.edit"))) {
        setLastError(QStringLiteral("当前用户无权导出配方"));
        return false;
    }
    if (path.trimmed().isEmpty()) {
        setLastError(QStringLiteral("导出路径为空"));
        return false;
    }

    const QJsonObject object = readObject(filePathForId(normalizedId(id)));
    if (object.isEmpty()
        || object.value(QStringLiteral("recipeType")).toString() != kRecipeType) {
        setLastError(QStringLiteral("配方不存在或格式无效"));
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setLastError(QStringLiteral("无法写入文件：%1").arg(file.errorString()));
        return false;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setLastError(QStringLiteral("导出配方失败：%1").arg(file.errorString()));
        return false;
    }
    setLastError(QString());
    return true;
}

QString ApplicationRecipeManager::importRecipe(const QString &path)
{
    AuthManager *auth = AuthManager::instance();
    if (!auth || !auth->can(QStringLiteral("recipe.edit"))) {
        setLastError(QStringLiteral("当前用户无权导入配方"));
        return {};
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setLastError(QStringLiteral("无法读取文件：%1").arg(file.errorString()));
        return {};
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setLastError(QStringLiteral("配方文件不是有效的 JSON"));
        return {};
    }

    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("recipeType")).toString() != kRecipeType) {
        setLastError(QStringLiteral("文件不是整机配方"));
        return {};
    }
    const int schemaVersion = object.value(QStringLiteral("schemaVersion")).toInt();
    if (schemaVersion <= 0 || schemaVersion > kRecipeSchemaVersion) {
        setLastError(QStringLiteral("配方版本不受支持：%1").arg(schemaVersion));
        return {};
    }

    const QVariantMap configuration =
        object.value(QStringLiteral("configuration")).toObject().toVariantMap();
    if (configuration.isEmpty()) {
        setLastError(QStringLiteral("配方缺少配置内容"));
        return {};
    }

    QString name = object.value(QStringLiteral("name")).toString().trimmed();
    if (name.isEmpty())
        name = QFileInfo(path).completeBaseName();

    // 重名时加后缀，避免导入后两行同名配方分不清。
    // 连续导入同一份文件时后缀可能重复，这里循环到真正唯一为止。
    QStringList existingNames;
    const QVariantList existing = recipes();
    for (const QVariant &entry : existing)
        existingNames << entry.toMap().value(QStringLiteral("name")).toString();

    if (existingNames.contains(name)) {
        const QString base = name + QStringLiteral(" (导入)");
        QString candidate = base;
        int suffix = 2;
        while (existingNames.contains(candidate)) {
            candidate = base + QStringLiteral(" %1").arg(suffix);
            ++suffix;
        }
        name = candidate;
    }

    return saveRecipe(QString(), name,
                      object.value(QStringLiteral("productCode")).toString(),
                      object.value(QStringLiteral("description")).toString(),
                      configuration);
}

namespace {

QByteArray normalizedJson(const QVariant &value)
{
    return QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact);
}

// 数组元素按 name/id 做键；没有键的退回按序号比较
QString entryKey(const QVariantMap &entry, int index)
{
    const QString name = entry.value(QStringLiteral("name")).toString();
    if (!name.isEmpty())
        return name;
    const QString id = entry.value(QStringLiteral("id")).toString();
    if (!id.isEmpty())
        return id;
    return QStringLiteral("#%1").arg(index);
}

QString describeDifference(const QVariant &current, const QVariant &recipe)
{
    const QVariantList currentList = current.toList();
    const QVariantList recipeList = recipe.toList();
    if (!currentList.isEmpty() || !recipeList.isEmpty()) {
        QHash<QString, QByteArray> currentEntries;
        QHash<QString, QByteArray> recipeEntries;
        for (int i = 0; i < currentList.size(); ++i)
            currentEntries.insert(entryKey(currentList.at(i).toMap(), i),
                                  normalizedJson(currentList.at(i)));
        for (int i = 0; i < recipeList.size(); ++i)
            recipeEntries.insert(entryKey(recipeList.at(i).toMap(), i),
                                 normalizedJson(recipeList.at(i)));

        int added = 0;
        int removed = 0;
        int modified = 0;
        for (auto it = recipeEntries.cbegin(); it != recipeEntries.cend(); ++it) {
            if (!currentEntries.contains(it.key()))
                ++added;
            else if (currentEntries.value(it.key()) != it.value())
                ++modified;
        }
        for (auto it = currentEntries.cbegin(); it != currentEntries.cend(); ++it) {
            if (!recipeEntries.contains(it.key()))
                ++removed;
        }
        return QStringLiteral("新增 %1，删除 %2，修改 %3")
            .arg(added).arg(removed).arg(modified);
    }

    const QVariantMap currentMap = current.toMap();
    const QVariantMap recipeMap = recipe.toMap();
    if (!currentMap.isEmpty() || !recipeMap.isEmpty()) {
        int modified = 0;
        for (auto it = recipeMap.cbegin(); it != recipeMap.cend(); ++it) {
            if (normalizedJson(currentMap.value(it.key())) != normalizedJson(it.value()))
                ++modified;
        }
        return QStringLiteral("修改 %1 项").arg(modified);
    }

    return QStringLiteral("值已变化");
}

} // namespace

QVariantList ApplicationRecipeManager::compareConfiguration(const QVariantMap &current,
                                                            const QVariantMap &recipe) const
{
    static const QStringList sectionOrder{
        QStringLiteral("cameras"), QStringLiteral("connections"),
        QStringLiteral("algorithms"), QStringLiteral("variables"),
        QStringLiteral("scripts"), QStringLiteral("layout"),
        QStringLiteral("motion"), QStringLiteral("stateMachine"),
        QStringLiteral("execution")
    };

    QVariantList result;
    for (const QString &key : sectionOrder) {
        const bool inCurrent = current.contains(key);
        const bool inRecipe = recipe.contains(key);
        if (!inCurrent && !inRecipe)
            continue;

        QVariantMap row{{QStringLiteral("key"), key}};
        if (inCurrent && !inRecipe) {
            row.insert(QStringLiteral("status"), QStringLiteral("removed"));
            row.insert(QStringLiteral("detail"), QStringLiteral("配方中没有这一项"));
        } else if (!inCurrent && inRecipe) {
            row.insert(QStringLiteral("status"), QStringLiteral("added"));
            row.insert(QStringLiteral("detail"), QStringLiteral("当前没有这一项"));
        } else if (normalizedJson(current.value(key)) == normalizedJson(recipe.value(key))) {
            row.insert(QStringLiteral("status"), QStringLiteral("same"));
            row.insert(QStringLiteral("detail"), QString());
        } else {
            row.insert(QStringLiteral("status"), QStringLiteral("changed"));
            row.insert(QStringLiteral("detail"),
                       describeDifference(current.value(key), recipe.value(key)));
        }
        result.append(row);
    }
    return result;
}

QString ApplicationRecipeManager::filePathForId(const QString &id) const
{
    return m_storageDirectory + QLatin1Char('/') + normalizedId(id)
        + QStringLiteral(".json");
}

void ApplicationRecipeManager::setLastError(const QString &message)
{
    if (m_lastError == message)
        return;
    m_lastError = message;
    emit lastErrorChanged();
}
