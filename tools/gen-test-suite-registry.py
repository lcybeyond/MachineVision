#!/usr/bin/env python3
"""生成 tests/TestSuiteRegistry.h/.cpp：扫描 tests/*_test.cpp 中的 QTEST_MAIN 宏。

新增测试文件后重新运行本脚本（CMake 配置阶段也会自动调用），
单一测试目标 machinevisionTests 依靠注册表依次执行所有套件。
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TESTS = ROOT / "tests"
PATTERN = re.compile(r"QTEST_(?:GUILESS_)?MAIN\(\s*(\w+)\s*\)")


def discover():
    classes = []
    for path in sorted(TESTS.glob("*_test.cpp")):
        match = PATTERN.search(path.read_text())
        if match and match.group(1) not in classes:
            classes.append(match.group(1))
    return classes


def main() -> int:
    classes = discover()
    if not classes:
        print("gen-test-suite-registry: no QTEST_MAIN suites found", file=sys.stderr)
        return 1

    header = [
        "// 由 tools/gen-test-suite-registry.py 生成：单一测试目标的套件注册表。",
        "#pragma once",
        "",
        "#include <QObject>",
        "",
        "struct TestSuiteEntry {",
        "    const char *name;",
        "    QObject *(*create)();",
        "};",
        "",
        "extern const TestSuiteEntry kTestSuites[];",
        "extern const int kTestSuiteCount;",
        "",
    ]
    header += [f"QObject *mvCreate{name}();" for name in classes]
    (TESTS / "TestSuiteRegistry.h").write_text("\n".join(header) + "\n")

    source = [
        "// 由 tools/gen-test-suite-registry.py 生成：套件名到工厂函数。",
        '#include "TestSuiteRegistry.h"',
        "",
    ]
    source += [f"QObject *mvCreate{name}();" for name in classes]
    source += ["", "const TestSuiteEntry kTestSuites[] = {"]
    source += [f'    {{"{name}", &mvCreate{name}}},' for name in classes]
    source += ["};", "",
               "const int kTestSuiteCount = int(sizeof(kTestSuites) / sizeof(kTestSuites[0]));",
               ""]
    (TESTS / "TestSuiteRegistry.cpp").write_text("\n".join(source))
    print(f"gen-test-suite-registry: {len(classes)} suites")
    return 0


if __name__ == "__main__":
    sys.exit(main())
