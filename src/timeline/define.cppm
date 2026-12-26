// hanim.timeline:define — the declared data hanim owns as TypeScript (D-139, D-209): the kinds a data module
// imports from "hanim/define" (a timeline; the rules a first cut is directed by; a machine, which hanim.machine reads) and their TypeScript declarations. The evaluation is the tool kernel's (mlibs.ts);
// a host that evaluates data modules composes this module with its own (omui.lang.ts does).
//
//     // promo.timeline.xdef.ts
//     import { defineTimeline } from "hanim/define";
//     export default defineTimeline({ name: "promo", rate: 60, tracks: […] });
export module hanim.timeline:define;

import std;

export namespace hanim::timeline {

// The kinds "hanim/define" makes, each at its first major version (the manifest registers the same).
inline constexpr std::array<std::string_view, 3> define_kinds{"timeline", "machine", "direction"};

// The TypeScript declarations of "hanim/define", for type-checking a data module.
[[nodiscard]] std::string_view define_types();

}  // namespace hanim::timeline
