// hanim.math:formula — a formula as a hanim object (design 2026-12-20 §25.2, F5): mlibs.text reads and lays it
// out (its tree of addressed nodes, appendix G over the face's MATH table); here each node is a part, named by its
// address (`formula.0.sup`), its glyphs' outlines and its rules the part's contours, placed where its box is from
// its parent's. hanim reads the layout and never lays out.
//
//     const math::FormulaFont font{&fonts, face};
//     auto square = *math::typeset("x^2", font, {.size = 64, .origin = {40, 120}});
//     auto cube   = *math::typeset("x^3", font, {.size = 64, .origin = {40, 120}});
//     auto written = *math::write_terms(object, square);             // term by term, in reading order
//     auto pair    = *math::match(square, cube);                     // the same parts at both ends
//     // anim::morph(snapshot of pair.from, snapshot of pair.to): only `formula.0.sup` changes
//
// Structure, not text, decides what corresponds: a node at the same address is the same term at both ends (its
// glyphs morph, its box moves); a term at one end only fades where it stands. `aligned` moves a formula so that a
// node of its (the first relation both have, by default) lands on the same node of another.
export module hanim.math:formula;

import std;
import mlibs.error;
import mlibs.text;
export import mlibs.text.math;
import hanim.program;

export namespace hanim::math {

// The face formulas are set in: a math face (with a MATH table) of a collection the caller keeps.
struct FormulaFont {
    mlibs::text::FontCollection* fonts = nullptr;
    mlibs::text::FaceId          face = 0;
};
struct FormulaOptions {
    double size = 48;                  // pixels an em
    Vec2   origin{0, 0};               // the start of its baseline, on the stage
    Rgba   ink{0.92f, 0.92f, 0.94f, 1};
    double outline = 1.5;              // the stroke write_terms draws along, pixels (0: none, and no writing in)
    mlibs::text::math::Style style = mlibs::text::math::Style::display;
    std::string root = "formula";      // the root part's id, the prefix of the others' (`<root>.<address>`)
};

// A formula read, laid out and made an object.
struct Typeset {
    mlibs::text::math::Formula tree;
    mlibs::text::math::Layout  layout;    // at the options' size, from the origin
    FormulaOptions             options;
    ObjectDescription          object;    // a part a node, in the tree's order (`term_part`)
};

enum class FormulaError : std::uint8_t { no_font, parse, layout, outline, no_stroke, not_found };
[[nodiscard]] constexpr mlibs::error::Description describe(FormulaError error) noexcept {
    using Kind = mlibs::error::Kind;
    switch (error) {
        case FormulaError::no_font: return {"hanim.math.formula.no-font", Kind::invalid_argument, "no font collection, or a size that is not finite and above 0", "give FormulaFont a collection and a math face of it (Latin Modern Math: mlibs.text.fonts.math), and a size above 0"};
        case FormulaError::parse: return {"hanim.math.formula.parse", Kind::invalid_argument, "LaTeX outside the subset mlibs.text reads", "correct the formula where `where` says (the byte, what is wrong and the way out)"};
        case FormulaError::layout: return {"hanim.math.formula.layout", Kind::refused, "a formula the face cannot set", "set it in a math face that has its glyphs (`where` names the node)"};
        case FormulaError::outline: return {"hanim.math.formula.outline", Kind::failed, "a glyph's outline the object could not take", "read `where`: the node and glyph; a face with plain outlines (CFF or TrueType) takes"};
        case FormulaError::no_stroke: return {"hanim.math.formula.no-stroke", Kind::invalid_argument, "writing in a formula typeset without an outline", "typeset it with `outline` above 0: writing in draws along its strokes"};
        case FormulaError::not_found: return {"hanim.math.formula.not-found", Kind::not_found, "no node at that address in both formulas (or no relation both have)", "name an address both trees have (`formula.find`), or align by another node"};
    }
    return {"hanim.math.formula.?", Kind::internal};
}
using FormulaFailure = mlibs::error::Error<FormulaError>;

// A node's part: `<root>` for the root, `<root>.<address>` for the others (the root `formula` by default).
[[nodiscard]] std::string term_part(std::string_view address, std::string_view root = "formula");
// The formula read, laid out and made an object.
[[nodiscard]] std::expected<Typeset, FormulaFailure> typeset(std::string_view latex, FormulaFont font, FormulaOptions options = {});
// The same formula with its baseline starting at `origin` (only the root part moves).
[[nodiscard]] Typeset placed_at(Typeset formula, Vec2 origin);
// The addresses of the nodes that draw (glyphs or rules), in reading order: the tree's.
[[nodiscard]] std::vector<std::string> terms(const Typeset& formula);

struct WriteOptions {
    seconds step{0.3};    // from one term's start to the next's
    seconds write{0.6};   // a term's outline drawn along its length
    seconds fill{0.3};    // then its fill coming up as its outline recedes
    Ease    easing = ease::in_out_cubic;
};
// Term by term (`terms`): each term's outline drawn in along its strokes, then filled as the outline recedes, the
// next starting `step` after; before its turn a term shows nothing, at the end every term is filled and no
// outline is left. `object` is the formula's object (made from `formula.object`, which has outlines).
[[nodiscard]] std::expected<Program, FormulaFailure> write_terms(ObjectInput object, const Typeset& formula, WriteOptions options = {});

// Two formulas as objects with the same parts in the same order and hierarchy — the union of their terms — so hanim
// morphs one into the other: a term at both ends morphs its glyphs and moves its box; a term at one end only is there
// at the other with its fill transparent, where it stands (moved as its parent moves). A row's terms are the same by
// what they say, not by their place in it: the two rows are aligned so that the most of them, a relation before all,
// stay themselves (`e^{i\pi} + 1 = 0` → `e^{i\theta} = \cos\theta`: the = moves, + and 1 go); what is left of one
// length between two that stay turns one into the other (2 → 3). A term alone that is one of a group at the other end
// (`\frac{a}{b}` → `\frac{a}{b+c}`) is that one: b keeps its part, `formula.0.den.0`. No outlines: a morph is of fills.
struct Matched {
    ObjectDescription from, to;
    // By key — the address in `from`, or its place in the group it joins; of a term only in `to`, its address there, an
    // `n` after its number where `from` has another at it: the same glyphs and place; other glyphs or another place;
    // only in `to`; only in `from`.
    std::vector<std::string> kept, changed, added, removed;
    // Of a key at both ends, its address at each.
    std::map<std::string, std::pair<std::string, std::string>, std::less<>> addresses;
};
[[nodiscard]] std::expected<Matched, FormulaFailure> match(const Typeset& from, const Typeset& to);
// `formula` moved so that its node at `address` stands where `anchor`'s node at `anchor_address` does (their
// boxes' left ends on the baseline; `anchor_address` empty: the same address). Both empty: each one's first
// relation (=, <, →, …) of the same text.
[[nodiscard]] std::expected<Typeset, FormulaFailure> aligned(const Typeset& anchor, Typeset formula, std::string_view address = {},
                                                             std::string_view anchor_address = {});

// A derivation (the plan 2026-12-21's HA9): steps of a formula, each set and aligned to the one before at a node —
// by default each one's first relation of the same text, so equations stand at their `=` — and each turned into the
// next by structure (`match`). What a transition moves on the stage (`moved`) is what changed: a term whose glyphs and
// place on the stage are the same at both ends stands still — a matrix's other cells, a case's other branches, an
// aligned block's other rows.
struct DeriveOptions {
    seconds hold{0.8};    // each step shown as it is
    seconds change{1.0};  // from one step to the next
    Ease    easing = ease::in_out_cubic;
    std::string align;    // the node each step is aligned at (its address in both); empty: the first relation both have
};
struct Derivation {
    std::vector<Typeset> steps;        // set, each aligned to the one before
    std::vector<Matched> transitions;  // step i to step i + 1
    // Per transition, by key: what moves or changes on the stage (kept or changed by structure, but not standing
    // still), what appears and what goes.
    std::vector<std::vector<std::string>> moved;
};
[[nodiscard]] std::expected<Derivation, FormulaFailure> derive(std::span<const std::string> steps, FormulaFont font, FormulaOptions options = {},
                                                               DeriveOptions derive = {});
// The derivation played: each step held, then morphed into the next by structure (anim::morph between the matched
// objects, made in `registry`); the last held.
[[nodiscard]] std::expected<Program, FormulaFailure> play(const Derivation& derivation, ObjectRegistry& registry, DeriveOptions options = {});

}  // namespace hanim::math
