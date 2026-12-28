# hanim.skeleton

Skeletal animation as hanim's channels: clips sampled as a pure function of time and compressed by ACL, blending, root motion, the stage that chooses the next pose, and the skin's matrices.

```cpp
namespace skeleton = hanim::skeleton;
auto bones = skeleton::Skeleton::make({{"hips", -1, {.translation = {0, 1, 0}}}, {"spine", 0, {}}});  // parents first
skeleton::Clip walk{.name = "walk", .duration = 1, .joints = channels, .root_motion = skeleton::RootMotion{0}};
walk.compress(*bones);                                     // ACL: 0.1 mm at 3 cm from each joint
auto rig = std::make_shared<skeleton::Rig>(skeleton::Rig{*bones, {idle, walk, run}});
skeleton::Crowd crowd(rig, machine);                       // states and transitions, fades eased
crowd.characters()[crowd.add()].stage.set("speed", 3.2f);  // walk to run, faded over 0.25 s
crowd.step();                                              // 1/60 s: chosen, sampled, mixed, moved by root motion
```

State machines, blend spaces, inertial transitions, motion matching, reaching, standing feet, 2D rigs (`:flat`) and glTF (feature `gltf`): [docs/skeleton.md](../../docs/skeleton.md). The suite [hanim.skeleton.cts](cts) holds the world contract on a crowd.

![Khronos' Fox at four moments of its walk, bent by the player's skin and drawn by the CPU reference](media/fox-walk.png)

## Agent surface

A crowd is a `Subject` of the agent kernel ([meng.agent](https://github.com/meng-engine/magent/blob/main/)), feature `agent`; catalog [skeleton.ops.xdef.ts](skeleton.ops.xdef.ts), use [skeleton.ops.md](src/agent/skeleton.ops.md).

| | |
|---|---|
| Subject and addresses | `skeleton`, `hanim.skeleton@0.1`; a character by index, clips, states, parameters and joints by name, places in metres |
| Observation | `skeleton.observe` (rig and characters), `skeleton.considered` (why a pose), `skeleton.joint`, `skeleton.sample` |
| Operations and effects | `skeleton.go`, `set`, `play`, `blend` act before the next step and are taken back by seeking |
| Preview and time | `skeleton.step`, `seek` back to the same bits; `skeleton.branch` looks ahead without touching the crowd |
| Causes and authority | Not recorded (`capabilities` says so; `observe` gives the last transition); openas decides operations |

## Against the strongest

| Field | The strongest | Here | Where |
|---|---|---|---|
| Compression | ACL (the industry's: Unreal's default codec) | ACL itself: par in bytes and error on the same data; the procedural biped's clips 2.8–3.7× smaller within 0.1 mm (ACL's measure 0.046–0.102 mm, at 240 a second between its samples 0.127 mm at most); Fox's Survey 3.6× within 0.0001 units <!-- claim:skeleton.compression --> | par |
| Playback cost | ACL with SIMD | 5.2 ns a joint against 4.1 for the raw channels (64 × 50 joints, release, x86-64); ACL with SSE was 17.2 ns a joint against 26.8 without on a 64-joint clip on the same machine (a standalone build, GCC 16, `-O2`): the same bits everywhere cost about 1.6× at decompression <!-- claim:skeleton.playback --> | behind by the SIMD factor, for determinism |

`mcpp test -p sunrisepeak.hanim.skeleton.cts`
