# 单轴取图检测（IO 启动 + Modbus 回传）

一个轴把物料送到拍照位 → 相机采图 → 脚本计算灰度均值并判定 OK/NG →
通过 Modbus TCP 回传结果 → 轴回原点 → 等待下一次启动按钮。

示例文件：

- `machine.json`：状态机文档（IO 绑定 + 5 个状态 + `raiseEvent` 串联）
- `script.js`：各状态的进入动作源码，便于阅读/单独调试

## 状态机流程

```
wait（等待启动）
  --start（IO 启动按钮）--> move（移动到拍照位）
  --moved--> inspect（采图 + 灰度均值 + 判定）
  --inspected--> report（写 Modbus：400=判定，401=灰度均值）
  --reported--> home（回原点）
  --homed--> wait（等待下一次启动）
```

- 启动按钮：`modbus1` 保持寄存器 **地址 0，bit0**（IO 语义 `start`，高有效）
- 状态机事件：IO 绑定里的 **「状态机事件」** 字段 = `start`；这个事件名完全可配置，
  改成 `buttonPressed` 等任意名字后，只要迁移线上的事件名一致即可触发，
  代码里没有写死任何事件名
- 触发后复位：IO 绑定勾选 **「触发后复位」**（`autoReset`），软件读到启动位为 1 后
  会自动把该位写回 0，操作员不需要手工松开；同时立即重新武装输入，可直接按下一轮
- 结果回传：`writeRegs("modbus1", 400, [ok ? 1 : 0, round(grayMean)])`
  - `400` = 判定（1 OK / 0 NG）
  - `401` = 灰度均值（取整）
- 阈值：脚本里 `grayMean > 20` 判 OK，可按需修改

## 开箱即用（默认配置）

应用默认就是这套示例：

- 运动：单轴 `X`（模拟）+ 点位 `photo`（X=100）/ `home`（X=0）
- 相机：模拟相机 `camera1`（640×480），启动后自动连接
- PLC：默认连接 `modbus1` = `127.0.0.1:15020`（设备模拟器默认端口）
- 状态机：`StateMachines/main.json` 缺失时自动写入本示例

### 用设备模拟器当 PLC（无硬件）

1. 启动设备模拟器：
   ```bash
   cmake --build build --target appDeviceSimulator -j4
   ./build/appDeviceSimulator.app/Contents/MacOS/appDeviceSimulator
   ```
   勾选「OpenPLC 兼容模式」不是必须的；普通从站模式即可。启动从站（默认 15020）。
2. 应用里启动 → 登录 → 连接页选中 `modbus1` →「建立连接」
3. 打开状态机页（会自动载入示例），点「运行流程」进入等待启动
4. **模拟按下启动按钮**：在设备模拟器寄存器表把 **寄存器 0 写成 1**
5. 观察流程：轴到 100 → 采图 → 底部状态栏「灰度均值: xx.xx · OK/NG」→
   模拟器寄存器 **400 = 1/0、401 = 灰度均值** → 回原点 → 回到「等待启动」
6. 把寄存器 0 改回 0，再改 1，即可触发下一轮
7. 结果图显示在运行页图像窗口 1，判定为 OK/NG 绿色/红色

> 也可以用状态机页的「发送事件」手动输入 `start` 触发，不需要 IO 连接。

## 自动化验证

```bash
cmake --build build --target machinevisionTests -j4

# 加载示例文档：模拟相机/模拟轴 + 本机 Modbus 从站，验证完整流程与 400/401 回传
./build/machinevisionTests SimpleInspectExample

# 真实 UI：登录 → 运行默认示例 → 校验结果图/灰度均值/等待下一次启动
./build/machinevisionTests LoginFlow

# IO 启动链路：Modbus 寄存器 0 bit0 上升沿触发，重复两次
./build/machinevisionTests IoStartExample

# 运行中停止、重启、多轮执行、运行中退出
./build/machinevisionTests SimpleInspectStop
```

界面截图见 [`docs/images/run-example.png`](../../docs/images/run-example.png)。

## 接真实设备

- 轴：运动页把 `X` 轴取消「模拟轴」，填 PLC/驱动器的 IP、端口与寄存器
- 相机：换成厂商插件相机
- PLC：把 `modbus1` 改成现场 PLC 地址；启动按钮接线到寄存器 0 bit0
  （或改 `machine.json` 的 `ioSignals` 地址）
- 结果寄存器 400/401 按现场约定在脚本里改地址
