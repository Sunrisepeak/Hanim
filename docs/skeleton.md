# Skeletal animation

`hanim.skeleton` ([modules/skeleton](../modules/skeleton)) is skeletal animation as hanim's channels: a clip is
channels keyed in time, a fade one of the core's eases, a pose a value. It is a package of its own because ACL and
glTF are dependencies the engine's consumers do not carry. The world contract (save, restore and branch to the same
bits on any number of workers) holds through `hanim.skeleton.cts`.

## Skeletons and clips

- **Skeleton**: joints in order, parents first, each with its rest (move, turn, scale) and inverse bind, a base above
  the roots; `mask(joint)` is a subtree as a weight per joint.
- **Clips**: each joint's translation, rotation and scale keyed linear, step or glTF cubic spline; an empty channel is
  the rest. `sample` is a pure function of time. Clips carry markers and tags for a stage.
- **Compression**: `Clip::compress` uses the Animation Compression Library (`mcpplibs.mwrap.acl`) within `precision`
  (0.1 mm) at `shell` (3 cm) from each joint; `Compressed::error` is ACL's measure and `measure` the same distance
  against the channels at any rate.
- **Blending**: by a weight, a weight per joint, or a difference from a reference added back. A layer is a clip mixed
  or added on top of the stage's choice, with its own time and speed.
- **Root motion** is a channel: the root joint across the ground and about the way up, taken out of the pose and given
  as `motion(clip, from, to, laps)`, mixed by the weights of what plays.

## Choosing the next pose

The stage is a concept, `PoseStage` (`advance`, `save`, `restore`), and an `Actor<Stage>` steps any.

- **State machine** (`MachineStage`): runs on hanim's `machine` (feature `machine-kernel`), so there is one machine in
  hanim. Transitions are by a parameter threshold, a trigger or a clip played through, from a state or any, and are
  taken as soon as they hold; an interrupted fade carries on from the mix as it was. The run's state is data; the
  machine's history before it is not kept.
- **Blend spaces** (`BlendSpace`): clips along a line or over a plane of parameters, the two or three around a place
  mixed (`mlibs.geom`'s `Delaunay`), all clips going round at the same stretch between their `sync` markers. A clip's
  weight is its share over its own length, so a lap of the mix moves the character by the speed asked
  ([space_test](../modules/skeleton/cts/tests/space_test.cpp): within 0.2 % between 0.2 and 4.0 m/s).
- **Inertial transitions** (`Transition::inertial`, `go(state, fade, true)`): the next state plays at once and a
  critically damped spring takes the difference, so no joint jumps and the character's speed goes over too
  ([inertia_test](../modules/skeleton/cts/tests/inertia_test.cpp)). Only what plays now is sampled.
- **Motion matching** (`Moments`, `MatchingStage`, `CrowdOf<MatchingStage>`): the clips' moments, 30 a second, are a
  table of the feet, hips and future trajectory (27 numbers for two feet); `stage.go(velocity, facing)` states the
  wish, ten times a second the nearest moment is looked up and gone over to by inertia, and left only for one that costs
  less by a share. A take plays up to 15 % faster or slower. Choices are functions of the requests and their steps, so
  crowds save, restore, branch and seek to the same bits; `considered(count)` says what a search was made among
  ([matching_test](../modules/skeleton/cts/tests/matching_test.cpp)).

## After the pose

- **Reaching** (`reach`, `look`): two bones by the law of cosines, chains of up to 32 by FABRIK, joints sharing a turn
  to look at a place; each answers how far off it ended and keeps nothing between poses
  ([reach_test](../modules/skeleton/cts/tests/reach_test.cpp)).
- **Standing** (`Standing`): feet on the ground a caller's ray finds; a foot down stays where it came down until the
  pose takes it further than `slip`, then goes back over `settle`; hips come down so the legs reach.
- **A part written down** (`Performance`, `Performer`): clips, turns, looks and reaches over a stretch of time; the
  pose is a function of the time and the places alone, asked in any order, nothing allocated
  ([performance_test](../modules/skeleton/cts/tests/performance_test.cpp)). Documents play their characters by it.
- **Going somewhere** (`Going`, `Way`): told where to be and when on gait clips, feet stay where they came down
  ([going_test](../modules/skeleton/cts/tests/going_test.cpp)). `fitted` gives another skeleton's clips by joint names.

## Output and glTF

`model()` gives each joint in the model's space, `skin()` each times its inverse bind, `world(joint)` with the
character's place. With feature `gltf`, `gltf::rig(imported)` makes a skin's joints a skeleton and each animation a
clip; `mrender.asset` reads the numbers, the conversion is here. `gltf::Bent` bends the file's meshes by the skin
matrices through `mrender.mesh`'s `bend`, keeping the frame before for velocity; a device that moves its own meshes is
given `matrices(player.skin())`. Morph target weights, channels of nodes outside the skeleton and joints placed by a
matrix are notes, not animated.

## Two dimensions (`hanim.skeleton:flat`)

The same channels and keys in the plane for sprite characters: bones with five inherit modes, slots, skins with regions
and weighted meshes, constraints and clips keying bones, slots, mesh deformations and IK. `flat::drawn(rig, pose)`
gives positions, uvs, triangles and colour for `DisplayList::draw_mesh`; the rig's y is up, a picture's down.

- **IK**: one or two bones by the law of cosines (`bend` picks the side), longer chains by FABRIK, `mix` animated;
  a pose is the same however often it is asked for.
- **Masks** (`flat::Mask`): an outline cutting what the slots after its own draw up to the slot it names; masks do not
  nest.
- **Constraints**: transform (follow a target bone) and path (bones laid along a path), each by mixes.
- **Weights painted** (`flat::painted`): a brush of one bone's weight on vertices; the other influences scale so the
  sum stays 1.
- **Documents** (feature `rig`, kind `rig@1`): [rig.md](rig.md); the `hanim` command serves them as the subject `rig`.

## Determinism

The package and the ACL wrap build with no contraction of `a*b+c` into an FMA and no fast math; ACL is built without
SIMD, because RTM's NEON paths fuse multiply and add and its SSE paths use approximate reciprocals. A crowd of 16
characters stepped 240 times with a disturbance has the same hash with 0, 1 and 4 workers in dev and release (Linux
x86-64, GCC 16), pinned in the tests. The wrap's CI pins ACL's compressed bytes and poses on Linux (x86-64, arm64),
macOS, Windows and wasm32.

## Against the strongest

Compression and playback cost are stated in the [package README](../modules/skeleton/README.md).

| Field | The strongest | Here |
|---|---|---|
| Runtime (sampling, blending, local to model) | ozz-animation (MIT, read as the reference; taking it would make two owners of the channel model) | The same jobs, plus root motion as a channel, a stage that chooses poses, a crowd that saves, restores and branches to the same bits, an agent's subject; ozz's SoA SIMD sampling is not measured side by side |
| State machines | Unreal's and Unity's animation graphs | States, transitions, eased fades that carry on when interrupted, layers, blend spaces at the asked speed, inertial transitions; behind in breadth |
| Motion matching | Unreal's [Pose Search](https://dev.epicgames.com/documentation/en-us/unreal-engine/motion-matching-in-unreal-engine) | The exact nearest by all the numbers without measuring every moment; a choice among 10,684 moments 7.2 µs at the median and 18.0 at p99 (release, x86-64, one thread; `motion/skeleton-match-10k`, gate 40); not measured side by side, behind in tools for a corpus |
| A frame | — | 64 characters of 50 joints stepped in 0.106 ms median and 0.121 ms p99 on one thread (release, x86-64; `motion/skeleton-crowd-64x50`, gate 0.6 ms), nothing allocated |

The `motion/skeleton-*` scenes of the workspace's benchmarks time these; their budgets hold ACL to at most twice the raw
channels.

## Open items

- On Khronos' Fox, ACL leaves 0.0235 and 0.0005 units at its samples where 0.0001 was asked (short clips keyed at 24
  a second), and between samples Run is 1.0 unit off at the right hand near 0.58 s. A trace of that joint's keys and
  of ACL's bit rates decides it.
- A foot let go within a few centimetres of a step's edge goes through its corner for two steps (17 ms): its way back
  is by time, not by where the edge is.
- Motion matching is measured on gaits made from formulas, not on captured motion.
- No spring physics on bones, path constraint with bone scaling, softness on IK or clip tracks for path and transform
  constraints.
