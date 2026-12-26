// Formulas as objects: a part a node, its glyphs' outlines and its rules its contours, written in term by term,
// matched by structure for a morph, aligned by a node.
module hanim.math;

import std;
import mlibs.geom;
import mlibs.text;
import mlibs.text.math;
import hanim.program;

namespace hanim::math {

namespace text_math = mlibs::text::math;

namespace {

FormulaFailure failure(FormulaError code, std::string where = {}) { return {.code = code, .where = std::move(where)}; }

const text_math::NodeBox& box_of(const Typeset& formula, std::size_t index) { return formula.layout.nodes[index]; }

// The contours of node `index`: its glyphs' outlines (ems, y down) at their size, and its rules, from the node's
// box origin.
std::expected<std::vector<Contour>, FormulaFailure> contours_of(const Typeset& formula, std::size_t index, FormulaFont font) {
    const auto& node = formula.tree.nodes[index];
    const auto& box = box_of(formula, index);
    std::vector<Contour> out;
    const auto font_ref = font.fonts->font(font.face, 400);
    for (const auto& glyph : formula.layout.glyphs) {
        if (glyph.node != node.id) continue;
        auto outline = font.fonts->outline(font_ref, glyph.glyph);
        for (auto& point : outline.points) {
            point.x = static_cast<float>(point.x * glyph.size + (glyph.x - box.x));
            point.y = static_cast<float>(point.y * glyph.size + (glyph.y - box.y));
        }
        auto imported = import_path(outline.view());
        if (!imported)
            return std::unexpected(failure(FormulaError::outline, std::format("node `{}`, glyph {}", node.address, glyph.glyph)));
        for (auto& contour : imported->contours) out.push_back(std::move(contour.geometry));
    }
    for (const auto& rule : formula.layout.rules) {
        if (rule.node != node.id) continue;
        const double left = rule.x - box.x, top = rule.y - box.y;
        const std::vector<ShapeSegment> sides{ShapeSegment::line({left + rule.width, top}), ShapeSegment::line({left + rule.width, top + rule.height}),
                                              ShapeSegment::line({left, top + rule.height})};
        auto made = Contour::copy({{left, top}, sides, true});
        if (!made) return std::unexpected(failure(FormulaError::outline, std::format("node `{}`, a rule", node.address)));
        out.push_back(std::move(*made));
    }
    return out;
}

// Where a node's box starts, from its parent's (the root's: the origin).
Transform2D local_of(const Typeset& formula, std::size_t index) {
    const auto& node = formula.tree.nodes[index];
    const auto& box = box_of(formula, index);
    if (node.parent == text_math::no_node) return {.tx = formula.options.origin.x + box.x, .ty = formula.options.origin.y + box.y};
    const auto& parent = box_of(formula, node.parent);
    return {.tx = static_cast<double>(box.x - parent.x), .ty = static_cast<double>(box.y - parent.y)};
}

Rgba faded(Rgba ink) { return {ink.r, ink.g, ink.b, 0}; }

// A term's colour: its own where the LaTeX says (\textcolor, \color), as opaque as the formula's ink; else that ink.
Rgba ink_of(const Typeset& formula, std::size_t index) {
    const auto node = formula.tree.nodes[index].id;
    std::uint32_t own = 0;
    for (const auto& glyph : formula.layout.glyphs)
        if (glyph.node == node && glyph.color != 0) own = glyph.color;
    for (const auto& rule : formula.layout.rules)
        if (rule.node == node && rule.color != 0) own = rule.color;
    if (own == 0) return formula.options.ink;
    const auto part = [&](int shift) { return static_cast<float>(own >> shift & 0xffu) / 255.0f; };
    return {part(24), part(16), part(8), part(0) * formula.options.ink.a};
}

// An address's parts, compared by role: numbers as numbers, roles in their order, so that the union of two trees
// is in an order both agree on, a parent before its children.
int role_rank(std::string_view role) {
    constexpr std::array<std::string_view, 8> roles{"base", "sub", "sup", "num", "den", "body", "index", "cell"};
    const auto found = std::ranges::find(roles, role);
    return found == roles.end() ? 100 : static_cast<int>(found - roles.begin());
}
bool address_before(std::string_view left, std::string_view right) {
    const auto pieces = [](std::string_view address) {
        std::vector<std::string_view> out;
        while (!address.empty()) {
            const auto dot = address.find('.');
            out.push_back(address.substr(0, dot));
            if (dot == std::string_view::npos) break;
            address.remove_prefix(dot + 1);
        }
        return out;
    };
    const auto a = pieces(left), b = pieces(right);
    for (std::size_t at = 0; at < std::min(a.size(), b.size()); ++at) {
        if (a[at] == b[at]) continue;
        const bool a_number = std::ranges::all_of(a[at], [](char c) { return c >= '0' && c <= '9'; });
        const bool b_number = std::ranges::all_of(b[at], [](char c) { return c >= '0' && c <= '9'; });
        if (a_number && b_number) return std::stoul(std::string(a[at])) < std::stoul(std::string(b[at]));
        if (a_number != b_number) return a_number;
        const int a_rank = role_rank(a[at]), b_rank = role_rank(b[at]);
        return a_rank != b_rank ? a_rank < b_rank : a[at] < b[at];
    }
    return a.size() < b.size();
}

bool same_contours(const std::vector<Contour>& left, const std::vector<Contour>& right) {
    if (left.size() != right.size()) return false;
    for (std::size_t at = 0; at < left.size(); ++at) {
        const auto a = left[at].view(), b = right[at].view();
        if (!a || !b || a->start != b->start || a->closed != b->closed || a->segments.size() != b->segments.size()) return false;
        for (std::size_t segment = 0; segment < a->segments.size(); ++segment) {
            const auto& x = a->segments[segment];
            const auto& y = b->segments[segment];
            if (x.verb != y.verb || x.control1 != y.control1 || x.control2 != y.control2 || x.end != y.end) return false;
        }
    }
    return true;
}

}  // namespace

std::string term_part(std::string_view address, std::string_view root) {
    return address.empty() ? std::string(root) : std::format("{}.{}", root, address);
}

std::expected<Typeset, FormulaFailure> typeset(std::string_view latex, FormulaFont font, FormulaOptions options) {
    if (options.root.empty()) return std::unexpected(failure(FormulaError::no_font, "an empty root id"));
    if (!font.fonts || !std::isfinite(options.size) || !(options.size > 0) || !std::isfinite(options.outline) || options.outline < 0)
        return std::unexpected(failure(FormulaError::no_font));
    auto tree = text_math::parse(latex);
    if (!tree) {
        const auto& error = tree.error();
        return std::unexpected(failure(FormulaError::parse, std::format("at byte {}: {} — {}", error.at, error.what, error.way)));
    }
    const auto* face = font.fonts->shaper_face(font.face);
    if (!face) return std::unexpected(failure(FormulaError::no_font, std::format("no face {} in the collection", font.face)));
    auto placed = text_math::layout(*tree, *face, font.fonts->face(font.face).units_per_em, {.size = static_cast<float>(options.size), .style = options.style});
    if (!placed) {
        const auto& error = placed.error();
        return std::unexpected(failure(FormulaError::layout, std::format("{}{}{} — {}", error.what, error.address.empty() ? "" : " at node ", error.address, error.way)));
    }
    Typeset out{std::move(*tree), std::move(*placed), options, {}};
    for (std::size_t index = 0; index < out.tree.nodes.size(); ++index) {
        const auto& node = out.tree.nodes[index];
        PartDescription part;
        part.id = term_part(node.address, options.root);
        if (node.parent != text_math::no_node) part.parent = term_part(out.tree.nodes[node.parent].address, options.root);
        part.local = local_of(out, index);
        auto contours = contours_of(out, index, font);
        if (!contours) return std::unexpected(contours.error());
        part.contours = std::move(*contours);
        if (!part.contours.empty()) {
            part.fill = ink_of(out, index);
            if (options.outline > 0) part.stroke = PartStroke{*part.fill, options.outline};
        }
        out.object.parts.push_back(std::move(part));
    }
    return out;
}

Typeset placed_at(Typeset formula, Vec2 origin) {
    const Vec2 by{origin.x - formula.options.origin.x, origin.y - formula.options.origin.y};
    formula.options.origin = origin;
    if (!formula.object.parts.empty()) formula.object.parts.front().local.tx += by.x, formula.object.parts.front().local.ty += by.y;
    return formula;
}

std::vector<std::string> terms(const Typeset& formula) {
    std::vector<std::string> out;
    for (std::size_t index = 0; index < formula.tree.nodes.size(); ++index)
        if (!formula.object.parts[index].contours.empty()) out.push_back(formula.tree.nodes[index].address);
    return out;
}

std::expected<Program, FormulaFailure> write_terms(ObjectInput object, const Typeset& formula, WriteOptions options) {
    if (!(formula.options.outline > 0)) return std::unexpected(failure(FormulaError::no_stroke));
    std::vector<Program> tracks;
    std::size_t turn = 0;
    for (const auto& address : terms(formula)) {
        const auto target = part(object, term_part(address, formula.options.root));
        const Rgba ink = ink_of(formula, static_cast<std::size_t>(formula.tree.find(address) - formula.tree.nodes.data()));
        // Nothing shown until its turn; then drawn along, filled as the outline recedes.
        tracks.push_back(sequence({Program(anim::to(target, ch::trim_end = 0.0, ch::fill = faded(ink)).duration(seconds(0))),
                                   wait(seconds(options.step.count() * static_cast<double>(turn))),
                                   Program(anim::to(target, ch::trim_end = 1.0).duration(options.write).easing(options.easing)),
                                   Program(anim::to(target, ch::fill = ink, ch::trim_start = 1.0).duration(options.fill).easing(options.easing))}));
        ++turn;
    }
    return parallel(tracks);
}

namespace {

// Which terms of two formulas are the same term, as a key each: two nodes of one key are one part (`match`).
class Pairing {
public:
    Pairing(const text_math::Formula& from, const text_math::Formula& to) : from_(from), to_(to) {
        for (const auto& node : from.nodes) from_keys_.push_back(node.address);
        to_keys_.resize(to.nodes.size());
        if (!from.nodes.empty() && !to.nodes.empty()) pair(0, 0);
    }
    [[nodiscard]] std::pair<std::vector<std::string>, std::vector<std::string>> keys() && { return {std::move(from_keys_), std::move(to_keys_)}; }

private:
    using Kind = text_math::Kind;
    using Node = text_math::Node;

    // What a node holds: a place of a kind that is not filled (a base's subscript) is left out.
    static auto held(const text_math::Formula& of, std::uint32_t node) {
        return of.nodes[node].children | std::views::filter([](std::uint32_t child) { return child != text_math::no_node; }) | std::ranges::to<std::vector>();
    }
    // A child's place in its parent: "2", "sup", "cell.1.0".
    static std::string_view role(const text_math::Formula& of, std::uint32_t child) {
        const Node&            node = of.nodes[child];
        const std::string_view at = node.address, above = of.nodes[node.parent].address;
        return above.empty() ? at : at.substr(above.size() + 1);
    }
    static std::string under(const std::string& key, std::string_view role) { return key.empty() ? std::string(role) : std::format("{}.{}", key, role); }

    static bool relation(const Node& node) { return node.kind == Kind::atom && node.atom == text_math::AtomClass::rel; }
    bool alike(std::uint32_t left, std::uint32_t right) const {
        const Node &a = from_.nodes[left], &b = to_.nodes[right];
        if (a.kind != b.kind || a.text != b.text || a.upright != b.upright || a.space != b.space || a.children.size() != b.children.size()) return false;
        for (std::size_t child = 0; child < a.children.size(); ++child) {
            const bool none = a.children[child] == text_math::no_node, nor = b.children[child] == text_math::no_node;
            if (none != nor || (!none && !alike(a.children[child], b.children[child]))) return false;
        }
        return true;
    }
    // How much two terms are the same one: a relation most, then what is written the same, then what has the same base.
    double same(std::uint32_t left, std::uint32_t right) const {
        const Node &a = from_.nodes[left], &b = to_.nodes[right];
        if (a.kind != b.kind) return 0;
        if (alike(left, right)) return a.kind == Kind::space ? 0.25 : relation(a) ? 8 : 3;
        if (a.kind == Kind::atom || a.kind == Kind::space || a.kind == Kind::operator_ || a.text != b.text || a.children.empty() || b.children.empty()) return 0;
        const std::uint32_t base = a.children.front(), other = b.children.front();
        return base != text_math::no_node && other != text_math::no_node && alike(base, other) ? 2 : 0.5;
    }

    // One of `to` that `from` has not, and all under it.
    void arrive(std::uint32_t node, std::string key) {
        for (const std::uint32_t child : held(to_, node)) arrive(child, under(key, role(to_, child)));
        to_keys_[node] = std::move(key);
    }
    std::string fresh(const std::string& key, std::string_view role) const {
        std::string made = under(key, role);
        return std::ranges::contains(from_keys_, made) ? made + "n" : made;
    }
    // One of `from`, and all under it, by another key.
    void rename(std::uint32_t node, const std::string& key) {
        for (const std::uint32_t child : held(from_, node)) rename(child, under(key, role(from_, child)));
        from_keys_[node] = key;
    }

    void pair(std::uint32_t left, std::uint32_t right) {
        const Node &a = from_.nodes[left], &b = to_.nodes[right];
        const auto here = held(from_, left), there = held(to_, right);
        const std::string key = from_keys_[left];
        if (a.kind == Kind::row && b.kind == Kind::row) {
            to_keys_[right] = key;
            rows(key, here, there);
        } else if (b.kind == Kind::row) {
            // Alone here, one of a group there: the group is new, and holds it.
            const auto one = best(there, [&](std::uint32_t child) { return same(left, child); });
            if (!one) return arrive(right, key + "n");
            to_keys_[right] = key;
            rename(left, under(key, role(to_, *one)));
            pair(left, *one);
            for (const std::uint32_t child : there)
                if (child != *one) arrive(child, fresh(key, role(to_, child)));
        } else if (a.kind == Kind::row) {
            const auto one = best(here, [&](std::uint32_t child) { return same(child, right); });
            if (one) pair(*one, right);
            else arrive(right, key + "n");
        } else if (a.kind == b.kind) {
            to_keys_[right] = key;
            for (const std::uint32_t child : there) {
                const auto same_place = std::ranges::find_if(here, [&](std::uint32_t other) { return role(from_, other) == role(to_, child); });
                if (same_place != here.end()) pair(*same_place, child);
                else arrive(child, fresh(key, role(to_, child)));
            }
        } else {
            arrive(right, key + "n");
        }
    }
    template <class Score>
    static std::optional<std::uint32_t> best(const std::vector<std::uint32_t>& among, const Score& score) {
        std::optional<std::uint32_t> found;
        double most = 0;
        for (const std::uint32_t one : among)
            if (const double now = score(one); now > most) most = now, found = one;
        return found;
    }

    // Two rows: the most of their terms kept themselves, in the order both have them.
    void rows(const std::string& key, const std::vector<std::uint32_t>& left, const std::vector<std::uint32_t>& right) {
        const std::size_t wide = right.size() + 1;
        std::vector<double> best((left.size() + 1) * wide, 0);
        for (std::size_t i = left.size(); i-- > 0;)
            for (std::size_t j = right.size(); j-- > 0;) {
                const double both = same(left[i], right[j]);
                best[i * wide + j] = std::max({best[(i + 1) * wide + j], best[i * wide + j + 1], both > 0 ? both + best[(i + 1) * wide + j + 1] : 0});
            }
        std::vector<std::uint32_t> gone, come;
        // What is left between two that stay: as many of the same kind on each side turn one into the other.
        const auto between = [&] {
            const bool turns = gone.size() == come.size() && std::ranges::equal(gone, come, [&](std::uint32_t one, std::uint32_t other) {
                const Node &a = from_.nodes[one], &b = to_.nodes[other];
                return a.kind == b.kind && a.atom == b.atom && a.kind != Kind::space;
            });
            for (std::size_t index = 0; index < come.size(); ++index)
                if (turns) pair(gone[index], come[index]);
                else arrive(come[index], fresh(key, role(to_, come[index])));
            gone.clear(), come.clear();
        };
        std::size_t i = 0, j = 0;
        while (i < left.size() && j < right.size()) {
            const double both = same(left[i], right[j]);
            if (both > 0 && best[i * wide + j] == both + best[(i + 1) * wide + j + 1]) {
                between();
                pair(left[i++], right[j++]);
            } else if (best[(i + 1) * wide + j] >= best[i * wide + j + 1]) {
                gone.push_back(left[i++]);
            } else {
                come.push_back(right[j++]);
            }
        }
        while (i < left.size()) gone.push_back(left[i++]);
        while (j < right.size()) come.push_back(right[j++]);
        between();
    }

    const text_math::Formula &from_, &to_;
    std::vector<std::string>  from_keys_, to_keys_;
};

}  // namespace

std::expected<Matched, FormulaFailure> match(const Typeset& from, const Typeset& to) {
    const auto [from_keys, to_keys] = Pairing(from.tree, to.tree).keys();
    const auto index_in = [](const std::vector<std::string>& keys, std::string_view key) -> std::optional<std::size_t> {
        const auto found = std::ranges::find(keys, key);
        if (found == keys.end()) return std::nullopt;
        return static_cast<std::size_t>(found - keys.begin());
    };
    // The union of the keys, in an order both ends share: a parent before its children.
    std::vector<std::string> keys = from_keys;
    for (const auto& key : to_keys)
        if (!index_in(from_keys, key)) keys.push_back(key);
    std::ranges::stable_sort(keys, address_before);
    const auto parent_of = [&](std::string_view key) -> std::optional<std::size_t> {
        if (key.empty()) return std::nullopt;
        std::string parent(key.substr(0, key.rfind('.') == std::string_view::npos ? 0 : key.rfind('.')));
        while (true) {
            if (const auto found = index_in(keys, parent)) return found;
            if (parent.empty()) return std::nullopt;
            const auto up = parent.rfind('.');
            parent = up == std::string::npos ? std::string() : parent.substr(0, up);
        }
    };
    // Where each part stands at each end, on the stage: its node's box; a part missing at one end stands where it
    // does at the other, moved as its parent moves.
    const auto absolute = [](const Typeset& formula, std::size_t index) {
        const auto& box = formula.layout.nodes[index];
        return Vec2{formula.options.origin.x + box.x, formula.options.origin.y + box.y};
    };
    std::vector<Vec2> at_start(keys.size()), at_end(keys.size());
    for (std::size_t k = 0; k < keys.size(); ++k) {
        const auto in_from = index_in(from_keys, keys[k]), in_to = index_in(to_keys, keys[k]);
        if (in_from) at_start[k] = absolute(from, *in_from);
        if (in_to) at_end[k] = absolute(to, *in_to);
        const auto parent = parent_of(keys[k]);
        const Vec2 drift = parent ? Vec2{at_end[*parent].x - at_start[*parent].x, at_end[*parent].y - at_start[*parent].y} : Vec2{};
        if (!in_from) at_start[k] = {at_end[k].x - drift.x, at_end[k].y - drift.y};
        if (!in_to) at_end[k] = {at_start[k].x + drift.x, at_start[k].y + drift.y};
    }
    const auto copy_of = [&](const Typeset& formula, std::size_t index, bool shown) {
        PartDescription part = formula.object.parts[index];
        part.stroke.reset();
        if (!part.contours.empty() && !shown) part.fill = faded(*part.fill);
        return part;
    };
    Matched out;
    for (std::size_t k = 0; k < keys.size(); ++k) {
        const auto& key = keys[k];
        const auto in_from = index_in(from_keys, key), in_to = index_in(to_keys, key);
        PartDescription start, end;
        if (in_from && in_to) {
            start = copy_of(from, *in_from, true), end = copy_of(to, *in_to, true);
            // A part drawn at one end only: the same contours, transparent, at the other.
            if (start.contours.empty() && !end.contours.empty()) start.contours = end.contours, start.fill = faded(*end.fill);
            if (end.contours.empty() && !start.contours.empty()) end.contours = start.contours, end.fill = faded(*start.fill);
        } else if (in_from) {
            start = copy_of(from, *in_from, true), end = copy_of(from, *in_from, false);
        } else {
            start = copy_of(to, *in_to, false), end = copy_of(to, *in_to, true);
        }
        const auto parent = parent_of(key);
        start.id = end.id = term_part(key, from.options.root);
        start.parent = end.parent = parent ? term_part(keys[*parent], from.options.root) : std::string();
        const Vec2 start_parent = parent ? at_start[*parent] : Vec2{}, end_parent = parent ? at_end[*parent] : Vec2{};
        start.local = {.tx = at_start[k].x - start_parent.x, .ty = at_start[k].y - start_parent.y};
        end.local = {.tx = at_end[k].x - end_parent.x, .ty = at_end[k].y - end_parent.y};
        if (in_from && in_to) {
            out.addresses.emplace(key, std::pair{from.tree.nodes[*in_from].address, to.tree.nodes[*in_to].address});
            const bool same = start.local == end.local && same_contours(from.object.parts[*in_from].contours, to.object.parts[*in_to].contours);
            (same ? out.kept : out.changed).push_back(key);
        } else {
            (in_from ? out.removed : out.added).push_back(key);
        }
        out.from.parts.push_back(std::move(start));
        out.to.parts.push_back(std::move(end));
    }
    return out;
}

std::expected<Typeset, FormulaFailure> aligned(const Typeset& anchor, Typeset formula, std::string_view address, std::string_view anchor_address) {
    std::string mine_at(address), theirs_at(anchor_address.empty() ? address : anchor_address);
    if (mine_at.empty() && theirs_at.empty()) {
        // Each one's first relation, of the same text.
        for (const auto& node : formula.tree.nodes) {
            if (node.kind != text_math::Kind::atom || node.atom != text_math::AtomClass::rel) continue;
            const auto found = std::ranges::find_if(anchor.tree.nodes, [&](const text_math::Node& other) {
                return other.kind == text_math::Kind::atom && other.atom == text_math::AtomClass::rel && other.text == node.text;
            });
            if (found == anchor.tree.nodes.end()) continue;
            mine_at = node.address, theirs_at = found->address;
            break;
        }
        if (mine_at.empty()) return std::unexpected(failure(FormulaError::not_found, "no relation of the same text in both formulas"));
    }
    const auto* mine = formula.tree.find(mine_at);
    const auto* theirs = anchor.tree.find(theirs_at);
    if (!mine || !theirs) return std::unexpected(failure(FormulaError::not_found, std::format("`{}` and `{}`", mine_at, theirs_at)));
    const auto& my_box = formula.layout.nodes[static_cast<std::size_t>(mine - formula.tree.nodes.data())];
    const auto& their_box = anchor.layout.nodes[static_cast<std::size_t>(theirs - anchor.tree.nodes.data())];
    const Vec2 origin{anchor.options.origin.x + their_box.x - my_box.x, anchor.options.origin.y + their_box.y - my_box.y};
    return placed_at(std::move(formula), origin);
}

std::expected<Derivation, FormulaFailure> derive(std::span<const std::string> steps, FormulaFont font, FormulaOptions options, DeriveOptions derive) {
    if (steps.empty()) return std::unexpected(failure(FormulaError::not_found, "a derivation has a step at least"));
    Derivation out;
    for (const std::string& latex : steps) {
        auto set = typeset(latex, font, options);
        if (!set) return std::unexpected(set.error());
        if (!out.steps.empty()) {
            // At the node asked, else the first relation both have; a step with none stands where it was set.
            auto placed = aligned(out.steps.back(), *set, derive.align, derive.align);
            if (placed) set = std::move(*placed);
            else if (!derive.align.empty()) return std::unexpected(placed.error());
        }
        out.steps.push_back(std::move(*set));
    }
    for (std::size_t index = 0; index + 1 < out.steps.size(); ++index) {
        const Typeset &from = out.steps[index], &to = out.steps[index + 1];
        auto matched = match(from, to);
        if (!matched) return std::unexpected(matched.error());
        // On the stage: a term kept by structure whose box and glyphs are the same at both ends stands still.
        const auto stage = [](const Typeset& formula, std::string_view address) -> std::optional<Vec2> {
            const auto* node = formula.tree.find(address);
            if (!node) return std::nullopt;
            const auto& box = formula.layout.nodes[static_cast<std::size_t>(node - formula.tree.nodes.data())];
            return Vec2{formula.options.origin.x + box.x, formula.options.origin.y + box.y};
        };
        const auto drawn = terms(from), drawn_next = terms(to);
        std::vector<std::string> moved;
        for (const auto* keys : {&matched->kept, &matched->changed})
            for (const std::string& key : *keys) {
                const auto& [was, is] = matched->addresses.at(key);
                if (!std::ranges::contains(drawn, was) && !std::ranges::contains(drawn_next, is)) continue;  // a group: its terms say
                const auto start = stage(from, was), end = stage(to, is);
                const auto* before = from.tree.find(was);
                const auto* after = to.tree.find(is);
                const bool same_glyphs = before && after &&
                    same_contours(from.object.parts[static_cast<std::size_t>(before - from.tree.nodes.data())].contours,
                                  to.object.parts[static_cast<std::size_t>(after - to.tree.nodes.data())].contours);
                const bool still = start && end && std::abs(start->x - end->x) < 1e-6 && std::abs(start->y - end->y) < 1e-6 && same_glyphs;
                if (!still) moved.push_back(key);
            }
        std::ranges::sort(moved, address_before);
        out.moved.push_back(std::move(moved));
        out.transitions.push_back(std::move(*matched));
    }
    return out;
}

std::expected<Program, FormulaFailure> play(const Derivation& derivation, ObjectRegistry& registry, DeriveOptions options) {
    if (derivation.steps.empty()) return std::unexpected(failure(FormulaError::not_found, "a derivation has a step at least"));
    std::vector<Program> parts;
    for (const Matched& transition : derivation.transitions) {
        auto from = registry.create(transition.from);
        auto to = registry.create(transition.to);
        if (!from || !to) return std::unexpected(failure(FormulaError::outline, "a step's object could not be made"));
        auto start = registry.capture(*from);
        auto end = registry.capture(*to);
        if (!start || !end) return std::unexpected(failure(FormulaError::outline, "a step's object could not be captured"));
        parts.push_back(wait(options.hold));
        parts.push_back(Program(anim::morph(*start, *end, {.apart = 0.4}).duration(options.change).easing(options.easing)));
    }
    parts.push_back(wait(options.hold));
    return sequence(parts);
}

}  // namespace hanim::math
