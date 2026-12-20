// hanim.studio:edit — changes at a JSON pointer, spliced into the text (see edit.cppm).
module hanim.studio;

import std;

namespace hanim::studio::edit {

namespace {

struct Span {
    std::size_t begin = 0, end = 0;
};

constexpr bool space(char letter) noexcept { return letter == ' ' || letter == '\t' || letter == '\n' || letter == '\r'; }

std::size_t skip(std::string_view text, std::size_t at) {
    while (at < text.size() && space(text[at])) ++at;
    return at;
}

// One past the string whose opening quote is at `at`.
std::optional<std::size_t> string_end(std::string_view text, std::size_t at) {
    for (std::size_t index = at + 1; index < text.size(); ++index) {
        if (text[index] == '\\') ++index;
        else if (text[index] == '"') return index + 1;
    }
    return std::nullopt;
}

// One past the value beginning at `at`.
std::optional<std::size_t> value_end(std::string_view text, std::size_t at) {
    if (at >= text.size()) return std::nullopt;
    if (text[at] == '"') return string_end(text, at);
    if (text[at] == '{' || text[at] == '[') {
        int depth = 0;
        for (std::size_t index = at; index < text.size(); ++index) {
            const char letter = text[index];
            if (letter == '"') {
                const auto end = string_end(text, index);
                if (!end) return std::nullopt;
                index = *end - 1;
            } else if (letter == '{' || letter == '[') {
                ++depth;
            } else if ((letter == '}' || letter == ']') && --depth == 0) {
                return index + 1;
            }
        }
        return std::nullopt;
    }
    std::size_t index = at;
    while (index < text.size() && !space(text[index]) && text[index] != ',' && text[index] != ']' && text[index] != '}') ++index;
    return index > at ? std::optional(index) : std::nullopt;
}

struct Member {
    std::string name;
    Span key, value;
};

// An object's members in order (`object`: from its '{' to one past its '}').
std::optional<std::vector<Member>> members_of(std::string_view text, Span object) {
    std::vector<Member> out;
    std::size_t at = skip(text, object.begin + 1);
    if (at < object.end && text[at] == '}') return out;
    while (at < object.end) {
        if (text[at] != '"') return std::nullopt;
        const auto key_end = string_end(text, at);
        if (!key_end) return std::nullopt;
        std::string name;
        for (std::size_t index = at + 1; index + 1 < *key_end; ++index) {
            if (text[index] == '\\' && index + 2 < *key_end) ++index;
            name += text[index];
        }
        const Span key{at, *key_end};
        at = skip(text, *key_end);
        if (at >= object.end || text[at] != ':') return std::nullopt;
        at = skip(text, at + 1);
        const auto end = value_end(text, at);
        if (!end) return std::nullopt;
        out.push_back({.name = std::move(name), .key = key, .value = {at, *end}});
        at = skip(text, *end);
        if (at < object.end && text[at] == ',') {
            at = skip(text, at + 1);
            continue;
        }
        break;
    }
    return out;
}

// An array's elements in order (`array`: from its '[' to one past its ']').
std::optional<std::vector<Span>> elements_of(std::string_view text, Span array) {
    std::vector<Span> out;
    std::size_t at = skip(text, array.begin + 1);
    if (at < array.end && text[at] == ']') return out;
    while (at < array.end) {
        const auto end = value_end(text, at);
        if (!end) return std::nullopt;
        out.push_back({at, *end});
        at = skip(text, *end);
        if (at < array.end && text[at] == ',') {
            at = skip(text, at + 1);
            continue;
        }
        break;
    }
    return out;
}

// A pointer's tokens, `~1` and `~0` read as `/` and `~`.
std::vector<std::string> tokens_of(std::string_view pointer) {
    std::vector<std::string> out;
    if (pointer.empty()) return out;
    for (const auto part : std::views::split(pointer.substr(1), '/')) {
        std::string token;
        const std::string_view raw(part.begin(), part.end());
        for (std::size_t index = 0; index < raw.size(); ++index) {
            if (raw[index] == '~' && index + 1 < raw.size()) {
                token += raw[index + 1] == '1' ? '/' : '~';
                ++index;
            } else {
                token += raw[index];
            }
        }
        out.push_back(std::move(token));
    }
    return out;
}

std::optional<std::size_t> index_of(std::string_view token) {
    std::size_t value = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (error != std::errc{} || end != token.data() + token.size() || token.empty()) return std::nullopt;
    return value;
}

// The value a pointer names: its span.
std::optional<Span> resolve(std::string_view text, std::span<const std::string> tokens) {
    const std::size_t begin = skip(text, 0);
    const auto end = value_end(text, begin);
    if (!end) return std::nullopt;
    Span at{begin, *end};
    for (const std::string& token : tokens) {
        if (text[at.begin] == '{') {
            const auto members = members_of(text, at);
            if (!members) return std::nullopt;
            const auto found = std::ranges::find(*members, token, &Member::name);
            if (found == members->end()) return std::nullopt;
            at = found->value;
        } else if (text[at.begin] == '[') {
            const auto elements = elements_of(text, at);
            const auto index = index_of(token);
            if (!elements || !index || *index >= elements->size()) return std::nullopt;
            at = (*elements)[*index];
        } else {
            return std::nullopt;
        }
    }
    return at;
}

std::string spliced(std::string_view text, Span span, std::string_view with) {
    return std::format("{}{}{}", text.substr(0, span.begin), with, text.substr(span.end));
}

std::string parent_of(std::string_view pointer) { return std::string(pointer.substr(0, pointer.rfind('/'))); }

}  // namespace

std::optional<std::string_view> value_at(std::string_view text, std::string_view pointer) {
    const auto span = resolve(text, tokens_of(pointer));
    if (!span) return std::nullopt;
    return text.substr(span->begin, span->end - span->begin);
}

std::expected<std::string, std::string> remove(std::string_view text, std::string_view pointer) {
    const auto tokens = tokens_of(pointer);
    if (tokens.empty()) return std::unexpected(std::string("the whole document is not taken out"));
    const auto parent = resolve(text, std::span(tokens).first(tokens.size() - 1));
    if (!parent) return std::unexpected(std::format("`{}` leads nowhere", pointer));
    // The spans of its siblings: the member or element, with the separator before it, or after it when it is first.
    std::vector<Span> siblings;
    std::optional<std::size_t> which;
    if (text[parent->begin] == '{') {
        const auto members = members_of(text, *parent);
        if (!members) return std::unexpected(std::format("`{}` is not read as JSON", parent_of(pointer)));
        for (std::size_t index = 0; index < members->size(); ++index) {
            siblings.push_back({(*members)[index].key.begin, (*members)[index].value.end});
            if ((*members)[index].name == tokens.back()) which = index;
        }
    } else if (text[parent->begin] == '[') {
        const auto elements = elements_of(text, *parent);
        if (!elements) return std::unexpected(std::format("`{}` is not read as JSON", parent_of(pointer)));
        siblings = *elements;
        if (const auto index = index_of(tokens.back()); index && *index < siblings.size()) which = *index;
    }
    if (!which) return std::unexpected(std::format("`{}` leads nowhere", pointer));
    const std::size_t index = *which;
    if (index > 0) return spliced(text, {siblings[index - 1].end, siblings[index].end}, "");
    if (siblings.size() > 1) return spliced(text, {siblings[0].begin, siblings[1].begin}, "");
    return spliced(text, siblings[0], "");
}

std::expected<std::string, std::string> set(std::string_view text, std::string_view pointer, std::string_view value) {
    const auto tokens = tokens_of(pointer);
    if (tokens.empty()) return std::unexpected(std::string("the whole document is replaced by its sources, not set"));
    const bool null = value == "null";
    if (const auto span = resolve(text, tokens)) {
        if (!null) return spliced(text, *span, value);
        const auto parent = resolve(text, std::span(tokens).first(tokens.size() - 1));
        if (parent && text[parent->begin] == '[') return std::unexpected(std::format("`{}` is an element: take it out with remove, not null", pointer));
        return remove(text, pointer);
    }
    const auto parent = resolve(text, std::span(tokens).first(tokens.size() - 1));
    if (!parent || text[parent->begin] != '{') return std::unexpected(std::format("`{}` leads nowhere", pointer));
    if (null) return std::string(text);  // absent, and to be absent
    const auto members = members_of(text, *parent);
    if (!members) return std::unexpected(std::format("`{}` is not read as JSON", parent_of(pointer)));
    std::string name;
    for (const char letter : tokens.back()) name += letter == '"' || letter == '\\' ? std::format("\\{}", letter) : std::string(1, letter);
    if (members->empty()) return spliced(text, {parent->begin + 1, parent->begin + 1}, std::format("\"{}\": {}", name, value));
    const std::size_t after = members->back().value.end;
    return spliced(text, {after, after}, std::format(", \"{}\": {}", name, value));
}

std::expected<std::string, std::string> insert(std::string_view text, std::string_view array, std::size_t index, std::string_view value) {
    const auto span = resolve(text, tokens_of(array));
    if (!span || text[span->begin] != '[') return std::unexpected(std::format("`{}` is no array", array));
    const auto elements = elements_of(text, *span);
    if (!elements) return std::unexpected(std::format("`{}` is not read as JSON", array));
    if (elements->empty()) return spliced(text, {span->begin + 1, span->begin + 1}, value);
    // The separator its elements already have; with one element, a comma and the line and indentation before it, or ", ".
    std::string between;
    if (elements->size() > 1) {
        between = text.substr((*elements)[0].end, (*elements)[1].begin - (*elements)[0].end);
    } else {
        const std::string_view before = text.substr(span->begin + 1, (*elements)[0].begin - span->begin - 1);
        between = before.contains('\n') ? std::format(",{}", before.substr(before.rfind('\n'))) : std::string(", ");
    }
    if (index >= elements->size()) {
        const std::size_t after = elements->back().end;
        return spliced(text, {after, after}, std::format("{}{}", between, value));
    }
    const std::size_t before = (*elements)[index].begin;
    return spliced(text, {before, before}, std::format("{}{}", value, between));
}

std::expected<std::string, std::string> move(std::string_view text, std::string_view pointer, std::string_view to, std::size_t index) {
    const auto value = value_at(text, pointer);
    if (!value) return std::unexpected(std::format("`{}` leads nowhere", pointer));
    const std::string moved(*value);
    // Where `to` is once the element is out: an index of the same array past the one taken out is one less.
    const std::string from_array = parent_of(pointer);
    const auto from_index = index_of(pointer.substr(pointer.rfind('/') + 1));
    if (!from_index) return std::unexpected(std::format("`{}` is no element: only elements move", pointer));
    std::string target(to);
    std::size_t place = index;
    if (target == from_array && place > *from_index) --place;
    if (target.starts_with(from_array + "/")) {
        const std::string rest = target.substr(from_array.size() + 1);
        const auto slash = rest.find('/');
        if (const auto inner = index_of(rest.substr(0, slash)); inner && *inner > *from_index)
            target = std::format("{}/{}{}", from_array, *inner - 1, slash == std::string::npos ? std::string() : rest.substr(slash));
        else if (inner && *inner == *from_index)
            return std::unexpected(std::format("`{}` does not move into itself", pointer));
    }
    auto out = remove(text, pointer);
    if (!out) return out;
    return insert(*out, target, place, moved);
}

}  // namespace hanim::studio::edit
