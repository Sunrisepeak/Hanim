// hanim.studio:edit — a document's text changed at a JSON pointer, the rest of it byte for byte as it was (the plan's
// H1: the write a designed subject's facets name). A value is replaced where it stands; a member added at its
// object's end, an element where it is asked, each with the separator its neighbours already use, so that a change
// and its inverse give back the text as it was, and a line-based history merges what two people changed apart. The
// edits do not check a document: their caller reads the result whole (`read`, `Studio::open`) before keeping it.
//
//     auto text = edit::set(document, "/objects/1/fill", R"("#3366ff")");     // replaced in place
//     text = edit::set(*text, "/program/items/0/ease", R"("out_cubic")");      // a member added: `, "ease": …`
//     text = edit::set(*text, "/program/items/0/ease", "null");                // … and taken out: as it was
export module hanim.studio:edit;

import std;

export namespace hanim::studio::edit {

// `value` (JSON text) at `pointer`. A member the object lacks is added at its end; `null` for a member takes it out
// (a document has no null values), for an absent one changes nothing. Error: the pointer leads nowhere (its parent
// is no object or array, an index past the end), or `value` is null for an element.
[[nodiscard]] std::expected<std::string, std::string> set(std::string_view text, std::string_view pointer, std::string_view value);
// `value` into the array at `array` before its element `index` (its length or more: at its end).
[[nodiscard]] std::expected<std::string, std::string> insert(std::string_view text, std::string_view array, std::size_t index, std::string_view value);
// The member or element at `pointer` taken out, with the separator before it (or after it, when it is the first).
[[nodiscard]] std::expected<std::string, std::string> remove(std::string_view text, std::string_view pointer);
// The element at `pointer` into the array at `to` before its element `index` (as `to` is before the move).
[[nodiscard]] std::expected<std::string, std::string> move(std::string_view text, std::string_view pointer, std::string_view to, std::size_t index);
// The value at `pointer` as it is written in `text`; nothing when the pointer leads nowhere.
[[nodiscard]] std::optional<std::string_view> value_at(std::string_view text, std::string_view pointer);

}  // namespace hanim::studio::edit
