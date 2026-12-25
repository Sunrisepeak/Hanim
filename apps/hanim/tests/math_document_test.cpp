// Formulas and graphs in documents (§25.5 F7; acceptance 17 and 18): a formula's terms and a graph's parts are
// nodes of the designed subject, by address; an agent writes one term's LaTeX through `props`' write and the
// picture changes; two typesettings draw the same bytes; x² → x³ played through a document, sampled over the whole
// course, changes only pixels of the exponent; a graph's function written and refused where it is wrong.
import std;
import hanim.studio;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace studio = hanim::studio;

namespace {

const std::filesystem::path examples = std::filesystem::path(__FILE__).parent_path().parent_path() / "examples";

std::filesystem::path fresh(std::string_view example) {
    static int made = 0;
    const auto directory = temp_dir() / std::format("math-document-{}", ++made);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory);
    std::filesystem::copy_file(examples / std::format("{}.animation.xdef.json", example), directory / std::format("{}.animation.xdef.json", example));
    return directory;
}
std::string read_text(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }
std::vector<std::string> asked(agent::Session& session, std::string_view line) {
    std::vector<std::string> out;
    session.request(line, [&](std::string_view record) { out.emplace_back(record); });
    return out;
}
std::string picture_of(studio::Documents& documents, std::string_view at, double time) {
    const auto picture = documents.preview({.at = std::string(at), .time = time, .scale = 1});
    expect(fatal(picture.has_value())) << (picture ? "" : picture.error());
    return picture->bytes;
}

}  // namespace

static UTest cases{"studio.math", [] {

    "a formula's terms are nodes by address; one term's LaTeX written through props changes the picture, and is taken back"_test = [] {
        const auto directory = fresh("formula-morph");
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const auto objects = asked(session, R"({"op":"tree","subject":"document","at":"formula-morph/objects/square"})");
        expect(objects.front().contains(R"("address":"formula-morph/objects/square/0","kind":"term","label":"scripts")")) << objects.front();
        const auto inner = asked(session, R"({"op":"tree","subject":"document","at":"formula-morph/objects/square/0"})");
        expect(inner.front().contains(R"("address":"formula-morph/objects/square/0.sup","kind":"term","label":"atom 2")")) << inner.front();
        const auto props = asked(session, R"({"op":"props","subject":"document","at":"formula-morph/objects/square/0.sup"})");
        expect(props.front().contains(R"("name":"latex")") && props.front().contains(R"("write":{"op":"document.set","node":"formula-morph/objects/square/0.sup","property":"latex")")) << props.front();
        const auto before = picture_of(documents, "formula-morph", 0.4);
        expect(before == picture_of(documents, "formula-morph", 0.4)) << "the same moment twice, the same bytes";
        studio::Documents another(directory);
        expect(before == picture_of(another, "formula-morph", 0.4)) << "typeset again from the text: the same bytes";
        const auto written = asked(session, R"({"op":"document.set","node":"formula-morph/objects/square/0.sup","property":"latex","value":"n"})");
        expect(written.back().contains("\"exitCode\":0")) << written.front();
        expect(read_text(directory / "formula-morph.animation.xdef.json").contains(R"("latex": "x^n + 1")")) << "the term's bytes replaced in the formula's LaTeX";
        const auto after = picture_of(documents, "formula-morph", 0.4);
        std::size_t changed = 0;
        for (std::size_t at = 0; at < before.size(); ++at) changed += before[at] != after[at];
        expect(changed > 40) << changed << " bytes of the picture changed";
        const auto refused = asked(session, R"({"op":"document.set","node":"formula-morph/objects/square/0.sup","property":"latex","value":"{1"})");
        expect(refused.front().contains("invalid-argument") && refused.front().contains("/objects/0/shape/formula/latex")) << refused.front();
        expect(asked(session, R"({"op":"tree","subject":"document","at":"formula-morph/objects/square/9"})").front().contains("no term")) << "a term that is not there";
        const auto undone = asked(session, R"({"op":"undo"})");
        expect(undone.back().contains("\"exitCode\":0") && read_text(directory / "formula-morph.animation.xdef.json").contains(R"("latex": "x^2 + 1")")) << undone.front();
        expect(picture_of(documents, "formula-morph", 0.4) == before) << "taken back: the same picture";
    };

    "x² → x³ through a document, sampled over the whole course: only the exponent's pixels change"_test = [] {
        const auto document = hanim::document::read(R"({"version": 1, "size": [240, 120], "background": "#101820",
            "objects": [{"id": "square", "shape": {"formula": {"latex": "x^2", "size": 64}}, "fill": "#f2f2f7", "at": [40, 90]},
                        {"id": "cube", "shape": {"formula": {"latex": "x^3", "size": 64}}, "fill": "#f2f2f7", "hidden": true, "at": [40, 90]}],
            "program": {"do": "morph", "object": "square", "into": "cube", "duration": 1, "ease": "linear"}})", studio::extensions());
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        auto opened = studio::Studio::open(*document);
        expect(fatal(opened.has_value())) << (opened ? "" : hanim::document::to_text(opened.error()));
        mrender::raster::Surface start(240, 120);
        expect(fatal(opened->render(hanim::seconds(0), start).has_value()));
        // 𝑥 is 0.572 em wide at 64 px: 36.6 px from 40; the exponent after it, above the baseline at 90.
        int outside = 0, moments_changed = 0;
        std::vector<std::uint8_t> previous(start.bytes().begin(), start.bytes().end());
        for (int moment = 1; moment <= 60; ++moment) {
            mrender::raster::Surface frame(240, 120);
            expect(fatal(opened->render(hanim::seconds(moment / 60.0), frame).has_value()));
            const auto bytes = frame.bytes();
            moments_changed += !std::ranges::equal(bytes, previous);
            for (int y = 0; y < 120; ++y)
                for (int x = 0; x < 240; ++x) {
                    const std::size_t at = static_cast<std::size_t>(y * 240 + x) * 4;
                    if (std::equal(bytes.begin() + at, bytes.begin() + at + 4, start.bytes().begin() + at)) continue;
                    if (x < 40 + 36 || y > 90) ++outside;
                }
            previous.assign(bytes.begin(), bytes.end());
        }
        expect(eq(outside, 0)) << "pixels changed left of the exponent or below the baseline";
        expect(moments_changed >= 50) << moments_changed << " of 60 moments differ from the one before";
        const auto states = opened->state(hanim::seconds(0.5));
        expect(fatal(states.has_value()));
        expect((*states)[0].drawn && (*states)[0].high.x > (*states)[0].low.x + 40) << "a formula's bounds cover its terms";
    };

    "a graph's parts are nodes; a function written changes the picture, one that does not read is refused where it is"_test = [] {
        const auto directory = fresh("graph-wave");
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const auto parts = asked(session, R"({"op":"tree","subject":"document","at":"graph-wave/objects/plot"})");
        expect(parts.front().contains(R"("address":"graph-wave/objects/plot/axes","kind":"axes","label":"number plane")") &&
               parts.front().contains(R"("address":"graph-wave/objects/plot/function.1","kind":"function","label":"y = 0.5x")")) << parts.front();
        const auto props = asked(session, R"({"op":"props","subject":"document","at":"graph-wave/objects/plot/axes"})");
        expect(props.front().contains(R"("name":"x")") && props.front().contains(R"("name":"grid")")) << props.front();
        const auto before = picture_of(documents, "graph-wave", 1);
        const auto written = asked(session, R"j({"op":"document.set","node":"graph-wave/objects/plot/function.1","property":"y","value":"cos(x)"})j");
        expect(written.back().contains("\"exitCode\":0")) << written.front();
        expect(before != picture_of(documents, "graph-wave", 1));
        const auto refused = asked(session, R"({"op":"document.set","node":"graph-wave/objects/plot/function.0","property":"y","value":"cos(x"})");
        expect(refused.front().contains("/objects/0/shape/graph/functions/0/y") && refused.front().contains("character 5")) << refused.front();
        const auto ranged = asked(session, R"({"op":"document.set","node":"graph-wave/objects/plot/axes","property":"x","value":[-3,3,0.5]})");
        expect(ranged.back().contains("\"exitCode\":0")) << ranged.front();
        expect(read_text(directory / "graph-wave.animation.xdef.json").contains(R"("x": [-3, 3, 0.5])")) << read_text(directory / "graph-wave.animation.xdef.json");
    };

    "a formula goes on after a morph that closed a letter's inner contour (θ into π, 0 into 1): it moves, fades, and is the target's picture"_test = [] {
        for (const auto& [from, into] : {std::pair{R"(e^{i\\theta})", R"(e^{i\\pi})"}, std::pair{"x=0", "x=1"}}) {
            const auto of = [&](std::string_view program) {
                return hanim::document::read(std::format(R"({{"version": 1, "size": [360, 120], "objects": [
                    {{"id": "f", "shape": {{"formula": {{"latex": "{}"}}}}, "fill": "#ffffff", "at": [40, 80]}},
                    {{"id": "g", "shape": {{"formula": {{"latex": "{}"}}}}, "fill": "#ffffff", "at": [40, 80], "hidden": true}}], "program": {}}})", from, into, program), studio::extensions());
            };
            const auto document = of(R"({"do": "sequence", "items": [{"do": "morph", "object": "f", "into": "g", "duration": 1}, {"do": "move_by", "object": "f", "by": [60, 0], "duration": 0.5},
                                                                    {"do": "rise_out", "object": "f", "duration": 0.5}]})");
            expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
            auto opened = studio::Studio::open(*document);
            expect(fatal(opened.has_value())) << (opened ? "" : hanim::document::to_text(opened.error()));
            // After the morph, moved: the pixels of the target alone, standing there.
            const auto alone = hanim::document::read(std::format(R"({{"version": 1, "size": [360, 120], "objects": [
                {{"id": "g", "shape": {{"formula": {{"latex": "{}"}}}}, "fill": "#ffffff", "at": [100, 80]}}], "program": {{"do": "wait", "duration": 1}}}})", into), studio::extensions());
            expect(fatal(alone.has_value())) << (alone ? "" : hanim::document::to_text(alone.error()));
            auto target = studio::Studio::open(*alone);
            expect(fatal(target.has_value())) << (target ? "" : hanim::document::to_text(target.error()));
            mrender::raster::Surface moved(360, 120), set(360, 120);
            expect(fatal(opened->render(hanim::seconds(1.5), moved).has_value() && target->render(hanim::seconds(0.5), set).has_value()));
            int worst = 0;
            const auto one = std::as_bytes(moved.pixels()), other = std::as_bytes(set.pixels());
            for (std::size_t at = 0; at < one.size(); ++at) worst = std::max(worst, std::abs(std::to_integer<int>(one[at]) - std::to_integer<int>(other[at])));
            expect(worst <= 40) << "one glyph's outline where another's was, to a level of antialiasing: " << worst;
        }
    };

    "a formula morphs into a formula only, and with one other"_test = [] {
        const auto mixed = hanim::document::read(R"({"version": 1, "objects": [
            {"id": "f", "shape": {"formula": {"latex": "x"}}, "fill": "#ffffff"},
            {"id": "c", "shape": {"circle": 5}, "fill": "#ffffff", "hidden": true}],
            "program": {"do": "morph", "object": "f", "into": "c"}})", studio::extensions());
        expect(fatal(mixed.has_value()));
        const auto opened = studio::Studio::open(*mixed);
        expect(!opened && hanim::document::to_text(opened.error()).contains("a formula morphs into a formula")) << (opened ? "opened" : hanim::document::to_text(opened.error()));
        const auto unread = hanim::document::read(R"({"version": 1, "objects": [{"id": "f", "shape": {"formula": {"latex": "\\frac{a}"}}, "fill": "#ffffff"}],
            "program": {"do": "fade_in", "object": "f"}})", studio::extensions());
        expect(!unread && hanim::document::to_text(unread.error()).contains("/objects/0/shape/formula/latex")) << (unread ? "read" : hanim::document::to_text(unread.error()));
    };
}};
