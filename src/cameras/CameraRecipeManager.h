#ifndef CAMERARECIPEMANAGER_H
#define CAMERARECIPEMANAGER_H

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class CameraRecipeManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariantList recipes READ recipes NOTIFY recipesChanged)
    Q_PROPERTY(QString storageDirectory READ storageDirectory
               NOTIFY storageDirectoryChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit CameraRecipeManager(QObject *parent = nullptr);

    QVariantList recipes() const { return m_recipes; }
    QString storageDirectory() const;
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString saveRecipe(const QString &id,
                                   const QString &name,
                                   const QVariantMap &payload);
    Q_INVOKABLE QVariantMap loadRecipe(const QString &id);
    Q_INVOKABLE bool deleteRecipe(const QString &id);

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

#endif // CAMERARECIPEMANAGER_H
