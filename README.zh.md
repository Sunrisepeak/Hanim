# hanim

A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation.

可组合、Agent 原生的动画引擎：同一套能力支撑 UI 动画、视频和游戏动画。

![三角形经由材质变形为圆，作为时间的纯函数采样](media/triangle-circle-material.webp)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 处处逐位一致：任意时刻都可求值，得到同样的比特（GCC、LLVM、Wasm） | 稳定 | [timeline_test](modules/core/tests/timeline_test.cpp)、[golden_test](modules/core/tests/golden_test.cpp) |
| 一个引擎服务 UI、视频与游戏：可求值的编排与可打断的交互通道（速度延续）共用一套仲裁 | 稳定 | [drive_test](modules/hanim/tests/engine/drive_test.cpp)、[recipes_test](modules/hanim/tests/program/recipes_test.cpp) |
| 跨表示的变形——属性、轮廓、显示列表片段、字形——匹配后作为时间的纯函数画出中间态 | 稳定 | [path_morph_test](modules/visual/tests/path_morph_test.cpp)、[travel_reentry_test](modules/visual/tests/travel_reentry_test.cpp) |
| Agent 可检查与控制的计划：不开 GUI 审查任意中间帧 | 预览 | [stage_test](tools/studio/tests/stage_test.cpp) |
| 四十个配方，每个都按全过程采样 | 稳定 | [docs/recipes.md](docs/recipes.md) |

## 开始

```toml
[dependencies]
sunrisepeak.hanim = { git = "https://github.com/Sunrisepeak/hanim", rev = "…" }  # 列车记下的提交；`import hanim;`
```

两个对象交换位置，暂停后求值到一半（两者从两侧错开），再到结尾：

<!-- code: tests/program/recipes_test.cpp#swap -->
```cpp
// Two objects.
Engine engine = take(Engine::make());
const auto a = take(engine.create_object(square({100, 100}))), b = take(engine.create_object(square({300, 100})));
const auto played = take(engine.play(anim::swap(a, b, {200, 0})));
take(engine.pause(played));
const double length = take(engine.inspect(played)).duration.count();
take(engine.seek(played, seconds(length / 2)));
const double ya = take(engine.frame(played, 0)).geometry.parts[0].local.ty, yb = take(engine.frame(played, 1)).geometry.parts[0].local.ty;
expect((ya - 100) * (yb - 100) < 0) << std::format("they pass on either side: {} and {}", ya, yb);
take(engine.seek(played, seconds(length)));
expect(near(take(engine.frame(played, 0)).geometry.parts[0].local.tx, 300) && near(take(engine.frame(played, 1)).geometry.parts[0].local.tx, 100)) << "and exchange places";
```

## Agent 面

舞台是 Agent 内核的主体 `animation`（feature `agent`）：观察用 `animation.list`、`inspect`、`plan`、`prepare`；控制用 `play`、`pause`、`resume`、`reverse`、`rate`、`cancel`、`release`；时间用 `seek` 与 `seek-progress`——求值到的位置就是那个位置的姿态，比特相同。目录 [hanim.ops.xdef.ts](modules/hanim/hanim.ops.xdef.ts)，任务 [hanim.ops.md](modules/hanim/src/control/hanim.ops.md)；舞台在打开这个 feature 的 [studio](tools/studio) 里测试。预演、原因与来源如实报告为不支持。完整的表：[docs/agent.md](docs/agent.md)。

## 包

| 包 | 标注 | 是什么 |
|---|---|---|
| `sunrisepeak.hanim`（`import hanim;`） | 稳定 | 对象、类型化通道、配方、效果、嵌套与时间映射的程序、显式时钟的 Engine 与它的交互模式；渲染按需（`render-vector`） |
| [hanim.core](modules/core) | 稳定 | 确定的时间、值、曲线、弹簧、路径、轮廓变形、时间线；只用标准库与 mlibs |
| [hanim.timeline](modules/timeline) | 稳定 | 各编辑器共用的时间线：精确时间上的片段轨道、带关键帧的属性、带精确逆操作的编辑；工具 `timeline/tool` |
| [hanim.visual](modules/visual) | 稳定 | 视觉表示：取自显示列表的物质，两幅画面匹配后画出中间 |
| [hanim.rhi](modules/rhi) | 预览 | 在 `mlibs.rhi` 设备上批量采样形状变形，一个 Slang 内核 |
| [hanim.skeleton](modules/skeleton) | 预览 | 作为通道的骨骼动画：ACL 压缩的片段、混合、根运动、蒙皮；glTF 的蒙皮；它的套件 |
| [hanim.studio](tools/studio) | 预览 | 命令 `hanim`：无头地检查、采样与渲染动画文档 |
| [hanim.devtools](tools) | 稳定 | `hanim-devtools`：本仓库的检查 |

包名是 `sunrisepeak.hanim.<名>`，模块名是 `hanim.<名>`（D-292）。深入：[docs/engine.md](docs/engine.md)。

## 状态

稳定：值、曲线、通道、程序、引擎、视觉表示、时间线、配方。预览：骨骼、GPU 批量求值、studio。带证据的标注：[docs/status.md](docs/status.md)。

### 已知局限

- **两幅画面之间的转动**（基础）：匹配变形沿直线插值，同一形状的两个角度会在中间缩小而不是转动；欠一条两者之间的弧线路径。
- **Lottie 的帧时间**（基础）：Lottie 文件画出的图与 ThorVG 相同（差 0.002 %），但 ThorVG 的帧时间只有 hanim 的 0.86；差距在 mrender 的光栅器（约占一帧的 63 %），在那里解决。
- **骨骼的后续阶段**（部件）：混合空间、惯性过渡、IK 与运动匹配在 `hanim.skeleton` 里预留了接口，未实现。

## 在系统里的位置

第 2 层：通用动画唯一的归属。依赖 [mlibs](https://github.com/meng-engine/mlibs)，画图时依赖 [mrender](https://github.com/meng-engine/mrender)；不依赖 UI、规范或游戏。使用它的有 [omui](https://github.com/meng-engine/omui)、[meng](https://github.com/meng-engine/meng)（媒体）、[gongfu](https://github.com/meng-engine/gongfu) 与 [Meng Studio](https://github.com/meng-engine/mstudio)。整个系统是 meng。

## 许可

Apache-2.0（`LICENSE`）。
