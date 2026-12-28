// HX1: Lottie animations as hanim's (hanim.lottie). The specification's examples are mapped, each refusal at its
// pointer, and drawn through their whole course: any frame the same pixels however it is reached.
import std;
import hanim.lottie;
import mlibs.hash;
import mlibs.json;
import mrender.raster;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace raster = mrender::raster;

namespace {

std::filesystem::path data() { return std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path() / "data" / "lottie"; }

std::string read(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

std::uint64_t drawn(const hanim::lottie::Scene& scene, double frame) {
    mrender::DisplayList list;
    scene.draw_frame(frame, list);
    raster::Surface surface(scene.width, scene.height);
    mrender::CpuRenderer renderer;
    (void)renderer.render(list, surface, {}, {.scale = 1});
    mlibs::hash::Fnv1a hash;
    hash.bytes(std::as_bytes(surface.pixels()));
    return hash.value();
}

// The column of the first pixel in row `y` whose alpha is past half: where a shape's left edge is.
int left_edge(const raster::Surface& surface, int y) {
    for (int x = 0; x < surface.width(); ++x)
        if (surface.at(x, y).a > 127) return x;
    return -1;
}
raster::Surface picture(const hanim::lottie::Scene& scene, double frame) {
    mrender::DisplayList list;
    scene.draw_frame(frame, list);
    raster::Surface surface(scene.width, scene.height);
    mrender::CpuRenderer renderer;
    (void)renderer.render(list, surface, {}, {.scale = 1});
    return surface;
}
// A 200 × 100 animation of one 20 × 20 square whose position is keyed as the file says (tests/data/lottie-keys).
hanim::lottie::Scene keyed(std::string_view name, const hanim::lottie::Options& options = {}) {
    const auto file = data().parent_path() / "lottie-keys" / std::format("{}.json", name);
    const auto model = mlibs::lottie::read(read(file), file.filename().string());
    expect(fatal(model.has_value())) << (model ? "" : model.error().front().text());
    return hanim::lottie::import(*model, options);
}

// A 200 × 100 animation of one shape layer that holds `shapes`.
hanim::lottie::Scene layer_of(std::string_view shapes) {
    const std::string text = std::format(
        R"({{"v":"5.7.0","fr":10,"ip":0,"op":10,"w":200,"h":100,"layers":[{{"ty":4,"ind":1,"ip":0,"op":10,"st":0,"ks":{{}},"shapes":[{}]}}]}})", shapes);  // OWNER-OK: a file as a player is given it, not read here
    const auto model = mlibs::lottie::read(text, "shapes.json");
    expect(fatal(model.has_value())) << (model ? "" : model.error().front().text());
    auto scene = hanim::lottie::import(*model);
    expect(fatal(scene.refused.empty())) << (scene.refused.empty() ? "" : scene.refused.front().text());
    return scene;
}
// A 10 × 40 bar in `colour` (r,g,b,a) whose centre is at (`x`, 50), as a group.
std::string bar(int x, std::string_view colour) {
    return std::format(R"({{"ty":"gr","it":[{{"ty":"rc","p":{{"a":0,"k":[{},50]}},"s":{{"a":0,"k":[10,40]}},"r":{{"a":0,"k":0}}}},)"
                       R"({{"ty":"fl","c":{{"a":0,"k":[{}]}},"o":{{"a":0,"k":100}}}},{{"ty":"tr","o":{{"a":0,"k":100}}}}]}})", x, colour);
}

}  // namespace

static UTest cases_lottie{"hanim.lottie", [] {
    "the specification's examples map and draw the same at any frame, in any order"_test = [] {
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(data()))
            if (entry.path().extension() == ".json") files.push_back(entry.path());
        std::ranges::sort(files);
        expect(fatal(eq(files.size(), std::size_t{24})));
        for (const auto& file : files) {
            const auto model = mlibs::lottie::read(read(file), file.filename().string());
            expect(fatal(model.has_value())) << file.filename().string();
            const auto scene = hanim::lottie::import(*model);
            // Every refusal is at a pointer the file has, and says what to do instead.
            const std::string text = read(file);
            for (const auto& refusal : scene.refused)
                expect(!refusal.instead.empty() && mlibs::json::locate(text, refusal.at).has_value()) << file.filename().string() << ": " << refusal.text();
            const double last = std::max(scene.in_point, scene.out_point - 1);
            const std::array<double, 4> frames{scene.in_point, (scene.in_point + last) / 2, last, scene.in_point + (last - scene.in_point) / 3};
            std::array<std::uint64_t, 4> first{};
            for (std::size_t index = 0; index < frames.size(); ++index) first[index] = drawn(scene, frames[index]);
            for (std::size_t index = frames.size(); index-- > 0;)
                expect(eq(drawn(scene, frames[index]), first[index])) << file.filename().string() << " at " << frames[index];
        }
    };

    "what it cannot draw is refused at its pointer: an unknown layer and shape, an image, an expression"_test = [] {
        const auto refusals = [](std::string_view name) {
            const auto model = mlibs::lottie::read(read(data() / name), std::string(name));
            expect(fatal(model.has_value()));
            return hanim::lottie::import(*model).refused;
        };
        const auto has = [](const std::vector<hanim::lottie::Refusal>& all, std::string_view at, std::string_view what, bool left_out) {
            return std::ranges::any_of(all, [&](const auto& one) { return one.at == at && one.what.contains(what) && one.left_out == left_out; });
        };
        expect(has(refusals("test-unknown-layer.json"), "/layers/0", "a layer of type 137", true));
        expect(has(refusals("test-unknown-shape.json"), "/layers/0/shapes/0", "a shape of type `unknown`", false));
        expect(has(refusals("test-embedded-image.json"), "/assets/0", "an image asset", true));
        expect(has(refusals("test-gradient-fill.json"), "/layers/0/ks/r", "an expression", false));
        expect(refusals("slots.json").empty()) << "slots are given their values";
    };

    "a file's counts are not what memory or time is asked for: a star's points, repeaters in repeaters, precompositions in each other, a length to bake"_test = [] {
        // A hundred thousand points are drawn as a star of a few thousand.
        const auto star = layer_of(R"({"ty":"sr","sy":1,"pt":{"a":0,"k":100000},"p":{"a":0,"k":[100,50]},"or":{"a":0,"k":40},"ir":{"a":0,"k":20},"os":{"a":0,"k":0},"is":{"a":0,"k":0},"r":{"a":0,"k":0}},)"
                                   R"({"ty":"fl","c":{"a":0,"k":[1,0,0,1]},"o":{"a":0,"k":100}})");
        mrender::DisplayList drawn;
        star.draw_frame(0, drawn);
        expect(mrender::encode(drawn).size() < 1'000'000u) << mrender::encode(drawn).size();
        expect(picture(star, 0).at(100, 50).r > 200);
        // A thousand copies of a thousand copies.
        const std::string repeater = R"({"ty":"rp","c":{"a":0,"k":1000},"o":{"a":0,"k":0},"tr":{"ty":"tr","p":{"a":0,"k":[1,0]},"so":{"a":0,"k":100},"eo":{"a":0,"k":100}}})";
        const auto many = layer_of(std::format(R"({{"ty":"gr","it":[{},{},{{"ty":"tr","o":{{"a":0,"k":100}}}}]}},{})", bar(15, "1,0,0,1"), repeater, repeater));
        mrender::DisplayList copies;
        many.draw_frame(0, copies);
        expect(mrender::encode(copies).size() < 60'000'000u) << mrender::encode(copies).size();
        expect(picture(many, 0).at(15, 50).r > 200);
        // Eighteen precompositions, each drawing the one before twice: a quarter of a million layers.
        std::string assets = R"({"id":"p0","layers":[{"ty":1,"ind":1,"sw":10,"sh":10,"sc":"#ff0000","ip":0,"op":10,"st":0,"ks":{}}]})";  // OWNER-OK: a file as a player is given it, not read here
        const auto drawing = [](int which, int at) { return std::format(R"({{"ty":0,"ind":{},"refId":"p{}","w":200,"h":100,"ip":0,"op":10,"st":0,"ks":{{}}}})", at, which); };  // OWNER-OK: a file as a player is given it, not read here
        for (int level = 1; level <= 18; ++level) assets += std::format(R"(,{{"id":"p{}","layers":[{},{}]}})", level, drawing(level - 1, 1), drawing(level - 1, 2));
        const auto model = mlibs::lottie::read(std::format(R"({{"v":"5.7.0","fr":10,"ip":0,"op":10,"w":200,"h":100,"assets":[{}],"layers":[{},{}]}})", assets, drawing(2, 1), drawing(18, 2)), "deep.json");
        expect(fatal(model.has_value())) << (model ? "" : model.error().front().text());
        const auto deep = hanim::lottie::import(*model);
        expect(deep.refused.size() == 1u && deep.refused.front().at == "/layers/1" && deep.refused.front().left_out) << (deep.refused.empty() ? "nothing refused" : deep.refused.front().text());
        expect(picture(deep, 0).at(5, 5).r > 200) << "what costs little is drawn";
        // A length no file holds.
        const auto baked = hanim::lottie::bake([](hanim::seconds) -> std::expected<std::vector<hanim::lottie::BakedPart>, std::string> { return std::vector{hanim::lottie::BakedPart{.id = "a"}}; },
                                               {.duration = hanim::seconds{1e12}});
        expect(!baked.has_value() && baked.error().contains("frames")) << (baked ? "baked" : baked.error());
    };

    "a radial gradient's highlight is its focal point (MR7): along the start→end direction turned by its angle"_test = [] {
        // A 100 × 100 square filled from its centre (50, 50) to (90, 50): black at the focal point, white on the circle
        // (tests/data/lottie-keys/highlight-*.json).
        const auto with = [](std::string_view name) {
            const auto scene = keyed(name);
            expect(scene.refused.empty()) << (scene.refused.empty() ? "" : scene.refused.front().text());
            return picture(scene, 0);
        };
        // No highlight: centred, darkest at the centre.
        const auto centred = with("highlight-centred");
        expect(centred.at(50, 50).r < 10 && centred.at(70, 50).r > centred.at(50, 50).r);
        // Half the radius at 0°: the focal point at (70, 50), right of the centre; at 90°, below it at (50, 70).
        const auto right = with("highlight-right");
        expect(right.at(70, 50).r < 16 && right.at(50, 50).r > 40) << std::format("{} at (70, 50), {} at the centre", int(right.at(70, 50).r), int(right.at(50, 50).r));
        const auto below = with("highlight-below");
        expect(below.at(50, 70).r < 16 && below.at(70, 50).r > 40) << std::format("{} at (50, 70), {} at (70, 50)", int(below.at(50, 70).r), int(below.at(70, 50).r));
    };

    "keys on hanim's eases: linear, a cubic bézier, a hold and a path the position travels by its length"_test = [] {
        // Linear from x 0 to 100 over 10 frames: the square's left edge (its centre − 10) at x = 10·frame − 10, +20.
        const auto linear = keyed("linear");
        for (const double frame : {0.0, 2.5, 5.0, 10.0, 20.0})
            expect(eq(left_edge(picture(linear, frame), 50), static_cast<int>(10 + 10 * std::min(frame, 10.0)))) << "linear at " << frame;
        // An ease in and out: slower than linear early, the same at the middle by symmetry, faster late.
        const auto eased = keyed("eased");
        const double at_quarter = hanim::Ease::bezier(0.42, 0, 0.58, 1)(0.25) * 100;
        expect(std::abs(left_edge(picture(eased, 2.5), 50) - (10 + at_quarter)) <= 1) << left_edge(picture(eased, 2.5), 50) << " vs " << 10 + at_quarter;
        expect(eq(left_edge(picture(eased, 5), 50), 60));
        // A hold: the first value until the next key.
        const auto held = keyed("held");
        expect(eq(left_edge(picture(held, 9.9), 50), 10) && eq(left_edge(picture(held, 10), 50), 110));
        // Spatial tangents: along a curve bulging up 40 px, at an even speed along it — halfway is its top.
        const auto arc = keyed("arc");
        const auto top = picture(arc, 5);
        int highest = -1;
        for (int y = 0; y < top.height() && highest < 0; ++y)
            for (int x = 0; x < top.width(); ++x)
                if (top.at(x, y).a > 127) {
                    highest = y;
                    break;
                }
        expect(std::abs(highest - 30) <= 2) << "the top of the curve, the square's top 10 above its centre: " << highest;
        // Any order, the same pixels.
        expect(eq(drawn(arc, 7), drawn(arc, 7))) << "the same frame twice";
    };

    "a text layer set by the caller: its documents' glyphs, the one in force at each frame, filled as it says"_test = [] {
        expect(eq(keyed("text").refused.size(), std::size_t{1})) << "no setter: refused";
        std::vector<std::string> asked;
        const hanim::lottie::Options options{.set_text = [&](const mlibs::lottie::Animation&, const mlibs::lottie::TextDocument& document)
                                                 -> std::expected<std::vector<mlibs::geom::PathData>, std::string> {
            asked.push_back(document.text);
            // A box a letter, 12 wide and 16 high, on the baseline.
            std::vector<mlibs::geom::PathData> glyphs;
            for (std::size_t index = 0; index < document.text.size(); ++index)
                glyphs.push_back(*mlibs::geom::parse_path_data(std::format("M {} 0 h 10 v -16 h -10 Z", 12 * index)));
            return glyphs;
        }};
        const auto scene = keyed("text", options);
        expect(scene.refused.empty() && asked == std::vector<std::string>{"AB", "ABC"});
        const auto before = picture(scene, 5), after = picture(scene, 15);
        // The layer at (10, 40): the boxes from x 10, their tops at y 24. The third box only from frame 10, green.
        expect(before.at(15, 32).b > 200 && before.at(39, 32).a == 0) << "two blue boxes before frame 10";
        expect(after.at(39, 32).g > 200 && after.at(15, 32).g > 200) << "three green ones after";
    };

    "a repeater's copies lie under the one before (m 1) or over it (m 2), each fading as a whole"_test = [] {
        // A red bar and a blue one beside it, and a copy 10 to the right: its red lies where the blue is.
        const auto repeated = [](int composite) {
            return layer_of(std::format(R"({},{},{{"ty":"rp","c":{{"a":0,"k":2}},"o":{{"a":0,"k":0}},"m":{},)"
                                        R"("tr":{{"ty":"tr","p":{{"a":0,"k":[10,0]}},"so":{{"a":0,"k":100}},"eo":{{"a":0,"k":100}}}}}})",
                                        bar(15, "1,0,0,1"), bar(25, "0,0,1,1"), composite));
        };
        const auto under = picture(repeated(1), 0).at(25, 50), over = picture(repeated(2), 0).at(25, 50);
        expect(under.b > 250 && under.r == 0) << "the original's blue on top";
        expect(over.r > 250 && over.b == 0) << "the copy's red on top";
    };

    "a group's opacity is the whole's: its shapes do not show through one another"_test = [] {
        const auto half = layer_of(std::format(R"({{"ty":"gr","it":[{},{},{{"ty":"tr","o":{{"a":0,"k":50}}}}]}})", bar(15, "1,0,0,1"), bar(15, "0,0,1,1")));
        const auto pixel = picture(half, 0).at(15, 50);
        expect(pixel.b == 0 && std::abs(int(pixel.r) - 128) <= 1 && std::abs(int(pixel.a) - 128) <= 1)
            << std::format("the red on top at one half, nothing of the blue under it: {} {} {}", pixel.r, pixel.b, pixel.a);
    };

    "a trim after a group trims what the group's own stroke paints, and one after a stroke what it paints"_test = [] {
        const std::string line = R"({"ty":"sh","ks":{"a":0,"k":{"c":false,"v":[[10,50],[110,50]],"i":[[0,0],[0,0]],"o":[[0,0],[0,0]]}}})";  // OWNER-OK: a file as a player is given it, not read here
        const std::string stroke = R"({"ty":"st","c":{"a":0,"k":[1,0,0,1]},"o":{"a":0,"k":100},"w":{"a":0,"k":4},"lc":1,"lj":1,"ml":4})";
        const std::string half = R"({"ty":"tm","s":{"a":0,"k":0},"e":{"a":0,"k":50},"o":{"a":0,"k":0},"m":1})";
        for (const std::string& shapes : {std::format(R"({{"ty":"gr","it":[{},{},{{"ty":"tr","o":{{"a":0,"k":100}}}}]}},{})", line, stroke, half), std::format("{},{},{}", line, stroke, half)}) {
            const auto trimmed = picture(layer_of(shapes), 0);
            expect(trimmed.at(40, 50).a > 250 && trimmed.at(90, 50).a == 0) << shapes.substr(0, 40);
        }
    };

    "shapes trimmed one after another follow in the order of the list (m 2)"_test = [] {
        const auto line = [](int y) { return std::format(R"({{"ty":"sh","ks":{{"a":0,"k":{{"c":false,"v":[[10,{0}],[110,{0}]],"i":[[0,0],[0,0]],"o":[[0,0],[0,0]]}}}}}})", y); };  // OWNER-OK: a file as a player is given it, not read here
        const auto trimmed = picture(layer_of(std::format(R"({},{},{{"ty":"tm","s":{{"a":0,"k":0}},"e":{{"a":0,"k":75}},"o":{{"a":0,"k":0}},"m":2}},)"
                                                          R"({{"ty":"st","c":{{"a":0,"k":[1,0,0,1]}},"o":{{"a":0,"k":100}},"w":{{"a":0,"k":4}},"lc":1,"lj":1,"ml":4}})", line(20), line(60))), 0);
        expect(trimmed.at(100, 20).a > 250 && trimmed.at(40, 60).a > 250 && trimmed.at(80, 60).a == 0) << "all of the first, half of the second";
    };
}};
