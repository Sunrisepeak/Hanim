# hanim

可组合、Agent 原生的动画引擎：同一套能力支撑 UI 动画、视频和游戏动画。

![三角形经由材质变形为圆，作为时间的纯函数采样](media/triangle-circle-material.webp)

[One Dot](https://github.com/meng-engine/mstudio/tree/main/examples/one-dot) 是一分钟的短片，由十二个写成代码的文档组成。[设计](docs/design.zh.md)与[全部特性](docs/features.md)。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| **处处逐位相同**：任意时刻的求值在 GCC、LLVM、Wasm 上结果一致 | 稳定 | [golden_test](tests/core/golden_test.cpp) |
| **UI、视频、游戏共用一个引擎**：可寻址的程序与可打断的通道共用一套仲裁 | 稳定 | [drive_test](tests/engine/drive_test.cpp) |
| **跨表示形变**：属性、轮廓、显示列表、字形都是时间的函数，匹配的部件沿弧线转动 | 稳定 | [path_morph_test](modules/visual/tests/path_morph_test.cpp)、[turn_test](modules/visual/tests/visual/turn_test.cpp) |
| **Agent 原生**：Agent 不开 GUI 就能规划、播放、寻址并审查任意一帧 | 预览 | [stage_test](apps/hanim/tests/stage_test.cpp) |
| **状态机是输入时间线的函数**：任意时刻再次寻址得到相同的位 | 预览 | [machine_test](tests/machine/machine_test.cpp)、[machine.md](docs/machine.md) |
| **页面播放工作室渲染的画面**：文档、Lottie 文件与状态机在画布上逐像素一致 | 预览 | [player_test](apps/player/tests/player_test.cpp)、[package_test](apps/player/tests/native/package_test.cpp) |

## 开始

```toml
[dependencies]
sunrisepeak.hanim = { git = "https://github.com/Sunrisepeak/hanim", rev = "…" }  # import hanim;
```

## 目录

| 目录 | 内容 |
|---|---|
| [src](src) | 核心包 `sunrisepeak.hanim`：`core/` 始终在；引擎默认开启；`timeline`、`machine`、`agent` 按 feature 选择（[engine](docs/engine.md)） |
| [modules](modules) | [visual](modules/visual) 与 [scene](modules/scene)（通向 mrender 的桥）、[document](modules/document)、[math](modules/math)、[rhi](modules/rhi)、[skeleton](modules/skeleton) |
| [apps](apps) | [hanim](apps/hanim)：文档与时间线的命令行；[player](apps/player)：页面播放器，一个 npm 包 |
| [tools](tools) | `hanim-devtools`：本仓库的检查 |

## Agent 面
引擎是主体 `animation`（feature `agent`）：观察、播放、寻址、控制任意一次播放；寻址到的位置就是那一刻的姿态。目录 [hanim.ops.xdef.ts](hanim.ops.xdef.ts)，详见 [agent.md](docs/agent.md)。

## 状态

稳定：核心、引擎、时间线、形变、配方。预览：骨骼、GPU 批量求值、命令行与状态机（[status](docs/status.md)）。

### 已知局限

- **Lottie 的效果**（部分）：鼓胀与变换效果按名拒绝；链式蒙版按规范绘制，各播放器做法不一。
- **三维广度**（部分）：角色没有布料，没有捕捉的面部；页面播放器不画三维场景。
- **运行时**（专用）：只有 C++ 与 WebAssembly；没有 iOS、Flutter 或第三方引擎的版本。

## 在系统中的位置
第 2 层，通用动画的唯一归属，依赖 [mlibs](https://github.com/meng-engine/mlibs) 与 [mrender](https://github.com/meng-engine/mrender)；使用者有 omui、meng、gongfu 与 Meng Studio。Apache-2.0。
