#include "ScriptReference.h"

namespace {
struct Entry {
    const char *name;
    const char *signature;
    const char *category;
    const char *description;
};

const Entry kEntries[] = {
    {"setResult", "setResult(key, value)", "结果与判定",
     "保存一个键值结果，供后续脚本读取。"},
    {"getResult", "getResult(key)", "结果与判定",
     "读取之前 setResult 保存的值。"},
    {"clearResults", "clearResults()", "结果与判定",
     "清除当前脚本引擎的全部结果。"},
    {"setVerdict", "setVerdict(\"ok\"|\"ng\")", "结果与判定",
     "设置当前检测判定，运行页会同步显示。"},
    {"setStatus", "setStatus(message)", "结果与判定",
     "把一条状态消息显示到底部状态栏。"},
    {"addInspectionItem", "addInspectionItem(name, value, unit, ok)", "结果与判定",
     "向运行数据表格追加一个检测项。"},
    {"clearInspectionItems", "clearInspectionItems()", "结果与判定",
     "清空当前物料的检测项结果。"},
    {"recordProduction", "recordProduction(record)", "结果与判定",
     "写入一条 PostgreSQL 生产检测记录。"},

    {"capture", "capture(cameraName)", "相机与算法",
     "触发相机拍照，返回图像数据。"},
    {"showResult", "showResult(pixelData)", "相机与算法",
     "把处理后的像素数据显示到界面。"},
    {"callProcess", "callProcess(algoName, input)", "相机与算法",
     "调用已注册算法，返回处理结果。"},
    {"algorithmNames", "algorithmNames()", "相机与算法",
     "返回所有已注册算法的名称列表。"},
    {"algorithmTypes", "algorithmTypes()", "相机与算法",
     "返回所有已注册算法的类型列表。"},

    {"readRegs", "readRegs(connName, addr, count)", "通信",
     "从连接读取连续多个寄存器。"},
    {"writeReg", "writeReg(connName, addr, value)", "通信",
     "向连接写入单个寄存器。"},
    {"writeRegs", "writeRegs(connName, addr, values)", "通信",
     "向连接批量写入多个寄存器。"},
    {"readNode", "readNode(connName, nodeId)", "通信",
     "读取 OPC UA 节点值。"},
    {"writeNode", "writeNode(connName, nodeId, value)", "通信",
     "写入 OPC UA 节点值。"},
    {"plcReadTag", "plcReadTag(connName, tagName, dataType)", "通信",
     "读取 EtherNet/IP PLC 标签。"},
    {"plcWriteTag", "plcWriteTag(connName, tagName, value)", "通信",
     "写入 EtherNet/IP PLC 标签。"},
    {"mqttPublish", "mqttPublish(connName, topic, payload)", "通信",
     "通过 MQTT 连接发布消息。"},
    {"sendText", "sendText(connName, text)", "通信",
     "向 TCP/UDP/WebSocket/串口发送文本。"},
    {"receiveText", "receiveText(connName)", "通信",
     "读取并清空连接接收缓存。"},
    {"isConnected", "isConnected(connName)", "通信",
     "查询连接是否已建立。"},
    {"connStatus", "connStatus(connName)", "通信",
     "读取连接状态文本。"},
    {"connectionNames", "connectionNames()", "通信",
     "返回全部连接名称。"},

    {"moveToPoint", "moveToPoint(pointId)", "运动控制",
     "移动到点位库中的指定点位。"},
    {"moveAxes", "moveAxes({axisId: position})", "运动控制",
     "按轴目标位置移动多个轴。"},
    {"homeAxis", "homeAxis(axisId)", "运动控制",
     "单轴回零。"},
    {"homeAll", "homeAll()", "运动控制",
     "全部轴回零。"},
    {"stopMotion", "stopMotion()", "运动控制",
     "停止所有轴运动。"},
    {"motionPositions", "motionPositions()", "运动控制",
     "读取全部轴当前位置。"},

    {"raiseEvent", "raiseEvent(event)", "流程与工具",
     "向状态机投递一个事件。"},
    {"delay", "delay(ms)", "流程与工具",
     "阻塞当前脚本指定毫秒数。"},
    {"now", "now()", "流程与工具",
     "返回当前时间戳（毫秒）。"},
    {"log", "log(message)", "流程与工具",
     "写入一条脚本日志。"}
};
}

ScriptReference::ScriptReference(QObject *parent)
    : QObject(parent)
{
}

QStringList ScriptReference::apiNames()
{
    QStringList names;
    for (const Entry &entry : kEntries)
        names.append(QString::fromLatin1(entry.name));
    return names;
}

QVariantList ScriptReference::functions() const
{
    QVariantList result;
    for (const Entry &entry : kEntries) {
        result.append(QVariantMap{
            {QStringLiteral("name"), QString::fromLatin1(entry.name)},
            {QStringLiteral("signature"), QString::fromLatin1(entry.signature)},
            {QStringLiteral("category"), QString::fromUtf8(entry.category)},
            {QStringLiteral("description"), QString::fromUtf8(entry.description)}
        });
    }
    return result;
}
