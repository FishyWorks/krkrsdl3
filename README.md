# KRKRSDL3

KRKRSDL3 是用 C++17 和 SDL3 实现的跨平台吉里吉里（KiriKiri）视觉小说引擎。这里维护 TJS2 脚本解释器、图层与窗口、资源读取、音视频播放和内置插件。

本仓库延续原 krkrsdl3 项目的代码与提交历史，由社区独立维护。

## 获取源码

引擎源码、构建脚本和测试在同一个仓库中。`cpp/` 是普通目录，克隆后即可检查七个平台的源文件清单（需要 CMake 3.28+）。

```sh
git clone https://github.com/FishyWorks/krkrsdl3.git
cd krkrsdl3
cmake -P tests/check_sources.cmake
```

试用开发版时，在克隆命令中加入 `--branch develop`。如果以前使用 `krkrsdl3_build`，请先保存主工程和 `cpp/` 里的本地修改，再将本仓库克隆到新目录。旧版本仍按对应提交的说明构建。

## Windows x64 快速开始

安装 Git、Visual Studio 的「使用 C++ 的桌面开发」工作负载和 Windows SDK。根据编译器选择 CMake 版本。

| Visual Studio | CMake | 脚本参数 | 输出目录 |
| --- | --- | --- | --- |
| 2026 | 4.2+ | `2026` | `out/windows-msvc-2026/Release` |
| 2022 | 3.28+ | `2022` | `out/windows-msvc/Release` |

在仓库根目录的 PowerShell 中运行。以下以 VS 2026 为例。

```powershell
./script/prepare-vcpkg.ps1
./script/build-windows-msvc.bat 2026
```

首次运行需要联网下载工具和依赖，FFmpeg 编译耗时较长。准备脚本按 [vcpkg.json](vcpkg.json) 中的 `builtin-baseline` 在 `out/` 检出 vcpkg，只在当前会话设置 `VCPKG_ROOT`。换一个 PowerShell 窗口后可重跑准备脚本。更换工具链时使用新的构建目录。

### 验证运行时

安装 Python 3.10+。下列命令使用自带场景，无需另行下载游戏。第一条测试插件加载和静态画面点击，第二条测试影片、图层、窗口、存读档和磁盘音频。

```powershell
$exe = "out/windows-msvc-2026/Release/krkrsdl3.exe"
python -B tests/smoke.py --exe $exe
python -B tests/regression.py --exe $exe --disk-audio
```

VS 2022 请改用表中的输出目录。测试报告位于 `out/regression-*/`。OpenGL、Vulkan、系统播放器和 H.264/AAC 长片测试的条件见[离屏测试说明](tests/autotest.md)。

### 可选的 Theora 视频解码器

默认由 FFmpeg 解码 Theora。若要优先使用 libtheora，在已准备好 vcpkg 的 PowerShell 中执行以下命令。

```powershell
cmake --preset "Windows Config MSVC 2026" -B out/theora -DUSE_THEORA=ON
cmake --build out/theora --config Release
```

此选项会启用 vcpkg 的 `theora` 特性。FFmpeg 仍负责解复用和音频解码，必须保留 `USE_FFMPEG=ON`。若 libtheora 无法打开视频流，播放器会尝试 FFmpeg。如何确认实际选择见[Theora 回归](tests/autotest.md#theora)。

### 分步构建与 BPG 检查

在已准备好 vcpkg 的 PowerShell 中执行。VS 2022 的预设名去掉末尾的 ` 2026`。

```powershell
cmake --preset "Windows Config MSVC 2026"
cmake --build --preset "Windows Debug Build MSVC 2026"
cmake --build --preset "Windows Release Build MSVC 2026"
cmake --build --preset "Windows Debug Build MSVC 2026" --target check_bpg
cmake --build --preset "Windows Release Build MSVC 2026" --target check_bpg
```

## 平台与构建入口

目前完整编译和离屏回归已在 Windows x64、VS 2026 上验证。其余平台列出构建入口，源清单通过不代表已在目标设备上运行。

| 平台 | 入口 | 主要工具 |
| --- | --- | --- |
| Windows | [MSVC](script/build-windows-msvc.bat) · [LLVM-MinGW](script/build-windows.bat) | Visual Studio 或 LLVM-MinGW |
| Linux | [build-linux.sh](script/build-linux.sh) | GCC、Ninja |
| Android | [Android 工程](android) | Android SDK、NDK |
| macOS | [build-macos.sh](script/build-macos.sh) | Xcode 或 Command Line Tools |
| iOS | [build-ios.sh](script/build-ios.sh) | Xcode、iOS SDK |
| WebAssembly | [build-emscripten.bat](script/build-emscripten.bat) | Emscripten SDK |
| OpenHarmony | [OHOS 工程](ohos) | DevEco Studio |

[构建预设](CMakePresets.json)和[源文件清单](cmake)决定参与构建的模块。常用开关包括 `USE_FFMPEG`、`USE_RENDER_GL`、`USE_RENDER_VK` 和 `ENABLE_AUTOTEST`，可用性取决于目标平台。

## 从哪里读代码

| 关注点 | 入口 |
| --- | --- |
| 脚本语法、编译与执行 | [tjs2](cpp/tjs2) |
| 脚本调用引擎对象 | [core/script](cpp/core/script) |
| 事件循环与窗口 | [core/main](cpp/core/main)、[平台适配](cpp/environ) |
| 图层、合成与渲染后端 | [core/render](cpp/core/render) |
| 数据包、图像、字体、音频与影片 | [core/archive](cpp/core/archive)、[core/media](cpp/core/media) |
| KAG 解析和扩展模块 | [plugins](cpp/plugins) |

## 核心单元测试

从仓库根目录运行以下命令，检查影片像素转换、Theora 头包拆分、精灵合成和图层快照。需要 CMake 3.20+ 和 C++17 编译器，无需下载引擎依赖。

```sh
cmake -S cpp/tests -B out/tests -DCMAKE_BUILD_TYPE=Release
cmake --build out/tests --config Release
ctest --test-dir out/tests -C Release --output-on-failure
```

## 文档和反馈

[图层](docs/layer-system.md) · [渲染](docs/rendering.md) · [窗口](docs/window-system.md) · [E-mote](docs/emoteplayer-analysis.md) · [离屏测试](tests/autotest.md)

请在本仓库的 Issues 中提交问题或建议。报告问题时请附上版本或 `git rev-parse HEAD` 的输出、运行环境和复现步骤。构建失败时请注明工具链、构建命令和第一条错误信息。请移除日志中的个人信息，优先提供可公开的最小脚本。

## 许可与致谢

感谢 W.Dee、KiriKiri Z、原 KRKRSDL3 维护者及历代贡献者。分发前请阅读 [LICENSE](LICENSE)，特别是商业游戏移植版的补充条款。第三方库及游戏素材的许可另行适用。
