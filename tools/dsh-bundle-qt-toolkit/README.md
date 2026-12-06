# Qt 代码导航 bundle

给 DeepSeek Harness 加一组只读代码导航工具（`lsp`），后端是本机的 clangd。

## 装了什么

| Row | 包 | 作用 |
| --- | --- | --- |
| `lsp` | `@deepseek-ai/dsh-lsp` | LSP 能力 seam |
| `lsp-stdio` | `@deepseek-ai/dsh-lsp-stdio` | 按扩展名把 C/C++/ObjC 文件交给 clangd |
| `tool-lsp` | `@deepseek-ai/dsh-tool-lsp` | 模型侧 `lsp` 工具：定义、引用、实现、悬停 |

## 前提

- `/usr/bin/clangd` 存在（Xcode Command Line Tools 自带）。
- 仓库根目录的 `compile_commands.json` 可读。本仓库通过软链接指向
  `build/compile_commands.json`，由 `CMakeLists.txt` 的
  `CMAKE_EXPORT_COMPILE_COMMANDS ON` 生成。

## 配置

`cordis.patch.yml` 里 `lsp-stdio` 的 `servers.clangd`：

```yaml
command: /usr/bin/clangd
args: [--background-index, --header-insertion=never]
extensionToLanguage: { '.h': cpp, '.cpp': cpp, ... }
```

换机器或换 clangd 路径时改这里；`extensionToLanguage` 的键必须是小写带点扩展名。

## 限制

- 只覆盖 C/C++/ObjC。QML 需要单独配 `qmlls`（还没配）。
- 查询是 transient open：每次查询按最新磁盘内容打开文件，不保留编辑中的文档状态。
- 首次索引 166 个编译单元，clangd 后台建索引期间跳转可能较慢。
- 不改代码、不写文件，纯只读。
