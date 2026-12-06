// SystemMonitor.h
// 系统资源监控：定时采集内存占用百分比，通过属性变更通知 QML 界面。

#ifndef SYSTEMMONITOR_H
#define SYSTEMMONITOR_H

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class SystemMonitor : public QObject
{
    Q_OBJECT
    // 当前内存占用百分比（0-100），每秒刷新
    Q_PROPERTY(int memoryUsagePercent READ memoryUsagePercent NOTIFY memoryUsageChanged)
    QML_ELEMENT

public:
    explicit SystemMonitor(QObject *parent = nullptr);
    ~SystemMonitor() override = default;

    int memoryUsagePercent() const { return m_memoryUsagePercent; }

signals:
    void memoryUsageChanged();

private slots:
    void updateMetrics();

private:
    // 读取内存占用百分比；不支持的平台返回 -1
    static int readMemoryUsagePercent();

    int m_memoryUsagePercent{0};
    QTimer *m_timer{nullptr};
};

#endif // SYSTEMMONITOR_H
