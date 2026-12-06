#include "AuthManager.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QTimer>
#include <QUuid>
#include <QtQml/QQmlEngine>

#include <algorithm>

namespace {
constexpr int kSchemaVersion = 1;
constexpr int kPasswordIterations = 120000;
constexpr int kMinimumPasswordLength = 8;
constexpr qint64 kMaximumAuditBytes = 5 * 1024 * 1024;

QString timestampNow()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

QString auditPathFor(const QString &directory)
{
    return directory + QStringLiteral("/audit.jsonl");
}

QString usersPathFor(const QString &directory)
{
    return directory + QStringLiteral("/users.json");
}

QString roleStorageName(AuthManager::Role role)
{
    switch (role) {
    case AuthManager::Admin:
        return QStringLiteral("admin");
    case AuthManager::Engineer:
        return QStringLiteral("engineer");
    case AuthManager::Operator:
        return QStringLiteral("operator");
    case AuthManager::Guest:
        break;
    }
    return QStringLiteral("guest");
}

bool constantTimeEquals(const QByteArray &left, const QByteArray &right)
{
    if (left.size() != right.size())
        return false;
    unsigned char difference = 0;
    for (qsizetype i = 0; i < left.size(); ++i)
        difference |= static_cast<unsigned char>(left.at(i) ^ right.at(i));
    return difference == 0;
}
}

AuthManager *AuthManager::s_instance = nullptr;

AuthManager::AuthManager(QObject *parent)
    : QObject(parent)
    , m_idleTimer(new QTimer(this))
{
    s_instance = this;

    const QString overrideDirectory = qEnvironmentVariable("MACHINEVISION_AUTH_DIR").trimmed();
    if (!overrideDirectory.isEmpty()) {
        m_storageDirectory = QDir(overrideDirectory).absolutePath();
    } else {
        const QString base = QDir::cleanPath(
            QCoreApplication::applicationDirPath() + QStringLiteral("/../../.."));
        m_storageDirectory = base + QStringLiteral("/Auth");
    }

    m_idleTimer->setSingleShot(true);
    connect(m_idleTimer, &QTimer::timeout, this, &AuthManager::expireSession);

    if (!QDir().mkpath(m_storageDirectory)) {
        setLastError(QStringLiteral("无法创建账号数据目录：%1").arg(m_storageDirectory));
        return;
    }

    if (!QFileInfo::exists(usersPathFor(m_storageDirectory))) {
        seedBootstrapAdmin();
        if (!saveUsers())
            return;
    } else if (!loadUsers()) {
        return;
    }
}

AuthManager::~AuthManager()
{
    if (s_instance == this)
        s_instance = nullptr;
}

AuthManager *AuthManager::instance()
{
    return s_instance;
}

AuthManager *AuthManager::create(QQmlEngine *qmlEngine, QJSEngine *jsEngine)
{
    Q_UNUSED(qmlEngine)
    Q_UNUSED(jsEngine)
    if (s_instance) {
        QQmlEngine::setObjectOwnership(s_instance, QQmlEngine::CppOwnership);
        return s_instance;
    }
    auto *instance = new AuthManager(QCoreApplication::instance());
    QQmlEngine::setObjectOwnership(instance, QQmlEngine::CppOwnership);
    return instance;
}

QString AuthManager::currentRoleName() const
{
    return roleName(currentRole());
}

QVariantList AuthManager::users() const
{
    if (!can(QStringLiteral("users.manage")))
        return {};
    QVariantList result;
    for (const UserRecord &user : m_users) {
        result.append(QVariantMap{
            {QStringLiteral("id"), user.id},
            {QStringLiteral("username"), user.username},
            {QStringLiteral("displayName"), user.displayName},
            {QStringLiteral("role"), static_cast<int>(user.role)},
            {QStringLiteral("roleName"), roleName(static_cast<int>(user.role))},
            {QStringLiteral("roleLabel"), roleLabel(static_cast<int>(user.role))},
            {QStringLiteral("active"), user.active},
            {QStringLiteral("mustChangePassword"), user.mustChangePassword},
            {QStringLiteral("createdAt"), user.createdAt},
            {QStringLiteral("lastLoginAt"), user.lastLoginAt},
            {QStringLiteral("isCurrent"), user.id == m_currentUserId}
        });
    }
    return result;
}

void AuthManager::setIdleTimeoutMinutes(int minutes)
{
    minutes = qBound(0, minutes, 24 * 60);
    if (m_idleTimeoutMinutes == minutes)
        return;
    m_idleTimeoutMinutes = minutes;
    emit idleTimeoutMinutesChanged();
    if (m_authenticated)
        touchSession();
}

bool AuthManager::login(const QString &username, const QString &password)
{
    const QString normalized = normalizedUsername(username);
    const int index = userIndexByUsername(normalized);
    if (index < 0) {
        setLastError(QStringLiteral("用户名或密码错误"));
        writeAudit(QStringLiteral("session.login"), QStringLiteral("denied"), QString(),
                   QStringLiteral("username=%1").arg(normalized));
        return false;
    }

    const UserRecord &candidate = m_users.at(index);
    if (!candidate.active || !verifyPassword(candidate, password)) {
        setLastError(QStringLiteral("用户名或密码错误"));
        writeAudit(QStringLiteral("session.login"), QStringLiteral("denied"), QString(),
                   QStringLiteral("username=%1").arg(normalized), &candidate);
        return false;
    }

    const QVector<UserRecord> snapshot = m_users;
    const QString snapshotCurrentUserId = m_currentUserId;
    m_currentUserId = candidate.id;
    m_users[index].lastLoginAt = timestampNow();
    if (!persistUsers(snapshot, snapshotCurrentUserId))
        return false;

    m_authenticated = true;
    setLastError(QString());
    writeAudit(QStringLiteral("session.login"), QStringLiteral("allowed"), QString(),
               QStringLiteral("role=%1").arg(roleStorageName(candidate.role)), &candidate);
    emit sessionChanged();
    emit passwordChangeRequiredChanged();
    touchSession();
    return true;
}

void AuthManager::logout()
{
    if (!m_authenticated)
        return;
    writeAudit(QStringLiteral("session.logout"), QStringLiteral("allowed"));
    m_idleTimer->stop();
    m_authenticated = false;
    m_sessionBusy = false;
    m_currentUserId.clear();
    emit sessionChanged();
    emit passwordChangeRequiredChanged();
}

bool AuthManager::changePassword(const QString &currentPassword,
                                 const QString &newPassword)
{
    const int index = userIndexById(m_currentUserId);
    if (!m_authenticated || index < 0) {
        setLastError(QStringLiteral("当前没有登录用户"));
        return false;
    }
    if (!verifyPassword(m_users.at(index), currentPassword)) {
        setLastError(QStringLiteral("当前密码不正确"));
        writeAudit(QStringLiteral("password.change"), QStringLiteral("denied"),
                   QStringLiteral("users.manage"), QStringLiteral("current password rejected"),
                   &m_users.at(index));
        return false;
    }
    if (!validatePassword(newPassword))
        return false;
    if (verifyPassword(m_users.at(index), newPassword)) {
        setLastError(QStringLiteral("新密码不能与当前密码相同"));
        return false;
    }
    const QVector<UserRecord> snapshot = m_users;
    const QString snapshotCurrentUserId = m_currentUserId;
    if (!setPassword(m_users[index], newPassword))
        return false;
    m_users[index].mustChangePassword = false;
    m_users[index].updatedAt = timestampNow();
    if (!persistUsers(snapshot, snapshotCurrentUserId))
        return false;
    setLastError(QString());
    writeAudit(QStringLiteral("password.change"), QStringLiteral("allowed"),
               QStringLiteral("users.manage"), QString(), &m_users.at(index));
    emit usersChanged();
    emit passwordChangeRequiredChanged();
    touchSession();
    return true;
}

bool AuthManager::resetPassword(const QString &userId, const QString &newPassword)
{
    if (!checkPermission(QStringLiteral("users.manage"), QStringLiteral("重置用户密码")))
        return false;
    const int index = userIndexById(userId);
    if (index < 0) {
        setLastError(QStringLiteral("用户不存在"));
        return false;
    }
    if (!validatePassword(newPassword))
        return false;
    const QVector<UserRecord> snapshot = m_users;
    const QString snapshotCurrentUserId = m_currentUserId;
    if (!setPassword(m_users[index], newPassword))
        return false;
    m_users[index].mustChangePassword = true;
    m_users[index].updatedAt = timestampNow();
    if (!persistUsers(snapshot, snapshotCurrentUserId))
        return false;
    setLastError(QString());
    writeAudit(QStringLiteral("password.reset"), QStringLiteral("allowed"),
               QStringLiteral("users.manage"), QStringLiteral("target=%1").arg(userId));
    emit usersChanged();
    if (userId == m_currentUserId)
        emit passwordChangeRequiredChanged();
    return true;
}

bool AuthManager::createUser(const QString &username,
                             const QString &displayName,
                             int role,
                             const QString &password)
{
    if (!checkPermission(QStringLiteral("users.manage"), QStringLiteral("新增用户")))
        return false;
    const QString normalized = normalizedUsername(username);
    if (normalized.isEmpty()) {
        setLastError(QStringLiteral("用户名不能为空"));
        return false;
    }
    if (userIndexByUsername(normalized) >= 0) {
        setLastError(QStringLiteral("用户名已存在"));
        return false;
    }
    if (role != Operator && role != Engineer && role != Admin) {
        setLastError(QStringLiteral("请选择有效角色"));
        return false;
    }
    if (!validatePassword(password))
        return false;

    UserRecord user;
    user.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    user.username = normalized;
    user.displayName = displayName.trimmed().isEmpty() ? normalized : displayName.trimmed();
    user.role = static_cast<Role>(role);
    user.active = true;
    user.mustChangePassword = true;
    user.createdAt = timestampNow();
    user.updatedAt = user.createdAt;
    if (!setPassword(user, password))
        return false;

    const QVector<UserRecord> snapshot = m_users;
    const QString snapshotCurrentUserId = m_currentUserId;
    m_users.append(user);
    if (!persistUsers(snapshot, snapshotCurrentUserId))
        return false;
    setLastError(QString());
    writeAudit(QStringLiteral("user.create"), QStringLiteral("allowed"),
               QStringLiteral("users.manage"),
               QStringLiteral("target=%1 role=%2").arg(user.id, roleStorageName(user.role)));
    emit usersChanged();
    return true;
}

bool AuthManager::updateUser(const QString &userId,
                             const QString &displayName,
                             int role,
                             bool active)
{
    if (!checkPermission(QStringLiteral("users.manage"), QStringLiteral("修改用户")))
        return false;
    const int index = userIndexById(userId);
    if (index < 0) {
        setLastError(QStringLiteral("用户不存在"));
        return false;
    }
    if (role != Operator && role != Engineer && role != Admin) {
        setLastError(QStringLiteral("请选择有效角色"));
        return false;
    }

    UserRecord &user = m_users[index];
    const bool self = user.id == m_currentUserId;
    if (self && (!active || role != Admin)) {
        setLastError(QStringLiteral("不能停用自己或降低自己的管理员角色"));
        writeAudit(QStringLiteral("user.update"), QStringLiteral("denied"),
                   QStringLiteral("users.manage"),
                   QStringLiteral("self role change rejected"));
        return false;
    }

    if (user.role == Admin && (!active || role != Admin)) {
        int activeAdmins = 0;
        for (const UserRecord &item : std::as_const(m_users)) {
            if (item.active && item.role == Admin)
                ++activeAdmins;
        }
        if (activeAdmins <= 1) {
            setLastError(QStringLiteral("系统必须保留至少一个启用的管理员"));
            writeAudit(QStringLiteral("user.update"), QStringLiteral("denied"),
                       QStringLiteral("users.manage"),
                       QStringLiteral("last active administrator protection"));
            return false;
        }
    }

    const QVector<UserRecord> snapshot = m_users;
    const QString snapshotCurrentUserId = m_currentUserId;
    user.displayName = displayName.trimmed().isEmpty() ? user.username : displayName.trimmed();
    user.role = static_cast<Role>(role);
    user.active = active;
    user.updatedAt = timestampNow();
    if (!persistUsers(snapshot, snapshotCurrentUserId))
        return false;
    setLastError(QString());
    writeAudit(QStringLiteral("user.update"), QStringLiteral("allowed"),
               QStringLiteral("users.manage"),
               QStringLiteral("target=%1 role=%2 active=%3")
                   .arg(user.id, roleStorageName(user.role))
                   .arg(active ? QStringLiteral("true") : QStringLiteral("false")));
    emit usersChanged();
    return true;
}

bool AuthManager::can(const QString &capability) const
{
    if (!m_authenticated || capability.trimmed().isEmpty())
        return false;
    return capabilitiesForRole(currentRole()).contains(capability);
}

QStringList AuthManager::capabilities() const
{
    QStringList result = capabilitiesForRole(currentRole()).values();
    result.sort();
    return result;
}

QVariantList AuthManager::roles() const
{
    return {
        QVariantMap{{QStringLiteral("value"), Operator},
                    {QStringLiteral("name"), QStringLiteral("operator")},
                    {QStringLiteral("label"), QStringLiteral("操作员")}},
        QVariantMap{{QStringLiteral("value"), Engineer},
                    {QStringLiteral("name"), QStringLiteral("engineer")},
                    {QStringLiteral("label"), QStringLiteral("工程师")}},
        QVariantMap{{QStringLiteral("value"), Admin},
                    {QStringLiteral("name"), QStringLiteral("admin")},
                    {QStringLiteral("label"), QStringLiteral("管理员")}}
    };
}

QString AuthManager::roleName(int role) const
{
    return roleStorageName(static_cast<Role>(role));
}

QString AuthManager::roleLabel(int role) const
{
    switch (static_cast<Role>(role)) {
    case Admin:
        return QStringLiteral("管理员");
    case Engineer:
        return QStringLiteral("工程师");
    case Operator:
        return QStringLiteral("操作员");
    case Guest:
        break;
    }
    return QStringLiteral("访客");
}

QVariantList AuthManager::recentAudit(int limit) const
{
    if (!can(QStringLiteral("audit.read"))) {
        const_cast<AuthManager *>(this)->setLastError(
            QStringLiteral("当前用户无权查看安全审计"));
        return {};
    }
    limit = qBound(1, limit, 1000);
    QFile file(auditPathFor(m_storageDirectory));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};

    QVector<QVariantMap> records;
    while (!file.atEnd()) {
        const QJsonDocument document = QJsonDocument::fromJson(file.readLine().trimmed());
        if (document.isObject())
            records.append(document.object().toVariantMap());
    }
    std::reverse(records.begin(), records.end());
    if (records.size() > limit)
        records.resize(limit);

    QVariantList result;
    result.reserve(records.size());
    for (const QVariantMap &record : std::as_const(records))
        result.append(record);
    return result;
}

void AuthManager::touchSession()
{
    if (!m_authenticated || m_sessionBusy || m_idleTimeoutMinutes <= 0) {
        m_idleTimer->stop();
        return;
    }
    m_idleTimer->start(m_idleTimeoutMinutes * 60 * 1000);
}

void AuthManager::setSessionBusy(bool busy)
{
    if (m_sessionBusy == busy)
        return;
    m_sessionBusy = busy;
    touchSession();
}

bool AuthManager::permit(const QString &capability, const QString &action)
{
    return s_instance && s_instance->checkPermission(capability, action);
}

bool AuthManager::checkPermission(const QString &capability, const QString &action)
{
    if (can(capability))
        return true;

    const QString description = action.trimmed().isEmpty()
        ? QStringLiteral("权限校验失败") : action.trimmed();
    setLastError(QStringLiteral("当前用户无权执行：%1").arg(description));
    writeAudit(QStringLiteral("permission.denied"), QStringLiteral("denied"), capability,
               description);
    emit permissionDenied(capability, description);
    return false;
}

AuthManager::UserRecord AuthManager::currentUser() const
{
    const int index = userIndexById(m_currentUserId);
    if (!m_authenticated || index < 0)
        return {};
    return m_users.at(index);
}

int AuthManager::userIndexById(const QString &id) const
{
    if (id.isEmpty())
        return -1;
    for (qsizetype i = 0; i < m_users.size(); ++i) {
        if (m_users.at(i).id == id)
            return static_cast<int>(i);
    }
    return -1;
}

int AuthManager::userIndexByUsername(const QString &username) const
{
    const QString normalized = normalizedUsername(username);
    for (qsizetype i = 0; i < m_users.size(); ++i) {
        if (m_users.at(i).username == normalized)
            return static_cast<int>(i);
    }
    return -1;
}

bool AuthManager::loadUsers()
{
    QFile file(usersPathFor(m_storageDirectory));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setLastError(QStringLiteral("无法读取账号文件：%1").arg(file.errorString()));
        return false;
    }

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()
            || document.object().value(QStringLiteral("schemaVersion")).toInt() != kSchemaVersion) {
        setLastError(QStringLiteral("账号文件格式无效或版本不受支持"));
        return false;
    }

    QVector<UserRecord> loaded;
    const QJsonArray users = document.object().value(QStringLiteral("users")).toArray();
    for (const QJsonValue &value : users) {
        const QJsonObject object = value.toObject();
        UserRecord user;
        user.id = object.value(QStringLiteral("id")).toString();
        user.username = normalizedUsername(object.value(QStringLiteral("username")).toString());
        user.displayName = object.value(QStringLiteral("displayName")).toString();
        user.role = roleFromName(object.value(QStringLiteral("role")).toString());
        user.passwordHash = object.value(QStringLiteral("passwordHash")).toString();
        user.passwordSalt = object.value(QStringLiteral("passwordSalt")).toString();
        user.passwordIterations = object.value(QStringLiteral("passwordIterations")).toInt();
        user.active = object.value(QStringLiteral("active")).toBool(true);
        user.mustChangePassword = object.value(QStringLiteral("mustChangePassword")).toBool(false);
        user.createdAt = object.value(QStringLiteral("createdAt")).toString();
        user.updatedAt = object.value(QStringLiteral("updatedAt")).toString();
        user.lastLoginAt = object.value(QStringLiteral("lastLoginAt")).toString();
        if (user.id.isEmpty() || user.username.isEmpty() || user.role == Guest
                || user.passwordHash.isEmpty() || user.passwordSalt.isEmpty()
                || user.passwordIterations <= 0) {
            setLastError(QStringLiteral("账号文件包含无效用户记录"));
            return false;
        }
        loaded.append(user);
    }
    if (loaded.isEmpty()) {
        setLastError(QStringLiteral("账号文件不包含任何用户"));
        return false;
    }
    m_users = loaded;
    setLastError(QString());
    return true;
}

bool AuthManager::persistUsers(const QVector<UserRecord> &snapshot,
                               const QString &snapshotCurrentUserId)
{
    if (saveUsers())
        return true;
    m_users = snapshot;
    m_currentUserId = snapshotCurrentUserId;
    if (m_lastError.isEmpty())
        setLastError(QStringLiteral("保存账号数据失败"));
    emit usersChanged();
    return false;
}

bool AuthManager::saveUsers() const
{
    QJsonArray users;
    for (const UserRecord &user : m_users) {
        users.append(QJsonObject{
            {QStringLiteral("id"), user.id},
            {QStringLiteral("username"), user.username},
            {QStringLiteral("displayName"), user.displayName},
            {QStringLiteral("role"), roleStorageName(user.role)},
            {QStringLiteral("passwordHash"), user.passwordHash},
            {QStringLiteral("passwordSalt"), user.passwordSalt},
            {QStringLiteral("passwordIterations"), user.passwordIterations},
            {QStringLiteral("active"), user.active},
            {QStringLiteral("mustChangePassword"), user.mustChangePassword},
            {QStringLiteral("createdAt"), user.createdAt},
            {QStringLiteral("updatedAt"), user.updatedAt},
            {QStringLiteral("lastLoginAt"), user.lastLoginAt}
        });
    }

    QSaveFile file(usersPathFor(m_storageDirectory));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        const_cast<AuthManager *>(this)->setLastError(
            QStringLiteral("无法保存账号文件：%1").arg(file.errorString()));
        return false;
    }
    const QJsonObject root{
        {QStringLiteral("schemaVersion"), kSchemaVersion},
        {QStringLiteral("users"), users}
    };
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        const_cast<AuthManager *>(this)->setLastError(
            QStringLiteral("保存账号文件失败：%1").arg(file.errorString()));
        return false;
    }
    QFile::setPermissions(usersPathFor(m_storageDirectory),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

void AuthManager::seedBootstrapAdmin()
{
    UserRecord admin;
    admin.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    admin.username = QStringLiteral("admin");
    admin.displayName = QStringLiteral("系统管理员");
    admin.role = Admin;
    admin.active = true;
    admin.mustChangePassword = true;
    admin.createdAt = timestampNow();
    admin.updatedAt = admin.createdAt;

    // 允许部署时通过环境变量覆盖引导密码；默认密码仅用于首次登录，且强制修改
    QString bootstrapPassword = qEnvironmentVariable("MACHINEVISION_BOOTSTRAP_PASSWORD");
    const bool usingDefaultPassword = bootstrapPassword.trimmed().isEmpty();
    if (usingDefaultPassword)
        bootstrapPassword = QStringLiteral("admin");
    if (!setPassword(admin, bootstrapPassword)) {
        setLastError(QStringLiteral("创建引导管理员失败：无法生成密码哈希"));
        return;
    }
    if (usingDefaultPassword)
        qWarning() << "AuthManager: 已创建默认引导账号 admin/admin，"
                      "首次登录会强制修改密码；生产环境请设置 "
                      "MACHINEVISION_BOOTSTRAP_PASSWORD";
    m_users.append(admin);
}

bool AuthManager::validatePassword(const QString &password, QString *error) const
{
    if (password.size() < kMinimumPasswordLength) {
        const QString message = QStringLiteral("密码至少需要 %1 个字符")
                                    .arg(kMinimumPasswordLength);
        if (error)
            *error = message;
        const_cast<AuthManager *>(this)->setLastError(message);
        return false;
    }
    return true;
}

bool AuthManager::setPassword(UserRecord &user, const QString &password)
{
    QByteArray salt(16, Qt::Uninitialized);
    for (qsizetype i = 0; i < salt.size(); ++i)
        salt[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
    user.passwordSalt = QString::fromLatin1(salt.toBase64());
    user.passwordIterations = kPasswordIterations;
    const QByteArray hash = QPasswordDigestor::deriveKeyPbkdf2(
        QCryptographicHash::Sha256, password.toUtf8(), salt, user.passwordIterations, 32);
    if (hash.isEmpty()) {
        setLastError(QStringLiteral("密码哈希计算失败"));
        return false;
    }
    user.passwordHash = QString::fromLatin1(hash.toBase64());
    return true;
}

bool AuthManager::verifyPassword(const UserRecord &user, const QString &password) const
{
    const QByteArray salt = QByteArray::fromBase64(user.passwordSalt.toLatin1());
    const QByteArray expected = QByteArray::fromBase64(user.passwordHash.toLatin1());
    const QByteArray actual = QPasswordDigestor::deriveKeyPbkdf2(
        QCryptographicHash::Sha256, password.toUtf8(), salt, user.passwordIterations, 32);
    return constantTimeEquals(expected, actual);
}

void AuthManager::expireSession()
{
    if (!m_authenticated)
        return;
    writeAudit(QStringLiteral("session.timeout"), QStringLiteral("allowed"), QString(),
               QStringLiteral("idleMinutes=%1").arg(m_idleTimeoutMinutes));
    m_authenticated = false;
    m_sessionBusy = false;
    m_currentUserId.clear();
    emit sessionChanged();
    emit passwordChangeRequiredChanged();
    emit sessionExpired();
}

void AuthManager::setLastError(const QString &message)
{
    if (m_lastError == message)
        return;
    m_lastError = message;
    emit lastErrorChanged();
}

void AuthManager::writeAudit(const QString &action,
                             const QString &result,
                             const QString &capability,
                             const QString &details,
                             const UserRecord *actor)
{
    const UserRecord effectiveActor = actor ? *actor : currentUser();
    QJsonObject record{
        {QStringLiteral("timestamp"), timestampNow()},
        {QStringLiteral("userId"), effectiveActor.id},
        {QStringLiteral("username"), effectiveActor.username},
        {QStringLiteral("displayName"), effectiveActor.displayName},
        {QStringLiteral("role"), roleStorageName(effectiveActor.role)},
        {QStringLiteral("action"), action},
        {QStringLiteral("result"), result},
        {QStringLiteral("capability"), capability},
        {QStringLiteral("details"), details},
        {QStringLiteral("machine"), QDir::cleanPath(QCoreApplication::applicationFilePath())}
    };

    const QString path = auditPathFor(m_storageDirectory);
    const QFileInfo info(path);
    if (info.exists() && info.size() > kMaximumAuditBytes) {
        const QString rotated = path + QStringLiteral(".1");
        QFile::remove(rotated);
        QFile::rename(path, rotated);
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;
    file.write(QJsonDocument(record).toJson(QJsonDocument::Compact));
    file.write("\n");
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

QSet<QString> AuthManager::capabilitiesForRole(Role role)
{
    QSet<QString> capabilities;
    if (role == Guest)
        return capabilities;

    capabilities = {
        QStringLiteral("run.execute"),
        QStringLiteral("run.pause"),
        QStringLiteral("run.stop"),
        QStringLiteral("production.read"),
        QStringLiteral("recipe.select")
    };
    if (role == Operator)
        return capabilities;

    capabilities.unite({
        QStringLiteral("recipe.edit"),
        QStringLiteral("recipe.publish"),
        QStringLiteral("camera.configure"),
        QStringLiteral("motion.configure"),
        QStringLiteral("connection.configure"),
        QStringLiteral("io.configure"),
        QStringLiteral("algorithm.configure"),
        QStringLiteral("layout.configure"),
        QStringLiteral("script.edit"),
        QStringLiteral("stateMachine.edit"),
        QStringLiteral("stateMachine.publish"),
        QStringLiteral("variables.edit"),
        QStringLiteral("system.diagnose")
    });
    if (role == Engineer)
        return capabilities;

    capabilities.unite({
        QStringLiteral("database.configure"),
        QStringLiteral("users.manage"),
        QStringLiteral("audit.read")
    });
    return capabilities;
}

AuthManager::Role AuthManager::roleFromName(const QString &name)
{
    if (name == QStringLiteral("admin"))
        return Admin;
    if (name == QStringLiteral("engineer"))
        return Engineer;
    if (name == QStringLiteral("operator"))
        return Operator;
    return Guest;
}

QString AuthManager::normalizedUsername(const QString &username)
{
    return username.trimmed().toLower();
}
