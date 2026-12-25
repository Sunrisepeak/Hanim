// hanim.studio's subject `document`: the studio's operations (studio.ops.xdef.ts) answered from a document
// read from a file — what the `hanim` command runs through the tool kernel's entries (meng.agent:host).
module hanim.studio;

import std;
import mlibs.geom;
import openas;
import meng.agent;
import mlibs.image;
import mlibs.image.gif;
import mlibs.hash;
import mlibs.json;
import mlibs.names;
import mlibs.rhi;
import mcpplibs.os;
import nlohmann.json;
import mrender.film;
import mrender.vector.svg;
import mrender.asset;
import :examples;
import :format;
import mlibs.quote;

namespace hanim::studio {

namespace {

namespace os = mcpplibs::os;
using Json = nlohmann::json;
using meng::agent::Answer;
using meng::agent::Request;

Json color(const std::optional<hanim::Rgba>& rgba) {
    if (!rgba) return nullptr;
    return mlibs::geom::hex_text({rgba->r, rgba->g, rgba->b, rgba->a},
                                 mlibs::geom::HexAlpha::always);
}
double round3(double value) { return std::round(value * 1000) / 1000; }
Json states(const std::vector<ObjectState>& objects) {
    Json list = Json::array();
    for (const auto& object : objects) {
        Json one{{"id", object.id}, {"drawn", object.drawn}};
        if (object.drawn || object.outline) {
            one["position"] = {round3(object.position.x), round3(object.position.y)};
            one["scale"] = {round3(object.scale.x), round3(object.scale.y)};
            one["rotation_degrees"] = round3(object.rotation * 180 / std::numbers::pi);
            if (object.drawn) one["fill"] = color(object.fill);
            if (object.drawn) one["opacity"] = round3(object.opacity);
            one["bounds"] = {round3(object.low.x), round3(object.low.y), round3(object.high.x), round3(object.high.y)};
        }
        list.push_back(std::move(one));
    }
    return list;
}
Json operations_of(const Studio& opened) {
    Json list = Json::array();
    for (const auto& op : opened.operations())
        list.push_back({{"operation", op.name}, {"decision", op.decision == openas::Decision::run ? "run" : op.decision == openas::Decision::ask ? "ask" : "refuse"}});
    return list;
}
Json plan(const Studio& opened) {
    Json markers = Json::array();
    for (const auto& marker : opened.markers()) markers.push_back({{"name", marker.name}, {"time", round3(marker.time.count())}});
    const double length = opened.duration().count();
    return {{"duration", std::isfinite(length) ? Json(round3(length)) : Json("forever")},
            {"tracks", opened.plan().tracks().size()},
            {"segments", opened.plan().segments().size()},
            {"markers", std::move(markers)},
            {"size", {opened.document().width, opened.document().height}}};
}

// An argument that is wrong: said, with the operation's ways out (the session's).
void wrong(Answer& answer, std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); }
// The document's or the work's problems: listed as data, then the failure.
void failed(Answer& answer, const Problems& problems) {
    Json list = Json::array();
    for (const auto& [where, text] : problems) list.push_back({{"where", where}, {"text", text}});
    answer.data(Json{{"ok", false}, {"problems", std::move(list)}}.dump());
    answer.fail(openas::error_code::invalid_argument, to_text(problems));
}

// One number, or an array of them.
std::optional<std::vector<double>> numbers(const mlibs::json::Node& node) {
    std::vector<double> out;
    if (!node) return out;
    for (const mlibs::json::Node& each : node.is_array() ? node.items() : std::vector{node}) {
        const auto value = each.number();
        if (!value || !std::isfinite(*value) || *value < 0) return std::nullopt;
        out.push_back(*value);
    }
    return out;
}

bool written(Answer& answer, const std::string& name, std::string_view bytes) {
    if (auto saved = os::fs::write_atomic(os::fs::from_utf8(name), bytes); !saved) {
        failed(answer, {{"", std::format("cannot write {}: {}", name, saved.error().message())}});
        return false;
    }
    return true;
}

mlibs::image::View view(const mrender::raster::Surface& surface) {
    return {reinterpret_cast<const std::uint8_t*>(surface.pixels().data()), surface.width(), surface.height(), surface.width() * 4, mlibs::image::Alpha::premultiplied};
}

// character.pack: a body and the clips of files with the same skeleton made into one small .glb, where each came from
// written in it (mrender.asset's `packed`).
void pack(Answer& answer, const std::filesystem::path& directory, const Request& request) {
    const std::string out = request["out"].text().value_or("");
    if (!out.ends_with(".glb")) return wrong(answer, "character.pack takes --out FILE.glb");
    if (!request["from"].is_array() || request["from"].items().empty())
        return wrong(answer, "`from` is a list, the body first: [{\"file\": \"ual2.glb\", \"clips\": [\"LayToIdle\"], \"author\": \"…\", \"licence\": \"CC0-1.0\"}, {\"file\": \"ual1.glb\", \"clips\": [\"Walk_Loop\"]}]");
    // (A designed directory's files are named alone; a command's are paths.)
    const auto path_of = [&](const std::string& name) -> std::expected<std::filesystem::path, std::string> {
        if (name.empty()) return std::unexpected(std::string("a file of `from` has no name"));
        if (directory.empty()) return os::fs::from_utf8(name);
        if (name.contains('/') || name.contains('\\') || name.starts_with('.')) return std::unexpected(std::format("`{}`: a file of this directory, by its name", name));
        return directory / os::fs::from_utf8(name);
    };
    mrender::asset::Packing packing{.textures = request["textures"].boolean().value_or(false)};
    bool first = true;
    for (const mlibs::json::Node& each : request["from"].items()) {
        const auto file = path_of(each["file"].text().value_or(""));
        if (!file) return wrong(answer, file.error());
        mrender::asset::Taken taken{.file = *file, .clips = {}, .author = each["author"].text().value_or(""), .licence = each["licence"].text().value_or("")};
        for (const mlibs::json::Node& clip : each["clips"].items()) taken.clips.emplace_back(clip.text().value_or(""));
        if (std::exchange(first, false)) packing.body = std::move(taken);
        else packing.more.push_back(std::move(taken));
    }
    const auto made = mrender::asset::packed(packing);
    if (!made) return wrong(answer, made.error());
    const auto target = path_of(out);
    if (!target) return wrong(answer, target.error());
    if (!written(answer, os::fs::utf8(*target), std::string_view(reinterpret_cast<const char*>(made->glb.data()), made->glb.size()))) return;
    Json sources = Json::array(), clips = Json::array();
    for (const auto& source : made->sources) {
        sources.push_back({{"file", source.file}, {"sha256", source.sha256}, {"author", source.author}, {"licence", source.licence}, {"clips", source.clips}});
        for (const std::string& clip : source.clips) clips.push_back(clip);
    }
    answer.data(Json{{"ok", true}, {"out", out}, {"bytes", made->glb.size()}, {"clips", std::move(clips)}, {"sources", std::move(sources)}, {"unmatched", made->unmatched}}.dump());
    answer.result();
}

// document.vary: alternatives a person picks from by looking — one value set several ways, every variant drawn at
// the same moments (the longest variant's course), a row each.
void vary(Answer& answer, const std::string& file, const std::string& text, const Document& document, const Request& request, std::vector<double> times, int frames) {
    const std::string set = request["set"].text().value_or(""), out = request["out"].text().value_or("");
    std::vector<std::string> values;
    for (const mlibs::json::Node& each : request["value"].is_array() ? request["value"].items() : std::vector{request["value"]})
        if (each) values.push_back(each.dump());
    if (set.empty() || values.empty() || out.empty()) return wrong(answer, "document.vary takes --set POINTER, --value JSON (one each) and --out PREFIX");
    if (values.size() > 15) return wrong(answer, "15 values at most");
    const auto variants = hanim::document::vary(text, set, values, extensions());
    if (!variants) return failed(answer, variants.error());
    std::vector<std::optional<Studio>> studios;
    double longest = 0;
    for (const auto& variant : *variants) {
        std::optional<Studio> one;
        if (variant.document)
            if (auto made = Studio::open(variant.text, document.directory)) one.emplace(std::move(*made));
        if (one && std::isfinite(one->duration().count())) longest = std::max(longest, one->duration().count());
        studios.push_back(std::move(one));
    }
    if (times.empty()) {
        const int count = frames ? frames : 8;
        for (int index = 0; index < count; ++index) times.push_back(count == 1 ? 0 : longest * index / (count - 1));
    }
    if (times.size() > 24) return wrong(answer, "24 moments at most");
    const int width = static_cast<int>(document.width), height = static_cast<int>(document.height), gap = 4;
    const int columns = static_cast<int>(times.size()), rows = static_cast<int>(variants->size());
    mrender::raster::Surface sheet(columns * width, rows * height + (rows - 1) * gap);
    sheet.clear(mrender::raster::Rgba8{96, 96, 96, 255});
    Json list = Json::array();
    for (std::size_t row = 0; row < variants->size(); ++row) {
        const auto& variant = (*variants)[row];
        Json one{{"row", row}, {"value", variant.value.empty() ? Json(nullptr) : Json::parse(variant.value)}};
        if (row > 0) {
            const std::string name = std::format("{}-v{}.animation.xdef.json", out, row);
            if (!written(answer, name, variant.text)) return;
            one["file"] = name;
        } else {
            one["file"] = file;
        }
        const auto problems = !variant.document ? variant.document.error() : !studios[row] ? Problems{{set, "the variant reads but does not open"}} : Problems{};
        if (!problems.empty()) {
            Json listed = Json::array();
            for (const auto& [where, what] : problems) listed.push_back({{"where", where}, {"text", what}});
            one["problems"] = std::move(listed);
            list.push_back(std::move(one));
            continue;  // its row stays the sheet's grey
        }
        auto& opened = *studios[row];
        one["duration"] = std::isfinite(opened.duration().count()) ? Json(round3(opened.duration().count())) : Json("forever");
        Json pixels = Json::array();
        for (std::size_t column = 0; column < times.size(); ++column) {
            mrender::raster::Surface surface(width, height);
            if (auto drawn = opened.render(hanim::seconds(times[column]), surface); !drawn) return failed(answer, drawn.error());
            pixels.push_back(std::format("{:016x}", surface.hash()));
            for (int y = 0; y < height; ++y) std::copy_n(surface.row(y), width, sheet.row(static_cast<int>(row) * (height + gap) + y) + static_cast<int>(column) * width);
        }
        one["pixels"] = std::move(pixels);
        list.push_back(std::move(one));
    }
    Json moments = Json::array();
    for (const double time : times) moments.push_back(round3(time));
    const std::string sheet_name = out + ".variants.png";
    const auto png = mlibs::image::encode_png(view(sheet));
    if (!png) return failed(answer, {{"", "PNG encoding failed: " + png.error()}});
    if (!written(answer, sheet_name, std::string_view(reinterpret_cast<const char*>(png->data()), png->size()))) return;
    Json report{{"kind", "hanim.variants"}, {"version", 1}, {"ok", true}, {"file", file}, {"set", set}, {"moments", std::move(moments)}, {"sheet", sheet_name}, {"variants", std::move(list)}};
    const std::string report_name = out + ".variants.xdef.json";
    if (!written(answer, report_name, report.dump(2) + "\n")) return;
    report["report"] = report_name;
    answer.data(report.dump());
}

// document.render: frames as PNG (and SVG), a strip of them, an animation in the formats asked for (`to`: an animated
// WebP or PNG, lossless, or a GIF on one palette), and a report. The answer lists as many frames as a reader takes in.
constexpr std::size_t frames_told = 24, most_frames = 7200, most_in_strip = 64;
constexpr int         strip_width = 1920;  // the widest a strip of them is: a picture that can be looked at whole
constexpr double      most_kept = 2e9;  // bytes of frames held at once
void render(Answer& answer, const std::string& file, Studio opened, const Document& document, const Request& request, std::vector<double> times, int frames, int fps,
            const std::vector<std::string>& formats, const mlibs::rhi::Drawers& on) {
    const std::string out = request["out"].text().value_or("");
    if (out.empty()) return wrong(answer, "document.render takes --out PREFIX");
    const bool svg = request["svg"].boolean().value_or(false);
    const double length = opened.duration().count();
    std::size_t first = 0;  // the number of the first frame drawn
    const bool rated = times.empty() && !frames && fps;  // a film's frames, one each 1/fps
    if (times.empty()) {
        if (!std::isfinite(length)) return wrong(answer, "a program that loops forever renders --at given times");
        // At a rate, its frames: one each 1/fps, so that the animation plays as long as the document does. A count, evenly
        // spaced from its start to its end.
        // Of a part of it (`from`, `until`): at a rate the whole's own frames that are in it, numbered as they are there.
        const double from = request["from"].number().value_or(0), until = std::min(request["until"].number().value_or(length), length);
        if (!(from >= 0 && from < until)) return wrong(answer, std::format("`from` and `until` are a part of 0 … {:.6g} s, the one before the other", length));
        const int count = frames ? frames : (fps ? std::max(1, static_cast<int>(std::lround(length * fps))) : 9);
        for (int index = 0; index < count; ++index) {
            const double time = rated ? static_cast<double>(index) / fps : count == 1 ? from : from + (until - from) * index / (count - 1);
            if (rated && time < from - 1e-9) first = static_cast<std::size_t>(index) + 1;
            else if (!rated || time < until - 1e-9 || until == length) times.push_back(time);
        }
        if (times.empty()) return wrong(answer, std::format("no frame of {} a second is in {:.6g} … {:.6g} s", fps, from, until));
    } else if (request["from"] || request["until"]) return wrong(answer, "`from` and `until` are of the frames evenly spaced: `at` names its moments");
    if (times.size() > most_frames) return wrong(answer, std::format("{} frames at most", most_frames));
    const int width = static_cast<int>(document.width), height = static_cast<int>(document.height);
    // Every picture is kept for an animation, and for a strip of them that can be looked at.
    const bool stripped = times.size() <= most_in_strip, keeps = stripped || !formats.empty();
    if (!formats.empty() && static_cast<double>(times.size()) * width * height * 4 > most_kept)
        return wrong(answer, std::format("{} frames of {} × {} are more than an animated picture holds: fewer (`fps`, `at`), smaller, or a film (`meng video render {} --out film.webm`)", times.size(), width, height, file));
    // Seen through its look, a document is drawn on a device where there is one; any other by the CPU, which is as fast.
    const auto drawer = on(opened.developed() ? request["device"].text().value_or("auto") : "cpu");
    if (!drawer) return wrong(answer, drawer.error());
    std::optional<mlibs::rhi::SharedDevice> device;
    if (drawer->device) device.emplace(*drawer->device);
    struct Drawn {
        std::optional<mrender::raster::Surface> picture;
        std::uint64_t                           pixels = 0;
        Json                                    told;
        std::vector<std::uint8_t>               encoded;  // its PNG, kept where it is the strip as well
    };
    std::vector<Drawn> drawn(times.size());
    const auto told = [&](Studio& stage, std::size_t index, const mrender::raster::Surface& surface) -> std::expected<void, Problems> {
        Drawn& one = drawn[index];
        const auto save = [](const std::string& name, std::string_view bytes) -> std::expected<void, Problems> {
            if (auto saved = os::fs::write_atomic(os::fs::from_utf8(name), bytes); !saved) return std::unexpected(Problems{{"", std::format("cannot write {}: {}", name, saved.error().message())}});
            return {};
        };
        const auto at = stage.state(hanim::seconds(times[index]));
        if (!at) return std::unexpected(at.error());
        // A film's frames are many and on their way to be one: packed quickly, each alike whichever others are drawn.
        auto png = mlibs::image::encode_png(view(surface), {.fast = rated});
        if (!png) return std::unexpected(Problems{{"", "PNG encoding failed: " + png.error()}});
        const std::string name = std::format("{}-{:03}.png", out, first + index);
        if (auto saved = save(name, std::string_view(reinterpret_cast<const char*>(png->data()), png->size())); !saved) return saved;
        mlibs::hash::Fnv1a hash;
        hash.bytes(std::as_bytes(surface.pixels()));
        one.pixels = hash.value();
        one.told = {{"time", round3(times[index])}, {"file", name}, {"pixels", std::format("{:016x}", hash.value())}, {"objects", states(*at)}};
        // A strip of one frame no wider than a strip is that frame: encoded once.
        if (times.size() == 1 && width <= strip_width) one.encoded = std::move(*png);
        if (svg) {
            // The same frame as vectors: what SVG cannot say stays the reference's pixels, listed.
            const auto list = stage.display(hanim::seconds(times[index]));
            if (!list) return std::unexpected(list.error());
            const auto& background = document.background;
            const auto picture = mrender::svg::write(**list, {}, {.view = {0, 0, static_cast<float>(document.width), static_cast<float>(document.height)},
                .background = mlibs::geom::Color{background.r, background.g, background.b, background.a},
                .encode_png = [](std::span<const std::uint8_t> rgba, int across, int down) {
                    return mlibs::image::encode_png({rgba.data(), across, down, across * 4, mlibs::image::Alpha::premultiplied});
                }});
            if (!picture) return std::unexpected(Problems{{"", "SVG: " + picture.error()}});
            const std::string svg_name = std::format("{}-{:03}.svg", out, first + index);
            if (auto saved = save(svg_name, picture->text); !saved) return saved;
            one.told["svg"] = svg_name;
            one.told["islands"] = picture->report.islands.size();
        }
        if (keeps) one.picture = surface;
        return {};
    };
    Frames drawing(std::move(opened), {.times = times, .device = device ? &*device : nullptr, .then = told});
    const auto began = std::chrono::steady_clock::now();
    if (auto done = drawing.all(); !done) return failed(answer, done.error());
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    const Studio& stage = drawing.stage();
    Json list = Json::array();
    std::size_t held = 0;  // frames the same as the one before: WebP and PNG store such a run once, shown longer
    for (std::size_t index = 0; index < drawn.size(); ++index) {
        held += index > 0 && drawn[index].pixels == drawn[index - 1].pixels;
        list.push_back(std::move(drawn[index].told));
    }
    Json outputs = Json::array();
    const auto put_strip = [&](std::span<const std::uint8_t> bytes) {
        if (os::fs::write_atomic(os::fs::from_utf8(out + ".strip.png"), std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()))) outputs.push_back(out + ".strip.png");
    };
    if (stripped && !drawn.front().encoded.empty()) put_strip(drawn.front().encoded);
    else if (stripped) {
        // The frames side by side, the whole course at a glance: at most eight a row as large as they are drawn; where
        // that is wider than can be looked at, so many a row that the sheet is about square, each made smaller to fit.
        const int count = static_cast<int>(drawn.size());
        int columns = std::min(8, count), across = width, down = height;
        if (columns * width > strip_width) {
            columns = std::clamp(static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count) * height / width))), 1, count);
            across = std::min(width, strip_width / columns);
            down = std::max(1, static_cast<int>(std::lround(static_cast<double>(height) * across / width)));
        }
        const int rows = (count + columns - 1) / columns;
        const std::size_t row_bytes = static_cast<std::size_t>(columns) * across * 4;
        std::vector<std::uint8_t> strip(row_bytes * rows * down, 96);  // grey where the last row ends early
        for (std::size_t alpha = 3; alpha < strip.size(); alpha += 4) strip[alpha] = 255;
        for (int index = 0; index < count; ++index) {
            const auto whole = view(*drawn[index].picture);
            std::optional<mlibs::image::Image> smaller;
            if (across != width) {
                mlibs::image::Image copied{.width = width, .height = height, .rgba = {}};
                copied.rgba.reserve(static_cast<std::size_t>(width) * height * 4);
                for (int y = 0; y < height; ++y) copied.rgba.append_range(std::span(whole.rgba + static_cast<std::ptrdiff_t>(y) * whole.stride, static_cast<std::size_t>(width) * 4));
                smaller = mlibs::image::scaled_down(copied, across, down);
            }
            for (int y = 0; y < down; ++y)
                std::copy_n(smaller ? smaller->rgba.data() + static_cast<std::size_t>(y) * across * 4 : whole.rgba + static_cast<std::ptrdiff_t>(y) * whole.stride, static_cast<std::size_t>(across) * 4,
                            strip.data() + (static_cast<std::size_t>(index / columns) * down + y) * row_bytes + static_cast<std::size_t>(index % columns) * across * 4);
        }
        if (const auto png = mlibs::image::encode_png({strip.data(), columns * across, rows * down, static_cast<std::int32_t>(row_bytes), mlibs::image::Alpha::premultiplied}))
            put_strip(*png);
    }
    // The frames as one animation each format asked for, `fps` a second: WebP and PNG lossless (their frames decode
    // to the very pixels drawn), GIF on one palette chosen from every frame.
    std::vector<mlibs::image::View> views;
    for (const Drawn& each : drawn)
        if (each.picture) views.push_back(view(*each.picture));
    const auto delay_den = static_cast<std::uint16_t>(fps);
    Json animations = Json::array();
    for (const std::string& format : formats) {
        const std::string name = std::format("{}.{}", out, format == "apng" ? "png" : format);
        const auto saved = format == "webp"   ? mlibs::image::save_animated_webp(os::fs::from_utf8(name), views, {.delay_num = 1, .delay_den = delay_den, .loops = 0, .lossless = true})
                           : format == "apng" ? mlibs::image::save_apng(os::fs::from_utf8(name), views, {.delay_num = 1, .delay_den = delay_den, .loops = 0})
                                              : mlibs::image::save_gif(os::fs::from_utf8(name), views, {.delay_num = 1, .delay_den = delay_den, .loops = 0});
        if (!saved) return failed(answer, {{"", std::format("{}: {}", format, saved.error())}});
        outputs.push_back(name);
        animations.push_back({{"file", name}, {"format", format}, {"size", {width, height}}, {"fps", fps}, {"frames", drawn.size()},
                              {"seconds", round3(static_cast<double>(drawn.size()) / fps)}, {"held", held}});
    }
    Json report{{"kind", "hanim.render"}, {"version", 1}, {"ok", true}, {"file", file}, {"plan", plan(stage)},
                {"drawn_on", drawer->name}, {"seconds", round3(took)}, {"animations", std::move(animations)}, {"frames", std::move(list)}, {"outputs", std::move(outputs)}, {"operations", operations_of(stage)}};
    if (!drawer->why.empty()) report["no_device"] = drawer->why;
    const std::string report_name = out + ".report.xdef.json";
    if (!written(answer, report_name, report.dump(2) + "\n")) return;
    report["report"] = report_name;
    report.erase("operations");
    if (drawn.size() > frames_told) {
        report.erase("frames");
        report["note"] = std::format("each of the {} frames — its time, file, pixels and objects — is in the report", drawn.size());
    }
    answer.data(report.dump());
}

// document.export: the stage as a Lottie animation, baked at `fps` (30): every part a shape layer keyed where it
// changes, the background a solid under them; what it costs beside the document is said.
void export_lottie(Answer& answer, const std::string& file, Studio& opened, const Document& document, const Request& request, std::size_t document_bytes) {
    const std::string out = request["out"].text().value_or("");
    if (out.empty()) return wrong(answer, "document.export takes --out FILE.json");
    if (const auto to = request["to"].text().value_or("lottie"); to != "lottie") return wrong(answer, std::format("`to` is lottie, not `{}`", to));
    const double fps = request["fps"].number().value_or(30);
    if (!(fps >= 1 && fps <= 120)) return wrong(answer, "frames a second (`fps`) are 1 … 120");
    double length = opened.duration().count();
    if (const auto given = request["duration"].number()) length = *given;
    if (!std::isfinite(length) || length < 0) return wrong(answer, "a program that loops forever is exported for a length: --duration S");
    Json refused = Json::array();
    if (document.world) refused.push_back("the world (3D) behind the objects: Lottie draws in the plane; render it as frames");
    if (std::ranges::any_of(document.objects, [](const ObjectSpec& object) { return object.gradient || object.stroke_gradient; }))
        refused.push_back("a fill or a stroke between colours: written as its first colour");
    auto baked = lottie::bake(
        [&](seconds time) -> std::expected<std::vector<lottie::BakedPart>, std::string> {
            auto parts = opened.baked(time);
            if (!parts) return std::unexpected(to_text(parts.error()));
            return std::move(*parts);
        },
        {.width = static_cast<int>(document.width), .height = static_cast<int>(document.height), .frame_rate = fps, .duration = seconds{length},
         .name = os::fs::utf8(os::fs::from_utf8(file).stem().stem()), .background = document.background});
    if (!baked) return failed(answer, {{"", "baking: " + baked.error()}});
    if (!written(answer, out, mlibs::lottie::write(baked->animation))) return;
    answer.data(Json{{"ok", true}, {"file", file}, {"out", out}, {"frames", static_cast<std::size_t>(baked->animation.out_point)}, {"fps", fps},
                     {"layers", baked->animation.layers.size()}, {"keyframes", baked->keyframes}, {"bytes", baked->bytes}, {"document_bytes", document_bytes},
                     {"growth", document_bytes ? round3(static_cast<double>(baked->bytes) / static_cast<double>(document_bytes)) : 0.0}, {"refused", std::move(refused)}}
                    .dump());
}

}  // namespace

meng::agent::control::Guide Documents::guide() const noexcept {
    return ::hanim::studio::guide;  // the catalog's: its doc and its tasks
}

namespace {

// The words a document uses: what its program does, and its shapes.
void words_of(const mlibs::json::Node& node, std::set<std::string>& out) {
    if (node.is_array())
        for (const auto& item : node.items()) words_of(item, out);
    if (!node.is_object()) return;
    if (const auto step = node["do"].text()) out.insert(std::string(*step));
    for (const std::string_view thing : {"shape", "mesh"})
        if (const auto made = node[thing]; made.is_object())
            for (const auto& [kind, value] : made.members()) out.insert(std::string(kind));
    for (const auto& [name, value] : node.members()) words_of(value, out);
}
// The files a document names, which stand beside it.
void files_of(const mlibs::json::Node& node, std::set<std::string>& out) {
    if (node.is_array())
        for (const auto& item : node.items()) files_of(item, out);
    if (!node.is_object()) return;
    if (const auto file = node["gltf"].text()) out.insert(std::string(*file));
    for (const auto& [name, value] : node.members()) files_of(value, out);
}
std::string quoted(const std::set<std::string>& words) {
    std::string said;
    for (const std::string& word : words) said += std::format("{}{}", said.empty() ? "" : ",", mlibs::quote::json(word));
    return std::format("[{}]", said);
}
void example(const Request& request, Answer& answer) {
    constexpr std::string_view ending = ".animation.xdef.json";
    const std::string named = request["name"].text().value_or(""), uses = request["uses"].text().value_or("");
    std::string listed;
    std::vector<std::string_view> names;
    for (const auto& [file, text] : example_files) {
        const std::string_view name = file.substr(0, file.size() - ending.size());
        names.push_back(name);
        const auto read = mlibs::json::Document::parse(text, std::string(file));
        std::set<std::string> needs;
        if (read) files_of(read->root(), needs);
        const std::string beside = needs.empty() ? std::string() : std::format(R"(,"needs":{})", quoted(needs));  // files of your own, or of hanim's examples/
        if (name == named) return answer.data(std::format(R"({{"name":{},"file":{}{},"text":{}}})", mlibs::quote::json(name), mlibs::quote::json(file), beside, mlibs::quote::json(text)));
        std::set<std::string> words;
        if (read) words_of(read->root(), words);
        if (!uses.empty() && std::ranges::none_of(words, [&](const std::string& word) { return word.contains(uses); })) continue;
        listed += std::format("{}{{\"name\":{},\"uses\":{}{}}}", listed.empty() ? "" : ",", mlibs::quote::json(name), quoted(words), beside);
    }
    if (!named.empty()) {
        const auto near = mlibs::names::nearest(named, names);
        return answer.fail(openas::error_code::not_found, std::format("no example `{}`{}", named, near.empty() ? std::string() : ": " + std::string(near)), openas::exit_code::failed,
                           std::format("[{}]", meng::agent::way_out("those there are", R"({"op":"document.example"})")));
    }
    answer.data(std::format(R"({{"examples":[{}]}})", listed));
}

// document.format: the format's parts, a line each; or one whole.
void format(const Request& request, Answer& answer) {
    const std::string named = request["part"].text().value_or("");
    std::string listed;
    std::vector<std::string_view> names;
    for (const FormatPart& part : format_parts()) {
        if (part.name == named) {
            Json told{{"part", part.name}, {"summary", part.line}, {"told", part.told}};
            if (!part.example.empty()) told["example"] = std::format("{{\"version\": 1, {}}}", part.example);
            return answer.data(told.dump());
        }
        names.push_back(part.name);
        listed += std::format("{}{{\"part\":{},\"summary\":{}}}", listed.empty() ? "" : ",", meng::agent::json_text(part.name), meng::agent::json_text(part.line));
    }
    if (named.empty()) return answer.data(std::format(R"({{"parts":[{}]}})", listed));
    const auto near = mlibs::names::nearest(named, names);
    answer.fail(openas::error_code::not_found, std::format("no part `{}`{}", named, near.empty() ? std::string() : ": " + std::string(near)), openas::exit_code::failed,
                std::format("[{}]", meng::agent::way_out("those there are", R"({"op":"document.format"})")));
}

}  // namespace

void Documents::operate(std::string_view operation, const Request& request, Answer& answer) {
    if (operation == "document.example") return example(request, answer);
    if (operation == "document.format") return format(request, answer);
    if (operation == "document.set" || operation == "document.insert" || operation == "document.remove" || operation == "document.move" || operation == "document.edit")
        return change(operation, request, answer);
    if (operation == "document.character") return character(request, answer);
    if (operation == "character.pack") return pack(answer, directory(), request);
    if (operation == "document.key") return key(request, answer);
    const auto where = file_of(request["file"].text().value_or(""));
    if (!where) return wrong(answer, where.error());
    const std::string file = request["file"].text().value_or("");
    const auto times = numbers(request["at"]);
    if (!times) return wrong(answer, "`at` is a time in seconds, 0 or more, or an array of them");
    // The animations asked for: `to` (one format or a list; "frames" alone writes none), and `webp: N` as before (an
    // animated WebP at N frames a second).
    std::vector<std::string> formats;
    for (const auto& one : request["to"].is_array() ? request["to"].items() : std::vector<mlibs::json::Node>{}) formats.emplace_back(one.text().value_or(""));
    if (const auto single = request["to"].text()) formats.emplace_back(*single);
    if (request["webp"] && !std::ranges::contains(formats, "webp")) formats.emplace_back("webp");
    std::erase(formats, "frames");
    for (const std::string& format : formats)
        if (format != "webp" && format != "apng" && format != "gif") return wrong(answer, std::format("`to` is frames, webp, apng or gif, not `{}`", format));
    const auto frames = request["frames"].integer().value_or(0);
    const auto fps = request["fps"].integer().value_or(request["webp"].integer().value_or(formats.empty() ? 0 : 30));
    if (request["frames"] && (frames < 1 || frames > static_cast<std::int64_t>(most_frames))) return wrong(answer, std::format("`frames` takes 1 … {}", most_frames));
    if ((request["fps"] || request["webp"]) && (fps < 1 || fps > 120)) return wrong(answer, "frames a second (`fps`, `webp`) are 1 … 120");
    const auto written = Studio::written(os::fs::utf8(*where));
    if (!written) return failed(answer, {{"", std::format("cannot read {}: {}", file, written.error())}});
    auto document = read(written->text, extensions());
    if (!document) return failed(answer, document.error());
    document->directory = written->directory;
    auto opened = Studio::open(*document);
    if (!opened) return failed(answer, opened.error());

    if (operation == "document.check") return answer.data(Json{{"ok", true}, {"file", file}, {"plan", plan(*opened)}, {"operations", operations_of(*opened)}}.dump());
    if (operation == "document.at") {
        // What governs a moment someone points at: the steps, innermost first, each with its JSON pointer, its
        // timing and its own JSON — the numbers to change.
        if (times->size() != 1) return wrong(answer, "document.at takes one moment: --at T");
        const double moment = times->front();
        const Json whole = Json::parse(written->text, nullptr, false);
        Json steps = Json::array();
        for (const auto& governing : opened->at(hanim::seconds(moment), request["object"].text().value_or(""))) {
            Json one{{"where", governing.where}, {"start", round3(governing.start)}, {"end", round3(governing.end)}, {"progress", round3(governing.progress)}, {"objects", governing.objects}};
            // Studio's pointers are well-formed (from its own reading): look the step up without throwing.
            const Json::json_pointer pointer(governing.where);
            if (!whole.is_discarded() && whole.contains(pointer)) one["step"] = whole[pointer];
            steps.push_back(std::move(one));
        }
        return answer.data(Json{{"ok", true}, {"file", file}, {"at", moment}, {"object", request["object"].text().value_or("")}, {"steps", std::move(steps)}}.dump());
    }
    if (operation == "document.sample") {
        if (times->empty()) return wrong(answer, "document.sample takes --at T (one each)");
        Json samples = Json::array();
        for (const double time : *times) {
            const auto at = opened->state(hanim::seconds(time));
            if (!at) return failed(answer, at.error());
            samples.push_back({{"time", time}, {"objects", states(*at)}});
        }
        return answer.data(Json{{"ok", true}, {"plan", plan(*opened)}, {"samples", std::move(samples)}, {"operations", operations_of(*opened)}}.dump());
    }
    if (operation == "document.vary") return vary(answer, file, written->text, *document, request, *times, static_cast<int>(frames));
    if (operation == "document.render") return render(answer, file, std::move(*opened), *document, request, *times, static_cast<int>(frames), static_cast<int>(fps), formats, [this](std::string_view asked) { return drawer(asked); });
    if (operation == "document.export") return export_lottie(answer, file, *opened, *document, request, written->text.size());
}

}  // namespace hanim::studio
