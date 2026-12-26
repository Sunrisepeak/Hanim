// hanim.svg — an SVG drawing as one of hanim's objects (D-359; the plan 2026-12-21's HX3): mlibs.svg's rendering
// tree mapped to parts — a part a container (its transform), a part a shape (its outline's contours, its fill and
// stroke), a part a glyph of a text the caller sets — so every element a person or an agent names by its id can be
// moved, turned, faded, drawn on or morphed like any part. What a part cannot hold is not dropped in silence: each
// is a refusal with the element's line and column and what to write instead, and the element is either left out or
// drawn without what was refused, as the refusal says.
//
//     auto document = mlibs::svg::read(text, "logo.svg");
//     auto imported = hanim::svg::to_object(*document, {.set_text = shape_with_my_fonts});
//     for (const auto& refusal : imported.refused) log(refusal.text());   // logo.svg:7:3: <rect id="r"> …
//     registry.create(imported.object);                                   // parts by the elements' ids
//     hanim::svg::draw(imported, list);                                   // as it stands, gradients and all
export module hanim.svg;

import std;
export import hanim.object;
export import mlibs.svg;
export import mrender.vector;

export namespace hanim::svg {

// A text's glyphs as the caller sets them (its fonts, its shaping): each glyph's outline in the text's user space,
// in the order they are read. hanim.studio sets them with mlibs.text.
using SetText = std::function<std::expected<std::vector<mlibs::geom::PathData>, std::string>(const mlibs::svg::Document&, std::size_t element)>;

struct Options {
    SetText set_text;  // none: a text is refused, and says how to give it
};

// What the mapping did not take: the element (its line and column), what it is and what to write instead. `left_out`
// is whether the element is not in the object at all, or is there without what the refusal names.
struct Refusal {
    std::size_t      element = mlibs::svg::none;
    mlibs::svg::Where where;
    std::string      what;
    std::string      instead;
    bool             left_out = false;
    [[nodiscard]] std::string text(std::string_view file) const;  // file:line:column: what (instead)
};

// A part's fill (or its stroke) as a gradient: drawn by hanim.render.vector's material binding in the part's own space.
struct PartGradient {
    std::string                          part;
    mrender::Gradient                    gradient;  // its stops are `stops`'
    std::vector<mrender::GradientStop>   stops;
    bool                                 stroke = false;  // the part's stroke, not its fill
    [[nodiscard]] mrender::Paint paint() const;     // borrows `stops`
};

struct Imported {
    ObjectDescription          object;     // its parts in drawing order, each after its container
    double                     width = 0, height = 0;  // the root viewport, what the parts are placed in
    std::vector<PartGradient>  gradients;
    std::vector<Refusal>       refused;
    // The part an element became, by its index in the document (the first, for an element a <use> draws more than
    // once); none for one that is not a part.
    std::vector<std::string>   parts;
};

// The drawing of `document` as an object. Each part's id is its element's id where it has one of its own, else its
// kind and index (`rect.12`); what a <use> draws is under the use's part, `<use>/<element>`. What SVG strokes and one
// part's stroke cannot is a part under the shape's: `<id>.dashes` over a fill (a shape without one is its dashes),
// `<id>.dots` (the caps of a subpath or a dash of no length), `<id>.flat` (closed subpaths that enclose nothing). The
// root's background-color is `<root>.background`; a shape a nested viewport cuts keeps what of its fill shows.
[[nodiscard]] Imported to_object(const mlibs::svg::Document& document, const Options& options = {});

// The object as it stands, recorded into `list` through hanim.render.vector (its gradients bound to their parts), in
// the root viewport's units: what an importer previews and the tests compare with other renderers.
[[nodiscard]] std::expected<void, std::string> draw(const Imported& imported, mrender::DisplayList& list);

}  // namespace hanim::svg
