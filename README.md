# MachineVision

基于 Qt 6 和 QML 的机器视觉桌面应用。项目支持模拟相机、Aravis GenICam
相机插件、海康 MVS 相机插件、算法脚本、Modbus TCP/串口连接以及全局变量和
运行状态监控。

## 目录结构

```text
MachineVision/
├── CMakeLists.txt                  # 项目入口，只负责寻找 Qt 和包含子模块
├── cmake/                          # CMake 配置拆分
│   ├── Modules.cmake               # C++/QML 业务模块
│   ├── HikCameraPlugin.cmake       # 海康相机插件构建
│   ├── AravisCameraPlugin.cmake    # Aravis 相机插件构建
│   ├── Application.cmake           # 主程序与 QML 文件
│   ├── Deployment.cmake            # 插件部署和安装
│   └── (Tests.cmake / DeviceSimulator.cmake 仅本地开发，不提交)
├── src/
│   ├── app/                        # 应用入口 main.cpp
│   ├── algorithms/                 # 算法接口、默认算法和算法管理
│   │   └── script/                 # JavaScript 脚本引擎和脚本 API
│   ├── cameras/                    # 相机管理、插件发现和模拟相机
│   ├── connections/                # Modbus TCP/RTU、串口和连接抽象
│   ├── configuration/              # 本地 JSON 配置
│   ├── logging/                    # 全局日志
│   ├── plugin_api/                 # 相机插件稳定接口
│   ├── recipes/                    # 整机产品配方快照管理
│   ├── system/                     # 系统资源监控
│   └── variables/                  # 全局变量管理
├── ui/qml/
│   ├── Main.qml                    # 应用主窗口
│   ├── MainContent.qml             # 业务对象装配和页面切换
│   ├── components/                 # Fluent 控件、顶栏、底栏、图像窗口
│   ├── pages/                      # 运行、配方、连接、相机、运动、脚本、状态机、诊断等页面
│   ├── panels/                     # 可复用的设置面板（连接、状态机右栏、状态图画布）
│   ├── logic/                      # 页面逻辑（状态机文档层）
│   └── dialogs/                    # 算法编辑、全局变量弹窗
├── plugins/aravis_camera/          # Aravis GenICam 相机插件
├── plugins/hik_camera/             # 海康 MVS 相机插件
├── resources/                      # QML 资源清单和 SVG 图标
├── tools/                          # 开发工具：uiShot 截图、i18n 检查；设备模拟器源码仅本地
├── tests/                          # 本地测试源码（.gitignore，不提交）
├── .dsh/skills/                    # 本仓库的自定义 skill（fluent-design / build）
└── docs/                           # 插件、开发与设计文档
```

`build/` 是 CMake 生成目录，不属于源码结构。

## 命名约定

- C++ 类、Qt 类型和源文件使用 `PascalCase`，例如
  `CameraManager.h`、`AlgorithmDialog.qml`。
- 可执行目标和 CMake 文件使用项目现有风格：前者使用
  `appMachineVision`，后者使用 `PascalCase.cmake`。
- QML 页面统一以 `Page` 结尾；可复用局部界面使用 `Panel`、`Dialog`
  或 `ImageWindow`。
- 业务对象按领域放入 `src/<domain>/`，不要继续堆在 `src/` 根目录。
- 厂商相关代码只放在 `plugins/<vendor>/`，主程序只依赖
  `src/plugin_api/`。

## 构建

需要 CMake 3.16+ 和 Qt 6.8+，当前开发环境使用 Qt 6.10。macOS 使用
Homebrew 安装 Aravis：

```bash
brew install aravis
```

```bash
cmake -S . -B build
cmake --build build --target appMachineVision -j4
```

macOS 启动：

```bash
./build/appMachineVision.app/Contents/MacOS/appMachineVision
```

## 测试（仅本地开发环境）

`tests/` 和 `cmake/Tests.cmake` 不进入 Git，干净 clone 不会生成
`machinevisionTests`。本地保留测试源码时：

```bash
cmake --build build -j4
ctest --test-dir build --output-on-failure
```

冒烟测试会构建并加载相机插件，检查插件接口、模拟相机、脚本采集链路以及
Aravis 虚拟相机取流。

## 账号与权限

应用采用设备本地账号，不依赖 PostgreSQL，因此数据库断开时仍可登录。首次
部署会创建管理员账号：

```text
用户名：admin
密码：admin
```

首次登录后必须修改密码，新密码至少 8 个字符。账号文件默认保存在应用目录下
的 `Auth/users.json`，安全审计写入 `Auth/audit.jsonl`。可通过环境变量
`MACHINEVISION_AUTH_DIR` 把账号和审计文件放到指定的持久化目录。

系统提供三级角色：

- 操作员：启动、暂停、继续和停止运行，选择并应用已发布配方。
- 工程师：包含操作员权限，并可修改相机、连接、布局、脚本、变量、状态机和
  配方草稿。
- 管理员：包含工程师权限，并可配置数据库、管理账号、重置密码和查看审计。

权限同时在 QML 和 C++ 业务入口校验。界面隐藏无权操作的按钮只是减少误操作，
真正的保护由 C++ 完成。登录会话默认空闲 30 分钟退出；设备执行期间不会因
空闲超时被强制退出。退出登录会销毁当前工作区并停止正在执行的状态机。

配方采用“草稿/已发布”流程：工程师可以编辑和保存草稿，发布后才能被操作员
投入生产。配方版本、发布人和发布时间会随配方保存。软件权限不能替代硬件
急停、安全门和安全继电器，设备安全回路必须独立实现。

## 整机配方

“配方”页面保存的是整台设备针对一款产品的完整配置，不是单独的相机参数：

- 相机、厂商、设备编号和相机参数
- Modbus TCP、串口连接
- 算法及其参数
- 窗口脚本、全局脚本和全局变量
- 运行布局
- 状态机、阵列点位和 IO 映射
- 光栅解除后自动恢复等执行设置

配方以独立 JSON 文件保存在 `build/Recipes/Applications/`。应用启动时不会
自动切换配方；选择配方后必须点击“载入并应用”。应用前会停止当前执行和状态
机，然后恢复整套设备配置。可通过环境变量 `MACHINEVISION_APP_RECIPE_DIR`
指定其他配方目录。

相机页中的“相机参数预设”只保存一台相机的曝光、增益、ROI、像素格式等
参数，与整机产品配方是两个不同层级。

## PostgreSQL 生产数据

应用可通过 Qt 的 QPSQL 驱动把生产批次、点位检测结果、运行日志和错误记录
异步写入 PostgreSQL。数据库断开或尚未配置时，视觉检测和状态机仍可正常
运行，写入任务会进入内存队列并定时重试。

macOS 推荐安装 [Postgres.app](https://postgresapp.com/downloads.html)。
当前开发机的 Qt QPSQL 插件直接依赖 Postgres.app 中的 `libpq`；如果改用
Homebrew PostgreSQL，需要让 Qt 的 QPSQL 插件指向对应的 `libpq`。

下载并启动 PostgreSQL 后，创建应用使用的角色和数据库：

```sql
CREATE ROLE machinevision LOGIN PASSWORD '请替换为强密码';
CREATE DATABASE machinevision OWNER machinevision;
```

然后在应用的“数据库”页面填写连接信息并点击“保存并连接”。应用会自动
创建 `mv_production_runs`、`mv_inspections`、`mv_logs` 和 `mv_errors`
四张表。详细配置、环境变量、表结构和故障排查见
[docs/postgresql.md](docs/postgresql.md)。

## Aravis 相机插件

构建时通过 `aravis-0.8` 的 pkg-config 自动发现 SDK，无需手写头文件和库路径。
配置成功时会输出：

```text
Aravis SDK enabled: 0.8.37
```

macOS 可以用 Aravis 自带虚拟 GigE 相机验证完整链路：

```bash
arv-fake-gv-camera-0.8 -i 127.0.0.1 -s MV-FAKE-01
```

然后在应用的“连接”页面选择 `Aravis GenICam`，刷新设备并连接。插件支持
Mono8、Mono16、RGB8、BGR8、RGBA8、BGRA8 和常见 8 位 Bayer 像素格式。
连接配置还可以设置 `timeoutMs`、`pixelFormat`、ROI、曝光、增益、帧率和
触发源。

## 海康相机插件

未安装 MVS SDK 时，插件仍会编译并以诊断模式加载；此时无法访问真实相机。
官网提供 Windows、Linux 和 macOS 版本，安装包需要与应用的操作系统和
CPU 架构一致。

```bash
cmake -S . -B build -DHIK_MVS_ROOT=/absolute/path/to/MVS
cmake --build build --target appMachineVision -j4
```

SDK 下载地址：

- 中文：https://www.hikrobotics.com/cn/machinevision/service/download/?module=0
- English: https://www.hikrobotics.com/en/machinevision/service/download/?module=0

插件运行时部署位置：

- macOS：`appMachineVision.app/Contents/PlugIns/MachineVision`
- Windows/Linux：`<application directory>/plugins`

完整配置和插件说明见 [docs/camera-plugins.md](docs/camera-plugins.md)。
