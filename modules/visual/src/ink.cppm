// hanim.visual:ink — HA5's drawn things, recorded: a path drawn on, a drawing repeated, a drawing through a mask, a
// text's letters under a range (hanim.core's trim, repeater and range selector, drawn into mrender's display list).
//
//     visual::stroke_trimmed(list, contours, {.end = progress}, {.width = 4}, paint);   // a path drawing itself on
//     visual::repeated(list, {.copies = 5, .shift = {24, 0}, .last_opacity = 0.2},
//                      [&](mrender::DisplayList& list, const hanim::RepeatedCopy&) { draw_dot(list); });
//     visual::masked(list, mrender::MatteMode::alpha, [&](auto& list) { fill_circle(list, radius); },
//                    [&](auto& list) { draw_photo(list); });                              // a track matte, MR5's
//     visual::style_glyph_range(list, run, {.start = 0, .end = 0.3, .offset = sweep}, keys, rest, lifted);
//
// Each is a function of what it is given, so a time is any time: the drawing at a progress is the same bits however
// it is reached (hanim.core's tests hold the numbers; this package's, the pixels).
export module hanim.visual:ink;

import std;
import hanim.core;
import mlibs.geom;
import mrender.vector;

export namespace hanim::visual {

// The contours as a display-list path: moves, lines and curves, and a close for a closed contour.
[[nodiscard]] mrender::Path path_of(std::span<const ShapeContour> contours);
[[nodiscard]] mrender::Path path_of(std::span<const PathContour> contours);

// The part of `contours` under `trim`, stroked. Nothing of them visible: nothing recorded.
void stroke_trimmed(mrender::DisplayList& list, std::span<const ShapeContour> contours, const Trim& trim,
                    const mrender::StrokeStyle& style, const mrender::Paint& paint);

// The affine matrix of a copy: its step's shift, turn and growth, the turn and the growth about its anchor.
[[nodiscard]] mlibs::geom::Affine copy_matrix(const RepeatedCopy& copy) noexcept;

// `draw(list, copy)` for each copy of `repeater`, in the order they are drawn, each under its transform and, where it
// is not opaque, in a layer of its opacity.
template <class Draw>
void repeated(mrender::DisplayList& list, const Repeater& repeater, Draw&& draw) {
    for (const RepeatedCopy& copy : repeat(repeater)) {
        list.push_transform(copy_matrix(copy));
        const bool faded = copy.opacity < 1;
        if (faded) list.push_layer(static_cast<float>(std::max(copy.opacity, 0.0)));
        draw(list, copy);
        if (faded) list.pop_layer();
        list.pop_transform();
    }
}

// `content` drawn through `matte`: a track matte (mrender's MR5) — the matte's own drawing gives each pixel's
// coverage, by its alpha or its luminance (or the opposite of it), and nothing of it is drawn. Both are called with the
// list. Animate either by what it draws.
template <class Matte, class Content>
void masked(mrender::DisplayList& list, mrender::MatteMode mode, Matte&& matte, Content&& content) {
    list.push_matte(mode);
    matte(list);
    list.matte_content();
    content(list);
    list.pop_matte();
}

// The glyphs of the DrawGlyphs command at `command` styled by a range: each glyph's style is `rest` mixed toward
// `target` by its weight under `selector` (the keys are the glyphs' stable keys, in order). How a text animator's
// effect — a lift, a fade, a tint — reaches the letters under a moving window.
void style_glyph_range(mrender::DisplayList& list, std::size_t command, const RangeSelector& selector,
                       std::span<const std::uint64_t> keys, const mrender::GlyphStyle& rest, const mrender::GlyphStyle& target);

// One style mixed toward another by `weight` (0: the first, 1: the second).
[[nodiscard]] mrender::GlyphStyle mixed(const mrender::GlyphStyle& from, const mrender::GlyphStyle& to, double weight) noexcept;

}  // namespace hanim::visual
