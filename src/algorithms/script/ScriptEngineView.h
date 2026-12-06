// ScriptEngineView.h
// 主线程只读镜像：窗口脚本引擎可能被移到工作线程执行，QML 不能直接绑定
// 工作线程对象的属性。这里把结果图/判定/错误镜像到主线程 QObject 上，
// 同时提供 evaluate/stop 入口（转发到引擎所在线程）。
#ifndef SCRIPTENGINEVIEW_H
#define SCRIPTENGINEVIEW_H

#include <QObject>
#include <QPointer>
#include <QString>

class AlgorithmScriptEngine;

class ScriptEngineView : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString resultImageUrl READ resultImageUrl NOTIFY resultImageUrlChanged)
    Q_PROPERTY(QString verdict READ verdict NOTIFY verdictChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit ScriptEngineView(QObject *parent = nullptr);

    void attachEngine(AlgorithmScriptEngine *engine);
    AlgorithmScriptEngine *engine() const { return m_engine; }

    QString resultImageUrl() const { return m_resultImageUrl; }
    QString verdict() const { return m_verdict; }
    QString lastError() const { return m_lastError; }

    // 在引擎线程执行脚本（异步，不阻塞 UI）
    Q_INVOKABLE void evaluate(const QString &code);
    // 中断引擎线程当前脚本
    Q_INVOKABLE void stop();

signals:
    void resultImageUrlChanged();
    void verdictChanged();
    void lastErrorChanged();

private:
    void updateResult(const QString &imageUrl, const QString &verdict);

    QPointer<AlgorithmScriptEngine> m_engine;
    QString m_resultImageUrl;
    QString m_verdict;
    QString m_lastError;
};

#endif // SCRIPTENGINEVIEW_H
