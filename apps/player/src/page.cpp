// What a page calls (js/index.js): one set of players an instance of the module. Text goes in as UTF-8 the caller
// frees and comes back as this unit's, good until the next call; pixels are the last picture drawn, straight alpha,
// as a canvas's ImageData has them. `used`: nothing in the program calls them, and the Web's link exports what is.
module hanim.player;

import std;
import openas;
import mlibs.image;

namespace {

struct Page {
    hanim::player::Players players;
    mrender::raster::Surface surface;
    mlibs::image::Image straight;  // the picture where its background shows the page
    std::string records, error;
};
Page& page() {
    static Page held;
    return held;
}

}  // namespace

extern "C" {

// A request (a JSON object) at the page's clock: its records, a line each. The page asks its own players, so an
// operation runs as it is: no session, whose description of the catalog, search and record are not carried — the
// catalog is a file of the package, given to a page's agent as tools (js/index.js).
[[gnu::used]] const char* hanim_player_request(const char* line, double now) {
    Page& held = page();
    held.players.tick(now);
    held.records.clear();
    const auto asked = meng::agent::parse_request(line);
    meng::agent::Answer answer([&](std::string_view record) { held.records.append(record).append("\n"); }, asked ? asked->re : std::string());
    if (!asked) answer.fail(openas::error_code::invalid_argument, asked.error());
    else if (!std::ranges::contains(held.players.operations(), asked->op, [](const auto& entry) { return entry.operation.name; }))
        answer.fail(openas::error_code::not_found, std::format("no operation `{}`: the package's catalog has them (hanim-player/catalog)", asked->op));
    else held.players.operate(asked->op, *asked, answer);
    if (!answer.finished()) answer.result();
    return held.records.c_str();
}

// A player's picture at the page's clock: 0 no such player, 1 the same as last drawn, 2 drawn, -1 it cannot be
// (hanim_player_error says why).
[[gnu::used]] int hanim_player_draw(unsigned player, double now, float scale) {
    Page& held = page();
    held.players.tick(now);
    const auto drawn = held.players.draw(player, scale, held.surface);
    if (!drawn) return held.error = drawn.error(), -1;
    if (*drawn != hanim::player::Drawn::changed) return *drawn == hanim::player::Drawn::none ? 0 : 1;
    held.straight.rgba.clear();
    const auto pixels = held.surface.pixels();
    if (!std::ranges::all_of(pixels, [](mrender::raster::Rgba8 pixel) { return pixel.a == 255; })) {
        held.straight.width = held.surface.width(), held.straight.height = held.surface.height();
        held.straight.alpha = mlibs::image::Alpha::premultiplied;
        held.straight.rgba.assign_range(held.surface.bytes());
        mlibs::image::unpremultiply(held.straight);
    }
    return 2;
}
// Whether it plays on after the picture just drawn: a page asks for no frame when it does not.
[[gnu::used]] int hanim_player_playing(unsigned player) { return page().players.playing(player); }
[[gnu::used]] const std::uint8_t* hanim_player_pixels() { return page().straight.rgba.empty() ? page().surface.bytes().data() : page().straight.rgba.data(); }
[[gnu::used]] int hanim_player_width() { return page().surface.width(); }
[[gnu::used]] int hanim_player_height() { return page().surface.height(); }
[[gnu::used]] const char* hanim_player_error() { return page().error.c_str(); }

}
