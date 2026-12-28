// Formulas as hanim objects, in Latin Modern Math: a part a node by address; written in term by term; x^2 → x^3
// with only the exponent moving; a fraction's bar stretching continuously; two equations aligned at their
// relations. Each animation is sampled over its whole course, and its frames drawn by the CPU reference through
// hanim's bridge to mrender (strips of PNGs: the evidence images).
import std;
import mlibs.text;
import mlibs.text.harfbuzz;
import hanim.math;
import hanim.render.vector;
import mrender.raster;
import mlibs.image;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace math = hanim::math;
namespace raster = mrender::raster;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection{mlibs::text::harfbuzz::shaper()};
    return collection;
}
math::FormulaFont font() {
    // Latin Modern Math as a program has it: installed beside the test by its package (mlibs.text.fonts.math), so
    // the test reads the same file in this repository alone as inside a larger tree.
    static const auto file = mlibs::text::FontCollection::default_file("latinmodern-math.otf");
    expect(fatal(file.has_value())) << "latinmodern-math.otf in the program's fonts/ (the dev-dependency mlibs.text.fonts.math)";
    static const auto face = fonts().add_file(*file);
    expect(fatal(face.has_value())) << (face ? "" : face.error());
    return {&fonts(), *face};
}
math::Typeset set(std::string_view latex, math::FormulaOptions options = {.size = 64, .origin = {40, 110}}) {
    auto made = math::typeset(latex, font(), options);
    expect(fatal(made.has_value())) << latex << (made ? "" : ": " + made.error().where);
    return std::move(*made);
}
std::size_t index_of(const hanim::FrameView& frame, std::string_view id) {
    for (std::size_t index = 0; index < frame.parts.size(); ++index)
        if (frame.parts[index].info.id == id) return index;
    expect(fatal(false)) << "no part " << id;
    return 0;
}
// A part's cubics in a frame, as numbers.
std::vector<double> points_of(const hanim::FrameView& frame, std::size_t part) {
    std::vector<double> out;
    const auto& info = frame.parts[part].info;
    for (std::size_t contour = info.first_contour; contour < info.first_contour + info.contour_count; ++contour) {
        const auto& range = frame.contours[contour];
        for (std::size_t at = range.first_cubic; at < range.first_cubic + range.cubic_count; ++at) {
            const auto& cubic = frame.cubics[at];
            for (const auto point : {cubic.start, cubic.control1, cubic.control2, cubic.end}) out.push_back(point.x), out.push_back(point.y);
        }
    }
    return out;
}
double farthest(const std::vector<double>& a, const std::vector<double>& b) {
    double most = 0;
    for (std::size_t at = 0; at + 1 < std::min(a.size(), b.size()); at += 2) most = std::max(most, std::hypot(a[at] - b[at], a[at + 1] - b[at + 1]));
    return most;
}

// A morph between two matched formulas, prepared.
struct Morph {
    hanim::ObjectRegistry registry = *hanim::ObjectRegistry::make();
    hanim::PreparedObjectAnimation plan;
    std::vector<hanim::FramePart> parts;
    std::vector<hanim::ShapeCubic> cubics;
    std::vector<double> values;
    explicit Morph(const math::Matched& matched) {
        const auto from = registry.create(matched.from);
        const auto to = registry.create(matched.to);
        expect(fatal(from.has_value() && to.has_value()));
        auto prepared = hanim::PreparedObjectAnimation::prepare(*registry.capture(*from), *registry.capture(*to));
        expect(fatal(prepared.has_value())) << (prepared ? "" : prepared.error().text());
        plan = std::move(*prepared);
        const auto needs = plan.requirements();
        parts.resize(needs.parts), cubics.resize(needs.cubics), values.resize(needs.values);
    }
    hanim::FrameView at(double progress) {
        const auto frame = plan.sample(progress, {parts, cubics, values});
        expect(fatal(frame.has_value()));
        return *frame;
    }
};

constexpr int width = 480, height = 180;
const mlibs::geom::Color ground{0.07f, 0.08f, 0.11f, 1};

void keep(const raster::Surface& strip, std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "openmui-tests" / "hanim-math";
    std::filesystem::create_directories(directory);
    const mlibs::image::View pixels{reinterpret_cast<const std::uint8_t*>(strip.pixels().data()), strip.width(), strip.height(), strip.width() * 4,
                                    mlibs::image::Alpha::premultiplied};
    expect(mlibs::image::save_png(directory / std::format("{}.png", name), pixels).has_value());
    std::println("    {}", (directory / std::format("{}.png", name)).generic_string());
}

// The morph's frames at `moments`, side by side.
raster::Surface strip_of(Morph& morph, std::span<const double> moments) {
    const auto bound = hanim::vector_render::PreparedVector::bind(morph.plan);
    expect(fatal(bound.has_value())) << (bound ? "" : bound.error().text());
    const auto buffers = bound->requirements();
    std::vector<mlibs::geom::Affine> world(buffers.world_transforms);
    std::vector<float> parameters(buffers.backend_parameters);
    std::vector<mlibs::geom::Rect> layers(buffers.effect_layers);
    raster::Surface strip(width * static_cast<int>(moments.size()), height);
    for (std::size_t k = 0; k < moments.size(); ++k) {
        mrender::DisplayList list, recording;
        expect(fatal(bound->record(morph.at(moments[k]), {}, list, {&recording, world, parameters, layers}).has_value()));
        raster::Surface frame(width, height);
        mrender::CpuRenderer renderer;
        (void)renderer.render(list, frame, {}, {.background = ground});
        for (int y = 0; y < height; ++y) std::copy_n(frame.row(y), width, strip.row(y) + static_cast<int>(k) * width);
    }
    return strip;
}

}  // namespace

UTest cases{"hanim.math.formula", [] {

    "a formula as an object: a part a node by its address, placed by its box, glyphs and rules its contours"_test = [] {
        const auto formula = set(R"(\frac{a}{x^2})");
        expect(eq(formula.object.parts.size(), formula.tree.nodes.size()));
        expect(formula.object.parts[0].id == "formula" && formula.object.parts[0].parent.empty());
        expect(eq(formula.object.parts[0].local.tx, 40.0) && eq(formula.object.parts[0].local.ty, 110.0)) << "the root at the origin";
        for (std::size_t index = 1; index < formula.tree.nodes.size(); ++index) {
            const auto& node = formula.tree.nodes[index];
            expect(formula.object.parts[index].id == math::term_part(node.address));
            expect(formula.object.parts[index].parent == math::term_part(formula.tree.nodes[node.parent].address));
        }
        expect(math::terms(formula) == std::vector<std::string>{"0", "0.num", "0.den.base", "0.den.sup"}) << "the bar (the fraction's), a, x, 2";
        const auto exponent = std::ranges::find(formula.object.parts, std::string("formula.0.den.sup"), &hanim::PartDescription::id);
        expect(!exponent->contours.empty() && exponent->fill && exponent->stroke);
        auto registry = *hanim::ObjectRegistry::make();
        expect(registry.create(formula.object).has_value());
        const auto refused = math::typeset(R"(\frac{a}{)", font());
        expect(!refused && refused.error().code == math::FormulaError::parse && refused.error().where.contains("byte")) << (refused ? "" : refused.error().where);
        expect(!math::typeset("x", {}) && math::typeset("x", {}).error().code == math::FormulaError::no_font);
    };

    "written in term by term: each outline drawn, then filled, the next after it; none left at the end"_test = [] {
        const auto formula = set(R"(\frac{a+b}{\sqrt{x^2+1}})");
        auto registry = *hanim::ObjectRegistry::make();
        const auto object = registry.create(formula.object);
        expect(fatal(object.has_value()));
        const math::WriteOptions options{};
        const auto program = math::write_terms(*object, formula, options);
        expect(fatal(program.has_value()));
        const auto plan = hanim::PreparedProgram::prepare(*program, registry);
        expect(fatal(plan.has_value())) << (plan ? "" : plan.error().text());
        const auto terms = math::terms(formula);
        const double end = options.step.count() * static_cast<double>(terms.size() - 1) + options.write.count() + options.fill.count();
        expect(std::abs(plan->duration().count() - end) < 1e-9) << plan->duration().count();
        const auto& track = plan->tracks()[0];
        std::vector<hanim::FramePart> parts(track.requirements.parts);
        std::vector<hanim::ShapeCubic> cubics(track.requirements.cubics);
        std::vector<double> values(track.requirements.values);
        std::vector<float> effects(track.max_effect_parameters + 1);
        std::vector<double> drawn(terms.size(), 0), filled(terms.size(), 0), first_drawn(terms.size(), -1);
        bool monotonic = true, hidden_before = true;
        for (int frame = 0; frame <= 600; ++frame) {
            const double time = end * frame / 600.0;
            const auto sample = plan->sample(0, hanim::seconds(time), {parts, cubics, values}, effects);
            expect(fatal(sample.has_value()));
            const auto& view = sample->geometry;
            for (std::size_t k = 0; k < terms.size(); ++k) {
                const auto index = index_of(view, math::term_part(terms[k]));
                const double trim = view.value(index, hanim::ch::trim_end).value_or(1);
                const double alpha = view.parts[index].fill ? view.parts[index].fill->a : 1;
                monotonic = monotonic && trim >= drawn[k] - 1e-12 && alpha >= filled[k] - 1e-6;
                drawn[k] = trim, filled[k] = alpha;
                if (trim > 0 && first_drawn[k] < 0) first_drawn[k] = time;
                if (time < options.step.count() * static_cast<double>(k) - 1e-9) hidden_before = hidden_before && trim == 0 && alpha == 0;
            }
        }
        expect(monotonic) << "drawn and filled only ever more";
        expect(hidden_before) << "nothing of a term before its turn";
        for (std::size_t k = 1; k < terms.size(); ++k) expect(first_drawn[k] > first_drawn[k - 1]) << terms[k] << " after " << terms[k - 1];
        const auto last = plan->sample(0, hanim::seconds(end), {parts, cubics, values}, effects);
        for (const auto& address : terms) {
            const auto index = index_of(last->geometry, math::term_part(address));
            expect(eq(last->geometry.parts[index].fill->a, 1.0f) && eq(last->geometry.value(index, hanim::ch::trim_start).value_or(0), 1.0)) << address << " filled, no outline left";
        }
        // The course drawn: eight moments.
        const auto bound = hanim::vector_render::PreparedVectorProgram::bind(*plan);
        expect(fatal(bound.has_value())) << (bound ? "" : bound.error().text());
        const auto needs = bound->requirements();
        mrender::DisplayList staging;
        std::vector<mlibs::geom::Affine> world(needs.buffers.world_transforms);
        std::vector<float> parameters(needs.buffers.backend_parameters);
        std::vector<mlibs::geom::Rect> layers(needs.buffers.effect_layers), bounds(needs.tracks + needs.scopes);
        std::vector<std::size_t> members(needs.scopes), order(needs.tracks), stack(needs.scope_depth);
        constexpr int moments = 8;
        raster::Surface strip(width * moments, height + 60);
        std::uint64_t previous = 0;
        int distinct = 0;
        for (int k = 0; k < moments; ++k) {
            const double time = end * k / (moments - 1);
            const auto sample = plan->sample(0, hanim::seconds(time), {parts, cubics, values}, effects);
            const std::array tracks{hanim::ProgramTrackView{sample->geometry, sample->segment_index, std::span<const float>(effects).first(sample->effect_parameters)}};
            mrender::DisplayList list;
            expect(fatal(bound->record({.tracks = tracks, .scope_effect_values = {}, .position = hanim::seconds(time), .preparation = plan->identity()}, list, {{&staging, world, parameters, layers}, bounds, members, order, stack}).has_value()));
            raster::Surface frame(width, height + 60);
            mrender::CpuRenderer renderer;
            (void)renderer.render(list, frame, {}, {.background = ground});
            distinct += frame.hash() != previous;
            previous = frame.hash();
            for (int y = 0; y < height + 60; ++y) std::copy_n(frame.row(y), width, strip.row(y) + k * width);
        }
        expect(eq(distinct, moments)) << "every moment a different picture";
        keep(strip, "formula-write");
    };

    "x^2 → x^3: only the exponent moves, the rest stands still the whole way"_test = [] {
        const auto matched = math::match(set("x^2"), set("x^3"));
        expect(fatal(matched.has_value()));
        expect(matched->changed == std::vector<std::string>{"0.sup"} && matched->added.empty() && matched->removed.empty()) << matched->changed.size();
        Morph morph(*matched);
        const auto start = morph.at(0);
        std::vector<std::vector<double>> before;
        for (std::size_t part = 0; part < start.parts.size(); ++part) before.push_back(points_of(start, part));
        const auto exponent = index_of(start, "formula.0.sup");
        const auto finish = points_of(morph.at(1), exponent);
        const double whole = farthest(before[exponent], finish);
        bool still = true;
        double largest_step = 0;
        auto previous = before[exponent];
        for (int step = 1; step <= 120; ++step) {
            const auto frame = morph.at(step / 120.0);
            for (std::size_t part = 0; part < frame.parts.size(); ++part) {
                if (part == exponent) continue;
                still = still && frame.parts[part].local == start.parts[part].local && points_of(frame, part) == before[part];
            }
            const auto now = points_of(frame, exponent);
            largest_step = std::max(largest_step, farthest(previous, now));
            previous = now;
        }
        expect(still) << "every part but the exponent the same at every step";
        expect(whole > 5) << "the exponent changes: " << whole << " px at most";
        expect(largest_step < whole / 120 * 4) << "continuously: " << largest_step << " px in a step of " << whole << " px";
        const std::array moments{0.0, 0.25, 0.5, 0.75, 1.0};
        keep(strip_of(morph, moments), "formula-square-to-cube");
    };

    "a fraction's bar stretches continuously as the denominator grows; the new terms fade in where they stand"_test = [] {
        const auto matched = math::match(set(R"(\frac{a}{b})"), set(R"(\frac{a}{b+c})"));
        expect(fatal(matched.has_value()));
        expect(matched->added == std::vector<std::string>{"0.den", "0.den.1", "0.den.2"}) << "the row, + and c; b is the row's first";
        expect(std::ranges::find(matched->changed, std::string("0.den.0")) != matched->changed.end()) << "b moves left, the same glyph";
        Morph morph(*matched);
        const auto bar = index_of(morph.at(0), "formula.0");
        const auto width_at = [&](double progress) {
            const auto points = points_of(morph.at(progress), bar);
            double low = std::numeric_limits<double>::max(), high = std::numeric_limits<double>::lowest();
            for (std::size_t at = 0; at < points.size(); at += 2) low = std::min(low, points[at]), high = std::max(high, points[at]);
            return high - low;
        };
        const double first = width_at(0), last = width_at(1);
        expect(last > first + 20) << first << " → " << last;
        double previous = first, largest = 0;
        bool growing = true;
        for (int step = 1; step <= 120; ++step) {
            const double now = width_at(step / 120.0);
            growing = growing && now >= previous - 1e-9;
            largest = std::max(largest, now - previous);
            previous = now;
        }
        expect(growing && largest < (last - first) / 120 * 4) << "a bar that only grows, by small steps: " << largest;
        const auto plus = index_of(morph.at(0), "formula.0.den.1");
        expect(eq(morph.at(0).parts[plus].fill->a, 0.0f) && eq(morph.at(1).parts[plus].fill->a, 1.0f)) << "the + fades in";
        const auto b = index_of(morph.at(0), "formula.0.den.0");
        bool solid = true;
        for (int step = 0; step <= 20; ++step) solid = solid && morph.at(step / 20.0).parts[b].fill->a == 1.0f;
        expect(solid) << "b stays itself the whole way: it moves, it does not fade";
        const std::array moments{0.0, 0.25, 0.5, 0.75, 1.0};
        keep(strip_of(morph, moments), "formula-bar-stretch");
    };

    "a row's terms are the same by what they say: the = stays itself, what goes is gone before what comes is seen"_test = [] {
        const auto matched = math::match(set(R"(e^{i\pi} + 1 = 0)"), set(R"(e^{i\theta} = \cos\theta + i \sin\theta)"));
        expect(fatal(matched.has_value()));
        const auto from = set(R"(e^{i\pi} + 1 = 0)");
        const auto said = [&](std::string_view key) { return from.tree.find(key) ? from.tree.find(key)->text : std::u32string(); };
        const auto equals = std::ranges::find_if(matched->addresses, [&](const auto& one) { return said(one.first) == U"="; });
        expect(fatal(equals != matched->addresses.end())) << "the = is at both ends";
        const auto to = set(R"(e^{i\theta} = \cos\theta + i \sin\theta)");
        expect(to.tree.find(equals->second.second)->text == U"=");
        std::u32string gone;
        for (const auto& key : matched->removed) gone += said(key);
        expect(gone.contains(U'+') && gone.contains(U'1') && gone.contains(U'0')) << "+ 1 and 0 go";
        // Every part of one id at both ends, a parent before its children.
        for (std::size_t part = 0; part < matched->from.parts.size(); ++part) {
            expect(matched->from.parts[part].id == matched->to.parts[part].id && matched->from.parts[part].parent == matched->to.parts[part].parent);
            const auto& parent = matched->from.parts[part].parent;
            expect(parent.empty() || std::ranges::contains(std::span(matched->from.parts).first(part), parent, &hanim::PartDescription::id)) << matched->from.parts[part].id;
        }
    };

    "a term has its own colour where the LaTeX gives it one, through a morph too"_test = [] {
        const auto formula = set(R"(\textcolor{#ff8000}{\theta} + 1)");
        const auto ink = [](const std::vector<hanim::PartDescription>& parts, std::string_view id) {
            const auto found = std::ranges::find_if(parts, [&](const auto& part) { return part.id.starts_with(id) && !part.contours.empty(); });
            return found == parts.end() ? hanim::Rgba{} : *found->fill;
        };
        const auto theta = ink(formula.object.parts, "formula.0"), one = ink(formula.object.parts, "formula.2");
        expect(theta.r == 1 && std::abs(theta.g - 128 / 255.0f) < 1e-6 && theta.b == 0) << std::format("{} {} {}", theta.r, theta.g, theta.b);
        expect(one.r == formula.options.ink.r && one.g == formula.options.ink.g && one.b == formula.options.ink.b) << "the rest in the formula's ink";
        const auto matched = math::match(formula, set("1"));
        expect(fatal(matched.has_value()));
        const auto gone = ink(matched->to.parts, "formula.0");
        expect(gone.a == 0 && gone.r == 1 && gone.b == 0) << "gone in its own colour";
    };

    "a morph a part at a time: what goes is gone by `apart`, what comes begins `apart` before the end"_test = [] {
        auto registry = hanim::ObjectRegistry::make();
        const auto matched = math::match(set("a + 1 = 0"), set("a = x + y + z"));
        expect(fatal(matched && registry));
        const auto from = registry->capture(*registry->create(matched->from)), to = registry->capture(*registry->create(matched->to));
        const auto plan = hanim::PreparedObjectAnimation::prepare(*from, *to, {.apart = 0.4});
        expect(fatal(plan.has_value()));
        const auto needs = plan->requirements();
        std::vector<hanim::FramePart> parts(needs.parts);
        std::vector<hanim::ShapeCubic> cubics(needs.cubics);
        std::vector<double> values(needs.values);
        const auto alphas = [&](double progress) {
            const auto frame = plan->sample(progress, {parts, cubics, values});
            double going = 0, coming = 0;
            for (std::size_t part = 0; part < frame->parts.size(); ++part) {
                const auto &a = matched->from.parts[part].fill, &b = matched->to.parts[part].fill;
                if (!a || !b || (a->a > 0) == (b->a > 0)) continue;
                (a->a > 0 ? going : coming) = std::max<double>(a->a > 0 ? going : coming, frame->parts[part].fill->a);
            }
            return std::pair{going, coming};
        };
        expect(alphas(0).first == 1 && alphas(0.41).first == 0 && alphas(0.59).second == 0 && alphas(1).second == 1);
    };

    "aligned by structure: the second equation's = where the first's is"_test = [] {
        const auto anchor = set("2x = 4");
        const auto other = math::aligned(anchor, set("x = 2", {.size = 64, .origin = {0, 0}}));
        expect(fatal(other.has_value()));
        const auto box = [](const math::Typeset& formula, std::string_view address) {
            const auto* node = formula.tree.find(address);
            const auto& placed = formula.layout.nodes[static_cast<std::size_t>(node - formula.tree.nodes.data())];
            return std::pair{formula.options.origin.x + placed.x, formula.options.origin.y + placed.y};
        };
        expect(eq(box(anchor, "2"), box(*other, "1"))) << "the two = at one place";
        expect(!math::aligned(anchor, set("x + 1")).has_value()) << "no relation to align by";
    };

    "a derivation moves only what changed: a matrix's cell, a case's branch, an aligned block's new row; the = stands"_test = [] {
        const auto derived = [](std::vector<std::string> steps) {
            auto made = math::derive(steps, font(), {.size = 48, .origin = {40, 120}});
            expect(fatal(made.has_value())) << (made ? "" : made.error().where);
            return std::move(*made);
        };
        const auto joined = [](const std::vector<std::string>& keys) {
            std::string out;
            for (const auto& key : keys) out += key + " ";
            return out;
        };
        // One cell of a matrix: its digit alone (digits are as wide as each other, so no column widens).
        const auto matrix = derived({R"(\begin{pmatrix} 1 & 2 \\ 3 & 4 \end{pmatrix})", R"(\begin{pmatrix} 1 & 2 \\ 3 & 5 \end{pmatrix})"});
        expect(matrix.moved.size() == 1u && matrix.moved[0].size() == 1u && matrix.moved[0][0].contains("cell.1.1")) << joined(matrix.moved[0]);
        // One branch of cases.
        const auto cases = derived({R"(f(x) = \begin{cases} 1 & x > 0 \\ 0 & x \le 0 \end{cases})", R"(f(x) = \begin{cases} 2 & x > 0 \\ 0 & x \le 0 \end{cases})"});
        expect(cases.moved[0].size() == 1u && cases.moved[0][0].contains("cell.0.0")) << joined(cases.moved[0]);
        // A row added to an aligned block: aligned at the first =, the rows there stand still; the new one appears.
        const auto rows = derived({R"(\begin{aligned} y &= 2(x+1) \\ &= 2x+2 \end{aligned})", R"(\begin{aligned} y &= 2(x+1) \\ &= 2x+2 \\ &= 2(x+1) \end{aligned})"});
        expect(rows.moved[0].empty() && !rows.transitions[0].added.empty()) << "moved: " << joined(rows.moved[0]);
        // A chain of steps, each aligned at its =: the = stands; the program holds each and morphs between.
        const auto chain = derived({"2x + 3 = 7", "2x = 4", "x = 2"});
        expect(chain.steps.size() == 3u && chain.transitions.size() == 2u);
        const auto equals = [](const math::Typeset& formula) {
            for (const auto& node : formula.tree.nodes)
                if (node.text == U"=") {
                    const auto& box = formula.layout.nodes[static_cast<std::size_t>(&node - formula.tree.nodes.data())];
                    return formula.options.origin.x + box.x;
                }
            return -1.0;
        };
        expect(std::abs(equals(chain.steps[0]) - equals(chain.steps[2])) < 1e-6) << "the = at one place through the steps";
        auto registry = hanim::ObjectRegistry::make();
        expect(fatal(registry.has_value()));
        auto played = math::play(chain, *registry, {.hold = hanim::seconds(0.5), .change = hanim::seconds(1.0)});
        expect(fatal(played.has_value()));
        const auto plan = hanim::PreparedProgram::prepare(*played, *registry);
        expect(fatal(plan.has_value())) << (plan ? "" : plan.error().text());
        expect(std::abs(plan->duration().count() - 3.5) < 1e-9) << plan->duration().count();
    };
}};
