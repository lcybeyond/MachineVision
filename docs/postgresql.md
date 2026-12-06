# PostgreSQL 生产数据

## 下载与选择

macOS 推荐安装 [Postgres.app](https://postgresapp.com/downloads.html)，启动后
点击初始化数据库。也可以从 PostgreSQL 官网下载其他发行版，但必须同时保证
Qt 的 QPSQL 驱动能够加载 `libpq`。

检查当前 Qt 驱动的依赖：

```bash
otool -L /path/to/Qt/plugins/sqldrivers/libqsqlpsql.dylib
```

本项目当前开发环境的输出包含：

```text
/Applications/Postgres.app/Contents/Versions/14/lib/libpq.5.dylib
```

因此该环境应使用 Postgres.app，并确保驱动指向的 PostgreSQL 版本存在。若
改用 Homebrew PostgreSQL，不要只安装数据库；还需要重新构建 QPSQL 驱动或
调整其 `libpq` 路径，否则页面会显示“PostgreSQL 驱动不可用”。

## 创建数据库

以下示例使用 `psql`。角色密码需要替换成实际强密码，并与应用配置保持一致。

```sql
CREATE ROLE machinevision LOGIN PASSWORD 'replace-with-a-strong-password';
CREATE DATABASE machinevision OWNER machinevision;
```

角色和数据库只需创建一次。应用连接成功后会自动建表，不需要手工执行建表
SQL；但 `machinevision` 角色必须是数据库所有者，或至少拥有建表和建索引的
权限。

## 应用配置

启动应用后打开“数据库”页面，填写主机、端口、数据库、用户名和密码，然后
点击“保存并连接”。默认配置保存在：

```text
build/Database/database.json
```

安装后的目录不同，实际路径会显示在“数据库”页面底部。可通过
`MACHINEVISION_BASE_DIR` 指定所有本地配置的根目录。密码以明文保存在该
JSON 文件中，文件权限会设置为仅当前用户可读写。生产环境如需更高安全性，
应使用环境变量或后续接入系统钥匙串。

环境变量：

```text
MACHINEVISION_DB_ENABLED
MACHINEVISION_DB_HOST
MACHINEVISION_DB_PORT
MACHINEVISION_DB_NAME
MACHINEVISION_DB_USER
MACHINEVISION_DB_PASSWORD
MACHINEVISION_DB_SSLMODE
MACHINEVISION_MACHINE_NAME
MACHINEVISION_STATION_NAME
```

只要设置了任一数据库环境变量，应用就视为正在使用环境配置，数据库页面
不允许覆盖这些值。`MACHINEVISION_DB_ENABLED` 接受 `1`、`true`、`yes`、
`on`，其他值视为关闭。

## 数据表

- `mv_production_runs`：一次阵列扫描或生产批次，包含配方、产品料号、开始和
  结束时间、总数、OK/NG 数量以及是否中止。
- `mv_inspections`：单个阵列点位的坐标、判定、错误、图像路径和扩展 JSON。
- `mv_logs`：所有 `info`、`warning`、`error`、`critical` 日志。
- `mv_errors`：由 `error` 和 `critical` 日志自动生成的错误记录。

写入在专用线程中执行。数据库断线时任务会保留在内存队列中，每 5 秒尝试
重连；队列上限为 20000 条，达到上限后会丢弃最旧任务并记录错误。数据库
故障不会阻塞图像采集和状态机执行。

PLC、相机插件或脚本中的失败应通过 `Logger.logError()`、`Logger.logWarning()`
或 `Logger.logCritical()` 写入。算法脚本中使用 `log("错误: ...")` 和
`log("警告: ...")` 会自动映射到对应等级。

脚本也可以直接写入一条检测结果：

```javascript
recordProduction({
    pointId: "P1",
    pointIndex: 0,
    x: 10.0,
    y: 20.0,
    z: 0.0,
    ok: true,
    verdict: "OK",
    imagePath: "/path/to/result.png",
    payload: { algorithm: "边缘检测" }
})
```

不传记录号时，主程序会为单条记录生成一个新的批次号。常规阵列扫描无需在
脚本中调用该函数，状态机会自动写入开始、点位结果和结束汇总。

## 集成测试

真实数据库测试默认跳过。设置测试连接串后可验证自动建表、批次、检测、
普通日志和错误日志的完整写入：

```bash
MACHINEVISION_TEST_DATABASE_URL='postgresql://machinevision:password@127.0.0.1:5432/machinevision' \
ctest --test-dir build -R postgres_integration_test --output-on-failure
```
