# hanim

可组合、Agent 原生的动画引擎：同一套能力支撑 UI 动画、视频和游戏动画。

![三角形经由材质变形为圆，作为时间的纯函数采样](media/triangle-circle-material.webp)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| **处处逐位相同**：任意时刻的求值在 GCC、LLVM、Wasm 上结果一致 | 稳定 | [golden_test](tests/core/golden_test.cpp) |
| **UI、视频、游戏共用一个引擎**：可寻址的程序与可打断的交互通道共用一套仲裁 | 稳定 | [drive_test](tests/engine/drive_test.cpp) |
| **跨表示形变**：属性、轮廓、显示列表、字形，都是时间的函数 | 稳定 | [path_morph_test](modules/visual/tests/path_morph_test.cpp) |
| **Agent 原生**：Agent 不开 GUI 就能规划、播放、寻址并审查任意一帧 | 预览 | [stage_test](apps/hanim/tests/stage_test.cpp) |
| **四十个配方**，每个都按全程采样验证 | 稳定 | [docs/recipes.md](docs/recipes.md) |

## 开始

```toml
[dependencies]
sunrisepeak.hanim = { git = "https://github.com/Sunrisepeak/hanim", rev = "…" }  # import hanim;
```

## 目录

| 目录 | 内容 |
|---|---|
| [src](src) | 核心包 `sunrisepeak.hanim`：`core/` 始终在；`object` 到 `engine` 默认开启；`timeline`、`agent` 按 feature 选择（[docs/engine.md](docs/engine.md)） |
| [modules](modules) | [visual](modules/visual)：通向 mrender 的桥；[scene](modules/scene)：通向其三维场景的桥；[math](modules/math)：数学图形；[rhi](modules/rhi)：设备内核；[skeleton](modules/skeleton)：骨骼动画 |
| [apps](apps) | [hanim](apps/hanim)：命令行，无头地检查、编辑、渲染动画文档与时间线 |
| [tools](tools) | `hanim-devtools`：本仓库的检查 |

## Agent 面

引擎是主体 `animation`（feature `agent`）：观察、播放、寻址、控制任意一次播放；寻址到的位置就是那一刻的姿态。目录 [hanim.ops.xdef.ts](hanim.ops.xdef.ts)，完整说明见 [docs/agent.md](docs/agent.md)。

## 状态

稳定：核心、引擎、时间线、形变、配方。预览：骨骼、GPU 批量求值、命令行（[docs/status.md](docs/status.md)）。

### 已知局限

- **两幅图之间的转动**（基础）：匹配后的形变让点沿直线移动；沿弧线的路径尚未实现。
- **Lottie 的帧时间**（基础）：是 ThorVG 的 0.86 倍，差距来自 mrender 的光栅化，在那里解决。
- **骨骼的后续阶段**（部分）：混合空间、IK、动作匹配目前只预留了接口。

## 在系统中的位置

第 2 层，通用动画的唯一归属，依赖 [mlibs](https://github.com/meng-engine/mlibs) 与 [mrender](https://github.com/meng-engine/mrender)；使用者有 omui、meng、gongfu 与 Meng Studio。Apache-2.0。
