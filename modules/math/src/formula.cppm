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

// Two formulas as objects with the same parts in the same order and hierarchy — the union of their nodes by
// address — so hanim morphs one into the other: a term at both ends morphs its glyphs and moves its box; a term at
// one end only is there at the other with its fill transparent, where it stands (moved as its parent moves). A
// group of one that is a group of more at the other end (`\frac{a}{b}` → `\frac{a}{b+c}`) is that group's first:
// b keeps its part, `formula.0.den.0`. No outlines: a morph is of fills.
struct Matched {
    ObjectDescription from, to;
    // By key (the address, or the group's first): the same glyphs and place; other glyphs or another place; only
    // in `to`; only in `from`.
    std::vector<std::string> kept, changed, added, removed;
};
[[nodiscard]] std::expected<Matched, FormulaFailure> match(const Typeset& from, const Typeset& to);
// `formula` moved so that its node at `address` stands where `anchor`'s node at `anchor_address` does (their
// boxes' left ends on the baseline; `anchor_address` empty: the same address). Both empty: each one's first
// relation (=, <, →, …) of the same text.
[[nodiscard]] std::expected<Typeset, FormulaFailure> aligned(const Typeset& anchor, Typeset formula, std::string_view address = {},
                                                             std::string_view anchor_address = {});

}  // namespace hanim::math
