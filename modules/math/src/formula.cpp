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
        return role_rank(a[at]) < role_rank(b[at]);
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
            part.fill = options.ink;
            if (options.outline > 0) part.stroke = PartStroke{options.ink, options.outline};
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
    const Rgba ink = formula.options.ink;
    std::vector<Program> tracks;
    std::size_t turn = 0;
    for (const auto& address : terms(formula)) {
        const auto target = part(object, term_part(address, formula.options.root));
        // Nothing shown until its turn; then drawn along, filled as the outline recedes.
        tracks.push_back(sequence({Program(anim::to(target, ch::trim_end = 0.0, ch::fill = faded(ink)).duration(seconds(0))),
                                   wait(seconds(options.step.count() * static_cast<double>(turn))),
                                   Program(anim::to(target, ch::trim_end = 1.0).duration(options.write).easing(options.easing)),
                                   Program(anim::to(target, ch::fill = ink, ch::trim_start = 1.0).duration(options.fill).easing(options.easing))}));
        ++turn;
    }
    return parallel(tracks);
}

std::expected<Matched, FormulaFailure> match(const Typeset& from, const Typeset& to) {
    // Each node's key: its address, except where a group of one at one end is a group of more at the other (b →
    // b+c: `0.den` is b, then the row whose `0.den.0` is b): the lone one takes its place in the group, so the same
    // term keeps its part.
    const auto keys_of = [](const Typeset& mine, const Typeset& other) {
        std::vector<std::string> keys;
        std::vector<std::pair<std::string, std::string>> moves;  // an address prefix, the one it becomes
        for (const auto& node : mine.tree.nodes) {
            const auto* there = other.tree.find(node.address);
            if (node.kind == text_math::Kind::row || !there || there->kind != text_math::Kind::row || there->children.empty()) continue;
            const auto& first = other.tree.nodes[there->children.front()];
            if (first.kind == node.kind && first.text == node.text) moves.emplace_back(node.address, first.address);
        }
        for (const auto& node : mine.tree.nodes) {
            std::string key = node.address;
            for (const auto& [prefix, becomes] : moves)
                if (key == prefix || (key.starts_with(prefix) && key.size() > prefix.size() && key[prefix.size()] == '.' && !prefix.empty())) {
                    key = becomes + key.substr(prefix.size());
                    break;
                }
            keys.push_back(std::move(key));
        }
        return keys;
    };
    const auto from_keys = keys_of(from, to), to_keys = keys_of(to, from);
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
        if (!part.contours.empty()) part.fill = shown ? formula.options.ink : faded(formula.options.ink);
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
            if (start.contours.empty() && !end.contours.empty()) start.contours = end.contours, start.fill = faded(to.options.ink);
            if (end.contours.empty() && !start.contours.empty()) end.contours = start.contours, end.fill = faded(from.options.ink);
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

}  // namespace hanim::math
