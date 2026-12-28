// The npm package as people have it: the packed archive installed by npm in a clean directory, then run twice — under
// Node, where its pictures are the native player's to the pixel, and in a page of a headless Chromium, where a canvas
// plays, is sought, takes a machine's inputs and stops asking for frames when nothing moves.
//
//     mcpp pack -p modules/projects/hanim/apps/player --target wasm32-emscripten --profile web -o hanim-player.tar.gz
//     HANIM_PLAYER_PACKAGE=$PWD/hanim-player.tar.gz mcpp test -p modules/projects/hanim/apps/player package
import std;
import hanim.player;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.base64;
import mlibs.http;
import mlibs.image;
import mlibs.json;

using namespace mcpplibs::mtest;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;

namespace {

// A ball on a stage whose background shows the page through: straight alpha on the way to a canvas.
constexpr std::string_view documents = R"js(
export const ball = { version: 1, size: [200, 100], background: "#00000000",
  objects: [{ id: "ball", shape: { circle: 10 }, fill: "#ff880080", at: [20, 50] }],
  program: { do: "move_to", object: "ball", to: [180, 50], duration: 0.5, ease: "linear" } };
const plate = (fill) => ({ version: 1, size: [40, 20], objects: [{ id: "plate", shape: { rect: [40, 20] }, fill, at: [20, 10] }], program: { do: "wait", duration: 0.1 } });
export const sources = { off: plate("#ff0000"), on: plate("#0000ff") };
export const lamp = { $format: "machine@1", machine: {
  sources: ["off", "on"], inputs: [{ name: "lit", type: "boolean" }],
  states: [{ name: "dark", play: { source: "off" } }, { name: "bright", play: { source: "on" } }], initial: "dark",
  transitions: [{ from: "dark", to: "bright", when: { input: "lit", is: true }, fade: 0 }] } };
export const pixel = (picture, x, y) => [...picture.data.slice((y * picture.width + x) * 4, (y * picture.width + x) * 4 + 4)];
)js";

constexpr std::string_view under_node = R"js(
import { readFileSync } from "node:fs";
import { load } from "hanim-player";
import { ball, lamp, sources, pixel } from "./documents.mjs";
let now = 0;
const runtime = await load({ clock: () => now });
const catalog = JSON.parse(readFileSync(new URL(import.meta.resolve("hanim-player/catalog")), "utf8"));
const tools = Object.fromEntries(runtime.tools(catalog).map((tool) => [tool.name, tool]));
const out = { required: tools["player.seek"].inputSchema.required };
const { player, size, duration } = await runtime.operations.open({ document: ball });
Object.assign(out, { size, duration });
await runtime.operations.play({ player });
now = 0.25;
const picture = runtime.draw(player, 2);
out.middle = pixel(picture, 200, 100);
out.pixels = Buffer.from(picture.data).toString("base64");
out.again = runtime.draw(player, 2);
out.asked = (await tools["player.state"].execute({ player })).time;
const machine = await runtime.operations.open({ document: lamp, sources });
await runtime.operations.set({ player: machine.player, input: "lit", value: true });
out.lit = pixel(runtime.draw(machine.player), 20, 10);
try {
  await runtime.operations.open({ document: { version: 1, objects: [{ id: "a" }], program: { do: "twirl" } } });
} catch (error) {
  out.problems = error.problems.length;
}
console.log(JSON.stringify(out));
)js";

constexpr std::string_view page = R"html(<!doctype html>
<meta charset="utf-8">
<script type="importmap">{ "imports": { "hanim-player": "/node_modules/hanim-player/js/index.js" } }</script>
<canvas id="ball"></canvas><canvas id="lamp"></canvas>
<script type="module">
const report = (out) => fetch("/report", { method: "POST", body: JSON.stringify(out) });
const pause = (time) => new Promise((done) => setTimeout(done, time));
const frame = () => new Promise((done) => requestAnimationFrame(() => requestAnimationFrame(done)));
try {
  const { play, PlayerError } = await import("hanim-player");
  const { ball, lamp, sources } = await import("/documents.mjs");
  const seen = (canvas, x, y) => [...canvas.getContext("2d").getImageData(x, y, 1, 1).data];
  const [first, second] = document.querySelectorAll("canvas");
  let asked = 0;
  const request = window.requestAnimationFrame.bind(window);
  window.requestAnimationFrame = (then) => (asked++, request(then));
  const out = {};
  const player = await play(first, ball, { scale: 2 });
  out.sized = [first.width, first.height, first.style.width];
  await pause(900);
  const state = await player.state();
  await frame();
  Object.assign(out, { ended: state.ended, there: seen(first, 360, 100), left: seen(first, 40, 100) });
  await frame();
  asked = 0;
  await pause(300);
  out.idle = asked;
  await player.seek(0);
  await frame();
  out.sought = seen(first, 40, 100);
  const machine = await play(second, lamp, { sources, scale: 1 });
  await frame();
  out.dark = seen(second, 20, 10);
  await machine.set("lit", true);
  await frame();
  out.lit = seen(second, 20, 10);
  out.refused = await play(second, { version: 1 }).catch((error) => error instanceof PlayerError && error.problems.length);
  await player.close();
  out.closed = player.closed;
  await report(out);
} catch (error) {
  await report({ failed: `${error}\n${error.stack}` });
}
</script>)html";

struct Ran {
    int code = -1;
    std::string out, error;
};
Ran run(const fs::path& directory, std::string_view program, std::vector<std::string> arguments) {
    const auto found = os::env::find_executable(program);
    if (!found) return {.error = std::format("no `{}` on PATH", program)};
    auto ran = os::process::run({.program = *found, .args = std::move(arguments), .cwd = directory, .in = os::process::stdio::null});
    if (!ran) return {.error = ran.error().message()};
    return {.code = ran->status.shell_code(), .out = std::move(ran->out), .error = std::move(ran->err)};
}
// The package installed in a directory of its own, the documents beside it; none without a package to install.
std::optional<fs::path> installed() {
    const auto package = os::env::get("HANIM_PLAYER_PACKAGE");
    if (!package || package->empty()) return std::nullopt;
    const fs::path directory = fs::path(temp_dir()) / "page";
    fs::create_directories(directory);
    expect(os::fs::write(directory / "package.json", R"({"name":"page","private":true,"type":"module"})").has_value());
    expect(os::fs::write(directory / "documents.mjs", documents).has_value());
    const auto install = run(directory, "npm", {"install", "--offline", "--no-audit", "--no-fund", *package});
    expect(fatal(eq(install.code, 0))) << install.error;
    return directory;
}
mlibs::json::Document parsed(std::string_view text) {
    auto read = mlibs::json::Document::parse(text, "answer");
    expect(fatal(read.has_value())) << text;
    return std::move(*read);
}
bool near(mlibs::json::Node pixel, std::array<int, 4> wanted) {
    for (std::size_t channel = 0; channel < 4; ++channel)
        if (std::abs(pixel[channel].number().value_or(-9) - wanted[channel]) > 1) return false;
    return true;
}

static UTest cases{"hanim.player.package", [] {
    "installed in a clean directory, its pictures under Node are the native player's to the pixel"_test = [] {
        const auto directory = installed();
        if (!directory) return void(skip("no package: HANIM_PLAYER_PACKAGE names the packed archive"));
        expect(os::fs::write(*directory / "check.mjs", under_node).has_value());
        const auto ran = run(*directory, "node", {"check.mjs"});
        expect(fatal(eq(ran.code, 0))) << ran.error;
        const auto out = parsed(ran.out);
        const auto node = out.root();
        expect(node["duration"].number() == 0.5 && node["size"][1].number() == 100.0 && node["asked"].number() == 0.25 && node["required"].dump().contains("time")) << node["required"].dump();
        expect(near(node["middle"], {255, 136, 0, 128})) << node["middle"].dump() << "the ball halfway, straight alpha";
        expect(node["again"].is_null()) << "the same picture is not drawn again";
        expect(near(node["lit"], {0, 0, 255, 255})) << node["lit"].dump();
        expect(ge(node["problems"].number().value_or(0), 2.0));

        // The native player's picture at the same moment, straight alpha as a canvas takes it: byte for byte.
        hanim::player::Players players;
        meng::agent::SubjectSession session({&players});
        std::string failed;
        const auto ask = [&](std::string_view line) {
            session.request(line, [&](std::string_view record) { if (record.contains(R"("kind":"error")")) failed = record; });
        };
        ask(R"({"op":"player.open","document":{"version":1,"size":[200,100],"background":"#00000000","objects":[{"id":"ball","shape":{"circle":10},"fill":"#ff880080","at":[20,50]}],"program":{"do":"move_to","object":"ball","to":[180,50],"duration":0.5,"ease":"linear"}}})");
        ask(R"({"op":"player.seek","player":1,"time":0.25})");
        expect(fatal(failed.empty())) << failed;
        mrender::raster::Surface surface;
        expect(players.draw(1, 2, surface).has_value());
        mlibs::image::Image native{.width = surface.width(), .height = surface.height(), .alpha = mlibs::image::Alpha::premultiplied};
        native.rgba.assign_range(surface.bytes());
        mlibs::image::unpremultiply(native);
        const auto pixels = mlibs::base64::decode(node["pixels"].text().value_or(""));
        expect(fatal(pixels && eq(pixels->size(), native.rgba.size())));
        std::size_t differing = 0;
        for (std::size_t at = 0; at < pixels->size(); ++at) differing += (*pixels)[at] != native.rgba[at];
        expect(eq(differing, std::size_t{0})) << "every channel of every pixel";
    };

    "on a page: a canvas plays and stops at the end, no frame asked for at rest, sought, a machine's input written"_test = [] {
        const auto directory = installed();
        if (!directory) return void(skip("no package: HANIM_PLAYER_PACKAGE names the packed archive"));
        std::optional<fs::path> browser;
        if (const auto chosen = os::env::get("OMUI_CHROME"); chosen && !chosen->empty()) browser = os::fs::from_utf8(*chosen);
        for (const std::string_view name : {"playwright-chromium-headless-shell", "chrome-headless-shell", "google-chrome", "chromium"})
            if (!browser) browser = os::env::find_executable(name).transform([](const auto& found) { return fs::path(found); });
        if (!browser) {
            expect(os::env::get("OMUI_REQUIRE_BROWSER") != "1") << "no headless Chromium (OMUI_CHROME)";
            return void(skip("no headless Chromium (OMUI_CHROME)"));
        }

        std::promise<std::string> reported;
        std::atomic_flag once;
        const auto serve = [&](const mlibs::http::Request& request) -> mlibs::http::Reply {
            if (request.method == "POST") {
                if (!once.test_and_set()) reported.set_value(request.body);
                return {.status = 200, .type = "text/plain"};
            }
            if (request.path == "/") return {.status = 200, .body = std::string(page), .type = "text/html"};
            const fs::path file = *directory / fs::path(mlibs::http::decoded(request.path)).relative_path();
            if (auto bytes = os::fs::read(file)) return {.status = 200, .body = std::move(*bytes), .type = std::string(mlibs::http::media_type(os::fs::utf8(file.extension())))};
            return {.status = 404, .type = "text/plain"};
        };
        auto server = mlibs::http::Server::start({}, serve);
        expect(fatal(server.has_value())) << (server ? "" : server.error());
        auto shown = os::process::process::spawn({.program = *browser,
                                                  .args = {"--headless", "--no-sandbox", "--no-first-run", std::format("--user-data-dir={}", os::fs::utf8(*directory / "profile")),
                                                           std::format("http://localhost:{}/", (*server)->local().port)},
                                                  .in = os::process::stdio::null, .out = os::process::stdio::null, .err = os::process::stdio::null, .own_unit = true, .bound_lifetime = true});
        expect(fatal(shown.has_value()));
        auto report = reported.get_future();
        const bool came = report.wait_for(std::chrono::seconds(60)) == std::future_status::ready;
        (void)shown->kill();
        (void)shown->wait();
        expect(fatal(came)) << "the page reported nothing in a minute";
        const auto out = parsed(report.get());
        const auto said = out.root();
        expect(fatal(!said["failed"])) << said["failed"].text().value_or("");
        expect(said["sized"][0].number() == 400.0 && said["sized"][2].text() == "200px") << said["sized"].dump();
        expect(said["ended"].boolean() == true && near(said["there"], {255, 136, 0, 128}) && near(said["left"], {0, 0, 0, 0})) << said["there"].dump() << said["left"].dump();
        expect(eq(said["idle"].number().value_or(-1), 0.0)) << "at its end no frame is asked for";
        expect(near(said["sought"], {255, 136, 0, 128})) << said["sought"].dump();
        expect(near(said["dark"], {255, 0, 0, 255}) && near(said["lit"], {0, 0, 255, 255})) << said["dark"].dump() << said["lit"].dump();
        expect(ge(said["refused"].number().value_or(0), 1.0) && said["closed"].boolean() == true);
    };
}};

}  // namespace
