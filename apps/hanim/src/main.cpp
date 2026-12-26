// hanim — animation without a GUI: hanim.studio's subject `document`, hanim.timeline.tool's subject `timeline`,
// hanim.machine.tool's subject `machine` and hanim.rig.tool's subject `rig` behind the tool kernel's entries
// (meng.agent:host, T0). Their operations are the catalogs' (studio, timeline, machine and rig .ops.xdef.ts):
//
//   hanim subjects | hanim describe document.render | hanim find render frames
//   hanim document.check  --file rise.animation.xdef.json
//   hanim document.render --file rise.animation.xdef.json --out rise --frames 5
//   hanim timeline.edit   --file short.timeline.xdef.json --edit split --track 0 --clip 0 --at 15f
//   hanim machine.at      --file button.machine.xdef.json --time 0.6
//   hanim rig.at          --file arm.rig.xdef.json --clip wave --time 0.5
//   hanim mcp                                  the same operations to an MCP client, on stdio
//
// Records out, one a line; exit 0 done, 1 the document or the work failed (its problems listed), 2 arguments that
// make no request.
import std;
import hanim.studio;
import hanim.timeline.tool;
import hanim.machine.tool;
import hanim.rig.tool;
import mrender.film;
import mrender.rhi.sdl;

int main(int argc, char** argv) {
    hanim::studio::Documents documents;
    documents.render_on([](std::string_view asked) { return mrender::rhi::sdl::drawer(asked, mrender::film::Film::shader_formats()); });
    hanim::timeline::tool::Timelines timelines;
    hanim::machine::tool::Machines machines;
    hanim::rig::tool::Rigs rigs;
    meng::agent::SubjectSession session({&documents, &timelines, &machines, &rigs});
    const std::vector<std::string_view> arguments(argv + 1, argv + argc);
    if (!arguments.empty() && arguments.front() == "mcp")
        return meng::agent::serve_mcp(session, std::cin, std::cout, {.name = "hanim", .version = "0.1.0"});
    return meng::agent::command_line(session, arguments, std::cout, std::cerr, {.program = "hanim"});
}
