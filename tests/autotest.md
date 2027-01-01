# 离屏自动化测试宿主（autotest）

给「不开窗口、不出声，按帧推进，随时截图，能点能打字，还能跑脚本」这套验证流程用的宿主模式。
自研取向：**无常驻服务、无网络**，一次跑一趟旅程，产物落成 PNG + 文本报告，
要改判据就改脚本再跑一遍。

- 引擎侧：`cpp/environ/PlatformAutoTest.h` + `cpp/environ/sdl3/sdl3_autotest.cpp`（SDL3 主循环与送显钩子）
- 脚本侧：`cpp/plugins/autotest.cpp`（ncbind 模块 `autotest.dll`，暴露全局 `AutoTest`）
- 启动器与示例旅程：`tests/run.py`、`tests/harness_boot.tjs`、`tests/harness_click.tjs`（本文档同目录）

## 运行时回归

在仓库根目录执行，替换实际可执行文件路径。需要 Python 3 和开启 ENABLE_AUTOTEST 的 SDL3 构建。默认影片测试使用支持 AVI、原始视频和 PCM 的 FFmpeg。

```sh
python -B tests/smoke.py --exe out/full/Release/krkrsdl3.exe
python -B tests/regression.py --exe out/full/Release/krkrsdl3.exe --disk-audio
```

第一条检查插件注册、正常解析与静态画面点击。第二条使用软件渲染和 SDL 虚拟窗口，生成自制短片、资源和独立存档。在 `out/regression-*` 中检查每个进程的 `runner.log`、`console.log`、`state.txt` 及截图。脚本缺少完成标记、进程非零退出或超时均判失败。常规用例限时 20 秒，两分钟影片限时 130 秒。

- 影片覆盖 I420、BGR24、PCM、损坏输入、暂停恢复、定位、片尾、重开与中途关闭。
- Windows 的 `USE_FFMPEG=OFF` 程序使用 `--media-foundation`。保留有声和无声 NV12，另测 I420 底部色条和 BGR24 的行填充、上下方向与通道顺序。损坏输入在系统后端应由空图层播放器结束，FFmpeg 应拒绝打开。两者随后都要重新打开正常影片。参数只选择测试场景，后端由编译选项决定。
- 可选的 `--disk-audio` 另跑一次连续播放，要求 SDL disk 输出 S16LE 双声道 44100 Hz。检查四次白条与四次音频脉冲各自相对首个事件的时间，目标间隔 500 ms，允许偏差 100 ms。此项无法测量扬声器和显示器之间的绝对延迟。没有该驱动时可省略此参数。
- 在具有显示驱动的机器上追加 `--gpu`，用 OpenGL 和 Vulkan 分别复测取景、混合、缩放和点击。窗口仍离屏，运行时检查初始化日志及软件回退。两种后端都必须可用。
- 画面与输入覆盖转场中间帧、两个主图层的取景与混合、缩放和全屏状态切换、模拟 ZoomView 回调、点击及关闭次窗口。实际 DPI 和移动端触摸需单独验证。
- 脚本与存储覆盖 KAG 错误行、目录枚举、PBD、LZ4、最小 PSB v4、同槽位隔离、嵌入与外置缩略图。读档时颠倒两个目录的顺序，并校验文件时间和摘要。

### KAG3 模板与跨进程读档

使用 [krkrz/kag3 固定版本的 ZIP](https://github.com/krkrz/kag3/archive/1f3ab309106d210e3169bbbe0fb4e066ae463b42.zip)，解压后把原始 `data` 目录传给 `--data`。保留日文文件名和原始换行。使用干净的程序目录，避免旁边的补丁包或初始化脚本改变结果。

```sh
python -B tests/kag3.py --exe out/full/Release/krkrsdl3.exe --data out/kag3-1f3ab309106d210e3169bbbe0fb4e066ae463b42/data
```

脚本校验模板目录摘要，在独立的 `out/kag3-*/` 下运行三个软件离屏进程。原样模板使用独立存档目录。后两个进程只在副本中换入 `tests/kag3/` 的剧本，共用本轮的 0 号槽位。

| 进程 | 检查内容 |
|---|---|
| `template` | KAG 3.32 stable rev. 2 使用内置解析器执行到 `*start`，历史行显示「こんにちは。」 |
| `save` | 点击翻页，跨文件调用后返回，检查宏、台词、两个链接和分数 7，保存后点击「海へ」到达「海の駅」，分数 17 |
| `load` | 从分数 −1 的入口读档，恢复同一选择页，点击「山へ」到达「山の駅」，分数 27 |

每个进程的 `state.txt` 记录插件、标签、帧摘要和断言。检查退出码和完成标记后，比较读档前后的选择页 PNG、槽位内容摘要和修改时间。不同剧情画面须可区分。失败时查对应的 `runner.log` 和 `console.log`。固定字体下的字形和存档菜单操作仍需单独验证。跨引擎互读见下节。

#### Windows 互读对照（可选）

将 [吉里吉里 Z 1.4.0r2](https://github.com/krkrz/krkrz/releases/tag/1.4.0r2) 的 `krkrz_20171225r2.7z` 解压到 `out/`，在上述命令末尾追加 `--krkrz out/krkrz_20171225`。脚本核对并单独复制 `tvpwin64.exe`、`plugin64/menu.dll` 和 `plugin64/KAGParser.dll`。不传该选项时仍只跑 SDL3。

启用对照后共启动 8 个进程。两端各跑模板问候、保存和自读，再分别读对方的存档。每次互读只把 `data0.kdt` 复制到空目录，检查读取前后文件摘要和修改时间。查看 `krkrz/from-sdl/state.txt` 和 `from-krkrz/load/state.txt` 核对两个方向。读档后都应回到分数 7 的选择页，走山线得到 27 分。

Z 侧在模板副本加入 `AfterInit.tjs`，通过 KAG 的 `onPrimaryClick` 和 `processLink` 推进同一剧本。两端核对停点、台词、变量、分支与结局。SDL3 侧额外比较读取两种来源存档时的选择页和结局截图。Z 侧的真实输入和画面差异需单独验证。

#### KAG3 扩展场景与音频对照

沿用上面的模板和构建。完整运行需要 SDL disk 音频驱动和支持原始 I420 AVI 的 FFmpeg 构建。测试在本地生成色块图、短片和单声道方波，原模板保持不变。

```sh
python -B tests/kag3_suite.py --exe out/full/Release/krkrsdl3.exe --data out/kag3-1f3ab309106d210e3169bbbe0fb4e066ae463b42/data
```

默认运行 17 项。Windows 追加 `--krkrz out/krkrz_20171225` 后共 37 项。可在命令末尾用 `--only saves layout` 等组合选项缩小范围。每个读取进程只拿一份槽位副本，写入进程一次生成四个槽位。

| 选项 | 验收条件 | Z 对照 |
|---|---|---|
| `saves` | 检查 c、z 两种 KDT 头和 8、24 位 BMP 的尺寸、色块及内嵌数据偏移。新写入的 24 位图还要核对消息框亮度 128 及中心列上下两处的混合色。重启后恢复到 chapter.ks 的渡し場，栈深 1，变量 41，输出「港」。返回 first.ks 后栈深 0，变量 42。读取前后槽位摘要、修改时间不变 | 自读及双向互读 |
| `semantics` | 嵌套宏、带空格参数、缺省值和条件求值产生「青 空A既定B」与 22。bad.ks 的未闭合引号必须在第 3 行被拒绝 | 同一组断言 |
| `complex` | 注册再移除自定义标签，捕获动态脚本异常。两层调用、嵌套宏和参数求值产生「入1青 空2青 空2出1戻0」与 23 | 同一组断言 |
| `layout` | 26 号斜体复位为 24 号常规，再设字号 32，注音「うみ」在「海」后清空，第二行原点 (8, 84)、基线 44、行距 6，记录字体和文本宽度，换行与历史匹配，文字延迟按 25 → 0 → 25 切换 | 同一组状态断言 |
| `modes` | 自动越过行末和页末等待，取消后停住，再跳过到停止标签并退出跳过模式 | 同一组断言 |
| `layers` | 观察到交叉淡化等待，结束后核对底图像素、可见按钮与单次命中 | Z 调用链接处理，SDL3 注入点击 |
| `wipe` | 黑白规则转场接左侧滚动，检查两次等待和结束像素。SDL3 另查中间帧方向与半透明消息框的合成像素 | 等待及结束状态 |
| `blend` | 20 组加法 Alpha 快照与缩略图，另查饱和加法和单行、单列缩小到一个像素 | 同一组像素断言 |
| `audio` | BGM、SE0、SE1 依次播放并等待结束。SE1 用测试信号模拟语音槽。磁盘录音须按顺序收到 132、220、367 个正沿 | 仅 SDL3 |
| `video` | 两秒 AVI 经 FFmpeg rawvideo 解码，图层像素随播放改变，进度前进，`[wv]` 后停止 | 仅 SDL3 |
| `plugins` | 剧本内调用 dirlist 列目录、util_generic 求摘要、PackinOne 写入并读回数组 | 仅 SDL3 |
| `wave` | 不加载 KAG，直接用 WaveSoundBuffer 首次播放约 300 ms 的同一段 BGM 标记，必须收到 132 个正沿 | 仅 SDL3 |
| `wave-short` | 同一播放器首次播放约 75 ms 的短音效，首个 125 ms 解码单元已到文件末尾，仍须收到 33 个正沿 | 仅 SDL3 |

单独排查首次播放时无需模板。每个用例在新进程中播放一次，可重复执行下面的命令核对间歇性缺段。

```sh
python -B tests/kag3_suite.py --exe out/full/Release/krkrsdl3.exe --only wave wave-short
```

检查命令退出码和 `out/suite-*/results.json`。脚本在单项断言失败后继续其余独立测试，全部通过才退出 0。`state.txt` 的 `DONE` 只表示脚本完成，仍需通过宿主的文件、解码器和音频检查。音频要求 SDL disk 输出为 S16LE 双声道 44100 Hz，查看 `audio.raw` 和 `cycles.json` 可区分状态切换正常但实际静音或缺段的情况。

SDL3 的 `sdl-layout/text.png`、`sdl-layers/button.png` 供复查。这组测试不判定跨引擎字形一致性、实体设备输出或真实作品兼容率。

#### KAG 窗口与 E-mote

```sh
python -B tests/kag3_viewport.py --exe out/full/Release/krkrsdl3.exe --data out/kag3-1f3ab309106d210e3169bbbe0fb4e066ae463b42/data --gpu
```

默认使用软件渲染。追加 `--gpu` 需要可用的图形会话，同时检查 OpenGL 和 Vulkan 的启动日志，回退到软件渲染即失败。副本在 KAG 创建主图层前挂接 DrawDeviceD2Dm，第二个主图层通过 Motion.ResourceManager 和 Motion.Player 加载本地生成的 PSB v3 信号灯。检查首帧、透明边界、动作切换、卸载重载及 LayerExImage 的亮度操作。测试脚本实现 `ZoomView.resetScreenRect`，在原尺寸、半尺寸、全屏和还原后检查回调、截图投影与主图层点击。这里只覆盖该回调和自制模型。

#### 旧测试存档与公开工程

使用同一份固定版本的 KAG3 模板。旧档用本机可信的 `kag3.py` 和 `kag3_suite.py` 成功运行目录，后者应包含 `saves`。将示例路径换成实际输出。不要传入未知来源的游戏存档。

```sh
python -B tests/kag3_migrate.py --exe out/full/Release/krkrsdl3.exe --data out/kag3-1f3ab309106d210e3169bbbe0fb4e066ae463b42/data --base-run out/kag3-OLD --suite-run out/suite-OLD
```

脚本在新目录读取五种槽位副本，比较默认路线与旧记录，按扩展场景的断言核对其余四档，检查读取前后的文件摘要和修改时间。此项只验证这些剧本的旧档。

公开工程分别取 [krkrz/kag3_ham 的 ZIP](https://github.com/krkrz/kag3_ham/archive/78906d60b61ca9dd5793920b134e22f8c15917b5.zip) 和 [Kirikiri SDL2 Demo 的 ZIP](https://github.com/krkrsdl2/krkrsdl2-kag3-demo/archive/56b5ec7aacf09bb8e0095192dfb423d1dfd93046.zip)。解压后保留原始目录和换行。以下命令校验输入摘要后使用独立副本，Windows 可分别追加 `--krkrz out/krkrz_20171225` 对照。

```sh
python -B tests/kag3_ham.py --exe out/full/Release/krkrsdl3.exe --data out/kag3_ham-78906d60b61ca9dd5793920b134e22f8c15917b5/data
python -B tests/kag3_demo.py --exe out/full/Release/krkrsdl3.exe --data out/kag3-1f3ab309106d210e3169bbbe0fb4e066ae463b42/data --demo out/krkrsdl2-kag3-demo-56b5ec7aacf09bb8e0095192dfb423d1dfd93046/data-demo
```

- Ham 运行原菜单和问候，在副本的 `1.ks` 末尾追加检查点。通过 Ham 的快捷存读接口写入 500 号 BMP，随系统文件复制给新进程。标题从四项变为五项，系统变量从 79 改为 93，读档后保留 93，历史恢复且剧情分数从 41 前进到 42。单引擎写读共两次，加入 Z 后两次写入与四次读取共六次。
- Demo 把原样 `data-demo` 覆盖到上述 Z 版 KAG3 模板副本，替换上游构建使用的 SDL2 模板。选择英文 KAG 介绍，使用跳读，先提交错误答案再输入正确乘积。核对 17 个雪花对象和计时器的启用与释放，最后从内部链接返回六项菜单。每个进程限时 90 秒，其他场景仍为 20 秒。只测这条路线，未触发外部网址。

#### 两部公开作品的指定路线

输入目录仅保留下表所列版本中的 `.ks`、`.tjs`、`.asd`、`.png`、`.bmp`、`.jpg`、`.tlg` 文件，扩展名忽略大小写。保留上游原始字节和路径大小写，排除 `bgm/`、`sound/`。使用有权测试的本地副本，脚本会在执行前校验目录摘要。仓库不提供作品文件。

| 参数 | 来源 | 目录和额外筛选 |
|---|---|---|
| `haunting` | [The Haunting · 76fc97e](https://github.com/xhuang6/The_Haunting/tree/76fc97e3b82e62d6caa8a8524bf10eac66c274fd) | `Data/`，141 个文件 |
| `yozakura` | [落樱约定 · 913c32c](https://github.com/bakaxh/Yozakura-Luminoir/tree/913c32c328406bedf061e3f23403cee4cdf4bd0c) | `data/`，排除 `fgimage/`，`rule/` 仅保留 `ysr036.png`，89 个文件 |

```sh
python -B tests/kag3_works.py haunting --exe out/full/Release/krkrsdl3.exe --data out/haunt-76fc97e/Data
python -B tests/kag3_works.py yozakura --exe out/full/Release/krkrsdl3.exe --data out/yoza-913c32c/data
```

两项均在独立副本里用静音 WAV 占位，通过剧本链接处理函数选择菜单。用例只执行指定路线，不验证原版音频、外部二进制插件或全部按钮。

- The Haunting 将混合编码的非 ASCII 脚本转为 UTF-16，存档重定向到独立目录。依次选择 Start、Accept、Corbitt's House、Leave、Report、Yes，检查坏结局、制作名单和返回主菜单。
- 落樱约定替换三个脚本中的音频后缀，在已发布的第一章末尾追加停止标签。检查标题、自定义存读菜单的 8 个槽位和 19 个链接、章节工具栏和 16 次等待。用 KAG 接口跳过确认框写入 0 号档，在新进程核对读档列表后恢复，再次抵达章节末尾。读档前后检查槽位内容和修改时间。

#### 多通道暂停与恢复

在同一播放设备上检查单路暂停。无需 KAG 数据，使用 SDL disk 和合成测试信号。

```sh
python -B tests/wave_controls.py --exe out/full/Release/krkrsdl3.exe
```

- `isolation` 让语音槽以暂停状态起播，另一通道播放音效。恢复语音后分别在播放前和暂停期间定位到第 6600 个采样，最后完整重播。五段分别应有 220、132、66、66、132 个正沿。
- `overlap` 验证两路实际混音、中途暂停后另一通道独立输出、再恢复剩余语音。
- `fades` 循环 75 ms 的短音效，检查淡入、持续输出、淡出和停止。检查点和录音保存在 `out/controls-*/`。

### 插件与可见窗口

插件冒烟会在全新进程中检查错误模块名、字节序常量、UTF-16LE 摘要、DrawDeviceD2D 尺寸、KAGParserExb 替换和 KAG 标签跳转。
`tests/regression.py` 的 `kag` 用例另外从磁盘读取 UTF-16LE 剧本，覆盖跨文件 `call`、`return`、错误行和内存回调。

在 Windows 桌面上运行以下命令会短暂切换全屏。默认使用 OpenGL，也可指定 `software` 或 `vulkan`。测试要求系统支持按显示器感知 DPI 的 V2 模式。

```sh
python -B tests/fullscreen.py out/windows-msvc-2026/Release/krkrsdl3.exe --renderer opengl
```

窗口显示后，脚本用 DrawDeviceD2Dm 复测双主图层的取景、混合和裁切。在初始窗口、缩放、全屏和恢复窗口四个阶段分别检查四角与中心的合成点击。截图取自引擎合成帧，ZoomView 使用模拟回调。

在输出目录查看 `metrics.log`。客户区应从 320×180 扩展至所在显示器的完整像素范围，左上角相对偏移为零，随后恢复 320×180。`run/console.log` 记录实际渲染后端，`run/state.txt` 记录像素与点击断言。后端回退、缺少窗口切换记录或缺少完成标记均判失败。

### 可选的 H.264/AAC 回归

提供带 libx264 和 AAC 编码器的 FFmpeg 命令行程序即可生成 MP4 测试片。播放端需支持 MP4、H.264 和 AAC。命令行程序只用于制片，常规回归无需安装它。

```sh
python -B tests/regression.py --exe out/full/Release/krkrsdl3.exe --ffmpeg ffmpeg --disk-audio --soak
```

系统播放器构建仍需追加 `--media-foundation`。只加 `--ffmpeg ffmpeg` 时测试两秒短片的播放、暂停和跳转。样片为 20 fps，关键帧间隔 40 帧，跳到 1100 ms 后位置和画面都应前进。

加上 `--disk-audio` 后检查完整短片的四次闪光和四次提示音。从 1200 ms 开始播放时，只应保留 1500 ms 的一组提示。每段音频脉冲至少需要 220 个左声道采样的绝对值超过 1000，以排除 AAC 尾部的短暂振铃。

FFmpeg 播放器还会检查 4 秒、10 fps 的 `mp4-tail`。低帧率会延长片尾视频帧等待展示的时间，期间仍应连续输出音频。八次提示须全部出现，末次也要满足 100 ms 的节奏偏差上限。

`--soak` 需要同时指定 `--ffmpeg` 和 `--disk-audio`。它追加两分钟连续播放，要求闪光和提示音各 240 次，分别沿用相对首次提示的 100 ms 偏差上限。

### Theora

制片程序还需要 libtheora 和 libvorbis 编码器。对启用 `USE_THEORA` 的构建执行以下命令。测试默认构建时，替换程序路径并改用 `--theora-decoder ffmpeg`。

```sh
python -B tests/regression.py --exe out/theora/Release/krkrsdl3.exe --ffmpeg ffmpeg --disk-audio --theora-decoder theora
```

脚本用同一段 Theora/Vorbis 数据测试 Ogg 和 Matroska。每次打开影片都要在 `console.log` 中看到预期的解复用器、视频解码器和编码格式。启用独立解码时应为 `Movie: demuxer=ffmpeg video=theora codec=theora`。

两秒短片应有四组闪光和提示音，跳到 1200 ms 后只剩一组。十秒 Ogg 应有二十组，跳到 7200 ms 后只剩五组。两种片长都按 100 ms 的节奏偏差上限检查。此项测试不适用于 `--media-foundation`。

脚本打印每份 Theora 样片的 SHA-256。以下三项检查失败恢复和退出行为。

- `ogv-recovery` 只保留 Ogg 首个识别页，要求打开失败。随后用同一播放器三次打开无音轨 Ogg，分别播放到片尾、播放中关闭、暂停后关闭。三次都要命中指定解码器。
- `mkv-fallback` 仅改动 Matroska 内 Theora 注释头签名的一个字节。启用独立解码时，正常样片应选 libtheora，损坏样片应回退到 FFmpeg，仍有四组闪光和提示音。默认构建的两份样片都应选 FFmpeg。
- `ogv-exit` 在十秒有声 Ogg 播放期间直接请求退出。检查已有画面和磁盘音频提示，进程须在超时前正常结束。

---

## 0. 编译开关

整块能力由根 `CMakeLists.txt` 的 `option(ENABLE_AUTOTEST ... ON)` 控制，可以整块摘掉：

```
cmake -D ENABLE_AUTOTEST=OFF out/windows && cmake --build out/windows --config Release   # 发布构建：摘掉测试宿主
cmake -D ENABLE_AUTOTEST=ON  out/windows && cmake --build out/windows --config Release   # 日常/测试构建（默认）
```

（宏是全局 `add_definitions`，所以来回切换会触发整棵工程重新编译；源文件数 304 ↔ 302。）

关闭时的效果：
- `sdl3_autotest.cpp`、`plugins/autotest.cpp` 不进源文件列表（`cmake/cmake_environ.txt`、
  `cmake/cmake_plugins.txt`），`autotest.dll` 模块不注册，`AutoTest` 全局不存在；
- 宏 `_KRKRSDL3_AUTOTEST` 不定义，`PlatformAutoTest.h` 里的声明换成同名 `inline` 空实现，
  所以 `sdl3_app.cpp` / `TVPWindow.cpp` 的调用点不需要各自的 `#ifdef`，编译期就被折成常量
  （`nm` 查产物里 `TVPAutoTest*` 符号数量为 0，实测已验证）；
- `-offscreen` / `-silent` / `-frames` / `-dump` / `-at_harness` 变成无人读取的普通命令行项，
  游戏照原样启动。

---

## 1. 命令行开关

| 开关 | 作用 |
|---|---|
| `-offscreen` | 窗口带 `SDL_WINDOW_HIDDEN` 创建且始终不显示；同时**不**隐藏控制台，stdout 可以继续收日志 |
| `-silent` | 在 `SDL_Init` 前把 `SDL_AUDIO_DRIVER` 设成 `dummy`：音频链路照常走，声音不落地 |
| `-frames=N` | 呈现满 N 帧就收尾退出（脚本卡住时的硬上限） |
| `-dump=PATH` | 退出前把最后一帧写成图片（扩展名 `png` / `bmp`） |
| `-at_harness=PATH` | 游戏**正常启动之后**再执行这个本地 TJS 脚本，由它接管后续流程 |

既有的 `-render=software` / `-window=WxH` / `-vsync=0` / `-stretch=1` 都照常可用；
离屏跑建议 `-render=software -vsync=0`（最快最稳，且三种后端都能截图，各后端回读方式见 §5）。

完全无显示环境再加 `SDL_VIDEODRIVER=dummy`（`run.py --dummy`），已实测截图照样有效。

不带任何上述开关时，主循环与送显路径各自只剩一个恒假的 `TVPAutoTestActive()` 分支，
除此之外没有任何残留（`autotest.dll` 也不加载）；想连这个分支都不要，按 §0 用 `ENABLE_AUTOTEST=OFF` 重新配置——
`TVPAutoTestActive()` 在关闭的构建里是 `inline` 常量 false，整个块编译期就折没了。

## 2. AutoTest 脚本 API

宿主脚本第一行先 `Plugins.link("autotest.dll");`，之后全局 `AutoTest` 可用。
坐标一律是**窗口像素坐标**（和真实鼠标事件同一解释路径，letterbox 偏移与缩放由引擎换算）。

| 调用 | 含义 |
|---|---|
| `AutoTest.capture(path)` | 预约抓取 → 跑一帧 → 写成 png/bmp。刚注入的输入会算进这一帧 |
| `AutoTest.pump(n)` | 立即跑 n 个完整帧，返回实际跑过的帧数 |
| `AutoTest.frame()` | 已呈现帧数 |
| `AutoTest.checksum()` / `brightness()` | 最近一次 capture 那帧的 RGB 指纹（16 位十六进制）与平均亮度 0-255 |
| `AutoTest.size()` / `title()` / `offscreen()` | 窗口尺寸串、窗口标题、是否离屏 |
| `AutoTest.click(x, y)` / `rightClick` / `doubleClick` | 移动 + 按下 + 空跑两帧 + 松开，节奏与真人点击一致 |
| `AutoTest.moveTo(x, y)` / `mouseDown` / `mouseUp` / `wheel(x, y, dx, dy)` | 拆开用的原子输入 |
| `AutoTest.tapKey(name, hold)` / `keyDown(name)` / `keyUp(name)` | 按键，`name` 用 SDL 扫描码名（`RETURN` `ESCAPE` `SPACE` `LEFT` `A` `F1` …） |
| `AutoTest.type(text)` | 文本输入（走引擎的 IME 提交路径，可输中文） |
| `AutoTest.log(n)` | 引擎日志最后 n 行 |
| `AutoTest.write(path, text)` | 把文本写进本地文件（自己的报告/断言结果） |
| `AutoTest.lastError()` | 最近一次注入/导出的失败原因 |
| `AutoTest.quit()` | 结束进程 |

TJS2 字面量提醒：数组是 `[a, b]`（`.add()` / `.length`），字典是 `%[k: v]`——`%[...]` 不是数组。

## 3. run.py 启动器

```
TESTGAME=/path/to/testgame        # 换成你的测试游戏目录
python tests/run.py --game "$TESTGAME/data.xp3" \
    --harness tests/harness_boot.tjs --frames 2400 --every 400
python tests/run.py --game "$TESTGAME/data.xp3" \
    --harness tests/harness_click.tjs --click 90,310 --key ESCAPE --arg at_settle=90 --dummy
```

常用项：`--game`（默认 `out/testgame/data.xp3`，仓库里通常不存在，请用 `--game`
显式指定测试游戏，如 `"$TESTGAME/data.xp3"`）、`--harness`、`--out`（默认 `out/autotest/<时间戳>`）、
`--frames`、`--every`、`--click X,Y`（可重复）、`--key NAME`（可重复）、`--type 文本`、
`--arg K=V`（任意自定义旋钮，转成 `-K=V`）、`--window WxH`、`--renderer`、`--visible`、`--dummy`、
`--dump-last`、`--dry-run`。

跑完打印 `exit=`、产物 PNG 列表、`state.txt` 内容和 console.log 末尾。

## 4. 示例旅程

在仓库根目录执行以下检查。第一条只需 CMake 和已检出的 cpp，第二条需要开启 AutoTest 的 SDL 构建和 Python 3.10 以上版本。

```sh
cmake -P tests/check_sources.cmake
python tests/smoke.py --exe out/windows/Release/krkrsdl3.exe
```

清单检查覆盖七个平台的常用开关组合，不能代替目标平台的编译和运行。
冒烟测试使用自带的小场景，验证内置插件、点击回调和前后画面指纹。任一检查未通过时返回非零退出码。
为保留静态场景首次送显的画面，run.py 对自带的交互脚本自动启用 `-dump`，会额外生成 last.png。
直接启动引擎时请显式传入 `-dump=路径`。持续回读会影响性能，其他自定义宿主仍自行选择。

- `tests/harness_boot.tjs`：按 `-at_frames` 推进，每 `-at_every` 帧存一张 `boot_<帧号>.png`，
  再把帧号 / 标题 / 指纹 / 亮度逐帧记进 `state.txt`。用来看启动过程在哪一帧变成什么。
- `tests/harness_click.tjs`：稳定 `-at_frames` 帧后，依次注入 `-at_clicks` / `-at_keys` /
  `-at_type`，每步前后各截一图，`state.txt` 里给出 `changed=0/1` 与前后指纹——这一步到底有没有生效。
- `tests/harness_perf.tjs`：预热 `-at_every` 帧后用 `System.getTickCount()` 测
  `-at_frames` 帧墙钟时间，写出 `perf.txt`（`fps` / `msPerFrame`）。用于渲染后端
  性能对比；须用真正绑定 DrawDeviceD3D 的游戏（如 `<测试游戏目录>/data.xp3`），
  否则只走软件 RenderManager 看不出后端差异。详见 `docs/rendering.md` §8。

迭代方式：先跑 boot 找到目标画面 → 看图定坐标 → 用 click 旅程带坐标重跑 → 看 `changed` 与前后两图。

## 5. 已知边界

1. **三种后端都能截屏，只有一条取帧通路**：预约后在 `TVPWindow::PresentTexture` 里经渲染后端的
   `LockTexture` 拿像素（接口约定 RGBA、自上而下行序）。软渲染是 CPU 缓冲零拷贝；OpenGL 复用
   `LockTarget` 的目标回读（一般贴图则挂临时 FBO 读）；Vulkan 复用 image→staging 拷贝
   （一般贴图本身就是 host-visible 线性图像，直接给指针）。截图语义是**首窗口送显的合成内容帧**，
   不含 letterbox 黑边与次级窗口；窗口实际尺寸看 `AutoTest.size()`。
2. 抓帧是**按需**的：只有预约（`capture()`）后的那次送显才取像素；主循环与 `TVPWindow::PresentTexture`
   各自只留一个 `TVPAutoTestActive()` 分支，普通进游戏恒假、OFF 构建整块折掉。
   软渲染拿到的是合成缓冲的零拷贝指针，实测 1280x720 约 40 fps（早期"每帧回读渲染目标"的写法只有 15-18 fps）。
   `-dump` 例外：它要的就是最后一帧，所以持续保留最新送显帧。
   `checksum()` / `brightness()` 描述的是最近一次抓到的帧，不是"当前"帧。
3. `pump()` 从脚本里嵌套驱动主循环（与模态窗口 `TVPDrawSceneOnce` 同一条路径），
   所以脚本可以同步地"等 N 帧"；引擎计时器仍按墙钟推进，长旅程建议直接多跑帧而不是 sleep。
4. 要更快迭代可以 `--window 640x360`（注意点击坐标随之减半）。
5. `AutoTest.write` 走引擎文本流，落盘是 UTF-16LE（`run.py` 已按 BOM 自动识别）。
6. 测试宿主只在 SDL3、非 OHOS 且 `ENABLE_AUTOTEST=ON` 的构建里编译（§0；
   `cmake/cmake_environ.txt`、`cmake/cmake_plugins.txt`、`_KRKRSDL3_AUTOTEST` 宏）。
   OHOS 等非 SDL3 环境里，核心侧的调用点由头文件的 `inline` 空实现接住，不需要额外条件编译。
7. `-render=vulkan` 的退出崩溃（原 0xC0000374 堆损坏）已修复：三个后端正常退出 `exit=0`。
   若再次出现非 0 退出码，先查是否有新增的重复释放（Target 的采样包装、mesh 资源）。
