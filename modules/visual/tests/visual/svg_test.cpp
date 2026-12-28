// HX3: SVG drawings as hanim's objects (hanim.svg). resvg's static cases that the mapping takes whole are drawn
// through hanim's bridge and compared with resvg's own pictures of them pixel by pixel; what it refuses is said with
// its line and column; a text without a setter is refused with its way out, and with one becomes a part a glyph.
import std;
import hanim.svg;
import mlibs.image;
import mrender.raster;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace svg = hanim::svg;
namespace raster = mrender::raster;

namespace {

std::filesystem::path here() { return std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path(); }

struct Case {
    std::string group, name;  // resvg's directory (`painting.fill`), the case in it
    std::string source;
    [[nodiscard]] std::string title() const { return group + "/" + name; }
};

// Each data file: records, each after a line "%%% <name>.svg"; usvg's outputs (".usvg.svg") are skipped.
std::vector<Case> cases(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(directory))
        if (entry.path().extension() == ".txt") files.push_back(entry.path());
    std::ranges::sort(files);
    std::vector<Case> out;
    for (const auto& file : files) {
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), {}};
        const std::string group = file.stem().string();
        std::size_t at = 0;
        while ((at = text.find("%%% ", at)) != std::string::npos) {
            const std::size_t line_end = text.find('\n', at);
            const std::string name = text.substr(at + 4, line_end - at - 4);
            const std::size_t next = text.find("\n%%% ", line_end);
            const std::string body = text.substr(line_end + 1, (next == std::string::npos ? text.size() : next + 1) - line_end - 1);
            if (!name.ends_with(".usvg.svg") && name.ends_with(".svg")) out.push_back({group, name.substr(0, name.size() - 4), body});
            at = next == std::string::npos ? text.size() : next + 1;
        }
    }
    return out;
}

// The drawing as hanim draws it, at the size of resvg's picture (its scale from the root viewport's).
raster::Surface drawn(const svg::Imported& imported, int width, int height) {
    mrender::DisplayList list;
    const auto recorded = svg::draw(imported, list);
    expect(recorded.has_value()) << (recorded ? "" : recorded.error());
    raster::Surface surface(width, height);
    mrender::CpuRenderer renderer;
    (void)renderer.render(list, surface, {}, {.scale = static_cast<float>(width / imported.width)});
    return surface;
}

// How far the two pictures are apart: the pixels whose premultiplied channels differ by more than `level` (of 255).
struct Apart {
    std::size_t pixels = 0, most = 0;
};
Apart apart(const raster::Surface& mine, const mlibs::image::Image& theirs, int level) {
    Apart out;
    for (int y = 0; y < mine.height(); ++y)
        for (int x = 0; x < mine.width(); ++x) {
            const auto ours = mine.at(x, y);
            const std::uint8_t* given = theirs.rgba.data() + (static_cast<std::size_t>(y) * theirs.width + x) * 4;
            const auto premultiplied = [&](int channel) { return (given[channel] * given[3] + 127) / 255; };
            const int difference = std::max({std::abs(ours.r - premultiplied(0)), std::abs(ours.g - premultiplied(1)), std::abs(ours.b - premultiplied(2)),
                                             std::abs(ours.a - static_cast<int>(given[3]))});
            out.most = std::max<std::size_t>(out.most, static_cast<std::size_t>(difference));
            if (difference > level) ++out.pixels;
        }
    return out;
}

// Where this reader keeps to CSS and resvg does not (mlibs.svg's resvg_test lists the first three), or sizes a
// drawing another way: the pictures differ by design.
constexpr std::array<std::pair<std::string_view, std::string_view>, 5> departures{{
    {"structure.svg/no-size", "no width, height or viewBox: the viewport is 100 × 100 (100% of 100); resvg sizes it to its content"},
    {"painting.fill/rgba-0-127-0-50percent", "CSS Color 4 takes a percentage alpha in rgba(); resvg refuses the colour"},
    {"painting.stroke-miterlimit/invalid-value", "a stroke-miterlimit below 1 is left out (4); resvg clamps it to 1"},
    {"painting.stroke-width/negative", "a negative stroke-width is left out (1); resvg draws no stroke"},
    {"paint-servers.radialGradient/focal-point-correction", "a focal point outside the circle is moved onto it (SVG 1.1, as the file's own comment asks); resvg draws a cone from where it was given"},
}};

// Dashes along a curve: resvg measures it by its chords, and its dashes run ahead by a third of a unit in one turn of a
// circle (measured from its pictures); ours stand where the arc length says (a case below). Held to two in a thousand.
constexpr std::array<std::string_view, 12> dashed_curves{
    "painting.stroke-dasharray/comma-ws-separator", "painting.stroke-dasharray/even-count",     "painting.stroke-dasharray/mm-units",
    "painting.stroke-dasharray/odd-count",          "painting.stroke-dasharray/on-a-circle",    "painting.stroke-dasharray/ws-separator",
    "painting.stroke-dashoffset/default",           "painting.stroke-dashoffset/em-units",      "painting.stroke-dashoffset/mm-units",
    "painting.stroke-dashoffset/negative-value",    "painting.stroke-dashoffset/percent-units", "painting.stroke-dashoffset/px-units"};

// Why the mapping refuses a file of the suite, by what the refusal says, and how many files each reason holds back.
constexpr std::array<std::pair<std::string_view, std::size_t>, 11> reasons{{
    {"<text>", 15},                 // needs a setter (Options::set_text), which knows its fonts
    {"clip-path", 6},               // parts are not clipped by one another
    {"opacity", 5},                 // over overlapping things: parts have no layer of their own
    {"pattern", 4},                 // a tile is a picture; hanim's parts are paths
    {"focal radius", 3},            // two circles; mrender's radial gradient has a point and a circle
    {"linear RGB", 3},              // color-interpolation
    {"stroke its viewport cuts", 2},
    {"cannot be inverted", 2},
    {"miter-clip", 2},
    {"stretched into an ellipse", 1},
    {"an <image>", 1},
}};

}  // namespace

static UTest cases_svg{"hanim.svg", [] {
    "resvg's static cases taken whole are resvg's pictures, pixel for pixel within anti-aliasing"_test = [] {
        // tests/data/resvg: resvg's 608 static files and its picture of each. A file the mapping takes with nothing
        // refused agrees when at most one pixel in a thousand differs by more than 64 of 255 in a premultiplied
        // channel (where two renderers' anti-aliasing of an edge may part); the pictures of those that do not are
        // written beside the system's temporary files. What it refuses is counted by its reason, each named below.
        const auto data = here() / "data" / "resvg";
        const auto all = cases(data);
        expect(fatal(eq(all.size(), std::size_t{608})));
        std::map<std::string, std::size_t, std::less<>> refused;  // files by the first reason given
        const auto differing = std::filesystem::temp_directory_path() / "hanim-svg";
        std::size_t agree = 0, exact = 0, taken = 0;
        for (const Case& one : all) {
            const auto document = mlibs::svg::read(one.source, one.title() + ".svg");
            expect(fatal(document.has_value())) << one.title();
            const auto imported = svg::to_object(*document);
            if (!imported.refused.empty()) {
                const std::string& what = imported.refused.front().what;
                const auto reason = std::ranges::find_if(reasons, [&](const auto& each) { return what.contains(each.first); });
                ++refused[reason == reasons.end() ? what : std::string(reason->first)];
                continue;
            }
            if (std::ranges::contains(departures, one.title(), [](const auto& each) { return each.first; })) continue;
            ++taken;
            std::string directory = one.group;
            std::ranges::replace(directory, '.', '/');
            const auto reference = mlibs::image::load_png(data / directory / (one.name + ".png"));
            expect(fatal(reference.has_value())) << one.title();
            const auto mine = drawn(imported, reference->width, reference->height);
            const auto distance = apart(mine, *reference, 64);
            const std::size_t most = std::ranges::contains(dashed_curves, one.title()) ? 2 : 1;
            const bool close = distance.pixels * 1000 <= most * static_cast<std::size_t>(mine.width() * mine.height());
            agree += close;
            exact += distance.most == 0;
            expect(close) << std::format("{}: {} pixels more than 64 apart, at most {}", one.title(), distance.pixels, distance.most);
            if (!close) {
                std::filesystem::create_directories(differing);
                std::vector<std::uint8_t> straight(static_cast<std::size_t>(mine.width()) * mine.height() * 4);
                for (int y = 0; y < mine.height(); ++y)
                    for (int x = 0; x < mine.width(); ++x) {
                        const auto pixel = mine.at(x, y);
                        std::uint8_t* to = straight.data() + (static_cast<std::size_t>(y) * mine.width() + x) * 4;
                        const std::array<int, 3> channels{pixel.r, pixel.g, pixel.b};
                        for (int channel = 0; channel < 3; ++channel) to[channel] = pixel.a ? static_cast<std::uint8_t>(std::min(255, (channels[channel] * 255 + pixel.a / 2) / pixel.a)) : 0;
                        to[3] = pixel.a;
                    }
                std::string file = one.title();
                std::ranges::replace(file, '/', '_');
                (void)mlibs::image::save_png(differing / (file + ".png"), {straight.data(), mine.width(), mine.height(), mine.width() * 4});
            }
        }
        expect(eq(agree, taken));
        std::string counted;
        for (const auto& [what, files] : refused) counted += std::format("{}: {}\n", what, files);
        for (const auto& [what, files] : reasons) expect(refused.contains(what) && refused.find(what)->second == files) << what << "\n" << counted;
        expect(eq(refused.size(), reasons.size())) << counted;
        expect(exact > 200) << std::format("{} of them the very same pixels", exact);
    };

    "what a part cannot hold is refused where it is written, with what to write instead"_test = [] {
        const auto document = mlibs::svg::read(R"svg(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 100 100">
  <defs>
    <radialGradient id="off" fr="0.2"><stop offset="0" stop-color="red"/><stop offset="1" stop-color="blue"/></radialGradient>
    <clipPath id="half"><rect width="50" height="100"/></clipPath>
    <rect id="tile" width="10" height="10" fill="green"/>
    <pattern id="tiles" width="5" height="5" patternUnits="userSpaceOnUse"><rect width="2" height="2"/></pattern>
  </defs>
  <rect id="tiled" x="10" y="10" width="30" height="30" fill="url(#tiles)" stroke="black" stroke-dasharray="4 2"/>
  <circle id="focal" cx="70" cy="30" r="20" fill="url(#off)"/>
  <g id="clipped" clip-path="url(#half)"><rect id="inside" x="10" y="60" width="80" height="30" fill="orange"/></g>
  <text id="words" x="10" y="95">Hi</text>
  <use id="again" xlink:href="#tile" x="80" y="80"/>
</svg>)svg", "refused.svg");
        expect(fatal(document.has_value()));
        const auto imported = svg::to_object(*document);
        const auto said = [&](std::string_view what, std::size_t line) {
            return std::ranges::any_of(imported.refused, [&](const svg::Refusal& refusal) { return refusal.what.contains(what) && refusal.where.line == line && !refusal.instead.empty(); });
        };
        expect(said("a fill by a pattern", 8)) << "the pattern, at its element";
        expect(said("focal radius", 9)) << "a radial gradient with a focal radius";
        expect(said("clip-path", 10)) << "the clip";
        expect(said("<text>", 11)) << "a text with no setter";
        std::string all;
        for (const auto& refusal : imported.refused) all += refusal.text("refused.svg") + "\n";
        expect(all.contains("refused.svg:11:") && all.contains("left out") && all.contains("set_text")) << all;
        // What is drawn keeps its element's id; what a <use> draws is under the use's part.
        const auto has = [&](std::string_view id) { return std::ranges::contains(imported.object.parts, id, &hanim::PartDescription::id); };
        expect(has("tiled") && has("focal") && has("clipped") && has("inside") && has("again") && has("again/tile")) << "parts by id";
        expect(!has("words")) << "the text left out";
        expect(eq(imported.parts[document->find("tiled")], std::string("tiled")));
    };

    "what one part's stroke cannot hold is a part beside it: dashes over a fill, the caps of no length, a flat ring"_test = [] {
        const auto document = mlibs::svg::read(R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100" style="background-color: white">
  <rect id="filled" x="10" y="10" width="30" height="30" fill="orange" stroke="black" stroke-width="2" stroke-dasharray="10 5"/>
  <line id="line" x1="10" y1="50" x2="90" y2="50" stroke="black" stroke-width="4" stroke-dasharray="0 10" stroke-linecap="round"/>
  <path id="flat" d="M 10 70 L 90 70 Z" stroke="black" stroke-width="4" stroke-linejoin="round"/>
</svg>)svg", "parts.svg");
        expect(fatal(document.has_value()));
        const auto imported = svg::to_object(*document);
        expect(imported.refused.empty()) << (imported.refused.empty() ? "" : imported.refused.front().text("parts.svg"));
        const auto part = [&](std::string_view id) {
            const auto found = std::ranges::find(imported.object.parts, id, &hanim::PartDescription::id);
            return found == imported.object.parts.end() ? nullptr : &*found;
        };
        // 120 round, 15 a dash and its gap: eight dashes, none over the corner it starts from.
        expect(fatal(part("filled") && part("filled.dashes")));
        expect(part("filled")->fill && !part("filled")->stroke && part("filled.dashes")->contours.size() == 8 && part("filled.dashes")->parent == "filled");
        expect(fatal(part("line.dots") != nullptr));
        expect(eq(part("line.dots")->contours.size(), std::size_t{8})) << "a dot every ten of eighty";
        expect(part("flat.flat") && part("flat.flat")->stroke->cap == hanim::StrokeCap::round && part("flat")->contours.empty());
        expect(imported.object.parts[1].id.ends_with(".background") && imported.object.parts[1].fill->r == 1);
    };

    "dashes along a circle stand where its arc length says"_test = [] {
        const auto document = mlibs::svg::read(
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 200 200"><circle id="c" cx="100" cy="100" r="60" fill="none" stroke="black" stroke-dasharray="10 20"/></svg>)", "circle.svg");
        expect(fatal(document.has_value()));
        const auto imported = svg::to_object(*document);
        const auto part = std::ranges::find(imported.object.parts, std::string_view("c"), &hanim::PartDescription::id);
        expect(fatal(part != imported.object.parts.end() && part->contours.size() == 13)) << "a dash every 30 of 377, the last from 360 to 370";
        double furthest = 0;
        for (std::size_t index = 0; index < part->contours.size(); ++index) {
            const auto   dash = part->contours[index].view();
            const double angle = 30.0 * static_cast<double>(index) / 60;  // from three o'clock, clockwise
            furthest = std::max(furthest, std::hypot(dash->start.x - (100 + 60 * std::cos(angle)), dash->start.y - (100 + 60 * std::sin(angle))));
        }
        // Four cubics are a circle within 0.03 %: the last dash, 360 along, is within a tenth.
        expect(furthest < 0.12) << furthest;
    };

    "a text set by the caller is a part a glyph, filled as the text is"_test = [] {
        const auto document = mlibs::svg::read(R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 40"><text id="hi" x="10" y="30" fill="#3366ff">Hi</text></svg>)", "hi.svg");
        expect(fatal(document.has_value()));
        std::size_t asked = 0;
        const svg::Options options{.set_text = [&](const mlibs::svg::Document& from, std::size_t element) -> std::expected<std::vector<mlibs::geom::PathData>, std::string> {
            ++asked;
            const auto text = from.text(element);
            if (!text) return std::unexpected("not a text");
            // A box a letter, 12 wide, from x = 10 along the baseline at y = 30.
            std::vector<mlibs::geom::PathData> glyphs;
            for (std::size_t index = 0; index < text->characters.size(); ++index) {
                const auto box = mlibs::geom::parse_path_data(std::format("M {} 30 h 10 v -20 h -10 Z", 10 + 12 * index));
                glyphs.push_back(*box);
            }
            return glyphs;
        }};
        const auto imported = svg::to_object(*document, options);
        expect(imported.refused.empty() && asked == 1);
        const auto glyph = std::ranges::find(imported.object.parts, std::string_view("hi.1"), &hanim::PartDescription::id);
        expect(fatal(glyph != imported.object.parts.end())) << "the second letter's part";
        expect(glyph->parent == "hi" && glyph->fill && std::abs(glyph->fill->b - 1.0f) < 1e-6 && glyph->contours.size() == 1);
        mrender::DisplayList list;
        expect(svg::draw(imported, list).has_value());
        raster::Surface surface(100, 40);
        mrender::CpuRenderer renderer;
        (void)renderer.render(list, surface, {}, {.scale = 1});
        expect(surface.at(27, 20).b > 200 && surface.at(27, 20).a == 255) << "the second box drawn in the text's blue";
        expect(surface.at(21, 20).a == 0) << "and the gap between the boxes empty";
    };
}};
