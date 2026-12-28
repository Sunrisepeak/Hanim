// "hanim": an animation made in code (D-421). What `animation` gives is its document: a film holds it, a tool draws it.
export const animation = (value) => ({ kind: "animation", format: "animation@1", value });
// Steps that hold others, and the pause between them; every other step is an object of its own words.
export const sequence = (...items) => ({ do: "sequence", items });
export const parallel = (...items) => ({ do: "parallel", items });
export const wait = (duration) => ({ do: "wait", duration });
