# zrpc

卫星影像 **RPC（Rational Polynomial Coefficient，有理多项式系数）模型** 工具库。

RPC 模型用于在隐藏相机内/外方位元素的情况下，支持地理坐标 `(lon, lat, alt)`
与影像坐标 `(col, row)` 之间的可逆转换。模型规范定义于：
<http://geotiff.maptools.org/rpc_prop.html>

> 当前仓库仅包含**项目框架**：构建系统、第三方依赖接入、代码风格与静态检查、
> 单元测试骨架、命令行工具骨架。RPC 正/逆变换功能后续将基于 GDAL 实现
> （`GDALRPCInfo` / `GDALCreateRPCTransformer` / `GDALRPCTransform`）。

## 依赖

| 依赖 | 版本 / 要求 | 用途 |
| ---- | ----------- | ---- |
| CMake | ≥ 3.20 | 构建系统 |
| 编译器 | C++20（GCC / Clang） | |
| GDAL | ≥ 3.x | RPC 模型读写与正逆变换 |
| OpenCV | ≥ 4.x | 影像处理 |
| Google Test | ≥ 1.x | 单元测试 |
| clang-format | | 代码格式化（Google 风格，列宽 120） |
| clang-tidy | | 静态检查 |

## 目录结构

```
zrpc/
├── .clang-format        代码格式（Google 风格 + 120 列）
├── .clang-tidy          静态检查配置
├── CMakeLists.txt       构建脚本
├── CMakePresets.json    预设（default / debug / tidy / sanitize）
├── cmake/               公共 CMake 模块（编译告警 / clang-tidy / sanitizer）
├── include/zrpc/        公共头文件
├── src/                 库源文件
├── tests/               GTest 单元测试
└── tools/               命令行工具
```

## 构建

```bash
# 配置 + 编译（默认 Release + Ninja）
cmake --preset default
cmake --build --preset default

# 运行测试
ctest --preset default
```

其他预设：

- `debug` —— 调试构建
- `tidy` —— 编译时同时运行 clang-tidy
- `sanitize` —— 开启 AddressSanitizer / UBSan

## 代码风格与静态检查

```bash
# 格式化全部源文件（in-place）
find include src tests tools \( -name '*.cpp' -o -name '*.h' \) -print0 \
  | xargs -0 clang-format -i

# 校验格式是否已规范（无输出即通过）
find include src tests tools \( -name '*.cpp' -o -name '*.h' \) -print0 \
  | xargs -0 clang-format --dry-run -Werror

# 单独运行 clang-tidy（任意预设构建后）
cmake --build build/default --target tidy
```

将编译告警视为错误：`cmake --preset default -DZRPC_WARNINGS_AS_ERRORS=ON`。
