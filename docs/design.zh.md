# 设计

## 问题

UI 动效、视频与游戏往往各带一套动画系统，对时间、打断与可复现性各有一套说法，且都无法由 Agent 驱动和审查。hanim 是三者共用的
一个引擎：动画的某一时刻是由时间算出的值，任何宿主里都用同一组操作触达它。

## 模型

```
时间、值、曲线、路径、轮廓形变、相机              hanim.core      t 的纯函数
          |
对象 -> library / effect -> program -> Engine -> Frame              每个宿主一个 Engine
                               ^                  |
文档（动画、时间线、状态机、骨架） ----------------+-> visual、scene 两座桥 -> mrender
Agent（hanim.control、hanim.agent） ------------------> 同一个 Engine
```

## 契约与归属

| 契约 | 内容 | 归属 |
|---|---|---|
| 时间 | 精确的速率与 flicks，虚拟、交互与渲染时钟 | `hanim.core` |
| 值 | 类型的通道、预乘 OKLab 颜色、位于弯曲空间的旋转与放置 | `hanim.core` |
| 程序 | 不可变表达式，准备成调度；任意时刻采样，缓冲由调用方提供 | [engine.md](engine.md)、[program 契约](../src/program/CONTRACT.md) |
| 句柄 | 槽位加 64 位代数；过期句柄被拒绝 | [objects.md](objects.md) |
| 播放 | 每个对象一个绑定；原子推进；类型化控制 | [engine.md](engine.md) |
| 错误 | 带稳定代码与出路的 `std::expected` | 各模块 |
| 文档 | 整份读入或整份拒绝，每个问题指向位置 | [documents.md](documents.md)、[timeline.md](timeline.md)、[machine.md](machine.md)、[rig.md](rig.md) |
| Agent 主体 | 由 openas 判定的操作、观察、以寻址控制时间 | [agent.md](agent.md) |

## 决定

- **纯动画是时间的函数。** 任意时刻可按任意顺序寻址，得到相同的位，因此视频可逐帧独立渲染、游戏可回退、测试可复现。
  未采用：逐帧步进的动画器。有状态的部分（弹簧、软体、状态机）在显式时钟上推进并重放。
- **每个宿主一个 Engine。** 可寻址的程序与可打断的驱动通道共用一套对象仲裁。未采用：UI 动画系统与时间线系统并立。
- **各平台逐位一致。** 初等函数是 fdlibm 的转写，构建关闭浮点收缩与 fast-math；测试固定采样曲线的哈希。
- **核心不认识渲染器。** 绘制是桥：[visual](visual.md) 通向 mrender 的平面，`hanim.scene` 通向三维场景。
  未采用：引擎内置渲染器，使每个使用方都链接它。
- **按对应关系形变。** 两端先匹配（id、特征、字形）再在其间绘制；只在一端的部分淡入淡出。未采用：以交叉淡化代替形变；
  不支持的情形直接拒绝。
- **配方是值。** 配方是由普通通道构成的 `Program`，可组合、可检查，并在准备期像任何程序一样被拒绝。
  未采用：每种效果一条专用采样路径。
- **功能在构建期选择。** `timeline`、`machine`、`agent` 默认关闭，只用引擎的使用方不链接任何文档或 Agent 内容。
  第三方代码（ACL、glTF）放在各自的包里。
- **代码是动画的来源。** 文档是数据，工程里的模块也可以导出一份，同样的操作在值写出的位置修改它。

## 边界

- 默认闭包不含 UI、规范、渲染器、设备与窗口。
- 准备受 `ProgramLimits` 限制，运行中的播放受 `EngineLimits` 限制；预热后的采样不分配。
- 三维变形目标只携带不绘制；`MotionPath` 上的曲线以每段三次曲线 32 个弦采样近似弧长。
- 运行时只有 C++ 与 WebAssembly；没有 iOS、Flutter 或第三方引擎的版本。

特性列表见 [features.md](features.md)，各包的标注与局限见 [status.md](status.md)。
