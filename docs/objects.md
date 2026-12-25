# Objects and morphs

`hanim.object` gives animation its identities and immutable captures; `hanim.library` prepares the plans between two
of them. Both are free of UI and renderer. The failure matrices are in
[src/object/CONTRACT.md](../src/object/CONTRACT.md) and [src/library/CONTRACT.md](../src/library/CONTRACT.md).

## The registry

An object is a hierarchy of parts with stable ids, contours, fills and strokes. `ObjectRegistry::create` validates
the whole description before publishing it; `capture` pins the current graph as a `Snapshot` in O(1).

```cpp
auto contour = hanim::Contour::copy({{0, -1}, edges, true});
auto objects = hanim::ObjectRegistry::make();
auto object = objects->create({{{ .id = "body", .contours = {*contour}, .fill = hanim::Rgba{1, 0, 0, 1} }}});
auto captured = objects->capture(*object);                 // keeps its payload alive
auto body = captured->get(captured->root());               // borrows the snapshot
```

- **Identity.** `ObjectRef` and `PartRef` carry a registry owner, a slot and a 64-bit generation, so a stale ref is
  refused. Refs are unique within a process and are not serialized ids. Copying a ref keeps nothing alive; copying a
  `Snapshot` or `Contour` does.
- **Parts.** Ids are unique within the object and name the part across `update`; input order is sibling order. A
  deleted id that returns is a new generation.
- **Captures.** Old captures keep names, hierarchy, transforms, contours and straight-alpha sRGB fills after update,
  deletion or destruction, and may be read concurrently. Borrowed views need a live owner.
- **Contours.** `Contour::copy` deeply owns its input, accepts open paths and checks coordinates; it does not certify
  simplicity or area. A morph refuses what it cannot use rather than closing it silently.
- **Threads.** A registry has one owning thread or external synchronization.

| Limit | Scope |
|---|---|
| `max_objects` | Registry slot capacity, including exhausted slots |
| `max_parts` | Per object: live parts and part-identity slots |
| `max_contours` | Per object: contour references, a shared lease counted each time |
| `max_segments` | Per object: stored segments across references |
| `max_depth` | Per object: parent chain, the root at depth 1 |
| Ids and parent keys | At most 128 bytes, no ASCII controls, byte-exact |

Rejected data returns `std::expected` errors and leaves snapshots, revision and refs as they were. Capabilities
report the facets a capture has: `hanim.parts`, `hanim.local-transform2d`, `hanim.contours`, `hanim.solid-fill`.
The log and trace category is `hanim.object`.

## Paths from elsewhere

`import_path(mlibs::geom::PathView, limits)` captures renderer, glyph-outline or application paths through the
shared geometry reader, keeping line, quadratic and cubic controls, open and closed contours and each segment's source
command. The result is ordinary part contours.

A part fills by `fill_rule` (nonzero or even-odd) and strokes with `PartStroke` (colour, width, caps, joins, miter
limit). Between two parts the colour, width and miter limit move; the rule, caps and joins are the first's until the
second is reached.

## Plans between snapshots

```cpp
auto plan = hanim::PreparedObjectAnimation::prepare(source, target);
const auto count = plan->requirements();                 // parts and cubics a frame holds
auto frame = plan->sample(0.5, {parts, cubics});         // caller-owned buffers
```

Parts are matched by id, sibling order kept from the source. Every contour goes through the core's
`PreparedShapeMorph`; transforms and fills use the core's `lerp` in premultiplied OKLab lanes.

- `MorphOptions::shape.point_path` moves matched control points along a `PointPath`; `translation_path` does the
  same for each part's local translation. `PointPath::jitter` and `swirl` add gradient or curl noise from `mlibs.math`.
  Correspondence and endpoints stay exact; invalid controls fail preparation.
- The same type also prepares property targets and independent property timelines
  (translation, rotation, scale, fill); sampling a time does not replay history.
- A part in space carries `ch::node_translation`, `node_rotation`, `node_scale`, its mesh's `morph_weights` (eight)
  and its material's `base_colour`, `emissive`, `roughness`, `metallic` and `opacity`, which `hanim.scene` binds to a
  scene. A channel's `ch::Shape` says how its lanes move: a rotation goes along the shorter arc by slerp and refuses
  a multiplied layer; every other channel moves lane by lane.
- Sampling writes only the caller's buffers and is atomic on failure. Recipes, pixel transport and arbitrary topology
  are not part of this type.

Tests: [object](../tests/object), [library](../tests/library). `mcpp test -p sunrisepeak.hanim`.
