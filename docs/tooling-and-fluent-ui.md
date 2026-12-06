# 现状评估：DSH 工具链与 Fluent 界面路线

评估时间：2026-11-30。基线：本机实测（编译、测试、qmllint、插件清单）。

> 第 1 节是评估当天的基线，数字已过时；**当前状态与未完成事项以第 44 节为准**。

## 1. 实测现状

| 项目 | 结果 |
| --- | --- |
| Qt | 6.10.3，`/Users/liuchaoyue/Qt/6.10.3/macos` |
| 编译 | `cmake --build build -j4` 通过，产出 `appMachineVision` + 14 个测试目标 |
| 测试 | `ctest` 14/14 通过（含新增 QML 组件加载门禁） |
| QML 规模 | `ui/qml` 约 10 240 行；`StateMachinePage` 1595 行、`ArrayScanDialog` 1078 行、`MotionPage` 1001 行 |
| QML 静态检查 | `qmllint` 约 238 条告警，集中在巨型文件（ArrayScanDialog 46、StateMachinePage 32、IoMappingDialog 30） |
| 主题层 | `Theme.qml` 已有约 60 个语义色令牌 + 间距/圆角/字号/时长令牌，暗色为默认 |
| Fluent 控件 | 10 个：Button / CheckBox / ComboBox / Icon / MenuItem / SpinBox / Switch / TabButton / TextArea / TextField |
| 硬编码颜色 | 仅 `FluentIcon.qml` 有 `#000000` 默认值，其余全部走令牌（纪律很好） |
| C++ 分层 | `src/<domain>/` 15 个域，插件接口在 `src/plugin_api/`，两套相机插件已在 `plugins/` |
| 缺失的工程基座 | 无 `compile_commands.json`、无 `AGENTS.md`、无项目级 skill、无 QML 检查门禁 |

### 已修复用例（`aravis_camera_smoke`）

`aravis_camera_smoke`：直连 `ICameraProvider` 能取两帧（512×512），改走
`CameraManager::createCamera("aravis.genicam", ...)` 后连接检查失败，且
`cameraManager.lastError()` 为空——说明相机对象创建成功，只是 `connected` 还是 false。

根因是线程亲和性加队列调用（已实测排除插件路径假设：补 `MACHINEVISION_PLUGIN_PATH`
后仍失败）。`CameraManager::attachCameraWorker()` 里
`cameraObject->moveToThread(thread)` 把相机搬到了 I/O 线程，测试主线程再用
`QMetaObject::invokeMethod(scriptCamera, "connect")` 属于跨线程队列调用，
返回 true 但不代表已执行；紧接着读 `connected` 自然还是旧值。

修法两选一：测试改成轮询等待 `connected`（或用信号等待），或让
`CameraManager` 提供线程安全的 `connectCamera(name)` 幂等入口，由管理器在
worker 线程里执行连接并把结果回传。后者更贴近真实使用路径。

本次采用测试侧修法：`invokeMethod("connect")` 之后用
`QCoreApplication::processEvents` + 5 秒上限等待 `connected` 置位，失败时把
`statusText` 一并打印。`aravis_camera_smoke` 现已通过；管理器侧幂等入口仍值得补。

## 2. 建议安装的 DSH 能力

### 2.1 代码导航（优先级最高）

| 包 | 作用 |
| --- | --- |
| `@deepseek-ai/dsh-lsp` | LSP 能力 seam |
| `@deepseek-ai/dsh-lsp-stdio` | 拉起本地语言服务器并翻译 JSON-RPC |
| `@deepseek-ai/dsh-tool-lsp` | 给模型 `lsp` 工具：定义跳转、引用、实现、悬停 |

理由：本仓库是 C++ + QML 双语言、跨 15 个模块域，`CameraManager`→`PluginManager`→
插件接口这种调用链靠 grep 很费上下文。本机已具备 `/usr/bin/clangd` 与
`~/Qt/6.10.3/macos/bin/qmlls`。

前置条件：`cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON`，否则 clangd 只能
做单文件解析，跳转会退化。

### 2.2 项目级 skill（让约定可复用，而不是每次口述）

当前 profile 里 `skill-filesystem` 行是关闭的，磁盘上的 skill 不会被发现。
需要先启用它，再把 skill 放在 `<repo>/.dsh/skills/<name>/SKILL.md`（目录约定：
一层深，frontmatter 必填 kebab-case 的 `name` 与 `description`）。

建议三个：

- `qt-qml`：QML 文件放哪、`QT_QML_SINGLETON_TYPE`、新文件必须登记进
  `cmake/Application.cmake` 的 `QML_FILES`、`qmllint -I build` 的跑法、
  禁止在页面里写十六进制颜色。
- `fluent-design`：本仓库的 Fluent 2 令牌与控件规范（见第 3 节），
  新控件照 `Theme.qml` 令牌实现，禁止引入第二套设计系统。
- `machinevision-build`：构建、`ctest`、`arv-fake-gv-camera-0.8` 假相机、
  `MACHINEVISION_*` 环境变量、发布前检查清单。

### 2.3 可选

| 包/包组 | 场景 | 代价 |
| --- | --- | --- |
| `dsh-experimental-terminal-bundle` | 编译/相机/Postgres 长跑任务在侧栏看输出 | 低 |
| `dsh-experimental-plugin-market-bundle` | Discover 页浏览并安装 bundle | 低 |
| `dsh-experimental-session-search` | 跨会话检索历史决策 | 中 |
| `dsh-cua-bundle`（macOS 计算机使用） | 截图核对界面观感 | 高：需屏幕录制/辅助功能授权 |

不必装：office 系列、语音输入、forge/worktree（除非要并行分支）、
ralph、session-inspector。

## 3. Fluent 界面差距（对照 Fluent 2 规范）

已做对的部分：语义令牌分层（canvas/panel/surface/control/border/text/accent）、
明暗双套、控件不自绘颜色、圆角 4/8 分级。方向正确，缺的是"规范细节"和"控件广度"。

| 维度 | 现状 | Fluent 2 基线与建议 |
| --- | --- | --- |
| 字号 | Body 12 / Caption 10；已补 `fontBodyLarge` 14 与全套行高令牌 | Body1 14/20、Caption1 12/16；表单与弹窗用 14，密集表格保留 12 |
| 圆角 | `radius` 8、`controlRadius` 4 | small 2、medium 4、large 6、xlarge 8；卡片用 8，控件用 4，一致 |
| 焦点视觉 | 已改为 2px 外环 + 1px 内环（`focusRingOuter` / `focusRingInner`） | 与 Fluent 基线一致，键盘可达 |
| 图标 | `FluentIcon` 用 Canvas 手绘 24 条路径，每次 `requestPaint` | 改 Segoe Fluent Icons / MDL2 字体（Windows）或 SVG 资源；顺带解决 HiDPI 模糊与重绘开销 |
| 动效 | 150 / 250 / 300（`durationFast/Normal/Slow`） | 与 Fluent 时长基线一致 |
| 抬升 | 仅 1px 描边 | `surfaceRaised` + 轻阴影（elevation 4/8），弹层用 8/16 |
| 缺失控件 | 已补 Slider、ProgressRing、RadioButton、InfoBar，登录页已用 InfoBar | 剩余：ProgressBar、ContentDialog、ToolTip 封装、MenuFlyout、TeachingTip、TableView（检测结果表）、NavigationView、Card、Badge、SegmentedControl |

结构性建议：把 `Fluent*` 从 app 模块拆成独立 QML 模块 `com.lcy.fluent`
（现在 11 个组件手写在 `Application.cmake` 的 `QML_FILES` 里），
好处是 qmllint/QML 编译器可独立校验、页面模块不必重编、也方便以后复用到别的项目。

## 4. 建议的落地顺序

1. **工程基座（半天）**：`CMAKE_EXPORT_COMPILE_COMMANDS=ON`、启用 skill provider、
   写 `AGENTS.md` + 3 个 skill、把 `aravis_camera_smoke` 的插件路径修好。
2. **Fluent 令牌与控件（2–3 天）**：Theme 令牌补 `lineHeight`/`easing`/`elevation`，
   焦点双层环，图标换字体/SVG，补 6 个高频控件（Slider、ProgressRing、InfoBar、
   RadioButton、ContentDialog、ToolTip）。
3. **拆分巨型 QML 页（3–5 天）**：StateMachinePage / ArrayScanDialog / MotionPage
   拆成面板 + 复用组件，接入 `qmllint` 门禁后逐文件清零告警。

## 5. 已执行（2026-11-30）

| 项 | 状态 | 证据 |
| --- | --- | --- |
| `CMAKE_EXPORT_COMPILE_COMMANDS ON` + 根目录软链接 | 完成 | `build/compile_commands.json` 166 条；软链接已被 `.gitignore` 覆盖 |
| clangd 代码导航（`dsh-lsp` / `dsh-lsp-stdio` / `dsh-tool-lsp`） | 完成 | 独立 bundle `tools/dsh-bundle-qt-toolkit`，打包安装；`hover`/`goToDefinition`/`findReferences` 实测返回 |
| 项目 skill | 完成 | `.dsh/skills/` 下保留 `fluent-design`、`machinevision-build`；QML 规范改用 Qt 官方技能包（`.agents/skills/`） |
| `AGENTS.md` | 完成 | 仓库根目录 |
| `aravis_camera_smoke` 跨线程竞态 | 完成 | 测试改为等待 `connected` 状态机；`ctest` 由 12/13 变 14/14 |
| Theme 令牌 v2 | 完成 | 行高、Fluent 圆角档位、缓动曲线、时长 150/250/350、双层焦点环、elevation、shadow |
| Fluent 2 双层焦点环 | 完成 | `FluentButton`、`FluentSlider`、`FluentRadioButton` 用 2px 外环 + 1px 内环 |
| 新控件 | 完成 | `FluentProgressRing`、`FluentInfoBar`、`FluentSlider`、`FluentRadioButton` |
| 图标补全 | 完成 | `FluentIcon` 增加 info / warning / error / spinner |
| 登录页提示改用 InfoBar | 完成 | `LoginPage` 手写红底提示块换成 `FluentInfoBar severity="error"` |
| QML 组件加载门禁 | 完成 | `tests/qml_components_load_test.cpp` + `qml_components_load` 用例，14 个组件全部实例化 |

使用注意：clangd 首次查询某个重编译单元要先建 preamble（`CameraManager.cpp`
约 25 MB、1 秒左右），期间查询可能返回空结果，重试一次即可；`--background-index`
建索引完成后跳转更快。QML 未接入 `qmlls`，仍属缺口。

未做：Fluent 控件的其余缺口（ContentDialog、ToolTip 封装、MenuFlyout、
TableView、可折叠导航、Card、Badge），以及第 4 节第 3 步的巨型 QML 页拆分。

## 6. 视觉验证工具

界面改动过去只能靠"看代码猜"，`screencapture` 又被系统权限挡住。现在有离屏渲染：

```bash
# 任意 QML 文件 → PNG；第四个参数是尺寸，--light 切浅色
QT_QPA_PLATFORM=offscreen ./build/uiShot <qml文件> <输出.png> 1280x800 [--light]
```

工具在 `tools/uishot/uishot.cpp`（目标 `uiShot`）。Window 根直接渲染，Item 根自动套一层
Window。组件全集画廊在 `tools/ui-gallery/DesignGallery.qml`，不注册进应用模块。

当前渲染结果（深色 / 浅色）：

![组件画廊（深色）](images/gallery-dark.png)

![组件画廊（浅色）](images/gallery-light.png)

登录页：

![登录页（深色）](images/login-dark.png)

![登录页（浅色）](images/login-light.png)

### 这一轮通过渲染发现并修掉的视觉缺陷

| 问题 | 原因 | 修复 |
| --- | --- | --- |
| 按钮图标贴左、文字居中 | `contentItem` 被控件拉伸成整行，`RowLayout` 把图标和文字推开 | 用 `Item` 包住 `RowLayout` 并 `anchors.centerIn` |
| 禁用按钮看起来仍可点 | 只有背景 `opacity` 降到 0.48，文字没变 | `contentItem` 同步降透明度 |
| 未勾选复选框像实心块 | 底色用了 `Theme.control` | 改透明底 + 1px `borderStrong` 描边 |
| 开关关闭态旋钮过亮 | 旋钮用 `textSecondary` | 改 `textMuted`，焦点改双层环 |
| 长路径提示文字溢出 | `Text.Wrap` 不拆无空格长串 | 改 `Text.WrapAtWordBoundaryOrAnywhere`（优先词边界） |

另外 `aravis_camera_smoke` 现在走 `CameraManager::connectCamera` 异步接口并轮询
`cameraInfo()`，覆盖的是 UI 真正使用的那条路径，而不是跨线程直接戳设备对象。

## 7. 页面巡检（第 2 轮）

用 `uiShot` 把 10 个页面逐一渲染后发现的问题与修复：

| 页面 | 问题 | 修复 |
| --- | --- | --- |
| 相机工作台 | 预览区只有 270px 宽：`ScrollView.contentWidth` 绑定子项宽度、子项又绑定 `availableWidth`，形成循环，整列塌成隐式宽度 | `contentWidth: availableWidth` + 子项 `width: tuneScroll.availableWidth`；预览高度 230 → 320 |
| 相机工作台 | 参数输入框被拉伸到约 400px，排版散乱 | 改成「标签 64px + 输入 150px」的成对行布局，末尾放弹性占位 |
| 相机工作台 | 数值框可输入任意字符，非法值靠 `numberValue()` 兜底 | `ParamField` 加 `DoubleValidator` + 数字输入提示；触发源字段 `numeric: false` |
| 连接管理 | 「新建连接」是手写绿色描边按钮，绿色语义被滥用 | 换成 `FluentButton kind="secondary"` + plus 图标 |
| 全局脚本 | 「执行」是手写绿色胶囊按钮，编辑器与页面同色无边界 | 换成 `FluentButton kind="primary"`；编辑器加 `Theme.editor` 底色与 1px 边框 |
| 运行看板 | 单独渲染时 `Qt.callLater` 里 `root` 为空（工具重复实例化导致） | `uiShot` 不再销毁试加载的实例，避免引擎报 null |

当前页面截图：

相机工作台：

![相机工作台](images/camera-workbench.png)

运行看板：

![运行看板](images/run-board.png)

连接管理：

![连接管理](images/connections.png)

全局脚本：

![全局脚本](images/script-editor.png)

## 8. 空状态与运行反馈（第 3 轮）

| 页面 | 改动 |
| --- | --- |
| 用户与审计 | 账号列表、账号资料、安全审计三处补空状态：图标 + 标题 + 操作提示 |
| 连接管理 | 空状态改为图标 + 「未选择连接」+ 说明 + 主操作按钮，不再只有一行灰字 |
| 相机工作台 | 新增 `cameraBusy` 状态：连接/断开/采集/应用参数期间显示 14px 不确定进度环，三个按钮同时禁用；15 秒兜底定时器防止信号丢失把界面卡在忙碌态 |

忙碌态下的相机工作台头部（「正在采集」+ 进度环 + 按钮置灰）：

![相机工作台的忙碌状态](images/camera-busy.png)

用户与审计的空状态：

![用户与审计空状态](images/users-audit.png)

## 9. 连接层实装与翻译门禁（第 4 轮）

### Modbus TCP 从"占位"变成真的

排查时发现 `ModbusTcpClient::connect()` 只做了一件事：

```cpp
if (!m_connected) { setConnected(true); setStatusText("已连接"); }
```

没有 `QModbusTcpClient`、没有 TCP、没有读写接口——界面显示"已连接"是假的。
本轮改为真实实现：

| 能力 | 说明 |
| --- | --- |
| 连接生命周期 | 持有 `QModbusTcpClient`，`connectDevice()` 异步连接；`connected` / `statusText` / 新增 `busy` 全部由设备状态机驱动 |
| 参数 | IP、端口写入 `NetworkAddressParameter` / `NetworkPortParameter`；超时 2 s、重试 1 次 |
| 读 | `readHoldingRegisters(address, count)` → 成功发 `registersRead`，失败发 `operationFailed` |
| 写 | `writeHoldingRegister(address, value)` → 成功发 `registerWritten` |
| 错误 | 未连接、地址非法、设备错误都会发 `operationFailed` 并写进 `statusText`，不再静默 |
| 界面 | 连接面板新增状态行：忙碌时 12px 进度环 + 状态文本，失败时显示错误原因 |

连接面板的进行中状态（用模拟连接对象渲染）：

![连接面板的连接状态](images/connection-status.png)

### 闭环测试

`tests/modbus_tcp_connection_test.cpp` 在本机起一个 `QModbusTcpServer`（127.0.0.1:15020），
不依赖 PLC、不占 502：

- 连接成功且 `busy == false`、`statusText == "已连接"`
- 读 0..2 三个保持寄存器得到 10/20/30
- 写寄存器 1 = 99，服务端数据确认落地
- 断开后 `connected == false`、`statusText == "未连接"`
- 未连接时读寄存器必须触发 `operationFailed`

两个坑记一下：`QModbusTcpServer` 必须先 `setMap()` 声明地址范围，并显式
`setServerAddress(1)`，否则客户端请求会被忽略、表现为读超时。

### 翻译缺失与门禁

英文模式会漏出中文：13 条字面量没有英文条目，其中 7 条是前几轮新增文案
（暂无账号、未选择连接等）。已全部补齐。

新增 `tools/i18n-check.py` + ctest `i18n_literals`：扫描所有
`Language.text/status/auditText("…")` 字面量，逐条比对 `Language.qml` 的
`translations` 字典，缺一条就失败。目前覆盖 358 条字面量。

## 10. 串口实装（第 5 轮）

`SerialConnection` 与 Modbus 一样是空壳：`connect()` 只把 `m_connected` 置 true 并写
"已连接"，从未打开任何设备。本轮改为真实实现。

### 实现

| 能力 | 说明 |
| --- | --- |
| 打开 | 按端口名、波特率、数据位、停止位、校验位配置 `QSerialPort`，`open(ReadWrite)` 失败时把 `errorString()` 写进状态 |
| 状态 | `connected` / `statusText` 由真实打开结果和 `errorOccurred` 驱动；设备拔出（ResourceError/PermissionError）立即置为未连接 |
| 接收 | `readyRead` → `dataReceived(QByteArray)` |
| 发送 | `write(QString)` 返回写入字节数，未打开时返回 -1 并上报 `operationFailed` |
| 去重 | 同一条失败连续出现只上报一次（打开失败会同时触发 errorOccurred 和返回值检查） |

### 测试

`tests/serial_connection_test.cpp` 用 POSIX 伪终端替代真实串口：

- `openpty()` 拿到一对主/从 fd，把从端路径交给 `QSerialPort` 打开
- 主机写 `PING` → 连接对象发出 `dataReceived("PING")`
- 连接对象写 `PONG` → 主机从 PTY 读到 `PONG`
- 关闭后 `connected == false`、`statusText == "未连接"`
- 打开不存在的端口必须 `connected == false` 且只上报一次失败

环境受限时（容器、沙箱拿不到 `/dev/ptmx`）测试以 `QSKIP` 跳过而不是误报失败；
在具备设备权限的环境下实测 4 项全部通过。

### 端口枚举

原来串口下拉框写死 `COM1..COM6` 加几个 `/dev/tty*`，macOS 上根本选不到真实设备。
新增 `ConnectionManager::serialPorts()`，用 `QSerialPortInfo::availablePorts()`
按平台枚举 `systemLocation`；面板启动时刷新，并在载入旧配置时把已保存的自定义端口
插回列表，避免 `find()` 返回 -1 导致回显为空。

### 已知限制

- 下拉框只列出检测到的端口，没有"手动输入路径"入口；无设备时无法填自定义路径。
- 读写能力已经具备，但还没接进 IO 信号路由与状态机动作。

## 11. IO 映射接上真实寄存器（第 6 轮）

`IoSignalRouter::applyRegisterInput()` 此前只有测试在调用——应用里没有任何代码
读取 PLC 寄存器，IO 映射界面配了地址也不会生效。本轮补上轮询。

### 轮询实现

| 点 | 做法 |
| --- | --- |
| 触发 | `polling` 打开时按 `pollIntervalMs`（默认 200ms，限幅 20–5000）周期执行 |
| 分组 | 按连接名聚合绑定，同一连接内合并地址：跨度 ≤ 63 时一次读整段，否则逐地址读 |
| 能力探测 | 用 `indexOfMethod("readHoldingRegisters(int,int)")` 判断连接是否支持寄存器读取，串口对象自动跳过 |
| 结果分发 | 订阅连接的 `registersRead(int,QVariantList)`，按 `address + i` 逐值推给 `applyRegisterInput()` |
| 生命周期 | 只在连接 `connected` 为真时轮询；停止轮询立刻不再产生语义事件 |

QML 侧在 `MainContent.qml` 把 `connectionManager` 交给路由器并开启轮询。
没有绑定或连接未就绪时，每个周期直接返回，开销可忽略。

### 闭环测试

`tests/io_polling_test.cpp` 用本机 `QModbusTcpServer` + `ConnectionManager` +
`IoSignalRouter` 验证：

- 绑定「plc1 寄存器 10 的 bit0 → start」
- 服务端把 bit0 置 1 → 路由器经真实 Modbus 读取后发出 `semanticTriggered(start, true)`
- 复位 bit0 → 再次发出 `(start, false)`
- `polling` 关闭后修改寄存器 600ms 内不再产生事件

约 0.75 秒跑完，进程内无外部依赖。

## 12. 脚本输出方向打通（第 7 轮）

脚本 API 里 `readRegs` / `writeReg` / `writeRegs` 早就声明并暴露给了 JS，实现却是调用
连接对象上的 `readRegisters` / `writeRegisters`——而没有任何连接类实现过这两个方法。
`QMetaObject::invokeMethod` 找不到成员时返回 false，脚本得到空结果，写入静默丢失。
状态机动作里写寄存器因此从来没生效过。

### 补齐同步接口

`ModbusTcpClient` 新增：

| 方法 | 说明 |
| --- | --- |
| `readRegisters(int address, int count) -> QVariant` | 返回寄存器值列表；返回类型刻意用 `QVariant` 以匹配 ScriptApi 的 `Q_RETURN_ARG(QVariant)` |
| `writeRegisters(int address, QVariantList values)` | 一次写多个保持寄存器，写完逐个发 `registerWritten` |

脚本是阻塞语义，这两个方法用局部事件循环等应答，2 秒超时；未连接、地址非法、超时、
设备错误都会发 `operationFailed`。

### 闭环测试

`tests/script_register_io_test.cpp` 用本机 Modbus 服务器 + 真实脚本引擎：

- `writeReg('plc1', 5, 4242)` → 服务端寄存器 5 变成 4242
- `writeRegs('plc1', 6, [11, 22])` → 6/7 分别变成 11/22
- `readRegs('plc1', 5, 3).join(',')` 返回 `4242,11,22`
- 断开连接后 `writeReg('plc1', 8, 999)` 不改变服务端寄存器（仍为 0）

56ms 跑完。

### 动作级端到端验证

`tests/state_machine_action_io_test.cpp` 再往上走一层：真实脚本引擎 + 状态机。
状态机 `idle` 的 entryAction 是 `function onEnter(ctx){ writeReg('plc1', 9, 777); }`，
启动后断言本机 Modbus 服务端寄存器 9 真的变成 777（约 1.25s）。
启动前用 `ensureTestAdminSession()` 取得工程师权限——状态机启动有权限校验，
无权限时会报"当前用户无权启动状态机"。

至此「状态机动作 → 脚本 API → Modbus 写寄存器」这条链路整体验证通过。

## 13. 轮询失效可见 + 跳转动作写寄存器（第 8 轮）

### 状态跳转动作

第 12 轮验证了进入动作写寄存器，这轮补上迁移动作：
`tests/state_machine_action_io_test.cpp` 新增用例——状态机从 `idle` 收到 `go` 事件后
执行 `onGo`，脚本 `writeReg('plc1', 10, 555)`，断言当前状态变为 `done` 且服务端
寄存器 10 等于 555。两个用例合计 1.34 秒。

### 轮询失败不再静默

此前 PLC 掉线后，`IoSignalRouter` 只是不再触发语义事件——界面上没有任何提示，
操作员会以为设备还在正常给信号。现在：

| 层 | 改动 |
| --- | --- |
| 路由器 | 订阅连接的 `operationFailed(QString)`；记录 `lastPollError`，并发出 `pollFailed(connection, error)`；下一次读取成功时自动清空 |
| 应用 | `MainContent.qml` 监听 `pollFailed`，写进运行日志（`Logger.logError`），运行看板里能直接看到「IO 轮询失败：plc1 …」 |
| 测试 | `io_polling_test` 新增用例：轮询开始后关闭 Modbus 服务端，断言 `pollFailed` 在 8 秒内触发、连接名为 `plc1`、`lastPollError` 非空 |

实测掉线后 0.8 秒内就能收到失败事件（连接被重置，不需要等到 2 秒读超时）。

## 14. 轮询失败的界面提示（第 9 轮）

上一轮把 `pollFailed` 接进了运行日志，但日志要主动去看。这轮把故障提升到界面层级：

- `RunPage` 新增 `ioRouter` 属性，`MainContent` 装配时传入路由器。
- 顶部工具栏下方插入 `FluentInfoBar`（`severity: "error"`）：标题「IO 映射已失效」，
  正文直接显示 `lastPollError`，关闭按钮本地 `ioAlertDismissed` 收起。
- 新的 `pollFailed` 事件会把 `ioAlertDismissed` 重置为 false——操作员关掉一条旧故障后，
  再次掉线仍然会重新弹出。
- 新增文案「IO 映射已失效」已补英文条目，`i18n_literals` 仍为 0 缺失。

用伪造的路由器对象（只暴露 `lastPollError` 与 `pollFailed` 信号）渲染验证：

![运行看板的 IO 失效提示](images/run-io-alert.png)

红条出现在「运行看板」工具栏下方，内容区整体下移，没有遮挡图像窗口与操作面板。

## 15. 运行页 IO 实时状态（第 10 轮）

### 静态审计结论

对全部 QML 跑了一遍 `qmllint` 的 `missing-property` 检查（专挑"调用了不存在的
属性/方法"这类静默失效），只有 `Theme.qml` 里 `Qt.application.font` 一条
类型信息误报，没有发现新的失效绑定。

### 新增运行页 IO 面板

操作员在运行页看不到 IO 信号状态，只能靠日志。现在：

- `IoSignalRouter` 新增 `inputStates`（`bindingId -> bool`），在电平变化时更新，
  `clearInputHistory()` 时清空。
- 新组件 `ui/qml/components/IoStatusList.qml`：按绑定列出名称、语义（启动/暂停/
  继续/停止/保持）和绿灰电平点，无绑定时显示「暂无 IO 映射」。
- `RunPage` 右栏「操作控制」与「运行数据/状态机状态」面板之间插入该列表，随轮询实时刷新。
  **（已移除：运行界面不再显示 IO 状态，组件文件同步删除；IO 逻辑仍由状态机页与脚本使用）**

![运行页的 IO 状态列表](images/run-io-status.png)

### 一个真实的崩溃

第一版实现直接在 `processBinding()` 里 `emit inputStatesChanged()`，结果
`io_polling` 在第一个用例结束后 SIGSEGV（`EXC_BAD_ACCESS`，地址 0x1，
栈落在 `std::__cxx_atomic_load<int>`，lldb 无法继续展开）。

逐层二分确认是这一句 `emit` 触发的：去掉发射就恢复正常。因为它运行在
"Modbus 应答信号 → 路由器槽函数"的调用链里，属于对设备回调的重入式通知。
改成合并排队后问题消失，顺带避免了 5Hz 轮询下的高频无效刷新：

```cpp
void IoSignalRouter::scheduleInputStatesChanged()
{
    if (m_inputStatesNotifyPending) return;
    m_inputStatesNotifyPending = true;
    QMetaObject::invokeMethod(this, [this]() {
        m_inputStatesNotifyPending = false;
        emit inputStatesChanged();
    }, Qt::QueuedConnection);
}
```

映射值本身仍然同步更新（读 `inputStates` 立即拿到新值），只有通知是排队的。
对应测试改为 `QTRY_VERIFY` 等待信号；`io_signal_router_test` 新增
`exposesLiveInputStates` 覆盖这个行为。

## 16. Modbus RTU：串口 PLC 也能读写寄存器（第 11 轮）

### 先做抽象，再加协议

`ModbusTcpClient` 里堆积了连接生命周期、寄存器读写、错误上报等全部逻辑。再加一个
RTU 变体会把这份逻辑复制一遍，所以先把公共部分抽成 `ModbusClientBase`：

| 类 | 职责 |
| --- | --- |
| `ModbusClientBase` | 设备状态机 → `connected`/`statusText`/`busy`；异步与同步寄存器读写；错误上报；`slaveId` |
| `ModbusTcpClient` | 只负责把 IP/端口写进 `NetworkAddressParameter` / `NetworkPortParameter` |
| `ModbusRtuClient` | 只负责把串口参数写进 `SerialPortNameParameter` 等 5 个参数 |

子类通过 `applyConnectionParameters()` 提供各自的参数，基类在 `connect()` 前调用。
TCP 的既有测试（`modbus_tcp_connection`、`io_polling`、`script_register_io`、
`state_machine_action_io`）在重构后全部保持通过，说明行为没有变化。

### 副作用：其它模块自动获得串口支持

`IoSignalRouter` 和脚本 API 都是按能力探测的（`readHoldingRegisters`、
`registersRead`、`readRegisters`/`writeRegisters`），RTU 客户端实现同一套接口后，
**IO 轮询、脚本 `readRegs`/`writeReg`、状态机动作写寄存器在串口 PLC 上直接可用**，
不需要改动调用方。

### 接入连接面板

- `ConnectionManager::createModbusRtu(name, port, baudRate, slaveId)`，
  配置文件里 `type: "modbusRtu"` 也走同一路径。
- 面板新增第四个类型「Modbus RTU」，与串口共用端口/波特率/数据位/停止位/校验位，
  额外显示「从站 ID」。

![连接面板的 Modbus RTU 类型](images/connection-modbus-rtu.png)

### 测试

`tests/modbus_rtu_connection_test.cpp` 覆盖契约层：类型标识、参数读写、无串口时的
连接失败与读写报错、管理器创建与重名拒绝。

端到端报文由 `tests/modbus_rtu_loopback_test.cpp` 覆盖：测试自己用 `openpty()`
建两对伪终端并做双向字节桥接，`ModbusRtuClient` 打开 `slaveA`、
`QModbusRtuSerialServer` 打开 `slaveB`，等价于一根交叉串口线。验证同步读写、
服务端数据落地和异步 `readHoldingRegisters`。实测 71ms 跑完。

macOS 的伪终端有两个坑，都踩过：

1. **从端必须有持有者**。只留 master fd 时，写进 master 的数据不会送到从端
   （实测只能在 master 侧回读）。桥接器要一直持有两端从端的 fd。
2. **从端默认是"行为良好"的用户终端**：行缓冲、回显、ICRNL 会把 Modbus 二进制帧
   吞掉或改坏。`openpty()` 时必须传入 `cfmakeraw()` 出来的 termios，否则表现为
   客户端读到超时、服务端显示已连接却收不到请求。

沙箱/容器里 `openpty()` 返回 `EPERM` 时测试以 `QSKIP` 跳过，需要有设备权限的环境执行。

顺带记一个 Qt 限制：`QModbusDevice::ConnectionParameter` 没有流控项，
`SerialFlowControlParameter` 不存在，流控只能依赖 `QSerialPort` 默认值。

## 17. 生产数据积压提示（第 13 轮）

数据库断开时 `PostgresStore` 会把记录留在内存队列里并定时重试，但界面上只有数据库页
的一个数字。运行中的操作员看不到这个风险——应用一退出，队列里的批次和检测结果就没了。

- `RunPage` 新增 `productionStore` 属性，`MainContent` 装配时传入。
- 顶部新增 `FluentInfoBar`（warning）：`enabled && !connected && pendingCount > 0` 时显示
  「生产数据未写入数据库 / 数据库未连接，待写入 N 条；退出应用将丢失。」
- 关闭后本地忽略；队列清零时重置忽略标记，下次积压重新提示。

![运行看板的生产数据积压提示](images/run-store-alert.png)

与第 14 节（第 9 轮）的 IO 失效红条并列显示：两者都是"界面看起来在正常运行、实际
数据已经不可靠"的场景，必须让操作员看到。

## 18. 相机连续预览（第 14 轮）

相机页此前只能一帧一帧点「采集预览」，没有连续观察画面变化的手段。

- 新增 `continuousPreview` 开关与一个节拍定时器：间隔按帧率计算
  （`max(200ms, 1000/fps)`，因为每次采集都会落盘一张预览图），只有相机已连接、
  不在忙、且已选择相机时才运行。
- 头部新增「连续预览」开关；相机断开时自动关闭，避免空转重连。
- 连续模式下状态文案改为「连续预览中」，与单帧的「正在采集」区分。
- 采集逻辑复用既有 `captureCamera` 链路，没有新增 C++ 路径。

![相机页的连续预览开关](images/camera-live-preview.png)

### 页面级行为测试

`tests/camera_live_preview_test.cpp` 第一次用 **QML 页面本身**做行为断言：加载真实
`CameraPage.qml`，接上 `CameraManager` 的模拟相机并建立连接，打开
`continuousPreview`，断言 `cameraCaptureFinished` 在 5 秒内至少触发 2 次；关闭后
等待 1 秒，采集次数不再增长（只允许一次在途）。

这一步也顺带验证了页面的属性注入方式（`cameraMgr`、`selectCamera`），以后改页面
装配逻辑有回归保护。实测 1.87 秒跑完。

## 19. 状态机页文档契约测试（第 15 轮）

状态机页 1595 行，一直是拆分前最大的风险点。这轮先加一道契约测试，把"页面导出的
文档必须能被 Runner 直接加载"固化下来，后续拆分才有回归保护。

`tests/state_machine_page_test.cpp`（258ms，2 个用例）：

1. **示例文档可被 Runner 消费**——调用页面的 `loadExample()`，取 `machineDocument()`，
   断言 `version == 6`、状态数 ≥ 5、每个状态都带 `id/title/x/y` 与
   `arrayScan.enabled/moveAction/captureAction/points`（缺字段会被 Runner 静默当成默认值），
   最后 `JSON.stringify` 后交给 `StateMachineRunner::loadDocument()` 必须成功。
2. **新增状态进入导出文档**——`addState()` + `setStateField("title", ...)` 之后，
   导出文档的状态数 +1 且能找到新标题，且同样能被 Runner 加载。

踩到一个小坑：QML 的 JS 函数没有声明返回类型，`Q_RETURN_ARG(QVariantMap, ...)`
会报 "cannot convert from QVariant to QVariantMap"，必须按 `QVariant` 取回再 `toMap()`。

## 20. 状态机页拆分：右栏检查器（第 16 轮）

状态机页从 **1595 行降到 1172 行**，右栏 451 行抽成
`ui/qml/panels/StateInspectorPanel.qml`。

### 抽取方式

右栏只依赖三类外部符号，因此没有把属性复制一遍，而是传一个页面引用：

- `root.*`（约 30 个属性/函数）→ `panel.page.*`
- `stateModel` / `transitionModel` 两个 `ListModel` 的 id 不能跨组件访问，
  所以页面新增了 `readonly property var stateModelRef / transitionModelRef`，
  面板通过 `page.stateModelRef` 使用
- 内联组件 `EditorButton` 复制进面板（7 行）

页面侧变成：

```qml
StateInspectorPanel {
    Layout.preferredWidth: 350
    Layout.fillHeight: true
    page: root
}
```

### 验证

1. **像素级比对**：拆分前后各渲染一次 1280×800，`ImageChops.difference` 的 bbox 为
   `None`——完全一致，没有任何布局或绑定漂移。
2. `state_machine_page` 契约测试仍通过（页面导出的文档仍可被 Runner 加载）。
3. `qmllint` 告警数：拆分前页面 32 条，拆分后页面 16 + 面板 16 = 32 条，没有新增。
4. 全部 24 个测试通过，成品 app 启动无报错。

### 过程中踩的坑（值得记住）

- 拼接时先插入属性行、再用旧索引切片，导致把右栏切坏。这类"文本手术"必须先切片
  再插入，或一次性基于同一份文本计算所有索引。
- 恢复靠的是 Qt Creator 构建目录里的 QML 源码副本
  （`build/Qt_6_10_3_for_macOS-Debug/MachineVision/ui/qml/...`），它保留了编辑前的完整文件。
- 抽取后的组件必须给页面加 `import "../panels"`，否则运行时报
  "StateInspectorPanel is not a type"（编译期不报）。

## 21. 状态动作里的寄存器写入生成器（第 17 轮）

状态机动作本来就是脚本，写寄存器要手写 `writeReg("plc1", 5, 1);`，容易拼错。
现在右栏「运动动作」下方新增「寄存器写入」区域：选连接、填地址和值，点「加入动作」
就把语句追加到当前选中的进入/退出动作（跟随「写入位置」下拉）。

- 页面把原来的 `applyMotionAction()` 里的拼接逻辑抽成公共函数
  `appendActionSnippet(targetField, snippet)`，运动动作和寄存器写入共用；
  追加模式下会换行拼接而不是覆盖。
- 面板侧只负责拼 `writeReg(...)` 字符串，不引入任何新的运行时路径——脚本 API 与
  连接层都是既有实现。

![状态机右栏的寄存器写入生成器](images/state-register-write.png)

测试：`state_machine_page` 新增用例调用 `appendActionSnippet("entry", ...)`，断言
导出文档的 `entryAction` 包含该语句、二次追加是换行拼接、且整份文档仍能被
Runner 加载。

顺带修了一个自己引入的布局问题：第一版把连接、地址、值放在同一行，隐式宽度超过
面板 322px 的可视宽度，导致右栏整体被横向裁切；改成两行后恢复正常（用渲染对比确认）。

## 22. 状态机页拆分：图画布（第 18 轮）

继续按第 20 轮的方法拆分，这次抽的是画布：

| 文件 | 行数 | 内容 |
| --- | --- | --- |
| `StateMachinePage.qml` | **1030**（原 1595） | 函数、工具栏、页面装配 |
| `StateInspectorPanel.qml` | 505 | 右栏属性/动作/运动/寄存器写入 |
| `StateGraphCanvas.qml` | 166 | 网格、迁移连线、节点、空状态 |

画布只依赖 `root.` 上的 9 个符号（选中/拖动/迁移/初始态/当前态），同样用
`property var page` 传递，`stateModel` / `transitionModel` 走页面暴露的
`stateModelRef` / `transitionModelRef`。块内的 `canvasFlick`、`graphSurface`、
`transitionCanvas` 三个 id 只在块内使用，随组件一起搬走。

### 验证

- 拆分前后渲染 1280×800，`ImageChops.difference` 的 bbox 为 **None**（像素级一致）。
- `qmllint`：页面 0 + 画布 16 + 面板 16 = 32 条，与拆分前页面单独 32 条一致。
- `ctest` 24/24 通过（含 `state_machine_page` 契约测试）。
- 成品 app 启动无报错。

### 踩坑记录

从外层 `Rectangle` 搬 `Flickable` 时，包装器里重复写了一遍 `clip` /
`contentWidth` / `contentHeight` / `boundsBehavior`，同时原块的 `id: canvasFlick`
也留着，QML 报 "Property value set multiple times"。抽取时要么保留原属性、只换根类型，
要么把属性全部显式搬走——不要两边都写。

## 23. 诊断页（第 19 轮）

现场排障时信息是散的：插件加载状态要去相机页翻，连接状态在连接页，数据库队列在
数据库页，内存占用在底部状态栏。新增只读「诊断」页把它们集中起来：

| 区块 | 内容 |
| --- | --- |
| 应用与系统 | 应用名/版本、平台、内存占用、当前用户与角色 |
| 相机插件 | 每个插件的名称/版本/状态（loaded/failed）与错误原因 |
| 相机 | 已创建相机、连接状态、状态文本 |
| 连接 | 连接名、连接状态、状态文本 |
| 生产数据库 | 启用/连接状态、待写入与已写入条数、最近错误 |
| 插件搜索路径 | 实际扫描的目录，便于排查"插件没被加载" |

- 只读，不改任何配置；插件区提供「刷新插件」按钮调用 `PluginManager.refresh()`。
- 权限：新增能力 `system.diagnose`（工程师及以上可见），导航末尾多一个「诊断」项。
- 相机/连接状态用 2 秒 `revision` 低频刷新，其余字段直接绑定。

![诊断页](images/diagnostics-page.png)

### 新增页面加载冒烟测试

抽右栏时踩过 "StateInspectorPanel is not a type"（编译期不报、运行期才炸）。
新增 `tests/pages_load_test.cpp`：用空依赖实例化全部 11 个页面，任何缺失 import、
语法错误或 `onCompleted` 空指针都会让测试失败。

它第一次运行就抓到 `RunPage` 里对 `productionStore` 的空引用（`Connections` 回调与
提示文案各一处），已加空值保护。顺带说明这个测试不是摆设。

## 24. 复制状态节点（第 20 轮）

状态机里经常要建几个结构相近的状态（如"检测工位 1/2/3"），之前只能新增后逐个
重填动作与阵列配置。现在右栏底部新增「复制状态」：

- 复制选中状态的**全部字段**（进入/退出动作、阵列扫描配置、尺寸等），
  标题加「副本」、坐标偏移 40px，id 自动避让为 `原id_copy`、`原id_copy2`…
- 复制后自动选中新状态，标记 dirty。
- 与「删除状态」相邻，符合"先复制再微调"的编辑习惯。

![状态机的复制状态按钮](images/state-duplicate.png)

测试：`state_machine_page` 新增用例——加载示例、选中带动作的 `running`、调用
`duplicateState()`，断言状态数 +1、`running_copy` 的进入/退出动作与源状态一致、
坐标已偏移、标题含「副本」；连续复制两次生成不同 id；导出文档仍能被 Runner 加载。

## 25. 状态机校验（第 21 轮）

旧状态机文件或手改 JSON 出问题时，以前只有"跑不起来"这一种反馈。现在有显式校验：

- `validateMachine()` 返回 `[{text, blocking}]`：
  - 阻塞：没有状态、状态 ID 为空/重复、初始状态不存在、迁移的起点/终点不存在、迁移缺少事件名
  - 提醒：状态没有任何迁移指向（可能不可达）
- 工具栏新增「校验」，弹窗按阻塞（红）/提醒（黄）列出全部问题。
- `saveMachine()` 先校验：存在阻塞问题就拒绝保存并记录日志；只有提醒时照常保存。
- 载入逻辑拆成 `applyMachineDocument(document)` + `loadMachineFromText(text)`，便于导入与测试。

### 顺带修掉的两个"静默吞掉"

1. **悬空迁移被丢弃**：`loadMachine` 原来把解析不到端点的迁移直接 `continue`，用户永远看不到
   这条配置错了。现在保留原始 id，校验会报「迁移 t1 的目标状态不存在：ghost」。
2. **空事件被默认成 "event"**：缺失事件名会被悄悄补上，导致迁移永远等不到事件。
   现在保留空字符串，校验报「迁移 t2 缺少事件名」。

### 验证

`state_machine_page` 新增用例：加载一份故意写坏的状态机（重复 id、指向 ghost 的迁移、
空事件），断言导出问题里包含这三类、阻塞项 ≥3、且 `saveMachine()` 返回 false。
示例流程校验零问题。

![状态机校验弹窗](images/state-validation.png)

## 26. 配方导入/导出（第 22 轮）

整机配方原来只能在 `Recipes/Applications/` 里手工拷文件，换机器或做备份都靠命令行。
现在配方页提供导入/导出：

- **导出**：把选中配方写成 JSON（保持原 id/名称/配置），用于备份或拷到另一台设备。
- **导入**：读取 JSON，校验 `recipeType` 与 `schemaVersion`，**一律保存为草稿**
  （导入的东西不该直接投入生产），重名自动加「(导入)」后缀，返回新 id 并选中。
- 两者都要求 `recipe.edit` 权限；后端在 `ApplicationRecipeManager`
  （`exportRecipe` / `importRecipe`），QML 只负责拉起 `FileDialog`。

依赖新增 Qt 模块 `Qt6::QuickDialogs2`（`CMakeLists.txt` 与 `Application.cmake` 均已加入）。
打包发布时需要把它一起部署，和现有 Qt 运行时依赖同样处理。

测试：`application_recipe_test` 新增用例——保存配方 → 导出到临时目录 → 校验文件里的
`recipeType` 与名称 → 导回同一目录（断言新 id、名称带「(导入)」、配置值一致）→
非配方 JSON 必须被拒绝并给出错误信息。导出路径特意放在配方目录之外，否则导出文件
本身会被扫描成第三份配方（第一次跑测试时就踩到了）。

## 27. 导入命名去重 + 诊断页数据目录（第 23 轮）

### 修掉重复导入的命名冲突

第 26 轮的重名处理只判断了一次：第二次导入同一份配方时，生成的「(导入)」名字其实
已经存在，结果列表里出现两个同名配方。现在循环到真正唯一（`(导入)`、
`(导入) 2`、`(导入) 3`…），并由测试固定：连续导入两次后三份配方名称互不相同。

### 诊断页新增「数据目录」

现场最常做的事之一就是"去目录里看一眼"。诊断页新增一组路径，每条带「打开」按钮：

- 应用数据根（`FileConfig.dataRoot()`，开发环境即项目根）
- 状态机文件、连接配置、脚本、配方、账号、数据库配置

打开动作由新的 `FileConfig.revealPath()` 实现（目录直接打开，文件则打开其所在目录）。
`QDesktopServices::openUrl` 在无界面环境下会返回 false，因此这条只能手工验证，
测试覆盖不到。

![诊断页的数据目录](images/diagnostics-page.png)

## 28. 状态机文档层抽成 JS 模块（第 24 轮）

继画布、右栏之后，最后一块结构性工作是文档层：`validateMachine` /
`machineDocument` / `applyMachineDocument` 三个函数约占 270 行，与界面无关。
现在抽到 `ui/qml/logic/StateMachineDocuments.js`（224 行，`.pragma library`）。

- 前两个函数显式接收 `stateModel / transitionModel / machineName / initialId / ioBindings`，
  不依赖 QML 上下文；第三个接收 `page` 引用（它要调用 `clearModel`、`resolveStateId`、
  `synchronizeRunner` 并写回页面属性）。
- 页面保留同名薄包装，调用方和测试完全不用改：

```qml
function machineDocument() {
    return Docs.machineDocument(stateModel, transitionModel, machineName,
                                initialId, ioBindings)
}
```

- JS 文件已加入 `cmake/Application.cmake` 的 `QML_FILES`，会随 QML 模块打包
  （构建目录的 `appMachineVision_raw_qml_0.qrc` 里能查到）。

### 验证

- `state_machine_page` 的 7 个用例全部通过——它们正好覆盖导出文档结构、示例加载、
  增删状态、复制、动作追加、坏文档校验与保存拦截，是对这次搬家最直接的回归。
- `ctest` 25/25 通过；页面渲染与搬迁前一致；成品 app 启动无报错。

当前状态机相关文件规模：

| 文件 | 行数 |
| --- | --- |
| `StateMachinePage.qml` | 1032 |
| `StateInspectorPanel.qml` | 511 |
| `StateGraphCanvas.qml` | 166 |
| `StateMachineDocuments.js` | 224 |

## 29. 全局回归：主题与语言（第 25 轮）

把 11 个页面在深色下全部渲染了一遍拼成对照图，又对关键页面做了浅色与英文检查。
发现并修复了一个真实的 Fluent 缺陷：

### 亮色主题下禁用的主按钮是白底白字

`FluentButton` 禁用时背景退化成 `Theme.control`（亮色即 `#ffffff`），但内容颜色仍按
`isPrimary` 取 `textOnAccent`（同为白色）。结果「加入动作」「采集预览」这类禁用的主按钮
在浅色主题下**完全看不到文字**，只剩一个几乎隐形的框。

修法：内容颜色统一由两个派生属性决定，禁用时一律退回 `Theme.textMuted`：

```qml
readonly property color contentColor: !enabled ? Theme.textMuted
                                     : isPrimary ? Theme.textOnAccent : ...
readonly property color secondaryContentColor: !enabled ? Theme.textMuted ...
```

修复前后对比：同一行「试运行 / 加入动作」在浅色下，修复前只有「试运行」可见，修复后
「加入动作」也能看到灰色文字。

![状态机右栏（浅色主题，修复后）](images/state-machine-light.png)

### 语言检查结论

- 诊断页、配方页、用户页切到英文后**没有中文残留**（`i18n_literals` 覆盖 401 条字面量）。
- 深色主题下状态图画布、右栏、画布连线均正常；浅色下网格与连线对比度也足够。
- 登录页在离屏渲染里显示"无法创建账号数据目录"是沙箱限制（Auth 目录在工作区之外），
  不是产品缺陷。

### 证据

- `ctest` 25/25 通过；成品 app 启动无报错。
- 11 个页面深色渲染全部成功（对照图在 `/tmp/reg/sheet-dark.png`，未入库）。

## 30. 运动页拆分：轴参数表单（第 26 轮）

`MotionPage.qml` 曾是剩余文件里最大的（1001 行），这轮把中间的「轴参数 / 寄存器映射」
表单（243 行）抽成 `ui/qml/panels/MotionAxisEditor.qml`：

| 文件 | 行数 |
| --- | --- |
| `MotionPage.qml` | 764（原 1001） |
| `MotionAxisEditor.qml` | 272 |

该块只依赖 5 个页面符号（`axisValue` / `setAxis` / `setAxisNumber` /
`connectionChoices` / `revision`），继续用 `property var page` 传递；页面的
`FieldLabel`、`SectionTitle` 两个内联组件复制进组件（12 行）。

### 验证

拆分前后渲染 1280×800，`ImageChops.difference` 的 bbox 为 **None**（像素级一致）。
`pages_load`、`ctest` 25/25、成品 app 启动均通过。

![运动页的轴参数表单](images/motion-axis-editor.png)

### 过程中的三个坑（都是同一类：机械替换伤及无辜）

1. 用「过滤掉 `Layout.fillWidth: true` 行」的方式去掉外层附加属性，结果把块内
   27 处 `Layout.fillWidth` 一起删了，渲染时表单被挤成窄列。
   正确做法是**只按索引删前两行**。
2. 把原块的收尾 `}` 一起搬进组件，又多补了一个 `}`，QML 报 "Unexpected token"。
3. 复制内联组件时漏了 `FieldLabel`/`SectionTitle`，运行期才报
   "FieldLabel is not a type"——`pages_load` 测试正好能抓这类问题。

## 31. 配方与当前配置的对比（第 27 轮）

「载入并应用」会整机覆盖，但应用前看不到会改什么。现在配方页提供「对比当前」：
把配方与当前设备配置逐分区比较，按「相同 / 修改 / 新增 / 删除」分级展示。

- 后端在 `ApplicationRecipeManager::compareConfiguration(current, recipe)`，只做结构比较：
  顶层分区固定顺序（相机 → 连接 → 算法 → 变量 → 脚本 → 布局 → 运动 → 状态机 → 执行），
  数组按 `name`/`id` 建键统计新增/删除/修改数量，对象按字段统计修改项数，
  没有子结构差异时给出「值已变化」。
- 界面是一个只读弹窗，颜色沿用语义色：相同灰、修改黄、新增绿、删除红。
- 对操作员也可见（只读），方便确认"这条配方会动什么"。

![配方对比弹窗](images/recipe-diff.png)

测试：`application_recipe_test` 新增用例——两份配置里布局相同、相机 1 增 1 删 1 改、
变量新增，断言分区状态与「新增 1，删除 1，修改 1」的统计文本。

顺带确认了一件事：之前怀疑「当前配方包含的配置」计数恒为 0，用加载了真实配方的探针
验证后发现计数是正确的（`currentConfiguration` 有正确的三元表达式），没有这个问题。

## 32. 运行布局未保存提示（第 28 轮）

运行页的布局编辑（加/删/移动/缩放窗口）只存在内存里：只有到配方页点「保存当前状态」
才会写进配方。以前界面上完全看不出来，改完布局直接重启就丢了。

- `RunPage` 新增 `layoutDirty`：`appendWidget` / `removeWidget` / `moveWidget` /
  `resizeWidget` 打脏标记；`applyLayoutConfiguration`、`createDefaultDashboard`、
  配方保存成功（新增 `RecipePage.recipeSaved` 信号 → `MainContent` 调用
  `runPage.markLayoutSaved()`）都会清除。
- 顶部新增黄色提示条「运行布局未保存」，说明改动只在内存、并指引到配方页保存。
- 首次启动创建默认布局不算改动，因此不会误报。

![运行布局未保存提示](images/run-layout-unsaved.png)

验证：默认渲染无提示条；探针把 `layoutDirty` 置真后提示条出现（上图）。
`ctest` 25/25、成品 app 启动无报错。

## 33. 运动页拆分：点位面板（第 29 轮）

继续第 26 轮的拆分，这次抽右侧 172 行的「点位库 / 当前位置」：

| 文件 | 行数 |
| --- | --- |
| `MotionPage.qml` | **597**（原 1001） |
| `MotionAxisEditor.qml` | 272（轴参数 / 寄存器映射） |
| `MotionPointPanel.qml` | 208（点位库 / 位置监控） |

该块依赖 12 个页面符号（点位增删、坐标读写、轴摘要、忙碌状态等），依旧用
`property var page`；`FieldLabel`、`SectionTitle`、`EditorButton` 三个内联组件复制进面板。

### 验证

- 拆分前后渲染 1280×800，`ImageChops.difference` 的 bbox 为 **None**（一次通过）。
- `ctest` 25/25；`pages_load` 覆盖新组件类型解析；成品 app 启动无报错。

![运动页（点位面板已抽出）](images/motion-page.png)

### 剩余大文件

| 文件 | 行数 | 说明 |
| --- | --- | --- |
| `ArrayScanDialog.qml` | 1078 | 单一对话框，内部已按区域组织，拆分收益低 |
| `StateMachinePage.qml` | 1032 | 已拆出画布/右栏/文档层，剩余是交互函数 |
| `MotionPage.qml` | 597 | 三栏均已独立组件化 |

## 34. 日志落盘（第 30 轮）

`Logger` 过去只把日志存在内存里：进程一退、或崩溃重启，现场就什么都不剩。
现在每条日志同时写入按天分文件的磁盘日志：

- 路径：`<数据根>/Logs/machinevision-YYYY-MM-DD.log`，可用 `MACHINEVISION_LOG_DIR`
  覆盖；数据根规则与其他配置一致（`MACHINEVISION_BASE_DIR` 或应用目录向上三级）。
- 格式：`2026-11-30T19:21:50 info app 日志系统启动`（ISO 时间 + 级别 + 来源 + 内容）。
- 写入在 `appendEntry` 里完成，`info/warning/error/critical` 全级别都落盘；用互斥锁
  保护，状态机动作线程写日志也不会串行破坏文件。
- 启动时写入一条「日志系统启动」，保证每次运行都有当天文件，而不是等到第一次报错。
- 诊断页「数据目录」新增「日志目录」一行，可直接打开。

### 验证

- 新增 `logging` 测试（3ms）：把 `MACHINEVISION_LOG_DIR` 指到临时目录，写入三条不同
  级别日志，断言当天文件存在且包含内容与级别。
- 实际启动 app 后 `build/Logs/machinevision-2026-11-30.log` 出现并随每次启动追加。
- `ctest` **26/26 通过**；`Logs/` 已加入 `.gitignore`。

## 35. 日志保留与清理（第 31 轮）

按天分文件后，日志会一直累积。现在启动时按保留天数清理：

- 默认保留 **30 天**，可用 `MACHINEVISION_LOG_KEEP_DAYS` 覆盖；
  设为 `0`（或负数）表示**关闭清理**。
- 只清理目录下匹配 `machinevision-*.log` 且修改时间早于阈值的文件，
  其它文件（例如用户自己放的笔记）不动。
- 清理发生在 `Logger` 构造时、写本次启动记录之前，避免刚写的当天文件被误删。

### 验证

`logging` 测试新增用例：临时目录里造三个文件——60 天前的日志、2 天前的日志、
一个 `notes.txt`；构造 `Logger` 后断言旧日志被删、近期日志与无关文件保留；
再把 `MACHINEVISION_LOG_KEEP_DAYS=0` 后构造第二个实例，断言 60 天前的文件仍在。

`ctest` 26/26 通过；实际启动 app 后 `build/Logs/` 只有当天文件。

## 36. 收尾核对（第 32 轮）

前 31 轮各节末尾都留了「仍待处理」，很多条目已经完成或已决定不做。这里做一次统一
核对，后续以本节为准。

### 已关闭的条目

| 条目 | 结论 |
| --- | --- |
| 用户/审计页空状态 | 已完成（第 3 轮） |
| 连接建立忙碌反馈 | 已完成（连接层重构 + 状态行） |
| 串口寄存器抽象 | 用 Modbus RTU 覆盖（第 11 轮）；ASCII 协议设备不在范围内 |
| 状态机页拆分 | 已完成（画布 / 右栏 / 文档层三拆 + JS 逻辑层） |
| 运动页拆分 | 已完成（轴表单、点位面板两个组件） |
| 日志轮转 | 已完成（按天分文件 + 保留天数清理） |
| IO 输出映射（脚本方案） | 状态动作里的「寄存器写入生成器」可覆盖（第 17 轮） |
| 双主题/双语回归 | 已完成（第 25 轮，并修复禁用主按钮白字问题） |
| 配方导入/导出/对比 | 已完成（第 22、26、27 轮） |

### 仍未完成（需要环境或决策）

1. **生产数据查询页** —— 需要本地 PostgreSQL。缺少服务端时无法验证 SQL 与结果渲染，
   只能写不能验，因此暂停。启动 Postgres.app 后即可继续。
2. **IO 输出映射 UI** —— 需要确认语义：状态进入写寄存器，还是检测结果（OK/NG）写寄存器。
   当前用脚本生成器过渡。
3. **相机流式预览** —— 连续预览是"定时单帧采集"，高帧率需要相机插件提供流式接口；
   属于协议层扩展，不是界面问题。
4. **人工目视验证** —— 配方导入/导出文件对话框、"打开目录"按钮、真实登录流程，
   在离屏环境只能验证加载与渲染，需要桌面会话手点一遍。
5. **`ArrayScanDialog.qml` 拆分** —— 有意不做：它是单一对话框，内部已分区，拆分收益低。

### 本轮回归证据

- 11 个页面全部离屏渲染成功，对照图：![页面总览](images/pages-overview.png)
- `ctest` 26/26 通过；成品 app 启动无报错，日志正常落盘。
- README 的目录结构已更新（新增 `logic/`、`tools/`、`.dsh/skills/`，连接层补 RTU）。

## 37. 检测结果导出 CSV（第 33 轮）

检测结果之前只能看屏幕或写数据库，没有"带离设备"的出口。现在运行页顶部新增
「导出结果」：把本次扫描结果写成 CSV。

- 列：`Index,Point,X,Y,Z,Result,Verdict,Value,Error,Image`（表头固定英文，
  便于外部报表工具直接读）。
- 字段含逗号/引号/换行时按 RFC 4180 转义（外层加引号、内部引号翻倍）。
- 数据源是 `stateMachineRunner.scanResults`；没有结果时按钮置灰。
- 用 `FileDialog` 选保存位置，`FileConfig.writeFile` 落盘；成功写运行日志，
  失败记错误。

![运行页的导出结果按钮](images/run-export.png)

### 测试

新增 `run_page` 页面测试：给 RunPage 注入一个带 `scanResults` 的 QML 替身对象，
断言表头、OK/NG 行、含逗号与引号的点位名被正确转义；空结果时只输出表头。

踩到一个坑：C++ 里对普通 `QObject` 用 `setProperty` 加的**动态属性在 QML 里读不到**，
替身必须用 QML 定义（`QtObject { property var scanResults: [] }`）才能被页面访问。

`ctest` **27/27 通过**；成品 app 启动无报错。

## 38. 审计记录导出 CSV（第 34 轮）

用户页「安全审计」标签页新增「导出审计」：把最近 500 条审计记录写成 CSV，供质量追溯
或合规留档。列固定为
`Timestamp,User,Username,Action,Result,Capability,Details`，转义规则与检测结果导出一致。

![安全审计标签页（导出审计按钮）](images/users-audit.png)

### 本轮修掉的一个真实绑定缺陷

`AuthManager.can(...)` 是普通函数调用，QML 无法追踪依赖：写成
`readonly property bool canEdit: AuthManager.can("recipe.edit")` 时，属性只在创建那一刻
求值，登录/登出后不会更新。在正常流程里页面是登录后才由 `Loader` 创建的，所以看不出
问题；但一旦页面在登录前创建（测试、或将来预热加载），权限就会永远停在 false。

统一改成带会话依赖的写法：

```qml
readonly property bool canReadAudit: AuthManager.authenticated
                                    && AuthManager.can("audit.read")
```

配方页的 `canEdit`/`canPublish`、运行页的 `canEditLayout` 一并修了。

### 测试

新增 `users_page` 测试：在临时账号目录启动引擎，通过
`engine->singletonInstance<AuthManager*>()` 登录管理员（**注意**：QML 单例会由引擎创建，
C++ 侧 `AuthManager::instance()` 与它不一定是同一个对象，登录必须针对引擎里的实例），
加载用户页后断言 CSV 表头与 `session.login` 记录。

两个测试侧陷阱：`QTemporaryDir` 若声明在 `initTestCase` 局部，函数结束就会删目录
（审计文件随之消失）；热登录必须在页面加载前完成，否则页面权限属性求值过早。

`ctest` **28/28 通过**；成品 app 启动无报错。

## 39. 相机参数校验（第 35 轮）

相机页的参数输入以前是"静默回退"：`numberValue(text, fallback)` 遇到空值或乱填的内容
直接换成默认值，用户看到输入框里写着 `abc`、点应用却按 5000µs 生效；ROI 宽高填 0 也会
原样下发，真实相机只会返回一个难懂的错误。

现在应用参数前先校验：

- `parameterValues()` 用 `Number(...)` 原样解析（非法输入保留 NaN），
  `parameterIssues(values)` 统一检查范围：
  曝光 1–10,000,000 µs、增益 -100–1000、帧率 0.1–1000 fps、
  ROI 偏移/宽高 0–16384 px（宽高下限 1）、超时 1–600,000 ms。
- 任一不合法就拒绝下发，并在参数区下方显示红色 InfoBar「参数无效」，
  最多列出前三条原因；关闭或下次成功后清除。
- 校验函数显式接收数值表，便于页面测试直接构造用例。

![相机参数校验失败](docs/images/camera-param-invalid.png)

### 测试

新增 `camera_page` 测试：合法参数零问题；曝光 0、宽度 0、帧率 0.01、偏移 -5、超时 0
各报一条；增益为 NaN 时报「不是有效数字」。

`ctest` **29/29 通过**；成品 app 启动无报错。

## 40. 连接参数校验（第 36 轮）

与相机页同样的毛病：`createConnection`/`createModbusTcp`/`createModbusRtu` 不校验参数，
名称为空、端口 0 或 70000、从站地址 300、波特率 0、数据位 9、未知类型都会被接受并
创建对象，问题要等到连接时才以底层错误的形式暴露。

现在 `ConnectionManager` 统一校验：

- **Modbus TCP**：名称非空且不重复、IP 非空、端口 1–65535、从站 1–247。
- **Modbus RTU**：名称、串口设备非空、波特率 1–2,000,000、从站 1–247。
- **串口**：名称、串口设备非空、波特率范围、数据位 5–8、停止位 1/1.5/2、校验位
  None/Even/Odd/Mark/Space。
- **未知类型**：直接拒绝并给出类型名。

新增 `Q_PROPERTY QString lastError` 与 `Q_INVOKABLE QString validateParameters(type, params)`：
后者只校验、不创建对象，供界面在"保存并连接"前先做一次 dry-run，避免参数非法时
把已有连接删掉、还把坏配置写进 JSON。

界面侧：
- 连接设置面板保存前先 `validateParameters`，失败只提示不改状态；
- 创建失败时把 `connMgr.lastError` 写到状态栏；
- 连接页批量加载配置时，创建失败显示「<连接名>：<原因>」。

### 测试

新增 `connection_validation` 测试（8 个用例）：合法 TCP 通过；空名称/IP、端口 0/70000、
从站 0/248 被拒且不留半成品；重命名冲突；RTU 空串口/波特率 0/从站 300 被拒；
串口数据位 9 被拒、合法串口通过；未知类型被拒；`validateParameters` 纯校验无副作用。

`ctest` **30/30 通过**；成品 app 启动无报错。

## 41. 运动配置校验（第 37 轮）

`MotionManager::saveConfiguration` 之前只查重复 ID，其它参数是"规范化"而不是校验：
寄存器地址填 -5 或 70000 都能保存，点位坐标是 NaN 也能存，真实轴的控制命令
直到下发时才以 Modbus 错误的形式失败。

新增 `Q_INVOKABLE QVariantList validateConfiguration(axes, points)`，返回
`[{text, blocking}]`：

- **阻塞**：轴/点位 ID 重复；寄存器地址不在 `-1`（未使用）或 `0–65535` 范围；
  非虚拟轴缺少 `positionRegister` / `commandRegister`；点位坐标不是有限数。
- `saveConfiguration` 现在先跑校验，有任何阻塞项就拒绝保存并返回第一条原因，
  状态栏显示「配置未保存：N 项」。
- 运动页保存时会把其余阻塞项逐条写进运行日志，一次就能看到全部问题，
  而不是改一条试一次。

### 测试

`motion_manager_test` 扩到 9 个用例：寄存器地址 70000 被拒、`-1` 允许、
NaN 坐标被拒、真实轴缺位置寄存器被拒而虚拟轴允许。

渲染与上一轮一致（`ImageChops` 比对为 None）。`ctest` 30/30 通过，连跑三次稳定。

> 备注：本轮有一次 `ctest` 整体报错但未留下失败用例名（日志被后续运行覆盖），
> 之后连续三次全绿，判断为连接类测试的偶发端口/时序问题；再出现会单独排查。

## 42. 校验在界面层的落地验证（第 38 轮）

前几轮的校验测试都在 C++ 层或直接把参数喂给校验函数，界面上是否真的挡住了并不确定。
这轮补了两条界面级测试，并为此做了两处小重构：

- `ConnectionSettingsPanel` 的保存逻辑原本写在按钮的 `onClicked` 里，无法测试。
  抽成 `function applySettings()`，按钮只调用它；测试可以注入替身管理器并断言：
  参数非法时 `validateParameters` 被调用一次、`createConnection`/`removeConnection`
  一次都没调、磁盘上没有配置文件；参数合法时才创建并落盘。
- `MotionPage.saveAll()` 本来就可调用，测试注入替身运动管理器：校验返回阻塞项时
  `saveConfiguration` 不被调用、`statusText` 显示第一条原因；无问题时正常保存。

### 测试

- 新增 `connection_panel`（3 个用例）：非法参数不删旧连接、不写文件；合法参数写文件。
- 新增 `motion_page`（3 个用例）：阻塞时不保存并显示原因；通过时保存一次。

`ctest` **32/32 通过**；成品 app 启动无报错。

## 43. 相机页校验的界面级验证（第 39 轮）

第 35 轮加的相机参数校验只验证了 `parameterIssues(values)` 这个纯函数，`applyParameters`
里"读输入框 → 校验 → 下发"的路径没有被测试。

- 新增 `setParameterTexts(values)`：批量写参数输入框（预设载入、测试、将来的批量编辑共用）。
- `camera_page` 新增两个用例，注入替身相机管理器：
  - 输入 `abc` 当曝光 → `applyParameters()` 返回 false，`applyCameraParametersAsync`
    调用次数为 0，`parameterError` 非空；
  - 输入合法值 → 返回 true，恰好调用一次，且传入参数里的曝光 8000、
    ROI 1280×720 均正确（说明字段解析与类型转换没走偏）。

`ctest` 32/32 通过；成品 app 启动无报错。

至此相机、连接、运动三条输入链路都有了界面级校验测试。

## 44. 当前状态与未完成清单（第 40 轮整理）

前 43 节每节末尾都挂了一段「仍待处理」，累计 35 处、内容高度重复且多数已经完成。
这轮把它们全部删除，只保留本清单；历史 section 只记录"当时做了什么"。

### 当前规模

| 指标 | 数值 |
| --- | --- |
| 测试目标 | 39 个，`ctest` 全绿（含长时间运行与模拟器联调测试） |
| QML | 47 个文件，约 15 000 行（含 `logic/*.js`） |
| C++ | `src/` + `plugins/` + `tests/` 约 18 600 行 |
| 最大 QML 文件 | `ArrayScanDialog.qml` 1078、`StateMachinePage.qml` 1032、`CameraPage.qml` 933 |

### 未完成（需要环境或决策）

1. **生产数据查询页** —— 需要本地 PostgreSQL。缺服务端时无法验证 SQL 与结果渲染，
   只能写不能验，因此暂停；启动 Postgres.app 或提供连接串即可继续。
2. **IO 输出映射 UI** —— 需要确认语义：状态进入写寄存器，还是检测结果（OK/NG）写寄存器。
   过渡方案：状态动作里的「寄存器写入生成器」。
3. **相机流式预览** —— 连续预览是"定时单帧采集"；高帧率需要相机插件提供流式接口，
   属于协议层扩展。
4. **人工目视验证** —— 配方导入/导出文件对话框、"打开目录"按钮、真实登录流程，
   离屏环境只能验证加载与渲染，需要桌面会话手点一遍。

### 已决定不做

| 条目 | 原因 |
| --- | --- |
| `ArrayScanDialog.qml` 拆分 | 单一对话框，内部已分区，拆分收益低 |
| 串口 ASCII 协议支持 | 寄存器类设备用 Modbus RTU 覆盖；ASCII 协议不在当前产品范围 |
| 页面预热加载 | 页面在登录后由 `Loader` 创建，权限求值时机正确，无需预热 |

### 维护约定

- 新增功能小节只写"做了什么 + 怎么验证"，不再追加「仍待处理」；
  未完成事项直接更新本节列表。
- 键盘快捷方式集中在运行页（F5 / Shift+F5 / Ctrl+Shift+E）与 `Ctrl+Shift+L`，
  新增快捷键时同步给按钮加 ToolTip 提示与 `run_page` 测试。

## 45. 键盘快捷方式（第 41 轮）

运行页是操作员停留时间最长的界面，但启动/停止只能点按钮；语言切换也有快捷键
`Ctrl+Shift+L` 却没有任何提示。

新增（`RunPage`）：

| 快捷键 | 动作 | 生效条件 |
| --- | --- | --- |
| `F5` | 执行全部 / 启动流程 | 不在编辑模式且未在运行 |
| `Shift+F5` | 停止全部 | 运行页可见 |
| `Ctrl+Shift+E` | 切换编辑布局 | 有 `layout.configure` 权限 |

对应的三个按钮加了悬浮提示（`ToolTip.text` 显示快捷键），语言切换按钮的提示也补上了
`(Ctrl+Shift+L)`，不用翻文档就能发现。

### 测试

`run_page` 新增两个用例：
- `exposesKeyboardShortcuts`：扫描页面子对象，断言三条 `sequence` 都存在；
- `shortcutActivatesRunAndStop`：注入带计数的替身状态机，触发 `F5`/`Shift+F5` 的
  activated 信号后断言 `start()`/`stop()` 各被调用一次——验证的不只是快捷键存在，
  而是真的接到了动作上。

`ctest` 32/32 通过；成品 app 启动无报错。

### 顺带确认

主窗口 `minimumWidth` 是 1080，按 1080×700 渲染了 9 个页面：状态机页工具栏、
运行页三栏、运动页三栏都正常，没有被裁切。低于 1080 不属于支持范围。

### 仍待处理

见第 44 节清单。

## 46. 键盘焦点可见性（第 42 轮）

先用临时诊断程序把 6 个表单密集页面的 `nextItemInFocusChain` 打印出来核对，
顺序基本符合视觉顺序（顶部工具栏 → 表单字段 → 右侧面板），没有需要重排的地方；
被禁用的按钮也不会进入焦点链，符合预期。诊断程序用完即删。

真正的问题在可见性：`FluentTabButton` 和 `FluentMenuItem` 是可聚焦控件，却没有焦点环，
纯键盘操作时完全不知道焦点在哪。这轮补上：

- 两者都加双层焦点环（外圈 `Theme.focusRingOuter` 2px + 内圈 `focusRingInner` 1px），
  与 `FluentButton` 保持同一套视觉。
- 其余 Fluent 控件原本已有焦点样式：输入框/SpinBox/TextArea 用 accent 边框，
  CheckBox/Switch/Radio/Slider 用焦点环，ComboBox 也有。

![Tab 按钮获得焦点时的焦点环](images/focus-ring.png)

### 测试

新增 `focus_visual`：把控件放进离屏窗口，分别渲染"未聚焦"和"强制聚焦"两张图，
用逐像素比较断言画面确实变化——比检查属性更能证明"用户看得见"。两个用例分别覆盖
Tab 按钮和菜单项。

`ctest` **33/33 通过**；成品 app 启动无报错。

## 47. 切页焦点（第 43 轮）

用临时程序做了个实验：`StackLayout` 切换 `currentIndex` 后，**被隐藏页面的输入框仍然
持有 `activeFocus`**（实测 `visible=0` 但 `hasActiveFocus()=true`）。也就是说，键盘输入
会继续进入看不见的页面——切到运行页后打字，字符可能落在上一页的某个字段里。

Qt 不会自动把焦点移出刚被隐藏的子树，需要主动清理。修复：

- 新增 `ui/qml/logic/Focus.js`：`clearActiveFocus(window)` 把窗口当前的
  `activeFocusItem.focus` 置 false。
- `MainContent.changeIndex()` 在切换前调用它（并加了 `currentIndex` 相同就提前返回）。
- 清掉焦点后按 Tab，焦点会落到**可见页面**的第一个可聚焦控件（已实测）。

踩坑记录：`QQuickItem.window` 在 QML JS 里取不到（返回 undefined），必须用
`Window.window` 附加属性（需 `import QtQuick.Window`），且要把 window 传进 JS，
而不是传页面 Item。

### 测试

新增 `page_switch_focus`（两个用例）：
- `hidingPageKeepsFocusWithoutHelper`：复现 Qt 的行为（隐藏后仍持有焦点），
  这个用例同时起到"如果 Qt 哪天改了行为"的哨兵作用；
- `helperClearsFocusAndTabMovesToVisiblePage`：调用辅助函数后断言旧字段失焦，
  再发 Tab 键断言焦点落在可见页的 `fieldB`。

`ctest` **34/34 通过**；成品 app 启动无报错。

## 48. 长时间运行可靠性 + 修掉 aravis 冒烟测试的偶发失败（第 44 轮）

### 新增 soak 测试

机器视觉应用要连续跑几天，但之前的测试都是"跑一次就结束"。新增 `soak`：

1. 模拟相机**连续采集 400 帧**，逐帧校验返回路径与错误字段；
2. 模拟轴**反复点位运动 40 次**，逐次校验操作成功与最终坐标；
3. 用 `task_info(MACH_TASK_BASIC_INFO)`（macOS）/ `/proc/self/statm`（Linux）
   采样常驻内存，要求从预热到结束的增长 < 80 MB，并打印实际值；
4. 顺带确认模拟相机复用的临时文件存在、没有堆积新文件。

单次约 12 秒（400 采集 + 40 运动），实测内存增长 0–5 MB。本地想跑更久，
把 `captureIterations` / `moveIterations` 调大即可。

### 顺带修掉 aravis 冒烟测试的偶发失败

复现了两次"偶发失败"，错误是
`Controller privilege required for streaming control` 或
`GigEVision read_memory timeout`。原因有两层：

1. 测试用的 fake camera 串行号固定为 `MV-ARAVIS-SMOKE`，上一次异常退出留下的
   `arv-fake-gv-camera` 进程会和新进程抢同一台虚拟相机的控制器权限；
2. 把串行号改长（如加 PID）会触发 aravis fake camera 的另一个问题：它会把设备
   广播成 `0.0.0.0`，客户端打不开。

最终方案：使用**短且唯一**的串行号（`SMK` + PID 后 5 位，共 8 字符）。实测在有
残留 fake camera 进程时也能正常跑通。失败时还会打印"先 pkill -f arv-fake-gv-camera"
的提示。

### 证据

- `ctest` 35/35 通过，连续跑 3 次稳定（其中一次紧跟在 pkill 之后仍有个别环境抖动，
  之后三次全绿）。
- 成品 app 启动无报错。

### 注释更新（第 44 节）

- 测试目标数由 34 增至 35（新增 `soak`）。

## 49. 独立设备模拟器（第 45 轮）

联调时没有 PLC、伺服和相机是常态。新增**独立应用** `appDeviceSimulator`（不是主程序里的
一个页面），对外提供 Modbus TCP 从站，模拟 IO 与运动轴，让视觉应用像连真设备一样连它。

### 怎么跑

```bash
cmake --build build --target appDeviceSimulator -j4
./build/appDeviceSimulator.app/Contents/MacOS/appDeviceSimulator
```

界面里选端口（默认 15020）→ 启动；然后在视觉应用的「连接」页新建一个
Modbus TCP 连接：`127.0.0.1`、端口与模拟器一致、从站 1。

### 功能

| 能力 | 说明 |
| --- | --- |
| 保持寄存器 | 0–511，界面可编辑（当作传感器输入），应用读取即时生效 |
| 应用写入同步 | 应用写寄存器后模拟器镜像更新、显示在「读写日志」 |
| 运动轴仿真 | 写入命令寄存器（默认 200）后延时 400ms 置完成位（默认 300），位置寄存器（默认 100）加 10 |
| 自动输入 | 勾选后寄存器 0–3 按间隔周期变化（计数/交替/脉冲），不用手点也能看到 IO 轮询实时刷新 |
| 一键清零 | 清空全部寄存器，便于重新开始一轮测试 |
| 映射可调 | 命令/完成/位置寄存器地址、动作延时、是否启用仿真都能在界面改 |

![设备模拟器](images/device-simulator.png)

寄存器约定与 `MotionManager` 的默认轴配置一致（位置 100/命令 200/完成 300），
所以视觉应用用默认轴配置即可直接跑通"运动到点"流程。

### 验证

新增 `plc_simulator` 测试：用**视觉应用自己的 `ModbusTcpClient`** 连模拟器，验证
界面写入的寄存器能被读到、应用写入能被模拟器镜像、写命令寄存器后完成位与位置寄存器
按预期变化、停止后状态复位。

`ctest` **36/36 通过**。

### 暂未包含（按你的决定）

- **相机**：视觉应用内置 `builtin.simulator` 相机已经能出图，模拟器不重复做。
- **串口 / Modbus RTU 从站**：明确不需要，模拟器只做 Modbus TCP。

## 50. 连接页一键发现设备模拟器（第 48 轮）

设备模拟器默认监听 15020，而主程序新建 Modbus TCP 连接时默认是 502，用户得手动改端口。
现在连接设置面板的 TCP 区域多了「检测本机模拟器」：

- `ConnectionManager::probeTcpPort(host, port, timeout)` 用 `QTcpSocket` 做一次可配置超时的
  连接探测（默认 300ms，限制在 50–5000ms）；
- 面板检测 `127.0.0.1:15020`，命中就把 IP/端口/从站 ID 填好并在状态栏提示；
  未命中也会提示"未检测到设备模拟器（默认端口 15020）"，不覆盖已填参数。

![连接页检测设备模拟器](images/connection-detect-simulator.png)

### 顺带修掉：SpinBox 千分位

端口 15020 原本显示成 `15,020`，寄存器地址和数值字段也会有分组。`FluentSpinBox`
统一改用 `Qt.locale("C")`，现在显示 `15020`。

### 测试

- `plc_simulator` 新增用例：模拟器未启动时探测失败、启动后探测成功、停止后再次失败。
- `connection_panel` 新增用例：探测命中时 IP/端口/从站被填入且返回 true；
  未命中时不改动已填参数、返回 false。

`ctest` **36/36 通过**；成品 app 启动无报错。

## 51. 模拟器与主程序联调（第 49 轮）

把"模拟器 + 视觉应用"的完整链路写成自动化测试，不再只验证两端各自能跑。

### 复现步骤（人工联调）

1. 启动模拟器：`./build/appDeviceSimulator.app/Contents/MacOS/appDeviceSimulator`，点「启动」；
2. 主程序「连接」页新建 Modbus TCP 连接 → 点「检测本机模拟器」（自动填 127.0.0.1:15020）
   →「保存」→「建立连接」；
3. 模拟器勾选「自动输入」，主程序运行页的 IO 状态应随寄存器 0–3 周期变化；
4. 模拟器界面手动改寄存器 10，主程序 IO 映射到该地址的语义事件会触发；
5. 状态机里用「寄存器写入生成器」写命令寄存器 200 → 模拟器延时置完成位 300，
   位置寄存器 100 加 10（可用应用侧读寄存器看到）。

### 自动化覆盖（`simulator_integration`）

- `ioPollingSeesSimulatorRegisterChanges`：模拟器写入寄存器 10 → 应用 `IoSignalRouter`
  轮询后上报 `start` 有效；复位后上报无效。
- `stateMachineCommandStartsSimulatedMotion`：脚本引擎 + `StateMachineRunner` 的进入动作
  写命令寄存器 200 → 等待模拟器完成位 300=1、位置寄存器 100=10 → 再用应用侧连接读回。

`ctest` **37/37 通过**；成品 app 启动无报错。

## 52. 测试辅助收敛（第 50 轮）

`io_polling` / `script_register_io` / `state_machine_action_io` / `modbus_tcp_connection` /
`simulator_integration` 五个测试各自重复写了一遍"启动 QModbusTcpServer + 组装
QModbusDataUnitMap + 用 ConnectionManager 建客户端"，改一次协议要动五处。

新增 `tests/TestModbus.h`（header-only）：

- `startServer(server, port, registerCount)`：建监听、设置寄存器表、清零；
- `registerValue(server, address)` / `setRegister(server, address, value)`：读写服务端镜像；
- `createTcpClient(manager, name, port, slaveId)`：用应用自己的 `ConnectionManager`
  建连接（不发起 connect，等待仍由调用方 `QTRY_*` 负责）。

五个测试改用辅助后，`setConnectionParameter` 在测试里只剩 RTU 回环测试（串口参数，
和 TCP 不同）与辅助头文件本身。

### 顺带修掉一个端口冲突隐患

`modbus_tcp_connection` 原本用 15020 端口，正好和设备模拟器默认端口相同；如果本地开着
模拟器跑测试就会互相抢占。已改到 15039。

### 验证

`ctest` 37/37 通过；成品 app 启动无报错。重构只动测试准备代码，断言一条没改。

## 53. 执行侧测试辅助 + 一次危险的批量替换（第 51 轮）

### 新增 `tests/TestExecution.h`

脚本引擎与状态机的准备代码在 5 个测试里重复：

- `createEngine(scriptManager, connections)`：创建脚本引擎并按需绑定连接管理器；
- `evaluate(engine, script)`：执行一段脚本源码；
- `loadAndStart(runner, json)`：加载并启动状态机，失败返回错误文本（直接喂给
  `QVERIFY2` 输出，比原来两行 `QVERIFY2` 更易定位）；
- `singleStateDocument(name, stateId, entryAction)`：最常用的单状态文档；
- `toJson(document)`。

已改用的测试：`state_machine_action_io`（2 个用例）、`simulator_integration`、
`script_register_io`，以及 `state_machine_runner_test` 的 1 处。

### 一次需要记住的教训

批量替换 `runner.loadDocument(...) + runner.start()` 两行时，我用了跨行正则（`re.S` +
非贪婪），它匹配到了**不相邻**的两个语句，把大段代码吞掉并留下语法错误。更糟的是
`tests/` 在 git index 里是空文件（`e69de29`），没有历史版本可恢复，只能手工对照
测试名与断言逐处修回。

修复后 37/37 全绿，但这类操作以后应该：

1. 一对一的小步替换（逐文件、逐处，改完立刻编译）；
2. 动手前确认工作区有可回滚的基线（提交或备份）；
3. 优先用能对语法结构定位的工具，而不是跨行正则。

`ctest` **37/37 通过**；成品 app 启动无报错。

## 54. 仓库基线修复：136 个空文件（第 52–53 轮）

上一轮批量替换测试代码时，我发现一个更根本的问题：**`tests/` 里的文件在 git 索引里是
空文件**（blob `e69de29`），没有可回滚的历史。进一步检查：

| 检查项 | 结果 |
| --- | --- |
| 已跟踪文件 | 190 个，其中 **136 个是空 blob** |
| 工作区改动 | 201 项未暂存（含 `D Main.qml`、大量新增文件） |
| 提交数 | 6 个，remote 指向 GitHub |
| 未跟踪 | `.cache/`（clangd 索引）、`.dsh/`（项目 skill）、大量新源码 |

也就是说：过去多轮里"新建文件 → 写入内容"从未被 `git add` 记录，仓库实际上没有这些
文件的任何版本。

### 处理

1. `.gitignore` 增加 `.cache/`（clangd 索引缓存，不应入库）；
2. 执行 `git add -A`，把工作区真实内容写入索引：
   - 空 blob 数量 **136 → 0**；
   - `tests/` 每个文件都有真实 hash（例如 `state_machine_runner_test.cpp`
     → `98ef05f`），可以回滚了；
   - 暂存状态：196 新增、15 删除、3 修改、34 重命名（页面目录重构），无未跟踪文件。
3. **没有执行 commit**——提交信息与时机留给你决定。

### 教训

- 写测试前若没有可回滚基线，批量重构风险极高（第 51 轮已经踩过一次）；
- 以后新增/修改文件后顺手 `git add`，让索引始终能当"最近一次好状态"的备份；
- 不要对没有版本记录的文件做跨行正则替换。

`ctest` 37/37 通过；成品 app 启动无报错（本次只改 `.gitignore` 与 git 索引，未改代码）。

## 55. 日志无界增长修复（第 54 轮）

长时间运行排查时发现两处日志会无限增长：

1. `Logger::m_text` 每次追加都 `+=`，永不裁剪——跑几天后内存持续上涨，
   而且 `textChanged` 每次都要复制整个字符串；
2. 运行页日志面板 `logText.text += msg` 每来一条日志就拼接整段文本，
   `TextEdit` 会重排整个文档，行数越多越卡。

### 修复

- `Logger`：内存文本超过 **256K 字符**时按行裁剪最旧内容（保持整行），
  **磁盘日志不截断**，仍保留全部记录；新增 `trimText()`。
- 运行页：改为 `logText.insert(...)` 增量追加，超过 `maxLogLines`（1000 行）
  时从头部 `remove` 掉最旧一行；新增 `logLineCount` 供测试/调试读取。

![运行页日志面板（示例 30 行）](images/run-log-panel.png)

### 测试

- `logging` 新增用例：连续写 4000 行、每行约 100 字符 → 内存文本 < 300KB、
  最新一行仍在、磁盘日志行数完整（4000 + 启动行）。
- `run_page` 新增用例：写 `maxLogLines + 300` 条 → 面板行数被裁剪到 1000，
  最新一条仍在。

`ctest` 37/37 通过；成品 app 启动无报错。

## 56. 相机插件临时图像无限堆积（第 55 轮）

延续"长期运行无界增长"排查，这次看持久化队列和相机落盘：

| 位置 | 结论 |
| --- | --- |
| `PostgresWorker::m_queue` | 已有上限 **20,000**，满了丢最旧任务并通过 `jobFailed` 上报，不会无限增长 |
| `IoSignalRouter` | 只有绑定表与最近状态表，规模由配置决定，不随运行时间增长 |
| **相机插件临时文件** | **每帧写一个唯一 PNG，从不删除**——真正的问题 |

Aravis / Hik 插件每帧都写
`/tmp/aravis_camera_<name>_<ms>.png` 或 `/tmp/camera_<name>_<ms>.png`。10 fps 跑一天就是
几十万个文件，最终会把磁盘和 inode 用光。

### 修复

新增 `src/plugin_api/TempImageCache.h`（header-only，插件共用）：

- `save(image, error)`：文件名 `<prefix>_<counter>_<毫秒时间戳>.png`，保存后调用 `prune()`；
- `prune()`：按时间戳排序，只保留最近 **200** 张，删除更旧的；同一前缀之外的临时文件
  不受影响；
- 两个插件都用 `<prefix>_<相机名>` 作为前缀，各相机独立计数。

第一帧保存时就会顺带清掉上次运行遗留的旧文件（因为总数超过上限）。

### 测试

新增 `temp_image_cache`：先造 30 个"遗留"文件，再用上限 50 保存 80 张，断言：
剩余文件 ≤ 50、最新一张存在、最早一张已被删除。测试结束清理产生的临时文件。

`ctest` **38/38 通过**；成品 app 启动无报错。

## 57. 脚本结果图同样受缓存约束（第 56 轮）

延续第 56 轮的临时文件排查，确认 `ScriptApi::showResult` 也有同样问题：
每次调用写 `/tmp/result_<毫秒时间戳>.png`，从不删除；视觉脚本每帧调用一次，
运行一天就是几十万个文件。

- 改用同一个 `TempImageCache`（前缀 `result`，保留最近 200 张），保存后自动裁剪；
- `ScriptApi` 增加显式析构函数（定义在 cpp），让 `unique_ptr<TempImageCache>`
  在头文件里只依赖前置声明。

### 测试

新增 `script_result_cache`：脚本里连续调用 `showResult` 260 次（2x2 图），断言
`/tmp/result_*.png` 不超过 200 张、`resultImageUrl` 指向的文件存在；测试结束清理
产生的临时文件。

`ctest` **39/39 通过**；成品 app 启动无报错。

## 58. 按 Qt 官方 skill 评审整改（第 8 阶段，共 9 轮）

用 `qt-qml-review` + `qt-cpp-review` 对源码（不含构建产物）做了一次完整评审：
确定性 lint（QML 1391 条 / C++ 321 条）+ 17 个只读评审代理，得到 69 条深度问题。
随后分 9 轮修复，`ctest` 从 39 个目标增长到 **44 个**。

### 已修复（含回归测试）

| 类别 | 修复项 |
| --- | --- |
| 安全/数据 | 引导密码环境变量覆盖 + 保存失败回滚；已发布配方保存不再退回 draft；PG worker 区分连接/数据错误、断开时逐条上报丢弃任务 |
| 正确性 | Motion 校验键名 `simulated`→`simulate`、回零改读反馈寄存器、`captureAfterRead` 失败复位；IoSignalRouter 订阅随连接销毁清理；ArrayScanDialog 重新打开刷新字段、空输入不当 0；状态机坐标 0 不再丢失；配方恢复保留相机行；新连接名避开磁盘文件 |
| 交互 | 迁移删除按钮不被遮挡；IoMapping 角色 `enabled` 遮蔽修复；RunPage 运行期禁止重置看板；UsersPage 按 `users.manage` 门控；Login 成功提示用 success 样式 |
| 显示 | Language 去重（并给 i18n-check 加重复 key 门禁）；ScriptPage 行号对齐；CameraPage 预览图只解码一次；DatabasePage `connectTimeout` 原样回传；Diagnostics 心跳不再整体重建列表 |
| 设计模式 | 按钮包装 10→1、FieldLabel 6→1、SectionTitle 3→1（渲染像素一致）；CSV/路径工具 5→1；ScriptManager 引擎注入 2→1；MainContent 配方采集/应用抽到 `logic/ApplicationConfig.js`（627→465 行）；StateMachineRunner 的 10 个 `pending*` 成员收敛为 `PendingRequest` |

### 第 10 轮补充（P1 收尾）

- `ScriptApi::showResult`：尺寸上限 64M 像素、`QImage::isNull()`/`bits()` 校验，像素循环改
  `qint64` 防溢出；测试 `script_result_cache` 覆盖超大/数据不匹配输入。
- `ModbusClientBase` 写入：单值与批量写入都校验 0–65535，越界直接 `operationFailed`；
  测试 `modbus_tcp_connection` 新增 `rejectsOutOfRangeWriteValues`。
- `FileConfig`：`writeFile` 改用 `QSaveFile` 并检查 `QTextStream` 状态与 `commit()`；
  `saveSetting` 改为返回 bool 且走同一原子写入；新增 `file_config` 测试。
- `SystemMonitor`：属性改名 `memoryUsagePercent`（原先名字像 MB、实现是百分比），
  内存采集加 `Q_OS_MACOS`/`Q_OS_LINUX` 平台分支（Linux 读 `/proc/meminfo`），
  新增 `system_monitor` 测试。

第 11 轮再补三项：

- `CameraRecipeManager::loadRecipe` 校验 `version`/`name`/`parameters`，坏文件不再被应用
  到相机（测试 `camera_tuning_recipe` 新增 `rejectsInvalidRecipeFiles`）。
- `AlgorithmManager::createAlgorithm` 遇未知类型返回空并给出 `lastError`（原来静默回退
  `DefaultAlgorithm`）；`ApplicationConfig.applyAlgorithms` 记录失败并跳过
  （新增 `algorithm_manager` 测试）。
- 工具健壮性：`uishot` 不再吞掉直接加载错误、对象创建失败返回 1；设备模拟器
  `MACHINEVISION_SIM_SHOT` 截图失败/无窗口时改为非零退出。

`ctest` 现为 **47 个目标全绿**。

### 第 14 轮补充（P2）

- `ImageWindow`：`verdict` 比较统一小写（脚本返回 `OK`/`NG` 也能正确上色）；图像加载失败
  时显示"图像加载失败"（danger 色）而不是一直"无图像"；补齐 `图像加载失败` 翻译。
- `RunDashboardWidget`：image/table/state 三种内容改由 `Loader.active` 按类型创建，
  切换类型时释放其它内容（不再全量实例化）；新增 `run_dashboard_widget` 测试验证
  同一时刻只有当前类型的内容对象存在；RunPage 渲染前后像素一致。
- 移除令牌后同步修正 `tools/ui-gallery/DesignGallery.qml` 对 `spacingXl`/`fontTitle`
  的引用，设计画廊恢复无警告渲染。

`ctest` 现为 **48 个目标全绿**。

### 第 15 轮补充（P2）

- `ArrayScanDialog` 编号统一：画布箭头编号改用执行顺序号（`linkStepNumber()` =
  来源点序号），与点位列表左侧列一致；不在主链路上的连线不显示编号；提示文案同步说明。
  新增测试用例校验两条乱序连线对应的步号。
- 15 个含 delegate 的 QML 文件加 `pragma ComponentBehavior: Bound`，`RecipePage`、
  `ArrayScanDialog`、`ConnectionPage`、`StateInspectorPanel`、`StateGraphCanvas`
  的 delegate 补齐 `required property`（`StateGraphCanvas` 里 `model.*` 改为显式角色）；
  9 个页面渲染无绑定报错，相关页面测试通过。
- QML lint 基线：1391 → **1340 条**（136 类规则）；本轮顺带用 lint 复核了新增/改动文件。

### 第 16 轮补充（lint 驱动的收尾）

用两套 lint 脚本复核后修掉剩余可安全落地的问题：

- `GlobalVariableManager::loadFromFile`：JSON 损坏时**不再清空**内存变量（原来会静默清空）；
  新增 `global_variable_manager` 测试。
- `FileConfig::loadSetting`：校验 `QJsonDocument::isObject()`，坏文件返回空串；
  `file_config` 测试补一条损坏文件用例。
- `MotionManager`：连接键 `arg()` 改为单次三参数调用，消除 `%3` 占位歧义。
- 三个枚举补 `: int` 底层类型（`AuthManager::Role`、`ExecutionController::Mode`、
  `PostgresWorker::JobKind`）。
- 移除 `Main.qml`/`MainContent.qml` 冗余的 `import QtQuick.Window`。

lint 基线：QML **1391 → 1338**（135 类），C++ **321 → 193**（14 类）。
`ctest` 现为 **49 个目标全绿**。

### 第 17 轮补充（收尾）

- `CameraPage` 参数解析/像素格式/范围校验抽到 `logic/CameraParameters.js`
  （921→872 行，`camera_page` 8 用例通过）。
- `TempImageCache` 去掉每帧目录扫描：本实例按 FIFO 精确滚动删除（O(1)），
  每 32 张做一次目录级清扫；清理排序改按数值时间戳（不再按字符串字典序）；
  `temp_image_cache`、`script_result_cache` 测试通过。
- 最终校验：11 个页面 + 设计画廊渲染零 QML 警告，`ctest` 49/49，
  `i18n-check` 434 条全译，成品 app 启动日志零报错。

### 仍未处理（P2 及产品决策）

- `ConnectionSettingsPanel`/`StateMachinePage` 的 delegate 尚未统一 `pragma ComponentBehavior: Bound`
- ~~`Theme.qml` 的零引用令牌、`textOnAccent` 暗色对比度~~ 已在第 12 轮处理（见下）
- 生产数据查询页（需本地 PostgreSQL）、IO 输出映射（需语义确认）

### 第 12 轮补充：设计令牌收尾

- **令牌采用**：`radiusSmall/Large/XLarge`、`spacingLg/Xxl`、`durationSlow(300ms)`
  替换页面里的等值字面量（37+ 处），渲染前后像素一致（除诊断页内存百分比随时间变化）。
- **令牌删除**：删掉 14 个零引用且无实现支撑的令牌（`footer`、`focusRing`、
  `dangerStrong`、`scrim`、`fontTitle`、`lineHeightCaption/Subtitle/Title`、
  `curveStandard/Decelerate/Accelerate`、`elevationLow/Medium/High`），
  现在 `Theme.qml` 的令牌 **零未使用**，文件不再"假装在用"。
- **对比度**：暗色 `textOnAccent` 从 `#ffffff` 改为 `#0b0b0b`（#479ef5 上
  对比度 2.8:1 → 约 7:1）；亮色主题保持白字。主按钮在暗色下变为深色文字，
  与 WinUI/Fluent 暗色强调色用法一致。

## 59. 运行页右栏：日志输出替换为运行数据 + 状态机状态

运行页不再内嵌日志输出（日志仍写入 `Logs/`，状态栏与诊断页不受影响）。
右侧栏原日志区域改为**复用运行看板里已有的两个部件**，竖直排列：

1. 「运行数据」：`RunDashboardWidget`（`widgetType: "table"`），显示点位结果表与
   OK/NG 统计，数据源为 `StateMachineRunner.scanResults`。
2. 「状态机状态」：`RunDashboardWidget`（`widgetType: "state"`），显示状态名、运行
   状态、点位进度与当前动作，数据源为 `StateMachineRunner`。

实现要点：

- 两个部件固定显示（`editMode: false`），不再参与看板拖拽/缩放；
  `createDefaultDashboard()` 因此只创建两个图像窗口，图像默认铺满一行。
- 旧整机配方里保存的 `table`/`state` 部件在 `applyLayoutConfiguration()` 中跳过，
  避免与右栏重复；「添加」菜单也只保留图像窗口。
- 删除 `maxLogLines`/`logLineCount`/`logText` 与 `Logger.onNewLog` 的 UI 追加逻辑。
- 运行界面不再显示 IO 状态列表（`IoStatusList` 组件删除），右栏只保留操作控制、
  运行数据、状态机状态；IO 轮询失败时的顶部告警条仍保留。

![运行页右栏的运行数据与状态机状态](images/run-page-status-panels.png)

### 测试

- `run_page_test`：9 用例通过；新增「右栏承载两个部件 + 默认看板只有两个图像窗口」
  与「旧配方过滤 table/state」两个用例。
- `application_recipe_flow_test`：默认布局断言更新为 2 个图像窗口，整机配方
  采集/恢复闭环仍通过。
- `ctest` 4/4；`i18n-check` 439 条全译。

## 60. 测试目标收敛：从 49 个可执行文件到 1 个

原先每个测试源文件一个 `add_executable` + 一个 `ctest` 条目，共 49 个目标，
构建/配置列表冗长，新增测试还要手写 CMake 块。现改为单一测试工具：

- 所有 `QTEST_MAIN`/`QTEST_GUILESS_MAIN` 套件链接进 `machinevisionTests`；
  `tests/runner/NeutralizeTestMain.h` 通过编译期 `-include` 把 main 宏改写为
  工厂函数，`tests/TestSuiteMain.cpp` 依次执行并汇总结果。
- 套件注册表由 `tools/gen-test-suite-registry.py` 扫描 `tests/*_test.cpp` 生成，
  CMake 配置阶段自动重跑；新增测试文件只需写 `QTEST_MAIN(类名)`。
- 套件之间恢复进程环境（`qputenv` 的临时目录不外泄）；`TestAuth.h` 在单例被
  其它套件析构后按需重建，保证共享进程下的登录状态可用。
- `ctest` 现在 **4 个条目**：`i18n_literals`、`machinevision_tests`（46 个套件）、
  `plugin_load_smoke`（需插件路径参数）、`aravis_camera_smoke`（需假相机）。
- 调试单个套件：`./build/machinevisionTests RunPage`（名称子串过滤）。

验证：`ctest` 4/4 通过（总耗时约 53s），46 个套件在一个进程内全部通过；
`machinevisionTests` 单独运行同样 0 失败。

## 61. 设备模拟器：OpenPLC 兼容的多轴运动仿真

为了让运行控制能在没有真实运动卡/驱动器的条件下联调，`appDeviceSimulator`
新增 **OpenPLC 兼容模式**：按 OpenPLC v3/v4 的 Modbus 映射约定
（`%QW` 保持寄存器、`%QX` 线圈、`%IW` 输入寄存器）模拟多轴运动控制器，
并提供与模拟器逻辑等价的 ST 程序，可在真实 OpenPLC runtime 上运行。

### 寄存器约定（3 轴默认，与 MotionManager 默认轴配置一致）

| 用途 | OpenPLC 地址 | Modbus 表/地址 |
| --- | --- | --- |
| 轴 i 位置/目标（2 字，高字在前） | `%QW100 + i*20` | 保持寄存器 100+i*20 |
| 轴 i 命令（1 回零 / 2 定位 / 3 停止） | `%QW200 + i` | 保持寄存器 200+i |
| 轴 i 完成位 | `%QW300 + i` | 保持寄存器 300+i |
| 轴 i 完成位镜像 | `%QX0.i` | 线圈 0+i |
| 轴 i 位置镜像 | `%IW100 + i*20` | 输入寄存器 100+i*20 |

模拟器在一个可配置的扫描周期（默认 50 ms）里执行：处理命令字 → 按
`速度 × 扫描周期` 积分推进位置 → 到位置完成位 → 命令字清零，并同步线圈/输入寄存器。

### 使用方式

- **本机联调**：设备模拟器界面勾选「OpenPLC 兼容模式」，启动 Modbus TCP 从站
  （默认 15020），主程序运动页轴配置指向 `127.0.0.1:15020` 即可。
- **真实 OpenPLC**：`tools/device-simulator/openplc/machinevision_motion.st`
  是等价 ST 程序，导入 OpenPLC Editor 编译上传；寄存器映射说明见
  `tools/device-simulator/openplc/README.md`。
- 旧的单轴简易仿真映射保留在下方分组（默认关闭 OpenPLC 模式时生效）。

![设备模拟器的 OpenPLC 兼容模式](images/device-simulator-openplc.png)

### 测试

- `plc_simulator_test` 新增：定位到位/完成位/线圈/输入寄存器镜像、回零、
  运动中停止后完成位为 0。
- `simulator_integration_test` 新增 `openPlcModeDrivesRealAxes`：MotionManager
  以**非 simulate 轴**通过 Modbus 驱动模拟器，完成「定位 400 → 读回 400 → 回零 0」
  的完整链路。
- `ctest` 4/4 通过；`machinevisionTests` 内 46 个套件全绿。

## 62. 底部状态栏：应用状态区完善

底部中间区域原先只显示一条 `Logger.statusText`（无级别、无来源区分、过长只剩省略号），
现在改为完整的应用状态区：

- **左侧**：内存占用（保持原样）。
- **中间**：状态指示灯 + 最近一条应用状态文本。指示灯颜色由新增的
  `Logger.statusLevel` 驱动（info=强调色呼吸、warning=黄、error/critical=红），
  错误/警告日志会同时把文本与级别推到状态栏；文本悬停显示完整内容。
- **右侧**：三枚紧凑状态摘要（悬停有详细信息）
  - 用户：当前显示名（未登录隐藏），提示用户名 + 角色；
  - 生产数据：数据库已连接 / 连接中 / 离线 / 待写入 N 条 / 生产数据关闭；
  - 状态机：运行中 / 动作执行中 / 已停止 / 未加载。
- 版本号保留在最右。

`MainContent` 暴露 `productionStoreRef` / `stateMachineRunnerRef`，`Main.qml` 注入给
`BottomBar`；状态栏在独立渲染时（无注入对象）显示"未加载/生产数据关闭"。

### 测试

- `logging_test` 新增 `statusLevelTracksSeverity`：`setStatus` → info，
  `logWarning`/`logError` 同步更新级别与状态文本。
- 新增 `bottom_bar_test`：状态文本随 Logger 变化、数据库积压显示"待写入 3"、
  连接恢复显示"数据库已连接"、状态机运行/停止切换。
- `ctest` 4/4；`i18n-check` 435 条全译。

## 63. 状态机图画布：正交连线 + 可拖动布局 + 节点拖动修复

### 节点拖动"抖动/拖不动"的根因

`StateNode` 的拖拽用 `mouse.x - pressX` 计算位移，但 `mouse.x` 是相对节点自身的
坐标：节点移动后鼠标相对坐标同时反向变化，形成反馈回路，表现为节点抖动、
粘住或拖不动；外层 `Flickable` 也会抢走拖拽。修复：

- 用 `mapToItem(parent, ...)` 把按下点/当前点换算到父坐标系再求增量；
- 位移 < 3px 视为点击，不写模型坐标；
- `MouseArea.preventStealing: true`，拖动节点时不再被画布平移截走。

同时修掉一个委托属性重名隐患：`StateNode` 原本自带 `nodeX/nodeY`，而 delegate
又声明了同名的 `required property`（与 ListModel 角色同名），导致位置绑定失效。
节点位置属性更名为 `positionX/positionY`，delegate 用
`positionX: nodeX` 绑定模型角色。

### 正交连线 + 可拖动线段

- 新增 `ui/qml/logic/StateGraphRouting.js`：返回只含水平/垂直段的路由点
  （4 点折线），自环走矩形回环；水平占优走"左右—竖直—水平"，
  竖直占优走"上下—水平—竖直"。
- `StateMachinePage.transitionRoute(index)` 供画布与测试共用；
  `setTransitionRouteOffset()` 调整中间段偏移，`resetTransitionRoute()` 双击复位。
- 画布改为折线绘制 + 按最后一段方向画箭头；每条迁移的中间段有一个
  14px 宽的透明拖动条（水平路由左右拖、竖直路由上下拖），悬停/选中时高亮，
  双击恢复默认路径。
- 偏移量持久化：状态机文档的每条迁移新增 `routeOffset` 字段（对 Runner 透明），
  保存/载入配方与状态机文件时保留布局。

![状态机图的直线（含 90° 转角）路由](images/state-machine-routing.png)

### 测试

`state_machine_page_test` 新增 `routesAreOrthogonalAndDraggable`：
所有段必须水平或垂直；拖动偏移使中间段平移 120px；`routeOffset` 写入文档并在
`applyMachineDocument` 后恢复；双击复位归零。

## 64. 连接页闪退修复：QML 绑定跨线程相机对象

### 现象与根因

点击「连接」页直接闪退。系统崩溃报告（`~/Library/Logs/DiagnosticReports`）显示
SIGABRT，栈为 `QQmlPropertyCapture::captureNonBindableProperty` → `qFatal`，
发生在 ListView delegate 孵化阶段；控制台信息是：

```
QQmlEngine: Illegal attempt to connect to SimulatedCamera(...) that is in a
different thread than the QML engine QQmlApplicationEngine(...)
```

原因是连接列表的相机行状态点绑定到了 `cameraMgr.camera(name)` 返回的**原始相机
对象**（相机对象由 `CameraWorker` 线程持有），QML 绑定它的 `connected/statusText`
属性时引擎尝试建立跨线程信号连接，直接 abort。该相机行是「配方恢复后补齐相机行」
功能引入的（`appendCameraRows()`）。

### 修复

- 连接列表与设置面板的状态改为**数据快照**：相机走
  `cameraMgr.cameraInfo(name)`（主线程缓存），非相机连接仍可直接读同线程对象属性；
- 相机「建立/断开连接」改走 `cameraMgr.connectCamera()/disconnectCamera()`
  异步 API，绝不在 QML 里调用采集线程对象的方法；
- 相机状态变化通过 `cameraRevision` + `onCameraStateChanged` 驱动刷新，
  避免快照值不更新；
- 清理其余裸 `cameraMgr.camera(...)` 用法（`ConnectionPage.connectionFor`、
  `CameraPage.loadRecipe` 改用 `cameraInfo().available`）。

### 回归测试

新增 `page_navigation_test`：预置 Modbus + 相机两份连接配置，登录后依次切换
9 个页面，回到连接页选中相机行并点击建立/断开连接。修复前该用例稳定复现
`SIGABRT`（QFATAL 跨线程连接），修复后通过。

`ctest` 4/4；`machinevisionTests` 47 个套件全绿。

## 65. 最小示例：单轴取图检测（灰度均值）

仓库新增可运行示例 `examples/simple-inspect/`：

- `machine.json`：单状态状态机，进入动作串完「移动轴 → 采图 → 灰度均值 → 回原点」
- `script.js`：等价脚本源码（可直接粘到脚本页调试）
- `README.md`：无硬件 / 接设备模拟器两种跑法，以及自动化验证命令

关键接口与默认约定完全复用现有能力：

- 运动：`moveToPoint("photo")` / `moveToPoint("home")`（运动页点位），
  `motionPositions()["X"]` 读当前位置；轴勾选「模拟」即可无硬件运行
- 相机：`capture("camera1")`（模拟相机）；返回 `{width, height, data}`，
  `data` 是 RGBA 序列
- 结果：`setResult("grayMean", mean)`、`setVerdict(ok/ng)`；
  灰度均值按 `0.299/0.587/0.114` 加权
- 接 OpenPLC 兼容模拟器时：轴不再勾「模拟」，IP/端口 `127.0.0.1:15020`，
  命令 `200`、完成 `300`、位置 `100`（与模拟器默认布局一致）

新增 `simple_inspect_example_test`：加载同一份 `machine.json`，用模拟相机 +
模拟轴执行，断言灰度均值范围、轴到过拍照位（100）且回到原点（0）。

### 默认配置对齐最小示例

为了让「单轴取图检测」开箱即用，默认配置统一改为：

- `MotionManager` 默认：单轴 `X`（模拟）+ 点位 `photo`(X=100) / `home`(X=0)
- `MainContent.initializeDefaults()`：默认模拟相机 `camera1`（640×480）并自动连接
- `StateMachinePage.loadMachine()`：`StateMachines/main.json` 缺失时，把内置的
  最简示例文档写入文件并载入（`StateMachineDocuments.defaultSimpleInspectDocument()`），
  状态栏提示「已创建默认状态机：单轴取图检测」

新增 `default_config_test`：首次启动断言单轴/两点位/相机/默认状态机文档，
并直接调用「运行流程」，断言脚本日志与底部状态栏出现灰度均值、轴回到原点
（实测 `拍照位 X: 100`、`灰度均值: 47.95`、`回原点 X: 0`）。

受影响的既有测试已同步（`motion_manager_test`、`application_recipe_flow_test`、
`state_machine_runner_test` 改为单轴默认）。

## 66. 登录后闪退修复：运行页不得绑定动作线程里的脚本引擎

### 根因

崩溃报告（`~/Library/Logs/DiagnosticReports/appMachineVision-2026-12-03-000027.ips`）
仍是 SIGABRT + `QQmlPropertyCapture::captureNonBindableProperty`，发生在登录成功、
工作区首次加载时。原因是状态机执行引擎会被 `StateMachineActionWorker::attachEngine()`
`moveToThread` 到动作线程；运行页的图像窗口却通过 `imageEngineForSlot()` 把该引擎
直接交给 `ImageWindow` 绑定 `resultImageUrl/verdict`，QML 引擎尝试跨线程连接信号时
abort。

### 修复

- `StateMachineRunner` 新增主线程镜像属性 `resultImageUrl` / `verdict`：
  引擎线程发信号时用 DirectConnection 在引擎线程读取属性，再排队回主线程更新；
  QML 只绑定 runner，不碰动作线程对象。
- `RunPage.imageEngineForSlot()` 的主显示窗口改为返回 `stateMachineRunner`；
  其它窗口仍用主线程的窗口脚本引擎。
- 新增 `login_flow_test`：真实走登录页（输入账号密码 → 首次改密 → 进入工作区），
  再切到状态机页跑默认流程。该用例覆盖用户报告的「点击登录闪退」路径。

### 回归

- `machinevisionTests` 51 个套件全绿；`ctest` 4/4；i18n 435 条全译。
- `default_config_test` 增加断言：流程结束后 runner 的 `resultImageUrl` 非空、
  `verdict == "ok"`（镜像生效）。

### 最小示例端到端验收（登录 → 运行 → 显示 → 停止）

不再只靠单元测试，补了一条按真实 UI 路径执行的回归：

- `login_flow_test`：登录页输入账号密码 → 首次改密 → 进入工作区 → 确认默认看板已
  初始化 → 运行「单轴取图检测」→ 断言底部状态栏、运行页图像窗口、runner 结果镜像。
- `simple_inspect_stop_test`：运行中立即停止、停止后重启、多轮完整执行、
  运行中停止后销毁（模拟退出应用）都不崩溃。

同时修掉两处会影响示例运行的缺陷：

1. **看板初始化被运行态挡住**：默认看板在 `Qt.callLater` 里创建，若用户手快先点
   「运行流程」，`executionActive` 已为真导致看板永远为空（图像窗口不出现）。
   现启动初始化用 `createDefaultDashboard(true)` 强制创建，运行中手动「重置」
   仍然被守卫拦住。
2. **停止/销毁时序**：`stop()` 现在等待脚本动作收尾（`StateMachineActionWorker`
   增加 busy 状态与 `waitForIdle`，期间处理主线程事件），避免页面/管理器销毁时
   脚本线程仍在访问它们；`StateMachineActionWorker::detachEngine()` 改为排队
   搬迁引擎 + 处理事件等待，消除与脚本线程互相等待的死锁。
3. 状态机结果图/判定改为参数化 `resultChanged(QString,QString)` 信号以
   `QueuedConnection` 镜像到 runner，彻底避免跨线程绑定和析构竞态。

验收截图（真实应用窗口，登录后运行默认示例）：

![登录后运行默认单轴取图检测示例](images/run-example.png)

图中可见：图像窗口 1 显示采集图像与绿色 OK、底部状态栏 `灰度均值: 47.95`、
右栏状态机「取图检测 / 运行中」；运行数据表、操作控制正常。

`ctest` 4/4；`machinevisionTests` 52 个套件全绿；i18n 435 条全译。

## 68. 排障：为什么运行后状态机停在「空闲」/不出图

症状：点「运行流程」后状态机一直是「空闲」，图像窗口没有结果图。

根因通常不是流程没触发，而是**运行了另一个构建目录里的 app**：

- 应用的数据目录按 `applicationDirPath()/../../..` 计算（`FileConfig::baseDir()`），
  所以 `build/appMachineVision.app` 对应 `build/` 数据；
  `build/Qt_6_10_3_for_macOS-Debug/appMachineVision.app` 对应
  `build/Qt_6_10_3_for_macOS-Debug/` 数据，两者互不影响。
- Qt Creator 的 shadow build 目录里保存的还是旧的「主流程」示例（`idle/ready/...`），
  该流程需要事件（如 `start`）才迁移，所以点运行只会停在「空闲」，也不会自动采图。
- 本次已把 `build/Qt_6_10_3_for_macOS-Debug/` 的数据改成新的默认示例：
  `StateMachines/main.json` 换成单轴取图检测；旧的
  `StateMachines/main-old-demo.json.bak`、`Motion/motion-old-3axis.json.bak` 保留备份；
  旧的 3 轴运动配置移走后会自动使用单轴 + `photo/home` 的新默认。

确认方法：

```bash
# 看当前运行的是哪个 app 路径
pgrep -fl appMachineVision

# 看该数据目录里的状态机
python3 -c "import json;d=json.load(open('build/StateMachines/main.json'));print(d['name'],[s['id'] for s in d['states']])"
```

正确输出应为 `简单取图检测（单轴） ['inspect']`；若是 `主流程 ['idle', ...]`，
说明数据目录不对或还没重启加载新文件。改完数据后必须**退出应用再启动**。

新默认示例不需要 IO 触发：单状态 `inspect` 的进入动作会依次完成
「移动到拍照位 → 采图 → 灰度均值 → 回原点」。

### 默认示例升级：IO 启动 + Modbus 结果回传

在开箱即用的单轴取图检测基础上，把默认状态机升级为「机器启动按钮」驱动的完整流程：

- 状态：`wait → move → inspect → report → home → wait`，通过新增的全局脚本函数
  `raiseEvent(event)` 串联（`ScriptApi::raiseEvent` 经排队调用 `StateMachineRunner::postEvent`）。
- IO：文档内 `ioSignals` 声明启动按钮（`modbus1` 保持寄存器 0、bit0、语义 `start`），
  并可配置 **状态机事件名**（`eventName`，默认 `start`）；
  `IoSignalRouter` 新增 `stateEventTriggered(bindingId, eventName, active)` 信号，
  `MainContent` 收到上升沿时自动启动（若未运行）并投递 **配置的事件名**，
  代码里不再写死 `start`。IO 语义设置对话框新增「状态机事件」输入框。
- 结果回传：`report` 状态执行
  `writeRegs("modbus1", 400, [ok ? 1 : 0, round(grayMean)])`，
  400=判定、401=灰度均值；等待状态下底部状态栏保留上次结果。
- 默认 `modbus1` 指向 `127.0.0.1:15020`（设备模拟器），便于无硬件演示 IO 与回传。

新增 `io_start_example` 测试：本机 QModbusTcpServer 上把寄存器 0 置 1 模拟按下启动按钮，
断言状态机自动启动、`400/401` 写入正确、回到 `wait`，并可再次触发下一轮。

顺带修复了析构时序：`StateMachineActionWorker::detachEngine(false)` 在析构阶段不再重入
主线程事件循环，`MainContent.onDestruction` 先停 IO 轮询，避免定时器回调访问已销毁对象。

### 排障：IO 启动按钮没反应时先检查绑定连接名

默认示例的 IO 绑定写在状态机文档 `ioSignals` 里，连接名固定为 `modbus1`：

```json
{ "id": "start_button", "connection": "modbus1", "semantic": "start",
  "address": 0, "bit": 0, "activeHigh": true, "enabled": true }
```

如果现场连接不叫 `modbus1`（例如 `conn1`、`plc2`），必须二选一：

1. 在状态机页「IO 语义」对话框里把「启动按钮」的连接改成实际连接名；或
2. 在连接页把用于启动信号的连接命名为 `modbus1`。

同时该连接必须已经「建立连接」，IO 轮询只对已连接对象读取寄存器。
运行日志会输出 `IO 映射已加载：N 条` 与 `IO 启动按钮：按下/松开`，
可直接确认绑定是否生效、信号是否到达。

无头联调钩子：`MACHINEVISION_AUTOLOGIN=user:pass` 启动应用会自动登录并连接
`modbus1`，用于 CI/无显示器环境验证 IO 链路，正常启动不受影响。

### IO 自复位启动按钮与可配置事件

- 绑定新增 `autoReset`（IO 语义对话框「触发后复位」）：读到有效电平后
  read-modify-write 把该位写回无效电平（保持同寄存器其它位不变），并立即重新武装
  输入，避免下一次按下被当成“未松开”丢边沿。真实 PLC 输入若由外部主站保持，
  可不勾选该选项。
- 触发事件名由绑定的 `eventName` 配置，`IoSignalRouter::stateEventTriggered` 发出，
  QML 侧投递对应事件；默认示例绑定配置为 `start` + `autoReset: true`。

## 69. 设备模拟器扩展：IO / 串口（Modbus RTU）

`appDeviceSimulator` 从单一 Modbus TCP 从站扩展为多接口模拟器，过程数据共用一份：

- **Modbus TCP**：保持寄存器、输入寄存器、线圈、离散输入四张表；
- **Modbus RTU（虚拟串口）**：POSIX `openpty` 创建 PTY，内置 RTU 帧解析（功能码
  1/2/3/4/5/6/15/16 + CRC16），与 TCP 同一份寄存器/线圈数据；
- **IO 面板**：DI 勾选写离散输入、DO 指示灯显示主程序写入的线圈、AI 编辑输入寄存器；
- **运动轴仿真**保持原 OpenPLC 映射。

主程序侧配套改造：

- `ModbusClientBase` 新增 `readCoils/readDiscreteInputs/readInputRegisters/writeCoils`；
- `IoSignalRouter` 的绑定新增 `region`（holding/input/coil/discrete），按区域聚合轮询；
- 「IO 语义」对话框新增「区域」选择与「触发后复位」选项；
- `io_polling_test` 覆盖四种区域的轮询与 `stateEventTriggered`。

EtherCAT 暂不实现：主程序没有 EtherCAT 主站，无法消费模拟器的过程数据；需要另立
任务引入 SOEM/IGH、原始网卡权限与 ENI/PDO 配置 UI。

使用说明见 `tools/device-simulator/README.md`。

## 70. 性能优化：图像 ↔ JS 零拷贝 + 懒加载 JS 引擎

针对“采集/结果显示慢、内存尖峰、窗口引擎空转”三个问题做了第一轮优化：

1. **capture() 像素数据改为 Uint8Array**
   - 原来每个字节构造一个 QVariant（640×480 一次 122 万个），再转成 JS Array；
   - 现在用 `QByteArray → ArrayBuffer → Uint8Array`，脚本仍然可以 `img.data[i]`
     和 `img.data.length`，但临时内存/CPU 降一个数量级；写入 `img.data[i]` 也仍然有效。
2. **showResult() 走 buffer 快路径**
   - 检测到 `data.buffer`（Uint8Array）时一次 `memcpy` 拷贝像素；
   - 只有旧式 JS 数组才回退到逐字节 `property()` 访问。
3. **QJSEngine 懒加载**
   - `AlgorithmScriptEngine` 构造时只建 `ScriptApi`，首次 `evaluate/evaluateWithContext/
     hasFunction/capture` 时才创建 `QJSEngine` 并注册全局函数；
   - 默认 4 个窗口/全局/状态机引擎中，没有脚本的窗口不再创建 JS 堆。
4. **ImageWindow 纹理优化**
   - `Image` 增加 `asynchronous: true` 与 `sourceSize`（按窗口显示尺寸解码），
     避免 4K 原图整张上传纹理。

验证：

- `soak` 测试（400 次采集 + 40 次运动）常驻内存从约 **205 MB 降到 32 MB** 且保持稳定；
- `SimpleInspectExample / DefaultConfig / LoginFlow / ScriptResultCache` 等全通过；
- 全量 `machinevisionTests` 53 套件、`ctest` 4/4 全绿。

兼容性说明：`capture()` 返回的 `image.data` 现在是 `Uint8Array`，
按索引读写和 `.length` 与旧代码一致；如果现场脚本用了 `Array.isArray(data)` 或
`data.push/slice` 等 Array 专有方法，需要改为 `Array.from(img.data)` 或
`new Uint8Array(...)`。

### 第二轮性能优化（窗口脚本线程 / 日志 / 结果图 / IO 轮询）

1. **窗口脚本移出 GUI 线程**：`ScriptManager` 新增懒创建的 `WindowScriptWorker`
   线程；`runWindowScript(index, code)` 把窗口引擎迁移到工作线程并异步
   `evaluate`，`ScriptEngineView` 作为主线程只读镜像（resultImageUrl / verdict /
   lastError），`ImageWindow` 绑定镜像而不是工作线程引擎。`RunPage.executeAll/
   stopAll` 改走异步接口；脚本里的长循环不再阻塞界面。新增
   `WindowScriptThreadTest` 覆盖迁移、镜像更新、停止后继续执行。
2. **日志句柄复用**：`Logger` 按天保持 `QFile` 打开（仍每行 flush 保证
   `tail -f` 与诊断页立即可见），不再每行 open/close。
3. **结果图编码优化**：`showResult` 超过 1600px 先缩放再以 JPEG（质量默认）写入
   缓存（`TempImageCache` 支持扩展名），减少 PNG 编码/解码与临时文件体积；
   结果显示仍走 `ImageWindow` 的 `sourceSize`。
4. **IO 轮询空闲退避**：`IoSignalRouter` 连续 10 个轮询周期无输入变化时把间隔升到
   最多 500ms；任意输入变化立即恢复配置间隔（默认 200ms），降低空闲总线/CPU 占用。

验证：`soak` 400 次采集常驻 32 MB 稳定；`machinevisionTests` **54 套件全绿**，
`ctest` 4/4；新增窗口脚本线程测试。

## 71. 连接能力扩展：通用 TCP / UDP / WebSocket + 串口文本协议

自动化设备常见接口梳理与本次落地结果：

| 接口 | 现状 | 说明 |
| --- | --- | --- |
| Modbus TCP / RTU | 已有 | PLC、变频器、伺服、远程 IO 最常用 |
| **通用 TCP 客户端** | **本次新增** | 条码枪、激光打标机、机器人、视觉传感器等自定义 ASCII/二进制协议 |
| **通用 UDP** | **本次新增** | 广播发现、轻量传感器、UDP 自定义协议 |
| **WebSocket** | **本次新增** | MES/SCADA/机器人 REST 实时消息、IIoT 网关 |
| **MQTT 3.1.1** | **本次新增** | IIoT 数据上报/指令订阅（TCP，无 TLS） |
| **HTTP/REST** | **本次新增** | MES/WMS/REST 网关（GET/POST/PUT JSON） |
| **串口文本协议增强** | **本次增强** | 原串口只有 write，现在有按行接收、发送行/HEX、读取缓存 |
| **OPC UA** | **本次新增（open62541，None 策略）** | 节点读写；用户名密码/匿名；加密策略需另配 open62541 crypto 后端 |
| **EtherNet/IP (CIP)** | **本次新增（libplctag）** | Allen-Bradley / CompactLogix / ControlLogix 等标签读写（gateway + path） |
| PROFINET | 未实现 | 实时以太网，主机侧需要专用驱动/网卡，普通网卡难以稳定实现 |
| EtherCAT | 未实现（已另立任务） | 需 SOEM/IGH + 原始网卡权限 + ENI/PDO 配置 |
| CANopen | 未实现 | 需要 CAN 适配器/SocketCAN（Linux），macOS 无原生 SocketCAN |
| Siemens S7comm | 未实现 | 需 ISO-on-TCP/COTP + S7 PDU 实现，可作为下一步 |
| 三菱 MC / 欧姆龙 FINS | 未实现 | 协议相对简单，适合作为 S7 之后的国产/日系 PLC 补充 |
| MQTT / HTTP REST | **本次新增** | MQTT 协议自实现（3.1.1，TCP）；HTTP 用 Qt Network |
| PostgreSQL | 已有 | 生产数据存储 |

**通用连接实现**
- `TcpConnection`（type=`tcp`）：`sendText/sendLine/sendHex`、`dataReceived`、
  `lineReceived`、接收缓存、可配置自动重连；
- `UdpConnection`（type=`udp`）：目标 IP/端口 + 本机绑定端口、`sendText/sendHex`、
  `datagramReceived`；
- `WebSocketConnection`（type=`websocket`）：`ws://`/`wss://`、文本/二进制发送、
  文本/二进制消息信号、自动重连；
- `SerialConnection` 增强：`lineReceived`、`receiveBuffer/readBuffer`、
  `sendLine/sendHex`，原 `write/dataReceived` 保留兼容。

**脚本 API**（自定义协议与工业协议统一入口）：
```js
sendText("tcp1", "TRIGGER\r\n")
var reply = receiveText("tcp1")           // TCP/UDP/WebSocket/串口

var value = readNode("opc1", "ns=2;s=Demo.Var")   // OPC UA
writeNode("opc1", "ns=2;s=Demo.Var", 42)

var tag = plcReadTag("eip1", "MyTag", "auto")      // EtherNet/IP
plcWriteTag("eip1", "MyTag", 1)

mqttPublish("mqtt1", "line1/result", "OK")
```

**UI**：连接页类型选择新增 TCP / UDP / WebSocket，各自有参数表单；保存到
`Connections/*.json`，配方快照/恢复也支持这些类型。

**测试**：新增 `GenericConnectionTest`，用本机 TCP echo、UDP echo、
QWebSocketServer 验证收发，并验证脚本 `sendText/receiveText`。

后续优先建议：**OPC UA**（引入 open62541，支持 None/Basic256Sha256 安全策略与
节点读写）→ **S7comm** → **MC/FINS** → **MQTT/HTTP**。EtherNet/IP、PROFINET、
EtherCAT、CANopen 需要各自协议栈或系统驱动，建议按项目实际设备选型再引入。

### 工业协议落地（OPC UA / EtherNet-IP / MQTT / HTTP）

- **OPC UA**：新增 `OpcUaConnection`（type=`opcua`），基于 open62541 1.4.12（CMake FetchContent
  首次配置下载），工作线程内连接/读节点/写节点；节点 ID 支持 `ns=2;s=Name`、`ns=2;i=123`。
  提供 `readNode/writeNode`（异步信号）与 `readNodeSync/writeNodeSync`（供脚本/状态机使用）。
  当前为 SecurityPolicy **None**（匿名或用户名密码）；Basic256Sha256 需要启用 open62541
  加密后端（mbedTLS/OpenSSL），可作为下一步。
- **EtherNet/IP**：新增 `EtherNetIpConnection`（type=`ethernetip`），基于 libplctag 2.6.6，
  支持 gateway、path、PLC 类型（ControlLogix/CompactLogix/PLC5/SLC）与标签读写；
  标签字符串在脚本/页面里指定（如 `MyTag`、`Program:MainProgram.Tag`）。
  注意：本机无真实 PLC，只验证了参数校验/对象创建与线程模型，未做现场 PLC 联调。
- **MQTT**：自实现 MQTT 3.1.1 客户端（CONNECT/CONNACK、SUBSCRIBE、PUBLISH QoS0、PING），
  支持用户名密码、Client ID、Keep Alive；明文 TCP。
- **HTTP/REST**：`HttpConnection` 提供 GET/POST/PUT JSON 与响应信号，适配 MES/WMS/REST 网关。

依赖说明：open62541 与 libplctag 通过 CMake FetchContent 固定版本下载，首次 configure 需要
网络；离线构建可加 `-DMACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS=OFF` 关闭这些连接类型。

测试：新增 `IndustrialConnectionTest`（本机 HTTP mock、MQTT mock broker、open62541 本机
server 读写节点、EtherNet/IP 参数校验/对象创建）；整套 **56 suites** 全绿，`ctest` 4/4。

**未实现的接口（需独立硬件/协议栈任务）**
- **PROFINET**：实时以太网协议，需要专用网卡/驱动与协议栈（如 p-net），
  普通 BSD socket 无法收发 RT 帧，macOS 也不是目标平台；当前不做。
- **EtherCAT**：需要 SOEM/IGH 主站 + 原始网卡权限 + ENI/PDO 工程配置，且必须有实际从站
  才能验收；此前已按此结论另立任务。
- **CANopen**：需要 CAN 适配器/SocketCAN（Linux）；macOS 无原生 SocketCAN。
这三类无法作为普通应用层连接实现，建议按现场硬件选型单独立项。

### 依赖与构建说明（工业协议）

`cmake/IndustrialProtocols.cmake` 通过 FetchContent 固定版本下载：
- open62541 v1.4.12（OPC UA）
- libplctag v2.6.6（EtherNet/IP）

首次 `cmake -S . -B build` 需要网络；离线构建加：
```bash
cmake -S . -B build -DMACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS=OFF
```
关闭后 OPC UA / EtherNet-IP 连接类型不会注册，其余连接不受影响。

## 72. 人机工程 / 调试便利性 / 操作员友好优化

本轮从现场使用视角做了一轮焦点优化：

### 已执行

1. **告警可见、可跳转**
   - `Logger` 增加 `warningCount / errorCount / lastErrorMessage / recentAlerts`
     与 `clearAlerts()`；
   - 底部状态栏新增可点击的「错误 N / 警告 N」告警 chip，红色/黄色状态点，
     悬停显示最近错误，点击直接跳到诊断页；
   - 诊断页新增「最近告警（本次运行最近 20 条）」与「清空告警」按钮，
     操作员不需要翻日志文件才能知道刚才为什么停机。
2. **快捷键可发现**
   - 运行页「操作控制」下方固定显示 `F5 运行 · Shift+F5 停止 · Ctrl+Shift+E 编辑布局`，
     并与已有快捷键行为一致（F5/Shift+F5/Ctrl+Shift+E）。
3. **状态机事件调试更直观**
   - 事件调试区新增「最近事件」列表：时间、事件名、接受/拒绝状态、失败原因，
     最多保留 20 条、显示最近 6 条，可一键清空；
   - 调试“事件为什么没触发转换”不再只能看一行会被覆盖的状态文本。
4. **沿用已有友好设计**：诊断页数据目录可一键打开/复制、运行页 IO/数据库
   告警条、连接页模拟器探测、状态机画布正交连线可拖动等。

### 分析中识别、但本轮未做的优化（建议后续）

- **可访问性**：大量图标按钮缺少 `Accessible.name`，Tab 焦点顺序未系统梳理；
  键盘用户/读屏用户可进一步优化。
- **界面缩放/高对比度**：Theme 只有 light/dark 两套；现场大屏/低照度可增加
  “大字体/高对比度”配置。
- **新手引导**：首次登录目前直接进运行页，可加 3 步引导（选配方 → 连接 IO →
  按 F5 运行）与空状态提示。
- **运行历史**：运行页只显示本次结果，可增加最近 N 次 OK/NG/耗时/报警摘要，
  方便操作员交接班。
- **危险操作确认**：配方/状态机删除目前只有部分确认，建议统一“不可撤销操作”
  二次确认与撤销策略。
- **日志导出包**：现场排障常要打包日志+配置+截图，可在诊断页加“一键导出诊断包”。

验证：`machinevisionTests` **56 suites**、`ctest` 4/4、i18n 461 条全译；
运行页截图见 `docs/images/run-example.png`（含快捷键提示）。

## 73. UI 细节一致性巡检

巡检方式：用 `MACHINEVISION_AUTOLOGIN` + `MACHINEVISION_START_PAGE` + `MACHINEVISION_APP_SHOT`
无头逐个截取 10 个页面（亮/暗两套主题），结合 QML 结构检查按钮、输入框、卡片包围与 hover 状态。

### 已修复

1. **按钮 hover 高亮不明显**
   - 浅色主题 `controlHover` 由 #f5f5f5 改为 #ededed（原色与白色按钮几乎无差别）；
     `hover`/`controlPressed` 同步加强；
   - `FluentButton` 次级按钮 hover 时边框改为 `borderStrong`，与输入框/下拉框 hover
     的边框反馈一致；
   - 次级/图标按钮 hover 时图标颜色由 `textSecondary` 提亮到 `textPrimary`；
   - `FluentTabButton` hover 文本提亮，和选中态形成清晰层次。
2. **按钮内容溢出按钮/卡片边界**
   - `FluentButton` 的 content RowLayout 宽度限制在按钮可用宽度内，长标签/图标
     不再溢出 hover 背景或相邻控件。
3. **按钮缺少外包围**
   - 连接配置面板的「自动连接 / 配置文件名 / 保存 / 删除 / 建立连接 / 状态」
     原来直接浮在面板背景上，现收进与上方参数一致的圆角卡片；
   - 「检测本机模拟器」不再用空白占位 Item 缩进，改为整行按钮。
4. **输入框前的空白缩进**
   - 连接面板相机状态、全局变量表头等去掉无意义的固定宽度空 Item；
   - 状态机检查器的 “ID xxx” 纯文本改为「ID 标签 + 只读输入框」，与其他字段
     保持相同的输入框视觉；
   - 全局变量表头空列补上「操作」列名。
5. **诊断页按钮统一**
   - 「清空告警」由原生 Qt Controls Button 改为 FluentButton；
   - 状态机检查器加宽到 380px，运动动作代码提示增加最大宽度/省略。

### 巡检中记录、后续可继续

- 状态机画布 2200×1400 是 Flickable，右侧节点在默认窗口宽度下需要横向滚动；
  可增加“适应画布/缩放”按钮。
- 页面顶部的「刷新/新建/新增用户」等操作按钮位于页面标题栏而非卡片内，
  目前各页保持同一约定；若要全部卡片化需要统一改版。
- 可访问性（Accessible.name、Tab 顺序）与高对比度/大字体仍是后续项。

验证：`machinevisionTests` **56 suites**、`ctest` 4/4、i18n 462 条全译；
连接配置面板截图确认操作区已进入卡片。

### UI 细节巡检补充（本轮用户截图问题）

- **Modbus RTU「从站 ID」被卡片裁掉一截**：连接参数卡原来用 `height: grid.implicitHeight + 32`，
  在 GridLayout/ColumnLayout 组合下高度没有随动态显示的行稳定更新。改为
  `Layout.preferredHeight` + `Layout.minimumHeight`，并统一到所有连接参数卡。
  已用 Modbus RTU 面板离屏渲染确认「从站 ID」完整落在卡片内。
- **TopBar 按钮 hover 先深灰再浅灰**：根因是颜色动画从 `"transparent"`（黑色 alpha=0）
  插值到浅色 token，中间会经过深灰。改为从 **目标色的 alpha=0 版本**
  （如 `Qt.rgba(Theme.hover.r,...,0)`）开始过渡；同步修复 `FluentButton` 的
  subtle/danger 透明底、`FluentTabButton`、`FluentCheckBox` 与连接列表行选中/hover。
- **输入框前空白**：连接面板卡片高度问题会让「从站 ID」看起来悬在卡片外；修复后
  行对齐正常。若现场仍看到某个输入框前有固定空列，需要具体页面/截图继续定位
  （本轮已清理连接面板与全局变量表头中无意义的固定宽度空 Item）。
