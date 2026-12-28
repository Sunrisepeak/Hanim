# Two-dimensional rigs as documents

`hanim.skeleton:flat` is a two-dimensional skeleton: bones, slots and their attachments, skins, weighted meshes, IK, transform and path constraints, and clips keyed on hanim's eases. `hanim.skeleton.rig` (feature `rig`) writes it as a document, and the `hanim` command's subject `rig` serves the document to Agents and to Meng Studio's generic editor. The format is hanim's own; no vendor's file is read.

## Masks

An attachment is a region (a picture's quad on a bone), a mesh (a picture on weighted vertices) or a mask. A mask's outline is weighted vertices, bent by the bones as a mesh's are. What the slots after the mask's own draw is cut to the outline (or, `inverted`, to what lies outside it), up to and including the slot the mask names in `until`; without `until`, it runs to the end of the draw order. A mask met while another is open ends the open one first, so masks do not nest. `flat::drawn` gives a mask's item in the draw order before what it cuts, and the item it ends on counts it in `closes`. A renderer lays it as a track matte: mrender.display's `push_matte`, the outline, `matte_content`, the items, `pop_matte` (`cts/tests/rig_test.cpp` checks the pixels inside and outside the window over a clip).

## Documents (`rig@1`)

A rig is data: `{ "$format": "rig@1", "rig": { … } }` as JSON (`*.rig.xdef.json`), references by name:

| Key | Holds |
|---|---|
| `bones` | `{ name, parent, length, x, y, rotation, scale, shear, inherit }`, each after its parent |
| `slots` | `{ name, bone, attachment, colour, blend }` in draw order |
| `skins` | `{ name, attachments: [{ slot, name, region \| mesh \| mask }] }`; the first is the default |
| `ik`, `transforms`, `paths` | the constraints, bones by name; a path's `points`, or a cubic chain with `curve` |
| `clips` | `{ name, duration, bones, slots, deforms, ik }`: tracks of keys in time order, each key's `ease` to the next |

A vertex is one influence (`{ bone, at }`, its weight 1) or a list of influences whose weights add to 1. A rotate key's `value` is degrees; the other channels' are `[x, y]`. A colour is `[r, g, b]` or `[r, g, b, a]`, each 0 … 1. Optional members take `flat`'s defaults. `doc` is allowed on every object, and `at` (where a designer draws it) is allowed on a bone, a slot and a clip, with no meaning to the rig.

`hanim::skeleton::rig::read` resolves the names, checks the rig (`flat::Rig::make`) and reports each problem at its JSON pointer, line and column, with its way out: the keys a place takes, the names a reference can take, a parent that must come first. `apps/hanim/examples/arm.rig.xdef.json` is an arm of two bones reaching a moving target through a window mask.

## The subject `rig`

The `hanim` command serves rigs as the subject `rig` (`apps/hanim/rig.ops.xdef.ts`):

- `rig.check` gives the bones as a tree, the slots in draw order, the skins' attachments and their kinds, the constraints, the clips and the pictures named.
- `rig.at` poses the rig at a clip's moment (the setup pose without a clip). It gives each bone's world place, tip, turn and scale, each IK's distance from its target, each slot's attachment and colour, and the items drawn with the masks that cut them.
- `rig.set`, `insert`, `remove` and `move` work at a JSON pointer or a designed node. They are hanim.studio's shared changes (`edit::change`, also used by `machine`). Every edit is read whole before it is written, and its undo gives back the file's bytes: a value set back, or an element put back, that equals the one taken out there is written as its text was.
- `rig.weights` reads a mesh as a brush meets it, at the bind pose, which is the setup without its IK: each vertex's place and what it has of a bone, the triangles between them, and where every bone lies.
- `rig.paint` brushes a bone's weight on those vertices (`flat::painted`): at a place, or along the places a stroke goes through, each vertex once by how near the stroke's line comes. It is one `rig.set` of the mesh's vertices, so its undo is that set's.
- `rig.key` puts a bone's channel at a moment of a clip. It changes the key there, or puts one in its place in time that goes on by the ease it divides, or makes the track; `value` says it, `by` adds to what the clip has there, and neither keeps the pose as a key. It is one change.

Over a directory, `rig` is a designed subject (meng.agent.design@1). Bones, slots, skins and their attachments, constraints, clips and their tracks are nodes (`<r>/bones/<name>`, `<r>/skins/<skin>/<i>`, `<r>/clips/<clip>/<list>/<i>`) with typed properties. A rig's time is its clips; a clip's time is its tracks, each a span from its first key to its last with a marker for each key. Its picture is the pose at a moment, drawn by mrender's CPU renderer. The pictures the attachments name are read beside the rig (PNG); an attachment whose picture is missing is drawn in its colour. Masks are laid as track mattes and the bones are drawn over the picture. The frame covers where the clip goes, so all of a clip's moments share one. The design service's suite holds it (`apps/hanim/tests/rig_tool_test.cpp`), and Meng Studio's generic editor opens it through hanim's domain plugin.
