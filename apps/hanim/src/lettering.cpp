module hanim.studio;

import std;
import mlibs.geom;
import mlibs.text;
import mlibs.text.harfbuzz;
import :lettering;

namespace hanim::studio {

namespace {

namespace text = mlibs::text;
namespace geom = mlibs::geom;

// Capitals stand this much of an em over the baseline (Inter's cap height): the middle of a line is half of it.
constexpr float capitals = 0.727f;

// An outline in ems as SVG path data, scaled and moved: numbers to a hundredth of a pixel.
void write(std::string& out, const text::GlyphOutline& outline, float size, geom::Point at) {
    std::size_t next = 0;
    const auto put = [&](const char* verb, std::size_t count) {
        out += verb;
        for (std::size_t index = 0; index < count; ++index) {
            const geom::Point point = outline.points[next++];
            out += std::format("{}{:.2f} {:.2f}", index ? " " : "", at.x + point.x * size, at.y + point.y * size);
        }
    };
    for (const geom::PathVerb verb : outline.verbs) switch (verb) {
        case geom::PathVerb::move: put("M", 1); break;
        case geom::PathVerb::line: put("L", 1); break;
        case geom::PathVerb::quad: put("Q", 2); break;
        case geom::PathVerb::cubic: put("C", 3); break;
        case geom::PathVerb::close: out += "Z"; break;
        }
}

}  // namespace

std::expected<std::vector<TextPiece>, std::string> lettering(const TextSpec& spec) {
    static text::FontCollection fonts{text::harfbuzz::shaper()};
    static const std::expected<void, std::string> loaded = fonts.add_defaults();
    if (!loaded) return std::unexpected(loaded.error());
    text::ParagraphStyle style;
    style.style.size = static_cast<float>(spec.size);
    style.style.weight = static_cast<float>(spec.weight);
    style.style.letter_spacing = static_cast<float>(spec.spacing);
    style.wrap = false;
    if (spec.face == TextSpec::Face::mono) {
        if (!fonts.find_family("monospace")) return std::unexpected(std::string("this program carries no mono face: it depends on `mlibs.text.fonts.mono`"));
        style.style.families = {"monospace"};
    }
    text::Paragraph paragraph(fonts, spec.text, style);
    paragraph.layout(std::numeric_limits<float>::infinity());
    const auto glyphs = text::outlines(paragraph, fonts);
    // Which part of each line stands at the origin: its inked box's middle, left or right.
    struct Extent {
        float left = std::numeric_limits<float>::infinity(), right = -std::numeric_limits<float>::infinity();
    };
    std::map<std::uint32_t, Extent> lines;
    const auto box = [](const text::PlacedOutline& glyph) {
        Extent out;
        for (const geom::Point point : glyph.outline.points) out.left = std::min(out.left, glyph.origin.x + point.x * glyph.size), out.right = std::max(out.right, glyph.origin.x + point.x * glyph.size);
        return out;
    };
    std::uint32_t last_line = 0;
    float first_baseline = std::numeric_limits<float>::infinity(), last_baseline = 0;
    for (const text::PlacedOutline& glyph : glyphs) {
        if (glyph.outline.points.empty()) continue;
        const Extent inked = box(glyph);
        Extent& line = lines[glyph.line];
        line.left = std::min(line.left, inked.left), line.right = std::max(line.right, inked.right);
        last_line = std::max(last_line, glyph.line);
        first_baseline = std::min(first_baseline, glyph.origin.y), last_baseline = std::max(last_baseline, glyph.origin.y);
    }
    if (lines.empty()) return std::unexpected(std::string("no letter of it has an outline in the program's fonts"));
    const float middle = (first_baseline + last_baseline) / 2 - capitals * static_cast<float>(spec.size) / 2;
    const auto origin_of = [&](std::uint32_t line) {
        const Extent& extent = lines.at(line);
        const float x = spec.align == TextSpec::Align::left ? extent.left : spec.align == TextSpec::Align::right ? extent.right : (extent.left + extent.right) / 2;
        return geom::Point{x, middle};
    };
    std::vector<TextPiece> out;
    // The glyphs of one piece, by its number: the whole text, a word, or a letter (a cluster: a ligature is one).
    std::map<std::uint64_t, std::vector<const text::PlacedOutline*>> pieces;
    for (const text::PlacedOutline& glyph : glyphs)
        if (!glyph.outline.points.empty())
            pieces[spec.split == TextSpec::Split::none ? 0 : spec.split == TextSpec::Split::words ? glyph.word : glyph.cluster].push_back(&glyph);
    for (const auto& [number, held] : pieces) {
        TextPiece piece;
        geom::Point about{0, 0};
        if (spec.split != TextSpec::Split::none) {
            Extent across;
            for (const auto* glyph : held) {
                const Extent inked = box(*glyph);
                across.left = std::min(across.left, inked.left), across.right = std::max(across.right, inked.right);
            }
            const geom::Point origin = origin_of(held.front()->line);
            about = {(across.left + across.right) / 2 - origin.x, held.front()->origin.y - capitals * static_cast<float>(spec.size) / 2 - origin.y};
        }
        piece.at = {about.x, about.y};
        piece.baseline = held.front()->origin.y - origin_of(held.front()->line).y - about.y;
        for (const auto* glyph : held) {
            const geom::Point origin = origin_of(glyph->line);
            write(piece.path, glyph->outline, glyph->size, {glyph->origin.x - origin.x - about.x, glyph->origin.y - origin.y - about.y});
        }
        out.push_back(std::move(piece));
    }
    return out;
}

}  // namespace hanim::studio
