# AGENTS.md

MachineVision：基于 Qt 6.10 + QML 的机器视觉桌面应用（相机采集、算法脚本、状态机执行、
配方、权限、PostgreSQL 生产数据）。

## 常用命令

```bash
cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --target appMachineVision -j4
ctest --test-dir build --output-on-failure
```

联调没有真实设备时，独立启动设备模拟器（虚拟 PLC / Modbus TCP 从站）：

```bash
cmake --build build --target appDeviceSimulator -j4
./build/appDeviceSimulator.app/Contents/MacOS/appDeviceSimulator
```

`compile_commands.json` 是 `build/` 的软链接（已在 `.gitignore` 中忽略），供 clangd 使用。

## 看界面（无需显示器）

```bash
cmake --build build --target uiShot
QT_QPA_PLATFORM=offscreen ./build/uiShot tools/ui-gallery/DesignGallery.qml /tmp/gallery.png 1280x820
QT_QPA_PLATFORM=offscreen ./build/uiShot ui/qml/pages/LoginPage.qml /tmp/login.png 1280x800 --light
```

改 QML 后先渲染再看，不要只靠读代码判断观感。截图已入库在 `docs/images/`。

## 硬性约定

- 新增 QML 文件必须登记到 `cmake/Application.cmake` 的 `QML_FILES`，否则不会进 QML 模块。
- 页面里禁止出现十六进制颜色；一律使用 `Theme.*` 语义令牌（`ui/qml/Theme.qml`）。
- 厂商相关代码只放 `plugins/<vendor>/`，主程序只依赖 `src/plugin_api/`。
- 业务对象按域放 `src/<domain>/`，不要堆在 `src/` 根目录。
- QML 页面用 `Page` 结尾，可复用局部界面用 `Panel` / `Dialog` / `*Widget`。

## 详细指引

本仓库的自定义 skill 位于 `.dsh/skills/`：

- `fluent-design`：Fluent 2 令牌与控件规范。
- `machinevision-build`：构建、测试、假相机、已知失败用例。

QML/CMake 相关规范现在由 Qt 官方技能包提供（`.agents/skills/`，
`npx skills add TheQtCompanyRnD/agent-skills` 安装）：`qt-qml`、`qt-qml-review`、
`qt-cpp-review`、`qt-cmake-project`、`qt-qml-test` 等。

设计与工具链评估见 `docs/tooling-and-fluent-ui.md`。

## 仓库基线

`tests/` 等目录曾长期只有空 blob（新建文件从未 `git add`）。2026-11-30 已执行
`git add -A` 把真实内容写入索引（未 commit）。改测试或做大范围替换前，先确认
`git ls-files --stage <path>` 有真实 hash，必要时先提交/暂存，再动手。

## 当前状态（2026-12-01）

- 测试：单一可执行文件 `machinevisionTests`（46 个 QTest 套件，套件注册表由
  `tools/gen-test-suite-registry.py` 生成）；`ctest` 共 4 个条目全绿
  （`i18n_literals`、`machinevision_tests`、`plugin_load_smoke`、`aravis_camera_smoke`）。
  调试单个套件：`./build/machinevisionTests <名称子串>`。
- Qt 官方 skill 评审（QML lint 1391→1338 / C++ lint 321→193）已闭环，修复记录见
  `docs/tooling-and-fluent-ui.md` 第 58 节。
- 独立应用：`appDeviceSimulator`（虚拟 PLC / Modbus TCP 从站，端口默认 15020），
  用于无真实设备时联调。
- 设计与工具链评估、每轮改动记录：`docs/tooling-and-fluent-ui.md`（第 44 节是
  当前状态与未完成清单）。
- 尚未完成（均需产品或环境输入）：生产数据查询页（需本地 PostgreSQL）、
  IO 输出映射 UI（语义待确认）、相机流式预览（需插件流式接口）。
