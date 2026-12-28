// hanim.skeleton.rig — a two-dimensional rig as a document (the plan's HX7; kind `rig@1`, `<name>.rig.xdef.json`):
// hanim.skeleton:flat's bones, slots, skins with their regions, meshes and masks, constraints and clips, written by
// name, read into a checked rig and its clips. What an Agent or a designer writes and an editor changes at a JSON
// pointer; the format is hanim's own (no vendor's file is read).
//
//     { "$format": "rig@1", "rig": {
//         "bones": [{ "name": "root" }, { "name": "upper", "parent": "root", "length": 40, "rotation": 90 },
//                   { "name": "lower", "parent": "upper", "length": 36, "x": 40 }, { "name": "target", "parent": "root", "x": 50, "y": 30 }],
//         "slots": [{ "name": "arm", "bone": "upper", "attachment": "arm" }, { "name": "window", "bone": "root", "attachment": "window" },
//                   { "name": "hand", "bone": "lower", "attachment": "hand", "colour": [1, 0.8, 0.6, 1] }],
//         "skins": [{ "name": "default", "attachments": [
//             { "slot": "arm", "name": "arm", "region": { "path": "arm.png", "x": 20, "width": 44, "height": 12 } },
//             { "slot": "window", "name": "window", "mask": { "until": "hand", "vertices": [{ "bone": "root", "at": [-60, -60] }, …] } },
//             { "slot": "hand", "name": "hand", "mesh": { "path": "hand.png", "uvs": [[0, 0], …], "triangles": [0, 1, 2, …],
//                                                          "vertices": [[{ "bone": "lower", "at": [0, 5], "weight": 0.7 }, { "bone": "upper", … }], …] } }] }],
//         "ik": [{ "name": "reach", "bones": ["upper", "lower"], "target": "target", "bend": 1 }],
//         "transforms": [], "paths": [],
//         "clips": [{ "name": "wave", "duration": 1, "bones": [{ "bone": "target", "channel": "translate",
//                                                             "keys": [{ "time": 0, "value": [0, 0], "ease": "smoothstep" }, { "time": 1, "value": [-20, 10] }] }],
//                     "slots": [{ "slot": "hand", "colour": [{ "time": 0, "value": [1, 1, 1, 1] }], "attachment": [{ "time": 0.5, "name": "hand" }] }],
//                     "deforms": [], "ik": [{ "ik": "reach", "keys": [{ "time": 0, "mix": 1, "bend": 1 }] }] }] } }
//
// A vertex is one influence ({ "bone", "at": [x, y] }, its weight 1) or a list of them, their weights adding to 1. A
// rotate key's `value` is degrees, the others' [x, y]; a key's `ease` is how it goes to the next (hanim's forms: a
// name, cubic-bezier(…), steps(…)). Optional members take hanim.skeleton:flat's defaults; `doc` is allowed on every
// object and `at` ([x, y], where a designer draws it) on a bone, slot and clip, with no meaning to the rig. Every
// problem is one at its JSON pointer, line and column, with its way out.
export module hanim.skeleton.rig;

import std;
export import hanim.skeleton;
import mlibs.json;  // its problems (`mlibs::json::Problem`) reach the caller with `read`

export namespace hanim::skeleton::rig {

struct Document {
    flat::Rig                rig;
    std::vector<flat::Clip>  clips;
    std::vector<std::string> pictures;  // the paths the attachments name, each once, as they first appear
    [[nodiscard]] const flat::Clip* clip(std::string_view name) const noexcept;
};

// The document read, its names resolved and its rig checked (flat::Rig::make); a problem at its pointer.
[[nodiscard]] std::expected<Document, mlibs::json::Problem> read(std::string_view text, std::string_view file = "rig.json");

}  // namespace hanim::skeleton::rig
