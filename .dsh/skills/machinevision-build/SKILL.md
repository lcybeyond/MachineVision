---
name: machinevision-build
description: MachineVision 的构建、测试、假相机与运行环境：CMake 选项、单一测试目标 machinevisionTests、Aravis/HIK SDK 位置、环境变量、已知失败用例根因与排查方法。编译、跑测试、连相机、部署插件时使用。
whenToUse: 需要编译、运行测试、启动应用、起 Aravis 假相机、排查插件加载或相机连接问题时。
---

# 构建与验证

## 环境事实（本机实测）

| 项目 | 值 |
| --- | --- |
| Qt | 6.10.3，`/Users/liuchaoyue/Qt/6.10.3/macos`（`CMAKE_PREFIX_PATH`） |
| CMake | `/usr/local/bin/cmake`，Ninja 在 miniconda 下 |
| Aravis | `0.8.37`，Homebrew 安装，`brew install aravis` |
| HIK MVS | `/Library/Frameworks/MvCameraControl.framework`（配置时自动发现） |
| PostgreSQL | Postgres.app 的 `libpq` 供 Qt QPSQL 插件使用 |

## 设备模拟器（OpenPLC 兼容）

`appDeviceSimulator` 勾选「OpenPLC 兼容模式」后，按 OpenPLC 的 Modbus 映射
（%QW 保持寄存器 / %QX 线圈 / %IW 输入寄存器）模拟多轴运动：
位置 `%QW100+i*20`（两字高字在前）、命令 `%QW200+i`（1 回零/2 定位/3 停止）、
完成位 `%QW300+i`。等价 ST 程序与真实 OpenPLC 用法见
`tools/device-simulator/openplc/`。

## 命令

```bash
cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --target appMachineVision -j4
ctest --test-dir build --output-on-failure
./build/appMachineVision.app/Contents/MacOS/appMachineVision

# 界面截图（无显示器也能跑）
cmake --build build --target uiShot
QT_QPA_PLATFORM=offscreen ./build/uiShot ui/qml/pages/LoginPage.qml /tmp/login.png 1280x800 --light
```

`build/` 下的 `compile_commands.json`（166 条）通过根目录软链接暴露给 clangd，
软链接已在 `.gitignore` 中。重新 configure 后条目会更新。

## 测试：一个目标即可

所有 QTest 套件链接进单个可执行文件 `machinevisionTests`，由
`tests/TestSuiteMain.cpp` 依次执行；套件注册表由
`tools/gen-test-suite-registry.py` 从 `tests/*_test.cpp` 的 `QTEST_MAIN` 扫描生成
（configure 阶段自动重跑）。`ctest` 现在只有 4 个条目：

```bash
cmake --build build --target machinevisionTests -j4
./build/machinevisionTests            # 全部 46 个套件
./build/machinevisionTests RunPage    # 只跑名称包含该子串的套件（调试用）
ctest --test-dir build                # i18n + machinevision_tests + 两个 smoke
```

`QTEST_MAIN`/`QTEST_GUILESS_MAIN` 通过 `tests/runner/NeutralizeTestMain.h`
（编译期 `-include`）改写为套件工厂，套件之间会恢复进程环境，避免各自
`qputenv` 的临时目录泄漏到后续套件。

仍在 `ctest` 中保留的独立条目：`i18n_literals`、`plugin_load_smoke`（需要插件
路径参数）、`aravis_camera_smoke`（需要 `arv-fake-gv-camera`）。`uishot` 是截图
工具、不属于测试。

测试统一以 `QT_QPA_PLATFORM=offscreen` 运行（`cmake/Tests.cmake`）。
`postgres_integration` 在没有数据库时是空跑跳过，不算失败。

`QmlComponentsLoadTest`（`tests/qml_components_load_test.cpp`）用 `QQmlComponent`
逐个实例化 14 个 `Fluent*` 组件，是 QML 的运行期门禁：新增或修改组件后必须
让它保持通过；`qmllint` 只查静态问题，查不出实例化失败。

`modbus_tcp_connection`（`tests/modbus_tcp_connection_test.cpp`）在本机起
`QModbusTcpServer`（127.0.0.1:15020）跑 Modbus 闭环：连接、读保持寄存器、
写保持寄存器、断开、未连接时报错。搭建要点：服务端必须先 `setMap()` 声明
地址范围并 `setServerAddress(1)`，否则请求会被静默忽略、表现为读超时。

`modbus_rtu_connection`（`tests/modbus_rtu_connection_test.cpp`）验证 RTU 客户端契约：
类型标识、串口参数、无串口时连接失败、管理器创建与重名拒绝。TCP 与 RTU 共用
`ModbusClientBase`，真实报文由 TCP 的闭环测试覆盖；RTU 端到端需要一对虚拟串口。

`modbus_rtu_loopback`（`tests/modbus_rtu_loopback_test.cpp`）是 RTU 端到端测试：
两对 PTY 双向桥接，客户端与服务端各占一条串口路径。macOS 上必须
① 一直持有从端 fd，② `openpty()` 传 `cfmakeraw()` 的 termios，否则二进制帧会被行规程
吞掉、表现为读超时。沙箱里 `openpty()` 返回 EPERM 时以 `QSKIP` 跳过，需在有权环境执行。

`serial_connection`（`tests/serial_connection_test.cpp`）用 `openpty()` 造一对伪终端，
让 `QSerialPort` 打开从端，验证收发、关闭和错误上报。沙箱/容器里拿不到 `/dev/ptmx`
时测试以 `QSKIP` 跳过；要真正验证这条链路，需要在有设备权限的环境执行。

拆分 QML 页时的验证步骤：先 `uiShot` 渲染基线 → 改 → 再渲染，用
`PIL.ImageChops.difference(...).getbbox()` 判断是否像素级一致（返回 None 即无差异）；
再跑对应页面测试与 `qmllint` 计数。注意 `qmllint` 总数应保持不变（告警只是随代码搬家）。

`FileConfig.revealPath()` 用 `QDesktopServices::openUrl` 打开目录，无界面环境下返回
false，属于只能手工验证的路径。

配方对比在 `ApplicationRecipeManager::compareConfiguration`，只做结构比较（数组按
`name`/`id` 建键），QML 只负责渲染分级结果。

配方导入/导出的后端在 `ApplicationRecipeManager::exportRecipe/importRecipe`，QML 用
`QtQuick.Dialogs` 的 `FileDialog` 触发。测试导出时不要把文件写进配方存储目录，
否则会被扫描成一份新配方。

## 设备模拟器（无真实 PLC 时联调）

```bash
cmake --build build --target appDeviceSimulator -j4
./build/appDeviceSimulator.app/Contents/MacOS/appDeviceSimulator   # 默认端口 15020
```

虚拟 Modbus TCP 从站：保持寄存器 0–511（界面可编辑当输入）、应用写入实时显示、
运动轴仿真（写命令寄存器 200 → 延时后完成位 300=1、位置寄存器 100+=10，
地址/延时可在界面改）、自动输入（寄存器 0–3 周期变化，便于观察 IO 轮询）、
一键清零。视觉应用用默认轴配置即可跑通运动流程。
`MACHINEVISION_SIM_SHOT=<png>` 可在无界面模式下截图后退出。

动手前先 `git add -A` 建立可回滚基线：`tests/` 曾在 git 索引里全是空 blob，
2026-11-30 已把真实内容写入索引（未 commit）。确认方式：
`git ls-files --stage tests/xxx.cpp` 返回真实 hash 即安全。

脚本引擎与状态机准备用 `tests/TestExecution.h`（`createEngine` / `evaluate` /
`loadAndStart` / `singleStateDocument` / `toJson`）。注意：`tests/` 在 git 里没有历史
版本，改测试前先备份或小步编译，别用跨行正则批量替换。

测试里需要本机 Modbus TCP 从站时，用 `tests/TestModbus.h`：
`startServer` / `registerValue` / `setRegister` / `createTcpClient`，不要每个测试重写一遍。

脚本 `showResult` 与相机插件落盘临时图统一用 `src/plugin_api/TempImageCache.h`（每个相机保留最近 200 张，
`temp_image_cache` 测试覆盖裁剪逻辑）。新增相机插件时必须用它，不要直接写
`/tmp/*.png`，否则长期运行会塞满磁盘。

`simulator_integration`（`tests/simulator_integration_test.cpp`）验证模拟器与主程序联调：
IO 轮询看到模拟器寄存器变化、状态机进入动作写命令寄存器后模拟器完成位/位置寄存器按预期变化。

`plc_simulator`（`tests/plc_simulator_test.cpp`）用视觉应用自己的 `ModbusTcpClient`
连模拟器验证读写、运动仿真、自动输入与端口探测。主程序连接面板的
「检测本机模拟器」会探测 `127.0.0.1:15020` 并自动填入参数。

`soak`（`tests/soak_test.cpp`）是长时间运行测试：模拟相机连采 400 帧 + 模拟轴
40 次运动，采样常驻内存要求增长 < 80 MB（约 12 秒）。

`page_switch_focus`（`tests/page_switch_focus_test.cpp`）验证切页焦点：StackLayout
隐藏旧页后旧输入框仍持有 activeFocus（Qt 行为），必须用 `logic/Focus.js` 主动清理，
清理后 Tab 落到可见页。

`focus_visual`（`tests/focus_visual_test.cpp`）验证可聚焦控件的焦点环可见性：把控件放进
离屏窗口，渲染未聚焦/强制聚焦两张图做逐像素比较。

`connection_panel`（`tests/connection_panel_test.cpp`）与 `motion_page`
（`tests/motion_page_test.cpp`）验证校验在界面层的落地：注入 QML 替身管理器，断言参数
非法时不会删除已有连接、不会写配置文件、不会调用底层保存。面板保存逻辑因此抽成了
`applySettings()`。

`connection_validation`（`tests/connection_validation_test.cpp`）覆盖连接参数校验：
名称/IP/端口/从站/波特率/数据位/停止位/校验位与未知类型，以及无副作用的
`validateParameters`。

`camera_page`（`tests/camera_page_test.cpp`）验证相机参数范围校验：直接给
`parameterIssues(values)` 传数值表，覆盖越界与 NaN。

`users_page`（`tests/users_page_test.cpp`）验证审计 CSV：引擎创建后通过
`engine->singletonInstance<AuthManager*>("com.lcy.authManager","AuthManager")` 登录
管理员——QML 单例由引擎创建，和 C++ 侧 `AuthManager::instance()` 不一定是同一个对象。
`QTemporaryDir` 要放成员变量，别放 `initTestCase` 局部（会提前删目录）。

`run_page`（`tests/run_page_test.cpp`）验证检测结果 CSV：给页面注入带 `scanResults`
的 QML 替身，断言表头、OK/NG 与字段转义。注意 C++ 对普通 `QObject` 用 `setProperty`
添加的动态属性在 QML 侧读不到，替身要用 QML 定义并声明 property。

`logging`（`tests/logging_test.cpp`）验证日志落盘与内存文本上限（256K 字符、
按行裁剪、磁盘不截断）：`MACHINEVISION_LOG_DIR` 指向临时目录，
写三种级别日志后断言当天文件内容；另一个用例验证按保留天数清理旧日志
（`MACHINEVISION_LOG_KEEP_DAYS`，`0` 关闭）。运行 app 时日志在 `<数据根>/Logs/`（开发构建下是
`build/Logs/`）。

`pages_load`（`tests/pages_load_test.cpp`）用空依赖实例化全部页面，能抓出"组件没加
import（xxx is not a type）"、QML 语法错误和 `onCompleted`/`Connections` 里的空指针。
新增或大改页面后先跑它。

`state_machine_page`（`tests/state_machine_page_test.cpp`）是状态机页的文档契约测试：
页面 `machineDocument()` 的输出必须能被 `StateMachineRunner::loadDocument()` 直接加载，
增删状态也要反映到导出文档。改状态机页结构时以它为准。

QML 的 JS 函数没有声明返回类型，C++ 侧取返回值必须用 `Q_RETURN_ARG(QVariant, ...)`
再 `toMap()`，用 `QVariantMap` 会报类型不匹配。

`camera_live_preview`（`tests/camera_live_preview_test.cpp`）是页面级行为测试：加载真实
`CameraPage.qml`、接上模拟相机并连接，断言连续预览会重复采集、关闭后停止。改相机页
装配逻辑时以它为准。

`io_polling`（`tests/io_polling_test.cpp`）把 `QModbusTcpServer`、`ConnectionManager`、
`IoSignalRouter` 串起来：改服务端寄存器 bit → 轮询读到 → 发出语义事件；停止轮询后
不再产生事件；关闭服务端后必须触发 `pollFailed`（掉线不允许静默）。改 IO 映射或
轮询逻辑时以它为准。

`script_register_io`（`tests/script_register_io_test.cpp`）验证脚本侧 IO：
`writeReg` / `writeRegs` / `readRegs` 真实落到本机 Modbus 服务器并读回，断连后写入
不生效。改动 ScriptApi 或连接同步接口时以它为准。

`state_machine_action_io`（`tests/state_machine_action_io_test.cpp`）验证动作脚本写寄存器：
entryAction 与 transition action 各一个用例，都真实写入本机 Modbus 服务端。测试里需要先
`ensureTestAdminSession()`，否则启动状态机会报"当前用户无权启动状态机"。

注意：`IoSignalRouter::inputStatesChanged` 是**合并排队**发出的（设备回调链里直接
emit 会重入崩溃），映射值同步可见、信号下一轮事件循环到达。测试里要用
`QTRY_VERIFY` 等信号，不能同步断言。

运行页顶部有两条健康提示：IO 轮询失效（红）与生产数据积压（黄）。前者由
`IoSignalRouter::pollFailed` 驱动，后者由 `PostgresStore.pendingCount/connected` 驱动；
调试这两条提示时可以先看 RunPage 的属性装配（`ioRouter`、`productionStore`）。

`i18n_literals`（`tools/i18n-check.py`）扫描 QML 里所有
`Language.text/status/auditText("…")` 字面量，比对 `Language.qml` 的
`translations` 字典，缺翻译即失败。新增界面文案必须同时补翻译。

### 已修复：`aravis_camera_smoke`（2026-11-30）

现象（修复前）：真机取帧通过，`CameraManager` 路径上 `connected` 仍为 false，
`lastError()` 为空。**不是插件路径问题**（测试本身已设置
`MACHINEVISION_PLUGIN_PATH`，补了也没用）。

根因：`CameraManager::attachCameraWorker()` 执行
`cameraObject->moveToThread(thread)`，相机对象归属于 I/O 线程；测试主线程的
`QMetaObject::invokeMethod(camera, "connect")` 变成跨线程队列调用，返回 true
但未执行完，紧接着读 `connected` 得到旧值。

修法：测试改为 `invokeMethod("connect")` 后用 `QCoreApplication::processEvents`
轮询 `connected`（上限 5 秒），失败时打印 `statusText`。若再次出现同类问题，
更彻底的做法是给 `CameraManager` 加线程安全的 `connectCamera(name)` 幂等入口。

## Aravis 假相机

```bash
arv-fake-gv-camera-0.8 -i 127.0.0.1 -s MV-FAKE-01
```

然后在应用的"连接"页选 `Aravis GenICam`，刷新设备并连接。插件支持 Mono8/16、
RGB8/BGR8/RGBA8/BGRA8 和常见 8 位 Bayer 格式。

## 插件部署

| 平台 | 运行时位置 |
| --- | --- |
| macOS | `appMachineVision.app/Contents/PlugIns/MachineVision` |
| Windows/Linux | `<应用目录>/plugins` |
| 开发构建 | `build/plugins`（含 `*.so` 与 `*.plugin.json`） |

`PluginManager` 搜索顺序：`MACHINEVISION_PLUGIN_PATH` →
`appDir/../PlugIns/MachineVision` → `appDir/plugins` → `appDir/../../../plugins`。
插件元数据（`*.plugin.json`）必须带 `id`、`kind: camera`、`apiVersion: 1`、
`libraryStem`；插件只依赖 `src/plugin_api/`。

## 环境变量

| 变量 | 作用 |
| --- | --- |
| `MACHINEVISION_PLUGIN_PATH` | 覆盖插件目录 |
| `MACHINEVISION_AUTH_DIR` | 账号 `users.json` 与审计 `audit.jsonl` 的持久化目录 |
| `MACHINEVISION_APP_RECIPE_DIR` | 整机配方目录（默认 `build/Recipes/Applications/`） |
| `MACHINEVISION_LOG_DIR` | 日志目录（默认 `<数据根>/Logs/`，按天分文件） |
| `MACHINEVISION_LOG_KEEP_DAYS` | 日志保留天数，默认 30；`0` 表示不清理 |

已知坑：`aravis_camera_smoke` 用的 fake camera 串行号必须**短且唯一**（当前是
`SMK` + PID 后 5 位）。固定串行号会被残留的 `arv-fake-gv-camera` 进程抢控制器权限；
串行号太长会让 aravis 把设备广播成 `0.0.0.0` 而打不开。失败时先
`pkill -f arv-fake-gv-camera`。

首次登录 `admin/admin`，随后强制改密（≥8 字符）。

## 交付前检查

1. `cmake --build build -j4` 无新增警告。
2. `ctest` 全绿（当前 39/39）；改动 QML 时特别确认 `qml_components_load` 和
   `i18n_literals` 通过。
3. 新增 QML 已登记 `cmake/Application.cmake`，`qmllint -I build` 告警不增加。
4. 相机相关改动用 Aravis 假相机跑一遍采集链路。
