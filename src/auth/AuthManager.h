#ifndef AUTHMANAGER_H
#define AUTHMANAGER_H

#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <QVector>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;
class QTimer;

class AuthManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool authenticated READ authenticated NOTIFY sessionChanged)
    Q_PROPERTY(QString currentUserId READ currentUserId NOTIFY sessionChanged)
    Q_PROPERTY(QString currentUsername READ currentUsername NOTIFY sessionChanged)
    Q_PROPERTY(QString currentDisplayName READ currentDisplayName NOTIFY sessionChanged)
    Q_PROPERTY(Role currentRole READ currentRole NOTIFY sessionChanged)
    Q_PROPERTY(QString currentRoleName READ currentRoleName NOTIFY sessionChanged)
    Q_PROPERTY(bool passwordChangeRequired READ passwordChangeRequired
               NOTIFY passwordChangeRequiredChanged)
    Q_PROPERTY(QVariantList users READ users NOTIFY usersChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString storageDirectory READ storageDirectory CONSTANT)
    Q_PROPERTY(int idleTimeoutMinutes READ idleTimeoutMinutes WRITE setIdleTimeoutMinutes
               NOTIFY idleTimeoutMinutesChanged)

public:
    enum Role : int {
        Guest = 0,
        Operator = 1,
        Engineer = 2,
        Admin = 3
    };
    Q_ENUM(Role)

    explicit AuthManager(QObject *parent = nullptr);
    ~AuthManager() override;

    static AuthManager *instance();
    static AuthManager *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    bool authenticated() const { return m_authenticated; }
    QString currentUserId() const { return m_currentUserId; }
    QString currentUsername() const { return currentUser().username; }
    QString currentDisplayName() const { return currentUser().displayName; }
    Role currentRole() const { return currentUser().role; }
    QString currentRoleName() const;
    bool passwordChangeRequired() const { return currentUser().mustChangePassword; }
    QVariantList users() const;
    QString lastError() const { return m_lastError; }
    QString storageDirectory() const { return m_storageDirectory; }
    int idleTimeoutMinutes() const { return m_idleTimeoutMinutes; }

    void setIdleTimeoutMinutes(int minutes);

    Q_INVOKABLE bool login(const QString &username, const QString &password);
    Q_INVOKABLE void logout();
    Q_INVOKABLE bool changePassword(const QString &currentPassword,
                                    const QString &newPassword);
    Q_INVOKABLE bool resetPassword(const QString &userId, const QString &newPassword);
    Q_INVOKABLE bool createUser(const QString &username,
                                const QString &displayName,
                                int role,
                                const QString &password);
    Q_INVOKABLE bool updateUser(const QString &userId,
                                const QString &displayName,
                                int role,
                                bool active);
    Q_INVOKABLE bool can(const QString &capability) const;
    Q_INVOKABLE QStringList capabilities() const;
    Q_INVOKABLE QVariantList roles() const;
    Q_INVOKABLE QString roleName(int role) const;
    Q_INVOKABLE QString roleLabel(int role) const;
    Q_INVOKABLE QVariantList recentAudit(int limit = 100) const;
    Q_INVOKABLE void touchSession();
    Q_INVOKABLE void setSessionBusy(bool busy);

    // Business code must use this entry point, not the QML-visible can() helper.
    static bool permit(const QString &capability, const QString &action = {});
    bool checkPermission(const QString &capability, const QString &action);

signals:
    void sessionChanged();
    void passwordChangeRequiredChanged();
    void usersChanged();
    void lastErrorChanged();
    void idleTimeoutMinutesChanged();
    void sessionExpired();
    void permissionDenied(const QString &capability, const QString &action);

private:
    struct UserRecord {
        QString id;
        QString username;
        QString displayName;
        Role role{Guest};
        QString passwordHash;
        QString passwordSalt;
        int passwordIterations{0};
        bool active{true};
        bool mustChangePassword{false};
        QString createdAt;
        QString updatedAt;
        QString lastLoginAt;
    };

    UserRecord currentUser() const;
    int userIndexById(const QString &id) const;
    int userIndexByUsername(const QString &username) const;
    bool loadUsers();
    bool saveUsers() const;
    // 保存失败时回滚内存中的用户表与当前用户，保证内存与磁盘一致
    bool persistUsers(const QVector<UserRecord> &snapshot,
                      const QString &snapshotCurrentUserId);
    void seedBootstrapAdmin();
    bool validatePassword(const QString &password, QString *error = nullptr) const;
    bool setPassword(UserRecord &user, const QString &password);
    bool verifyPassword(const UserRecord &user, const QString &password) const;
    void expireSession();
    void setLastError(const QString &message);
    void writeAudit(const QString &action,
                    const QString &result,
                    const QString &capability = {},
                    const QString &details = {},
                    const UserRecord *actor = nullptr);
    static QSet<QString> capabilitiesForRole(Role role);
    static Role roleFromName(const QString &name);
    static QString normalizedUsername(const QString &username);

    static AuthManager *s_instance;

    QVector<UserRecord> m_users;
    QString m_currentUserId;
    QString m_storageDirectory;
    QString m_lastError;
    bool m_authenticated{false};
    int m_idleTimeoutMinutes{30};
    bool m_sessionBusy{false};
    QTimer *m_idleTimer{nullptr};
};

#endif // AUTHMANAGER_H
