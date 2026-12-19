// hanim — animation without a GUI: hanim.studio's subject `document` and hanim.timeline.tool's subject `timeline`
// behind the tool kernel's entries (meng.agent:host, T0). Their operations are the catalogs' (studio.ops.xdef.ts,
// timeline.ops.xdef.ts):
//
//   hanim subjects | hanim describe document.render | hanim find render frames
//   hanim document.check  --file rise.animation.xdef.json
//   hanim document.render --file rise.animation.xdef.json --out rise --frames 5
//   hanim timeline.edit   --file short.timeline.xdef.json --edit split --track 0 --clip 0 --at 15f
//   hanim mcp                                  the same operations to an MCP client, on stdio
//
// Records out, one a line; exit 0 done, 1 the document or the work failed (its problems listed), 2 arguments that
// make no request.
import std;
import hanim.studio;
import hanim.timeline.tool;

int main(int argc, char** argv) {
    hanim::studio::Documents documents;
    hanim::timeline::tool::Timelines timelines;
    meng::agent::SubjectSession session({&documents, &timelines});
    const std::vector<std::string_view> arguments(argv + 1, argv + argc);
    if (!arguments.empty() && arguments.front() == "mcp")
        return meng::agent::serve_mcp(session, std::cin, std::cout, {.name = "hanim", .version = "0.1.0"});
    return meng::agent::command_line(session, arguments, std::cout, std::cerr);
}
