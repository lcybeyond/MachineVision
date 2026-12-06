// ScriptHighlighter.h
// 脚本编辑器语法高亮：关键字/字符串/注释/数字/自定义脚本 API。
#ifndef SCRIPTHIGHLIGHTER_H
#define SCRIPTHIGHLIGHTER_H

#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

class QQuickTextDocument;
class QSyntaxHighlighter;
class QTextDocument;

class ScriptHighlighter : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject *textDocument READ textDocument WRITE setTextDocument NOTIFY textDocumentChanged)
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)

public:
    explicit ScriptHighlighter(QObject *parent = nullptr);
    ~ScriptHighlighter() override;

    QObject *textDocument() const { return m_textDocument; }
    void setTextDocument(QObject *textDocument);
    bool darkMode() const { return m_darkMode; }
    void setDarkMode(bool darkMode);

signals:
    void textDocumentChanged();
    void darkModeChanged();

private:
    void rebuildHighlighter();

    QObject *m_textDocument{nullptr};
    QPointer<QTextDocument> m_textDoc;
    QPointer<QSyntaxHighlighter> m_highlighter;
    bool m_darkMode{true};
};

#endif // SCRIPTHIGHLIGHTER_H
