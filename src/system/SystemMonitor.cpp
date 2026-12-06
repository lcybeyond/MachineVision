// SystemMonitor.cpp —— 按平台读取内存占用百分比，每秒刷新一次。

#include "SystemMonitor.h"

#include <QDebug>
#include <QFile>
#include <algorithm>

#if defined(Q_OS_MACOS)
#include <mach/mach.h>
#include <mach/mach_host.h>
#elif defined(Q_OS_LINUX)
#include <QRegularExpression>
#endif

SystemMonitor::SystemMonitor(QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    connect(m_timer, &QTimer::timeout, this, &SystemMonitor::updateMetrics);
    m_timer->start(1000);
    updateMetrics();
}

int SystemMonitor::readMemoryUsagePercent()
{
#if defined(Q_OS_MACOS)
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    vm_statistics64_data_t vmStats{};
    const mach_port_t hostPort = mach_host_self();
    if (host_statistics64(hostPort, HOST_VM_INFO64,
                          reinterpret_cast<host_info64_t>(&vmStats), &count) != KERN_SUCCESS) {
        qWarning() << "SystemMonitor: host_statistics64 failed";
        return -1;
    }
    const int64_t usedPages = vmStats.active_count + vmStats.wire_count
            + vmStats.speculative_count;
    const int64_t totalPages = usedPages + vmStats.free_count + vmStats.inactive_count;
    if (totalPages <= 0)
        return -1;
    return std::clamp(int((usedPages * 100) / totalPages), 0, 100);
#elif defined(Q_OS_LINUX)
    QFile meminfo(QStringLiteral("/proc/meminfo"));
    if (!meminfo.open(QIODevice::ReadOnly | QIODevice::Text))
        return -1;
    const QString text = QString::fromLatin1(meminfo.readAll());
    const QRegularExpression totalRe(QStringLiteral("MemTotal:\\s*(\\d+)"));
    const QRegularExpression availableRe(QStringLiteral("MemAvailable:\\s*(\\d+)"));
    const auto totalMatch = totalRe.match(text);
    const auto availableMatch = availableRe.match(text);
    if (!totalMatch.hasMatch() || !availableMatch.hasMatch())
        return -1;
    const qint64 total = totalMatch.captured(1).toLongLong();
    const qint64 available = availableMatch.captured(1).toLongLong();
    if (total <= 0)
        return -1;
    return std::clamp(int(((total - available) * 100) / total), 0, 100);
#else
    return -1;
#endif
}

void SystemMonitor::updateMetrics()
{
    const int usage = readMemoryUsagePercent();
    if (usage < 0 || usage == m_memoryUsagePercent)
        return;
    m_memoryUsagePercent = usage;
    emit memoryUsageChanged();
}
