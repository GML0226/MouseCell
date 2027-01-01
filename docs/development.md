# 开发与复测

## 目录

| 位置 | 内容 |
| --- | --- |
| [src/](../src/) | `mousecell.c` 包含 Win32 消息循环、HID 通信和调度，`battery.h` 实现读数复核，其余头文件按界面功能拆分 |
| [assets/](../assets/) | 应用图标、清单、版本信息和构建所需的 BGRA 纹理 |
| [tests/](../tests/) | 模拟设备、充电回放、界面绘制、任务栏和窗口事件测试 |
| [tools/](../tools/) | 资源转换、绘制基准和进程占用测量 |
| [docs/](./) | [使用指南](usage.md)与模拟数据生成的界面预览 |
| `build/` | 本地生成的程序、测试、位图和测量数据，Git 忽略此目录 |

## 构建与测试

在 Windows x64 上使用 PowerShell 和 MinGW-w64。通过 `gcc -dumpmachine` 确认目标为 `x86_64-w64-mingw32`。以下命令从仓库根目录执行。

```powershell
.\build.ps1
.\build.ps1 -Test
.\build\tests.exe --windows
```

- 默认产物是 `build/MouseCell.exe`。如果该文件正在运行，可以用 `.\build.ps1 -Output build/MouseCell.next.exe` 指定另一个文件名。相对路径以项目根目录为准。
- `-Test` 使用模拟 HID 验证接收器、有线优先和断线恢复，模拟两轮 30 分钟兜底，检查唤醒来源、读数复核、通知、设置、托盘和不同 DPI 下的绘制。测试程序在自身目录中写入 BMP 预览。
- `--windows` 需要交互式桌面。它用独立的透明窗口验证全屏遮挡、同一窗口缩放、重新显示和事件清理。
- `.\build\tests.exe --device` 会读取真实鼠标，并输出未经显示过滤的电量和充电标志。建议先退出其他电量工具。该测试不在默认构建和 CI 中运行。

[Windows 工作流](../.github/workflows/windows.yml) 在推送、拉取请求和手动触发时运行 `.\build.ps1 -Test`，随后检查构建是否在 `build/` 之外留下文件。工作流不发布软件。

运行 `.\build\MouseCell.exe --show` 可打开面板，`.\build\MouseCell.exe --quit` 可退出当前实例。程序同一时间只运行一个实例。

在程序的最终存放位置运行 `MouseCell.exe --enable-startup` 或 `MouseCell.exe --disable-startup` 可设置当前用户的登录启动，成功返回 0，失败返回 1。登录快捷方式使用 `--startup`，重复启动时不弹出面板。`-Test` 在临时目录中验证真实快捷方式，模拟注册表操作，不改本机启动项。

## 充电记录

[charge.csv](../tests/fixtures/charge.csv) 保留两次接线和拔线过程中的 223 条接收器读数。已移除本地时钟、窗口内容和完整 HID 报文。单独回放可执行 `.\build\charge_replay.exe tests/fixtures/charge.csv`。

| 字段 | 含义 |
| --- | --- |
| `ms` | 从采样开始累计的毫秒数，保留复核间隔 |
| `pid` | 十六进制 USB 产品 ID |
| `level` | 原始百分比，`-1` 表示读取失败 |
| `charging` | 充电标志，取值 0 或 1 |
| `status` | 十六进制状态字节，最高位是充电标志，低七位是电量。读取失败时忽略 |

这组数据包含 4 次读取失败和 99 次充电读数，其中 93 次同时报告 100%。回放应得到 0 次错误充电标签和 0 次充满提醒。真正充满的时序单独由 [tests.c](../tests/tests.c) 覆盖。

## 性能复测

```powershell
.\tools\measure.ps1 -Seconds 60
.\tools\benchmark.ps1 -Seconds 130
.\build.ps1 -PaintBench
```

第一条命令每两秒采样一次正在运行的 MouseCell。第二条要求同时运行一个 BatteryHub 和一个 MouseCell，每秒各采一次。CSV 按时间戳写入 `build/measurements/`。第三条命令在 150% 缩放下离屏测量打开面板、悬停和重绘的耗时。

以下是一次本机短时观测。每组约 61 秒，使用 16 个逻辑处理器。在线两组各含两次主动刷新，旧版还发生了读数复核。唤醒组包含等待连接和恢复后的活动。原始进程采样仅在本地保留。

| 版本与场景 | 平均私有工作集 | 平均总工作集 | 累计 CPU 时间 |
| --- | ---: | ---: | ---: |
| 0.6.1 在线 | 1.199 MiB | 9.804 MiB | 15.625 ms |
| 0.6.2 在线 | 1.255 MiB | 9.863 MiB | 15.625 ms |
| 0.6.2 等待连接至唤醒 | 1.247 MiB | 9.631 MiB | 计数器未增加 |

总工作集包括共享页。CPU 占比按进程累计 CPU 时间除以采样时长和逻辑处理器数计算。短时间内计数器可能低于计时精度。测量不包含系统桌面合成器的开销，也无法推断鼠标续航。

## 资源维护

C 源码与测试共用根目录的 `.clang-format`。主程序按依赖顺序包含各模块，模拟测试会在包含主程序之前替换系统调用，因此格式化时保留原有的包含顺序。

日常构建直接嵌入 `assets/S9Pro-red.bgra`，尺寸为 122 × 242，使用预乘透明度。原始 AVIF 仅在本地保留。需要重新生成纹理时，请准备有使用权限的透明源图，放在 `assets/S9Pro-red.avif`，安装 libavif 的开发库后执行以下命令。转换会覆盖现有 BGRA 文件。

```powershell
.\build.ps1
gcc tools/pack.c -lavif -o build/pack.exe
.\build\pack.exe
.\build.ps1 -Test
```

更新版本时同步修改 `assets/app.rc` 与 `assets/app.manifest`。提交前检查 `git diff --cached --check` 和暂存文件列表，避免把原始日志、下载的网页文件、二进制程序和历史发布包带进仓库。
