#include "InspectionResultStore.h"

InspectionResultStore::InspectionResultStore(QObject *parent)
    : QObject(parent)
{
}

int InspectionResultStore::okCount() const
{
    int count = 0;
    for (const QVariant &item : m_items) {
        if (item.toMap().value(QStringLiteral("ok")).toBool())
            ++count;
    }
    return count;
}

int InspectionResultStore::ngCount() const
{
    return m_items.size() - okCount();
}

void InspectionResultStore::clear()
{
    if (m_items.isEmpty())
        return;
    m_items.clear();
    emit itemsChanged();
}

void InspectionResultStore::addItem(const QString &name, const QVariant &value,
                                    const QString &unit, bool ok)
{
    if (name.trimmed().isEmpty())
        return;
    m_items.append(QVariantMap{
        {QStringLiteral("name"), name},
        {QStringLiteral("value"), value},
        {QStringLiteral("unit"), unit},
        {QStringLiteral("ok"), ok}
    });
    // 单次物料检测项通常不会很多，限制上限避免异常脚本无限追加
    while (m_items.size() > 200)
        m_items.removeFirst();
    emit itemsChanged();
}
