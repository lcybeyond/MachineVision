#ifndef APPLICATIONRECIPEMANAGER_H
#define APPLICATIONRECIPEMANAGER_H

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class ApplicationRecipeManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariantList recipes READ recipes NOTIFY recipesChanged)
    Q_PROPERTY(QString storageDirectory READ storageDirectory
               NOTIFY storageDirectoryChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit ApplicationRecipeManager(QObject *parent = nullptr);

    QVariantList recipes() const { return m_recipes; }
    QString storageDirectory() const;
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString saveRecipe(const QString &id,
                                   const QString &name,
                                   const QString &productCode,
                                   const QString &description,
                                   const QVariantMap &configuration);
    Q_INVOKABLE QVariantMap loadRecipe(const QString &id);
    Q_INVOKABLE QVariantMap loadRecipeForRun(const QString &id);
    Q_INVOKABLE bool canApplyRecipe(const QString &id) const;
    Q_INVOKABLE bool publishRecipe(const QString &id);
    Q_INVOKABLE bool deleteRecipe(const QString &id);
    Q_INVOKABLE QString duplicateRecipe(const QString &id,
                                        const QString &newName);
    // 导出配方到指定文件，供备份或迁移到其它设备
    Q_INVOKABLE bool exportRecipe(const QString &id, const QString &path);
    // 从文件导入配方，导入后一律为草稿；返回新配方 id，失败返回空
    Q_INVOKABLE QString importRecipe(const QString &path);
    // 比较两份整机配置，返回每个顶层分区的差异：
    // [{key, status: same|changed|added|removed, detail}]
    Q_INVOKABLE QVariantList compareConfiguration(const QVariantMap &current,
                                                  const QVariantMap &recipe) const;

signals:
    void recipesChanged();
    void storageDirectoryChanged();
    void lastErrorChanged();

private:
    QString filePathForId(const QString &id) const;
    void setLastError(const QString &message);

    QVariantList m_recipes;
    QString m_storageDirectory;
    QString m_lastError;
};

#endif // APPLICATIONRECIPEMANAGER_H
