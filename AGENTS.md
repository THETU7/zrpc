# agent.md

本文件为 AI 编程 agent 在本仓库工作时的指引。请先完整阅读再动手。

## 1. 项目简介

**zrpc** —— 卫星影像 **RPC（Rational Polynomial Coefficient，有理多项式系数）模型** 工具库。

RPC 模型在隐藏相机内/外方位元素的情况下，支持地理坐标 `(lon, lat, alt)` 与影像坐标
`(col, row)`（pixel/line）之间的**可逆**转换。模型规范：

- <http://geotiff.maptools.org/rpc_prop.html>

**当前状态**：仓库仅含项目框架（构建系统、依赖接入、风格与静态检查、测试/工具骨架），
尚无 RPC 业务代码。新增 RPC 功能时遵循下方“核心约束”。

## 2. 技术栈与环境

| 项 | 要求 / 实测版本 |
| -- | --------------- |
| 语言标准 | **C++20**（`CMAKE_CXX_EXTENSIONS OFF`） |
| 构建系统 | CMake ≥ 3.20（实测 4.3） |
| 编译器 | GCC（实测 16）/ Clang（实测 22） |
| 依赖 | **GDAL**（实测 3.12.4）、**OpenCV**（实测 4.13.0）、**Google Test**（实测 1.17，config 模式，目标 `GTest::gtest_main`） |
| 风格 | clang-format（**Google 风格 + 列宽 120**）、clang-tidy |
| 生成器 | Ninja（预设默认） |

依赖通过 `find_package` 以 config 模式接入；GTest 用系统安装，**不要**引入 FetchContent。

## 3. ⚠️ 核心约束（务必遵守）

**RPC 的正逆变换必须基于 GDAL 已封装的 API 实现，禁止手写多项式求值 / 求逆。**

相关 GDAL API（外部用户视角，均为 `*V2` 的宏别名，见 `gdal.h` / `gdal_alg.h`）：

```c
// 1) RPC 系数与归一化参数容器（= GDALRPCInfoV2，由 GDALRPCCoefficientTag / "RPC" 元数据域填充）
GDALRPCInfo info;   // #define GDALRPCInfo GDALRPCInfoV2

// 2) 创建转换器（= GDALCreateRPCTransformerV2）
//    bReversed: 方向；dfPixErrThreshold: 像素收敛阈值；papszOptions: 选项（如 RPC_HEIGHT）
void* tr = GDALCreateRPCTransformer(&info, bReversed, dfPixErrThreshold, papszOptions);

// 3) 批量变换（原地改写 x/y/z 数组，成功与否写入 panSuccess）
int ok = GDALRPCTransform(tr, bDstToSrc, nPointCount, x, y, z, panSuccess);

// 4) 释放
GDALDestroyRPCTransformer(tr);
```

要点：

- GDAL 头注释明确：RPC 转换器 “src is pixel/line/elev, dst is long/lat/elev”。**方向由
  `bReversed`（创建时）与 `bDstToSrc`（调用时）共同决定**，语义容易混淆，**必须用往返
  测试（round-trip）验证方向，不要凭记忆下结论。**
- 项目自身只做薄封装（RAII 管理转换器、批量/单点便捷接口、错误处理、可选的高度/DEM 注入）。
- 不要重新实现 20 项三次有理多项式，不要自写牛顿迭代求逆。

## 4. 常用命令

```bash
# 构建（默认 Release + Ninja）
cmake --preset default
cmake --build --preset default

# 测试（注册到 CTest）
ctest --preset default

# 代码风格：检查 / 就地格式化
find include src tests tools \( -name '*.cpp' -o -name '*.h' \) -print0 \
  | xargs -0 clang-format --dry-run -Werror      # 检查（无输出即通过）
find include src tests tools \( -name '*.cpp' -o -name '*.h' \) -print0 \
  | xargs -0 clang-format -i                      # 就地格式化

# 静态检查：单独跑 clang-tidy（任意预设构建后均可）
cmake --build build/default --target tidy

# 编译时即对每个目标跑 clang-tidy（最严格）
cmake --preset tidy && cmake --build --preset tidy

# 调试 / 内存检查预设
cmake --preset debug        # Debug
cmake --preset sanitize     # Debug + ASan/UBSan
```

可选开关：`-DZRPC_WARNINGS_AS_ERRORS=ON`（告警视作错误）。
跳过子项：`-DZRPC_BUILD_TESTS=OFF` / `-DZRPC_BUILD_TOOLS=OFF`。

## 5. 代码规范

- **格式**：clang-format 已配置为 Google 风格 + 120 列（见 [.clang-format](.clang-format)）。
  提交前务必跑 `clang-format -i`。
- **静态检查**：见 [.clang-tidy](.clang-tidy)。已按库场景排除若干误报项
  （如 `misc-use-internal-linkage`），新增误报优先在 `.clang-tidy` 中按需排除，而非改坏代码。
- **编译告警**：默认开启 `-Wall -Wextra -Wpedantic` 等（见 [cmake/CompilerWarnings.cmake](cmake/CompilerWarnings.cmake)）。
  **不得引入新的编译告警。**
- **命名**：沿用 Google 风格惯例——函数/类 `PascalCase`、变量 `snake_case`、常量 `kPascalCase`。
- **C++ 头**：项目公共头放 `include/zrpc/`，源文件中用 `#include "zrpc/xxx.h"`。

## 6. 目录与新增代码位置

```
include/zrpc/   公共头（库对外 API）
src/            库源文件；新增 .cpp 需在根 CMakeLists.txt 的 add_library(zrpc ...) 中登记
tests/          GTest；新增用例需 link `zrpc::zrpc GTest::gtest_main`，并经 gtest_discover_tests 注册
tools/          命令行工具
cmake/          公共 CMake 模块（编译告警 / clang-tidy / sanitizer）
```

新增库源后，记得：① 加入 `add_library(zrpc ...)`；② 如需被 `tidy` 目标覆盖，它已自动包含
`zrpc` 的 SOURCES。新增的头/源都会被第 4 节的 `find ... clang-format` 命令覆盖。

## 7. 完成定义（Definition of Done）

改动自认为完成前，**必须**依次跑通且全绿：

1. `cmake --build --preset default` —— 无编译告警、无错误；
2. `ctest --preset default` —— 全部用例通过；
3. clang-format `--dry-run -Werror` —— 无格式违规；
4. `cmake --build build/default --target tidy`（或 `--preset tidy`）—— 无 clang-tidy 诊断。

不要在未验证的情况下声称“已完成”。

## 8. 其他注意

- 不要擅自重写或扩大本框架（如引入 RPC 手写实现、更换依赖管理方式）；按需增量推进。
- `compile_commands.json` 通过根目录软链指向 `build/default/`，供 clangd / clang-tidy 使用；
  切换预设后注意软链目标可能需要更新。
- GDAL 链接到 `zrpc` 库（PRIVATE）；工具与测试通过 `zrpc::zrpc` 别名使用库。
