# hanim.scene

hanim's bridge to mrender's scenes in three dimensions, symmetric to the plane's ([hanim.visual](../visual)): a frame of an animation — a part's `ch::node_translation`, `ch::node_rotation`, `ch::node_scale`, its material's channels and its morph weights — written onto a scene's nodes, and a camera's pose (`hanim::anim::camera`'s courses) as the scene's view. Experimental (D-199).

![A crate travelling, turning and reddening while its lid tips, seen from an orbiting camera: six moments drawn by the CPU reference](media/crate-orbit.png)

```cpp
import hanim.scene;
namespace bridge = hanim::scene;

const auto binding = *bridge::Binding::make({{.part = "crate", .node = 17, .material = 0}});
const auto frame = playback.sample(seconds(1.25), buffers);          // any time, any order
const auto applied = *binding.apply(frame, world, materials);        // the nodes moved, the materials set
const auto view = bridge::view_of(orbit.value(seconds(1.25)), 16.0f / 9.0f, 0.1f, 100.0f);
// mrender::mesh::Pass draws world from view; mesh::at(x, y) says instance 17; applied.source(17) says
// part "crate", channels node.rotation and material.base.
```

| | |
|---|---|
| **A node from a part** | A bound part's placement is its channels where it has them, the binding's rest where it does not: translation and scale by lane, rotation by slerp (never lane by lane). A part under a bound parent is placed in the parent's placement |
| **Materials and weights** | A part bound to a material writes `material.base`, `material.emissive`, `material.roughness`, `material.metallic`, `material.opacity` into it; `morph.weights` is kept per node in what `apply` returns (mrender's mesh pass draws no morph targets yet: the host applies them) |
| **Cameras** | `view_of(pose, aspect, near, far)`: the pose's view and a perspective of its field of view, mrender's `scene::View` |
| **The same bits** | `apply` and `view_of` are functions of the frame and the pose; the CPU reference then draws the same pixels for the same moment however it was reached (`tests/scene_test.cpp`) |

## Agent surface

The bridge is part of the engine's subject (`animation`, [hanim](../../.)); it adds no operation of its own.

| | |
|---|---|
| Subject and addresses | A node by its stable scene id; a part by its id in the animated object; a channel by its name (`node.rotation`) |
| State | What `apply` returns: for each bound node, its part, the channels that wrote it this frame, its placement and morph weights |
| Observation | The scene's own (`mrender.scene`'s `extract`, `world_bounds`) and the frame's pixels (`mrender.frame`) |
| Causes | From a pixel to the channel: `frame.at` gives the mesh pass's draw (its place and one), the draw its scene instance (`mesh::at` gives the instance directly); `Applied::source(instance)` gives the part and the channels that placed and coloured it; `Applied::describe` appends them to `frame.at`'s answer (`"part"`, `"channels"`) |
| Control | None here: an agent plays, seeks and steers the animation through the engine's subject; the scene follows the frame it is given |
| Preview and time | A moment is sought on the engine; `apply` of that frame is the scene at that moment, the same bits each time |
| Refusals | A binding naming a part twice or a node twice, a part the frame lacks, a node the scene lacks, a material outside the list, a placement that is not finite: each with its way out (`describe(SceneError)`) |
| Not here | Morph targets drawn (mrender's mesh pass has none yet); skeletons (hanim.skeleton's skin matrices); lights as animated nodes |

## Experimental (release 0.1, D-199)

- **Target**: every 3D property an animation writes reaches mrender's scene, seekable to the bit, traced from a pixel to its channel.
- **Now**: node placements (a child within its parent), material parameters and a camera's view from a frame, headless on the CPU reference; the same moment the same bytes, a pixel traced to the part and its channels ([scene_test](tests/scene_test.cpp)).
- **Gap**: morph weights are carried, not drawn (mrender's mesh pass has no morph targets); lights are not bound; one consumer (its test).
- **Limits**: a node is one part; a part's placement is absolute in its parent's (no layering of placements across parts); `frame.at` names the mesh pass's draw, the draw its instance.
- **Graduation to preview**: morph targets drawn by mrender's mesh pass, lights bound, a second consumer (Meng Studio's 3D stage), a GPU frame of the same moment held to the CPU reference.

```sh
mcpp test -p sunrisepeak.hanim.scene
```
