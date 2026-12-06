// ScriptReference.h
// 脚本可调用函数目录：供语法高亮和“函数提示”弹窗共用。
#ifndef SCRIPTREFERENCE_H
#define SCRIPTREFERENCE_H

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class ScriptReference : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit ScriptReference(QObject *parent = nullptr);

    // 所有脚本全局函数名（语法高亮用）
    static QStringList apiNames();
    // 函数目录：[{name, signature, category, description}]
    Q_INVOKABLE QVariantList functions() const;
};

#endif // SCRIPTREFERENCE_H
