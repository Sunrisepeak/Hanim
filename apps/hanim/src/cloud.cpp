module hanim.studio;

import std;
import mlibs.math;
import mlibs.geom;
import hanim.math;
import mrender.particle;
import mrender.raster;
import :cloud;
import :lettering;

namespace hanim::studio {

namespace {

using mlibs::math::normalized;
using mlibs::math::Vec3;
using mlibs::math::Vec4;
using mlibs::math::color::linear_of_display;
namespace det = mlibs::math::det;

constexpr double turn = 6.283185307179586;
// Numbers spread evenly whatever their count (the plastic number's sequence): a point's place on a form, the same point
// near the same place of every form.
constexpr double spread_a = 0.7548776662466927, spread_b = 0.5698402909980532;
double part(double value) noexcept { return value - std::floor(value); }
double unit(std::uint64_t key) noexcept { return static_cast<double>(mlibs::math::mix64(key) >> 11) * 0x1.0p-53; }

struct Placed {
    double a, b, u, v;  // evenly spread; from the seed
};
Placed of(std::uint32_t index, std::uint64_t seed) noexcept {
    const double number = static_cast<double>(index) + 0.5;
    return {part(number * spread_a), part(number * spread_b), unit(seed * 2654435761u + index * 2ull), unit(seed * 2654435761u + index * 2ull + 1)};
}
Vec3 at(double x, double y, double z) noexcept { return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)}; }
// A point is a function of its number, so a cloud's points are worked out by runs of them, a run a thread's: the same
// whatever the threads are.
constexpr std::size_t points_run = 4096;
template <class Work>
void each_point(std::size_t count, const Work& work) {
    mrender::mesh::in_parallel((count + points_run - 1) / points_run, 0, [&](std::size_t run) {
        for (std::size_t point = run * points_run; point < std::min(count, (run + 1) * points_run); ++point) work(static_cast<std::uint32_t>(point));
    });
}
// The points of a surface as it is at `time`: each over its place of the ground, and which way the surface faces there.
void over(const FormSpec& spec, const math::Field& height, std::uint64_t seed, double time, std::span<Vec3> places, std::span<Vec3> faces) {
    constexpr std::size_t run = 1024;
    mrender::mesh::in_parallel((places.size() + run - 1) / run, 0, [&](std::size_t which) {
        std::array<double, run> x, z, high, along_x, along_z;
        const std::size_t from = which * run, count = std::min(run, places.size() - from);
        for (std::size_t index = 0; index < count; ++index) {
            const Placed one = of(static_cast<std::uint32_t>(from + index), seed);
            x[index] = spec.x.from + (spec.x.to - spec.x.from) * one.a, z[index] = spec.z.from + (spec.z.to - spec.z.from) * one.b;
        }
        height.at(std::span(x).first(count), std::span(z).first(count), time, high, along_x, along_z);
        for (std::size_t index = 0; index < count; ++index) {
            places[from + index] = at(x[index], high[index], z[index]);
            faces[from + index] = normalized(at(-along_x[index], 1, -along_z[index]));
        }
    });
}
std::pair<float, float> heights(std::span<const Vec3> places) noexcept {
    float low = std::numeric_limits<float>::infinity(), high = -low;
    for (const Vec3& each : places) low = std::min(low, each.y), high = std::max(high, each.y);
    return {low, high};
}
float smooth(float from, float to, float value) noexcept {
    const float part = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return part * part * (3 - 2 * part);
}

// Places along words: the pixels their outlines cover, drawn once at 256 pixels a line, one unit of height a line.
std::expected<std::vector<Vec3>, std::string> along(const FormSpec& spec, std::uint32_t count, std::uint64_t seed) {
    constexpr double size = 256;
    const auto set = lettering({.text = spec.data, .size = size, .weight = 700});
    if (!set) return std::unexpected(set.error());
    const auto path = mlibs::geom::parse_path_data(set->front().path);
    if (!path) return std::unexpected(path.error().message);
    float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
    for (const auto& point : path->points) left = std::min(left, point.x), right = std::max(right, point.x), top = std::min(top, point.y), bottom = std::max(bottom, point.y);
    const int width = static_cast<int>(right - left) + 3, height = static_cast<int>(bottom - top) + 3;
    mrender::DisplayList list;
    mrender::Path shape;
    std::size_t next = 0;
    const auto point = [&] {
        const auto here = path->points[next++];
        return mlibs::geom::Point{here.x - left + 1, here.y - top + 1};
    };
    for (const mlibs::geom::PathVerb verb : path->verbs) switch (verb) {
        case mlibs::geom::PathVerb::move: shape.move_to(point()); break;
        case mlibs::geom::PathVerb::line: shape.line_to(point()); break;
        case mlibs::geom::PathVerb::quad: {
            const auto control = point();
            shape.quad_to(control, point());
            break;
        }
        case mlibs::geom::PathVerb::cubic: {
            const auto first = point(), second = point();
            shape.cubic_to(first, second, point());
            break;
        }
        case mlibs::geom::PathVerb::close: shape.close(); break;
        }
    list.fill_path(shape, mrender::FillRule::nonzero, mrender::Paint::solid({1, 1, 1, 1}));
    mrender::raster::Surface surface(width, height);
    mrender::CpuRenderer renderer;
    (void)renderer.render(list, surface, {}, {.background = mlibs::geom::Color{0, 0, 0, 0}});
    std::vector<std::pair<int, int>> covered;
    for (int x = 0; x < width; ++x)
        for (int y = 0; y < height; ++y)
            if (surface.row(y)[x].a > 127) covered.emplace_back(x, y);
    if (covered.empty()) return std::unexpected(std::string("the words cover nothing"));
    const double scale = spec.size.y / static_cast<double>(height);
    std::vector<Vec3> out(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        const Placed one = of(index, seed);
        const auto [x, y] = covered[std::min(covered.size() - 1, static_cast<std::size_t>(one.a * static_cast<double>(covered.size())))];
        out[index] = at((x + one.u - width / 2.0) * scale, (height / 2.0 - y - one.v) * scale, (one.b - 0.5) * 0.06 * spec.size.y);
    }
    return out;
}

}  // namespace

std::expected<Cloud::Form, std::string> Cloud::form_of(const FormSpec& spec, std::uint32_t count, std::uint64_t seed) {
    Form out{.spec = spec, .height = {}, .still = {}};
    using Kind = FormSpec::Kind;
    switch (spec.kind) {
    case Kind::character: return out;
    case Kind::text: {
        auto placed = along(spec, count, seed);
        if (!placed) return std::unexpected(placed.error());
        out.still = std::move(*placed);
        return out;
    }
    case Kind::surface: {
        auto height = math::Field::of(spec.data);
        if (!height) return std::unexpected(height.error().where);
        out.height = std::move(*height);
        if (out.height->moves()) return out;
        out.still.resize(count), out.out.resize(count);
        over(spec, *out.height, seed, 0, out.still, out.out);
        return out;
    }
    case Kind::torus: {
        // Its near side stands before its far one: a surface to say which is seen.
        constexpr std::uint32_t round = 72, about = 24;
        for (std::uint32_t along = 0; along < round; ++along)
            for (std::uint32_t across = 0; across < about; ++across) {
                const double to = turn * along / round, over = turn * across / about, out_to = spec.radius + spec.tube * det::cos(over);
                out.shell.corners.push_back(at(out_to * det::cos(to), spec.tube * det::sin(over), out_to * det::sin(to)));
                const std::uint32_t next = (along + 1) % round, up = (across + 1) % about, here = along * about + across;
                for (const std::uint32_t corner : {here, next * about + across, next * about + up, here, next * about + up, along * about + up}) out.shell.indices.push_back(corner);
            }
        break;
    }
    default: break;
    }
    out.still.resize(count), out.out.resize(count);
    const double sides = spec.size.x * spec.size.y + spec.size.y * spec.size.z + spec.size.x * spec.size.z;
    for (std::uint32_t index = 0; index < count; ++index) {
        const Placed one = of(index, seed);
        Vec3& place = out.still[index];
        Vec3& faces = out.out[index];
        switch (spec.kind) {
        case Kind::sphere:
        case Kind::ball: {
            const double y = 1 - 2 * one.a, across = std::sqrt(std::max(0.0, 1 - y * y));
            // In a ball, evenly through it: the cube root by its logarithm.
            const double radius = spec.kind == Kind::sphere ? spec.radius : spec.radius * det::exp(det::log(std::max(one.u, 1e-9)) / 3);
            place = at(radius * across * det::cos(turn * one.b), radius * y, radius * across * det::sin(turn * one.b));
            if (spec.kind == Kind::sphere) faces = at(across * det::cos(turn * one.b), y, across * det::sin(turn * one.b));
            break;
        }
        case Kind::torus: {
            const double round = turn * one.a, about = turn * one.b, out_to = spec.radius + spec.tube * det::cos(about);
            place = at(out_to * det::cos(round), spec.tube * det::sin(about), out_to * det::sin(round));
            faces = at(det::cos(about) * det::cos(round), det::sin(about), det::cos(about) * det::sin(round));
            break;
        }
        case Kind::ring: {
            const double radius = spec.radius + spec.tube * (one.b - 0.5);
            place = at(radius * det::cos(turn * one.a), 0, radius * det::sin(turn * one.a));
            break;
        }
        case Kind::box: {
            // A side by its area, one of the two that face each other, a place on it.
            const double which = one.u * sides, near = one.v < 0.5 ? -0.5 : 0.5, x = one.a - 0.5, y = one.b - 0.5;
            if (which < spec.size.x * spec.size.y) place = at(x * spec.size.x, y * spec.size.y, near * spec.size.z), faces = at(0, 0, 2 * near);
            else if (which < spec.size.x * spec.size.y + spec.size.y * spec.size.z) place = at(near * spec.size.x, x * spec.size.y, y * spec.size.z), faces = at(2 * near, 0, 0);
            else place = at(x * spec.size.x, near * spec.size.y, y * spec.size.z), faces = at(0, 2 * near, 0);
            break;
        }
        default: break;
        }
    }
    return out;
}

std::expected<Cloud, std::string> Cloud::make(const CloudSpec& spec) {
    Cloud out;
    out.spec_ = spec;
    if (spec.form.kind == FormSpec::Kind::character) out.bodies_.insert(spec.form.data);
    auto first = form_of(spec.form, spec.count, spec.seed);
    if (!first) return std::unexpected(first.error());
    out.first_ = std::move(*first);
    return out;
}

std::expected<void, std::string> Cloud::send(Flow flow) {
    if (flow.burst) {
        if (!flow.burst->node.empty()) places_.insert(flow.burst->node);
        flows_.emplace_back(std::move(flow), Form{});
        return {};
    }
    if (flow.form.kind == FormSpec::Kind::character) bodies_.insert(flow.form.data);
    auto form = form_of(flow.form, spec_.count, spec_.seed);
    if (!form) return std::unexpected(form.error());
    flows_.emplace_back(std::move(flow), std::move(*form));
    return {};
}

Cover::Cover(const Body& body, const mlibs::math::Mat4& seen) : seen_(seen), near_(static_cast<std::size_t>(side_ * side_), std::numeric_limits<float>::infinity()) {
    // The corners as the eye has them: across and up by how far off they are, and how far off that is.
    std::vector<Vec3> flat;
    flat.reserve(body.corners.size());
    Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
    for (const Vec3& corner : body.corners) {
        const Vec3 in = mlibs::math::point(seen, corner);
        const float off = std::max(-in.z, 1e-3f);
        const Vec3 one{in.x / off, in.y / off, off};
        low = {std::min(low.x, one.x), std::min(low.y, one.y), std::min(low.z, one.z)}, high = {std::max(high.x, one.x), std::max(high.y, one.y), std::max(high.z, one.z)};
        flat.push_back(one);
    }
    const float wide = std::max({high.x - low.x, high.y - low.y, 1e-6f});
    left_ = low.x, top_ = low.y, scale_ = static_cast<float>(side_ - 1) / wide;
    slack_ = 0.012f * wide * low.z;  // a hundredth of its size: a point is on its own triangle
    for (std::size_t corner = 0; corner + 2 < body.indices.size(); corner += 3) {
        const auto of = [&](std::size_t which) {
            const Vec3 one = flat[body.indices[corner + which]];
            return Vec3{(one.x - left_) * scale_, (one.y - top_) * scale_, one.z};
        };
        const Vec3 a = of(0), b = of(1), c = of(2);
        const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (std::abs(area) < 1e-9f) continue;
        const int first_x = std::max(0, static_cast<int>(std::floor(std::min({a.x, b.x, c.x})))), last_x = std::min(side_ - 1, static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
        const int first_y = std::max(0, static_cast<int>(std::floor(std::min({a.y, b.y, c.y})))), last_y = std::min(side_ - 1, static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));
        for (int y = first_y; y <= last_y; ++y)
            for (int x = first_x; x <= last_x; ++x) {
                const float px = static_cast<float>(x), py = static_cast<float>(y);
                const float u = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) / area, v = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) / area, w = 1 - u - v;
                if (u < 0 || v < 0 || w < 0) continue;
                float& near = near_[static_cast<std::size_t>(y * side_ + x)];
                near = std::min(near, u * a.z + v * b.z + w * c.z);
            }
    }
    // How much of what is about each pixel is the figure's, by sums over the rows and columns before it: half at a straight
    // edge, all well inside.
    constexpr int      about = 5;
    std::vector<int>   sums(static_cast<std::size_t>((side_ + 1) * (side_ + 1)));
    const auto         sum = [&](int x, int y) -> int& { return sums[static_cast<std::size_t>(y * (side_ + 1) + x)]; };
    for (int y = 0; y < side_; ++y)
        for (int x = 0; x < side_; ++x) sum(x + 1, y + 1) = sum(x, y + 1) + sum(x + 1, y) - sum(x, y) + std::isfinite(near_[static_cast<std::size_t>(y * side_ + x)]);
    edge_.resize(near_.size());
    for (int y = 0; y < side_; ++y)
        for (int x = 0; x < side_; ++x) {
            const int left = std::max(0, x - about), right = std::min(side_, x + about + 1), top = std::max(0, y - about), bottom = std::min(side_, y + about + 1);
            const int filled = sum(right, bottom) - sum(left, bottom) - sum(right, top) + sum(left, top);
            edge_[static_cast<std::size_t>(y * side_ + x)] = std::clamp(2 * (1 - static_cast<float>(filled) / static_cast<float>((2 * about + 1) * (2 * about + 1))), 0.0f, 1.0f);
        }
}

std::optional<std::size_t> Cover::pixel(Vec3 at, float& off) const noexcept {
    const Vec3 in = mlibs::math::point(seen_, at);
    off = std::max(-in.z, 1e-3f);
    const int x = static_cast<int>((in.x / off - left_) * scale_ + 0.5f), y = static_cast<int>((in.y / off - top_) * scale_ + 0.5f);
    if (x < 0 || y < 0 || x >= side_ || y >= side_) return std::nullopt;
    return static_cast<std::size_t>(y * side_ + x);
}
bool Cover::hides(Vec3 at) const noexcept {
    float      off = 0;
    const auto here = pixel(at, off);
    return here && off > near_[*here] + slack_;
}
float Cover::edge(Vec3 at) const noexcept {
    float      off = 0;
    const auto here = pixel(at, off);
    return here ? edge_[*here] : 1.0f;
}

void Cloud::place(const Form& form, double time, const mlibs::math::Mat4& world, const Around& around, Set& out) const {
    using Kind = FormSpec::Kind;
    out.at.resize(spec_.count);
    out.out.assign(spec_.count, Vec3{});
    out.closed = form.spec.kind == Kind::sphere || form.spec.kind == Kind::torus || form.spec.kind == Kind::box || form.spec.kind == Kind::character;
    out.body = nullptr;
    out.shell = form.shell;
    for (Vec3& corner : out.shell.corners) corner = mlibs::math::point(world, corner);
    if (form.spec.kind == Kind::character) {
        // On its triangles, each point by the area it has among them: where its pose has them now, in the world already.
        const Body* held = around.body(form.spec.data);
        if (!held || held->indices.empty()) return void(std::ranges::fill(out.at, Vec3{0, 0, 0}));
        out.body = held;
        std::vector<double> until;
        until.reserve(held->indices.size() / 3);
        double area = 0;
        for (std::size_t corner = 0; corner + 2 < held->indices.size(); corner += 3) {
            const Vec3 a = held->corners[held->indices[corner]], b = held->corners[held->indices[corner + 1]], c = held->corners[held->indices[corner + 2]];
            until.push_back(area += mlibs::math::length(mlibs::math::cross(b - a, c - a)));
        }
        each_point(spec_.count, [&](std::uint32_t index) {
            const Placed one = of(index, spec_.seed);
            const auto triangle = std::min(until.size() - 1, static_cast<std::size_t>(std::ranges::upper_bound(until, one.a * area) - until.begin())) * 3;
            const double root = std::sqrt(one.u);
            const auto first = static_cast<float>(1 - root), second = static_cast<float>(root * (1 - one.v)), third = static_cast<float>(root * one.v);
            const Vec3 a = held->corners[held->indices[triangle]], b = held->corners[held->indices[triangle + 1]], c = held->corners[held->indices[triangle + 2]];
            out.out[index] = normalized(mlibs::math::cross(b - a, c - a));
            // It lies on the skin, not in it: a body that is drawn as well does not hide the half of each.
            out.at[index] = a * first + b * second + c * third + out.out[index] * static_cast<float>(spec_.size * 0.6);
        });
        return;
    }
    const auto faced = [&](Vec3 way) { return normalized(mlibs::math::point(world, way) - mlibs::math::point(world, Vec3{0, 0, 0})); };
    const bool still = !form.still.empty();
    if (still) {
        std::ranges::copy(form.still, out.at.begin());
        if (!form.out.empty()) std::ranges::copy(form.out, out.out.begin());
    } else {
        over(form.spec, *form.height, spec_.seed, time, out.at, out.out);
    }
    each_point(spec_.count, [&](std::uint32_t index) {
        Vec3& faces = out.out[index];
        out.at[index] = mlibs::math::point(world, out.at[index]);
        if (faces.x != 0 || faces.y != 0 || faces.z != 0) faces = faced(faces);
    });
}

void Cloud::shade(const Set& set, const Eye& eye, std::vector<float>& out) const {
    out.assign(spec_.count, 1.0f);
    const auto rim = static_cast<float>(spec_.rim);
    std::optional<Cover> cover;
    if (set.body) cover.emplace(*set.body, eye.seen);
    else if (set.closed && !set.shell.indices.empty()) cover.emplace(set.shell, eye.seen);
    each_point(spec_.count, [&](std::uint32_t point) {
        const Vec3 faces = set.out[point];
        if (faces.x == 0 && faces.y == 0 && faces.z == 0) return;
        // Its edge is bright, where the eye looks along it through more of it; a closed form's far side is behind it.
        const float facing = mlibs::math::dot(faces, normalized(eye.at - set.at[point])), away = 1 - std::abs(facing);
        if (set.body) {
            // Where a limb turns from the eye its points stand closer together in the picture: each gives less, so that the
            // seams between its parts are no brighter than its face.
            const float spread = 1.55f * std::max(std::abs(facing), 0.12f);
            // A figure's outline, whatever parts it is made of; between them, a little of how each is turned.
            const float edge = cover->edge(set.at[point]);
            out[point] = cover->hides(set.at[point]) ? 0 : spread * (1 - rim + rim * (0.45f + 0.35f * away + 2.2f * edge * edge));
            return;
        }
        out[point] = 1 - rim + rim * (0.3f + 2.7f * away * away * away);
        if (set.closed) out[point] *= cover && cover->hides(set.at[point]) ? 0.06f : 0.06f + 0.94f * smooth(-0.15f, 0.2f, facing);
    });
}

void Cloud::points(double time, const mlibs::math::Mat4& world, Vec3 tint, const Around& around, const Eye& eye, std::vector<mrender::particle::Particle>& into, Room& room) const {
    Set&                held = room.now;
    Set&                coming = room.next;
    std::vector<float>& shaded = room.shade;
    std::vector<float>& shaded_coming = room.shade_next;
    // Only what is on its way is worked out: the last form reached, and those begun after it (a burst reaches none).
    std::size_t from = 0;
    const Form* reached = &first_;
    for (std::size_t index = 0; index < flows_.size(); ++index)
        if (!flows_[index].first.burst && time >= flows_[index].first.start + flows_[index].first.duration) reached = &flows_[index].second, from = index + 1;
    place(*reached, time, world, around, held);
    shade(held, eye, shaded);
    std::vector<float>& lit = room.lit;
    std::vector<float>& hot = room.hot;
    std::vector<float>& young = room.young;
    lit.assign(spec_.count, 1.0f), hot.assign(spec_.count, 0.0f), young.assign(spec_.count, 0.0f);
    Vec3 heat;
    const Vec3 middle = mlibs::math::point(world, Vec3{0, 0, 0});
    for (std::size_t index = from; index < flows_.size() && time >= flows_[index].first.start; ++index) {
        const Flow& flow = flows_[index].first;
        if (flow.burst) {
            // Out from where it is struck: what is nearest goes first, each its own way, falling, glowing and going out.
            const Flow::Burst& burst = *flow.burst;
            const Vec3 source = burst.node.empty() ? burst.from : around.place(burst.node).value_or(burst.from);
            if (burst.color)
                heat = at(linear_of_display(burst.color->r), linear_of_display(burst.color->g),
                          linear_of_display(burst.color->b));
            float farthest = 1e-6f;
            for (const Vec3& each : held.at) farthest = std::max(farthest, mlibs::math::length(each - source));
            each_point(spec_.count, [&](std::uint32_t point) {
                const Placed one = of(point, spec_.seed);
                const Vec3 off = held.at[point] - source;
                const double late = 0.22 * flow.duration * (0.8 * mlibs::math::length(off) / farthest + 0.2 * one.v), gone = time - flow.start - late;
                if (gone <= 0) return;
                const double way = std::clamp(gone / std::max(flow.duration - late, 1e-6), 0.0, 1.0);
                const double round = turn * one.b, high = 2 * one.a - 1, across = std::sqrt(std::max(0.0, 1 - high * high));
                // One in three a spark: farther, brighter, burning to its end. The rest is dust: it keeps more of its own colour,
                // is soon stopped and soon gone.
                const bool spark = one.u + one.v < 0.82;
                // Away from the blow, and every way: a body bursts, it is not blown to one side.
                const Vec3 out = normalized(normalized(off) * 0.75f + at(across * det::cos(round), high, across * det::sin(round)));
                // Slowed by the air: as far as its speed carries it in 0.55 of a second, and no farther.
                const double carried = 0.55 * (1 - det::exp(-gone / 0.55)), speed = std::max(0.0, burst.speed + burst.spread * (2 * one.u - 1)) * (spark ? 0.8 + 0.9 * one.b : 0.55);
                held.at[point] = held.at[point] + out * static_cast<float>(speed * carried) + at(0, -0.5 * burst.gravity * gone * gone, 0);
                held.out[point] = Vec3{};
                const auto left = static_cast<float>((1 - way) * (1 - way));
                shaded[point] += (1 - shaded[point]) * std::min(1.0f, static_cast<float>(gone * 12));
                lit[point] *= spark ? 3.4f * left : left * left * left;
                hot[point] = burst.color ? std::min(spark ? 1.0f : 0.45f, static_cast<float>(gone * 10)) : 0.0f;
                young[point] = spark ? left * left : left * left * left;
            });
            held.closed = false, held.body = nullptr;
            continue;
        }
        place(flows_[index].second, time, world, around, coming);
        shade(coming, eye, shaded_coming);
        const auto [low, high] = heights(held.at);
        const auto [floor, top] = heights(coming.at);
        const double through = flow.duration > 0 ? std::clamp((time - flow.start) / flow.duration, 0.0, 1.0) : 1.0;
        each_point(spec_.count, [&](std::uint32_t point) {
            // The top sets out first, and what lands lowest before what lands on it, a little by chance: one form comes apart
            // from above while the next is built from the ground.
            const Placed one = of(point, spec_.seed);
            const double leaves = high > low ? (high - held.at[point].y) / (high - low) : 0, lands = top > floor ? (coming.at[point].y - floor) / (top - floor) : 0;
            const double late = flow.sweep * (0.35 * leaves + 0.4 * lands + 0.25 * one.v);
            const double way = std::clamp((through - late) / std::max(1 - flow.sweep, 1e-6), 0.0, 1.0);
            const auto eased = static_cast<float>(flow.ease(way));
            Vec3 now = held.at[point] + (coming.at[point] - held.at[point]) * eased;
            const double swing = det::sin(way * turn / 2);
            if (flow.swirl != 0 && way > 0 && way < 1) {
                const double angle = flow.swirl * swing * swing * (0.4 + 1.2 * one.u), wide = 1 + 0.35 * std::abs(flow.swirl) * swing * one.v;
                const double x = (now.x - middle.x) * wide, z = (now.z - middle.z) * wide, cosine = det::cos(angle), sine = det::sin(angle);
                now = at(middle.x + x * cosine - z * sine, now.y + flow.swirl * 0.15 * swing * (one.b - 0.5), middle.z + x * sine + z * cosine);
            }
            held.at[point] = now;
            held.out[point] = way >= 1 ? coming.out[point] : held.out[point] * static_cast<float>(1 - way);
            const float part = std::clamp(eased, 0.0f, 1.0f);
            shaded[point] += (shaded_coming[point] - shaded[point]) * part;
            lit[point] += (1 - lit[point]) * part + static_cast<float>(1.5 * swing);  // whole again, and brighter on its way
            hot[point] *= 1 - part;
        });
        held.closed = coming.closed;
    }
    // How far along its colours' direction each is, from the first to the last.
    const auto way = at(spec_.along.x, spec_.along.y, spec_.along.z);
    const auto reach = [&](const Vec3& each) { return each.x * way.x + each.y * way.y + each.z * way.z; };
    float low = std::numeric_limits<float>::infinity(), high = -low;
    for (std::uint32_t point = 0; point < spec_.count; ++point)
        if (hot[point] <= 0) low = std::min(low, reach(held.at[point])), high = std::max(high, reach(held.at[point]));
    into.resize(spec_.count);
    constexpr std::size_t steps = 128;
    std::array<Vec3, steps + 1> colours;  // from each to the next through OKLab
    for (std::size_t step = 0; step < colours.size(); ++step) {
        const double through = static_cast<double>(step) / steps * static_cast<double>(spec_.colors.size() - 1);
        const auto from_color = std::min(static_cast<std::size_t>(through), spec_.colors.size() - 2);
        const Rgba mixed = hanim::lerp(spec_.colors[from_color], spec_.colors[from_color + 1], through - static_cast<double>(from_color));
        colours[step] =
            at(linear_of_display(mixed.r), linear_of_display(mixed.g), linear_of_display(mixed.b));
    }
    const auto light = static_cast<float>(spec_.light), size = static_cast<float>(spec_.size), vary = static_cast<float>(spec_.vary), taken = light * static_cast<float>(spec_.lamps);
    each_point(spec_.count, [&](std::uint32_t point) {
        const Placed one = of(point, spec_.seed);
        const Vec3 here = held.at[point];
        const float along = high > low ? std::clamp((reach(here) - low) / (high - low), 0.0f, 1.0f) : 0.5f;
        Vec3 colour = colours[static_cast<std::size_t>(along * steps)];
        // Struck, it glows nearly white, then the burst's colour, and darkens as it cools.
        const Vec3 struck = heat + (Vec3{1, 0.92f, 0.8f} - heat) * (0.7f * young[point]);
        colour = colour + (struck - colour) * hot[point];
        // A few large and bright among many small and faint, as much light in all.
        const auto  chance = static_cast<float>(one.u * one.u);
        const float bright = light * lit[point] * shaded[point] * (1 + vary * (3 * chance - 1));
        Vec3        shown{colour.x * tint.x * bright, colour.y * tint.y * bright, colour.z * tint.z * bright};
        if (taken > 0) for (const Lamp& lamp : eye.lamps) {
            const Vec3  off = lamp.at - here;
            const float away = mlibs::math::length(off), left = 1 - away * away / (lamp.reach * lamp.reach);
            if (left <= 0) continue;
            // A surface takes what it faces, and a little of what it does not (its points are light, not paint).
            const Vec3  faces = held.out[point];
            const float toward = faces.x == 0 && faces.y == 0 && faces.z == 0 ? 1.0f : 0.25f + 0.75f * std::max(0.0f, mlibs::math::dot(faces, off) / std::max(away, 1e-6f));
            shown = shown + lamp.colour * (taken * std::min(lit[point], 1.0f) * std::max(shaded[point], 0.3f) * (shaded[point] > 0 ? 1.0f : 0.0f) * left * left * toward);
        }
        float wide = size * (1 + vary * (1.2f * static_cast<float>(one.v) - 0.6f));
        const float off = mlibs::math::length(here - eye.at);
        if (eye.fade > 0 && off > eye.clear) shown = shown * static_cast<float>(det::exp(-(off - eye.clear) / eye.fade));
        if (eye.aperture > 0 && eye.sharp > 0) {
            // Out of focus: as much light over a wider disc.
            const float spread = static_cast<float>(eye.aperture) * std::abs(off - static_cast<float>(eye.sharp)) / static_cast<float>(eye.sharp);
            const float now = std::sqrt(wide * wide + spread * spread);
            shown = shown * (wide * wide / (now * now)), wide = now;
        }
        into[point] = {.at = here, .size = wide, .colour = {shown.x, shown.y, shown.z, 1}, .turn = 0, .id = point};
    });
}

}  // namespace hanim::studio
