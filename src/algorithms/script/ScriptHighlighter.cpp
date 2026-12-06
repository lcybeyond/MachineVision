#include "ScriptHighlighter.h"

#include "ScriptReference.h"

#include <QColor>
#include <QFont>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QVector>
#include <utility>

namespace {
struct Rule {
    QRegularExpression pattern;
    QTextCharFormat format;
};

class ScriptHighlighterImpl final : public QSyntaxHighlighter
{
public:
    ScriptHighlighterImpl(QTextDocument *document, bool darkMode)
        : QSyntaxHighlighter(document)
    {
        buildRules(darkMode);
    }

    void setDarkMode(bool darkMode)
    {
        buildRules(darkMode);
        rehighlight();
    }

protected:
    void highlightBlock(const QString &text) override
    {
        QVector<bool> masked(text.size(), false);

        // 跨行块注释
        if (previousBlockState() == 1) {
            const int end = text.indexOf(QStringLiteral("*/"));
            const int length = end < 0 ? text.size() : end + 2;
            apply(masked, 0, length, m_commentFormat);
            if (end >= 0)
                setCurrentBlockState(0);
            else
                setCurrentBlockState(1);
        }
        if (previousBlockState() != 1) {
            QRegularExpressionMatchIterator starts =
                    m_blockCommentStart.globalMatch(text);
            while (starts.hasNext()) {
                const QRegularExpressionMatch start = starts.next();
                const int begin = start.capturedStart();
                const int end = text.indexOf(QStringLiteral("*/"), begin + 2);
                const int length = end < 0 ? text.size() - begin : end + 2 - begin;
                apply(masked, begin, length, m_commentFormat);
                if (end < 0) {
                    setCurrentBlockState(1);
                    break;
                }
            }
        }

        // 单行注释
        const QRegularExpressionMatch lineComment =
                m_lineComment.match(text);
        if (lineComment.hasMatch())
            apply(masked, lineComment.capturedStart(),
                  text.size() - lineComment.capturedStart(), m_commentFormat);

        // 字符串
        QRegularExpressionMatchIterator strings = m_string.globalMatch(text);
        while (strings.hasNext()) {
            const QRegularExpressionMatch match = strings.next();
            apply(masked, match.capturedStart(), match.capturedLength(), m_stringFormat);
        }

        // 关键字、数字、自定义 API
        for (const Rule &rule : std::as_const(m_rules)) {
            QRegularExpressionMatchIterator matches = rule.pattern.globalMatch(text);
            while (matches.hasNext()) {
                const QRegularExpressionMatch match = matches.next();
                if (isMasked(masked, match.capturedStart()))
                    continue;
                apply(masked, match.capturedStart(), match.capturedLength(), rule.format);
            }
        }
    }

private:
    void apply(QVector<bool> &masked, int start, int length,
               const QTextCharFormat &format)
    {
        if (start < 0 || length <= 0)
            return;
        const int end = qMin(start + length, masked.size());
        setFormat(start, end - start, format);
        for (int i = start; i < end; ++i)
            masked[i] = true;
    }

    static bool isMasked(const QVector<bool> &masked, int index)
    {
        return index >= 0 && index < masked.size() && masked.at(index);
    }

    void buildRules(bool darkMode)
    {
        m_commentFormat = QTextCharFormat();
        m_commentFormat.setForeground(QColor(darkMode ? QStringLiteral("#6A9955")
                                                       : QStringLiteral("#008000")));
        m_stringFormat = QTextCharFormat();
        m_stringFormat.setForeground(QColor(darkMode ? QStringLiteral("#CE9178")
                                                      : QStringLiteral("#A31515")));

        const QColor keywordColor(darkMode ? QStringLiteral("#569CD6")
                                           : QStringLiteral("#0000FF"));
        const QColor numberColor(darkMode ? QStringLiteral("#B5CEA8")
                                          : QStringLiteral("#098658"));
        const QColor apiColor(darkMode ? QStringLiteral("#4FC1FF")
                                       : QStringLiteral("#0078D4"));

        m_rules.clear();
        QTextCharFormat keywordFormat;
        keywordFormat.setForeground(keywordColor);
        keywordFormat.setFontWeight(QFont::DemiBold);
        m_rules.append({QRegularExpression(
                            QStringLiteral("\\b(?:var|let|const|function|return|if|else|for|while|do|break|continue|switch|case|default|try|catch|finally|throw|new|typeof|instanceof|in|of|this|true|false|null|undefined)\\b")),
                        keywordFormat});

        QTextCharFormat numberFormat;
        numberFormat.setForeground(numberColor);
        m_rules.append({QRegularExpression(
                            QStringLiteral("\\b(?:0[xX][0-9a-fA-F]+|\\d+(?:\\.\\d+)?)\\b")),
                        numberFormat});

        QTextCharFormat apiFormat;
        apiFormat.setForeground(apiColor);
        apiFormat.setFontWeight(QFont::DemiBold);
        QStringList names = ScriptReference::apiNames();
        names.sort();
        QStringList escaped;
        for (const QString &name : std::as_const(names))
            escaped.append(QRegularExpression::escape(name));
        m_rules.append({QRegularExpression(
                            QStringLiteral("\\b(?:%1)\\b").arg(escaped.join(QLatin1Char('|')))),
                        apiFormat});
    }

    Rule m_lineCommentRule;
    QRegularExpression m_lineComment{QStringLiteral("//[^\\n]*")};
    QRegularExpression m_blockCommentStart{QStringLiteral("/\\*")};
    QRegularExpression m_string{QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"|'(?:\\\\.|[^'\\\\])*'|`(?:\\\\.|[^`\\\\])*`")};
    QTextCharFormat m_commentFormat;
    QTextCharFormat m_stringFormat;
    QList<Rule> m_rules;
};
}

ScriptHighlighter::ScriptHighlighter(QObject *parent)
    : QObject(parent)
{
}

ScriptHighlighter::~ScriptHighlighter()
{
    // 高亮器挂在 QTextDocument 下；文档先销毁时由 QPointer 自动置空，
    // 不能在这里无条件 delete，否则编辑器销毁顺序变化会访问已释放文档。
    if (m_textDoc && m_highlighter) {
        m_highlighter->setDocument(nullptr);
        delete m_highlighter;
    }
}

void ScriptHighlighter::rebuildHighlighter()
{
    if (m_textDoc && m_highlighter) {
        m_highlighter->setDocument(nullptr);
        delete m_highlighter;
    }
    m_highlighter = nullptr;
    if (!m_textDoc)
        return;
    auto *impl = new ScriptHighlighterImpl(m_textDoc, m_darkMode);
    impl->setParent(m_textDoc);
    m_highlighter = impl;
}

void ScriptHighlighter::setTextDocument(QObject *textDocument)
{
    if (m_textDocument == textDocument)
        return;
    m_textDocument = textDocument;
    if (auto *quickDocument = qobject_cast<QQuickTextDocument *>(textDocument))
        m_textDoc = quickDocument->textDocument();
    else
        m_textDoc = nullptr;
    rebuildHighlighter();
    emit textDocumentChanged();
}

void ScriptHighlighter::setDarkMode(bool darkMode)
{
    if (m_darkMode == darkMode)
        return;
    m_darkMode = darkMode;
    rebuildHighlighter();
    emit darkModeChanged();
}
