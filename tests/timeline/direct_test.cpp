// The director (FE4; the presentation design's §4.2): a show's timeline from what each beat of a history changed —
// how long a beat lasts, the words read, where the camera looks, the transition into each step — as a pure function
// whose rules are data. And the first cut of a record of work (P7; the participants' motion design's §7).
import std;
import hanim.timeline;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace tl = hanim::timeline;

namespace {

// Five steps of a design on a 1280 × 800 frame: the page appears whole; nothing visible changes; a heading's words
// change in a small place; something close to it moves; nothing visible changes at the end.
std::vector<tl::Beat> history() {
    return {
        {.source = "design:site#1", .caption = "A page begins", .regions = {{0, 0, 1280, 800}}, .appeared = 12},
        {.source = "design:site#2", .caption = "Its words settle", .retexted = 1},
        {.source = "design:site#3", .caption = "A heading changes its words", .regions = {{900, 100, 80, 40}}, .retexted = 2},
        {.source = "design:site#4", .regions = {{910, 110, 60, 30}}, .moved = 3},
        {.source = "design:site#5"},
    };
}

const tl::Track& track(const tl::Timeline& show, std::string_view name) {
    return *std::ranges::find(show.tracks, name, &tl::Track::name);
}

std::int64_t frames(const tl::Timeline& show, mlibs::time::Flicks length) { return length / show.rate.frame_length(); }

mlibs::time::Flicks moment(double seconds) { return mlibs::time::from_seconds(seconds); }

// Twenty seconds of work on a 1280 × 800 frame: a title changed by three requests on top of one another, a long run
// that shows the whole frame, and an answer elsewhere just after it.
std::vector<tl::Happening> record() {
    const tl::Region title{100, 100, 80, 40}, answer{900, 600, 80, 40}, page{0, 0, 1280, 800};
    return {
        {.at = 2.0, .words = "Make the title blue", .who = "agent:ada", .regions = {title}},
        {.at = 2.0, .who = "agent:ada", .regions = {title}},
        {.at = 2.2, .who = "person:ana", .regions = {{110, 110, 40, 20}}},
        {.at = 7.0, .lasts = 5.0, .words = "Build the page", .who = "agent:bo", .regions = {page}},
        {.at = 12.05, .words = "Yes", .who = "person:ana", .regions = {answer}},
    };
}

}  // namespace

static UTest cases{"timeline.direct", [] {
    "a beat lasts by how much of the frame it changed, a still one 0.3 s; its words are read before it ends"_test = [] {
        const auto beats = history();
        const tl::Timeline show = tl::direct(beats, 1280, 800);
        expect(show.width == 1280 && show.height == 800 && show.rate.num == 60);
        expect(tl::check(show).empty()) << "a timeline that holds together";
        const auto& states = track(show, "states");
        expect(states.kind == tl::Kind::video && eq(states.clips.size(), std::size_t{5}));
        std::vector<std::int64_t> lengths;
        for (const auto& clip : states.clips) lengths.push_back(frames(show, clip.length));
        // The whole frame: the longest (2.4 s). Nothing visible: 0.3 s, both times. A small place: 0.82 s, lengthened
        // to read the words it carries with the still beat before it (43 characters at 18 a second: 143 frames for
        // the two). Close by: 0.81 s.
        expect(lengths == std::vector<std::int64_t>{144, 18, 125, 49, 18}) << std::format("{}", lengths);
        expect(eq(states.clips[1].source, std::string("design:site#2")) && eq(states.clips[1].at, show.rate.frame_time(144)));
        expect(eq(show.markers.size(), std::size_t{5}) && eq(show.markers[2].name, std::string("beat 3")) && eq(show.markers[2].at, show.rate.frame_time(162)));
    };

    "words: a still beat's join the next visible beat's, a still beat at the end joins the one before; one clip a group"_test = [] {
        const tl::Timeline show = tl::direct(history(), 1280, 800);
        const auto& captions = track(show, "captions");
        expect(captions.kind == tl::Kind::events && eq(captions.clips.size(), std::size_t{2}));
        if (captions.clips.size() != 2) return;
        expect(eq(captions.clips[0].name, std::string("A page begins")) && eq(frames(show, captions.clips[0].length), std::int64_t{144}));
        expect(eq(captions.clips[1].name, std::string("Its words settle\nA heading changes its words")));
        expect(eq(captions.clips[1].at, show.rate.frame_time(144)) && eq(frames(show, captions.clips[1].length), std::int64_t{143}));
    };

    "the camera: the whole frame for a whole change, pushed in on a small one inside the frame, kept for a place close by"_test = [] {
        const tl::Timeline show = tl::direct(history(), 1280, 800);
        const auto& camera = track(show, "camera");
        expect(camera.kind == tl::Kind::animation && eq(camera.clips.size(), std::size_t{1}));
        if (camera.clips.empty()) return;
        const tl::Clip& clip = camera.clips.front();
        expect(eq(clip.length, show.rate.frame_time(354)));
        const auto at = [&](std::int64_t frame, std::string_view property) { return clip.value(property, show.rate.frame_time(frame)); };
        expect(eq(at(0, "zoom"), 1.0) && eq(at(0, "x"), 640.0) && eq(at(0, "y"), 400.0)) << "the whole frame first";
        expect(eq(at(161, "zoom"), 1.0)) << "still there through the still beat";
        // 80 px wide: a third of 800 is 266.7 px, so 3.33 — the deepest is 3. Its centre (940, 120) is kept where a
        // picture pushed in 3 times stays inside the frame (y from 133.3).
        expect(at(170, "zoom") > 1.0 && at(170, "zoom") < 3.0) << "on the way, eased";
        expect(eq(at(198, "zoom"), 3.0) && eq(at(198, "x"), 940.0) && std::abs(at(198, "y") - 800.0 / 6) < 1e-9) << std::format("{} {} {}", at(198, "x"), at(198, "y"), at(198, "zoom"));
        expect(eq(at(300, "zoom"), 3.0) && eq(at(300, "x"), 940.0)) << "a place close by: the camera stays";
        expect(eq(clip.properties.front().keys.keys().size(), std::size_t{3})) << "one move";
    };

    "the transition into a step: what most of its nodes had happen, a registered recipe's name"_test = [] {
        const tl::Timeline show = tl::direct(history(), 1280, 800);
        std::vector<std::string> names;
        for (const auto& clip : track(show, "states").clips) names.push_back(clip.name);
        expect(names == std::vector<std::string>{"settle_in", "morph", "morph", "morph", "fade_in"}) << std::format("{}", names);
        tl::Direction rules;
        rules.relocate = "arc_to";
        expect(eq(tl::direct(history(), 1280, 800, rules).tracks[0].clips[3].name, std::string("arc_to"))) << "the rules name it";
    };

    "how long a beat's change is seen to move, when measured, rides on its states clip for the player; unmeasured, nothing"_test = [] {
        auto beats = history();
        beats[0].moving = 1.23456;
        beats[2].moving = 0.5;
        const tl::Timeline show = tl::direct(beats, 1280, 800);
        const auto& clips = track(show, "states").clips;
        expect(eq(clips[0].value("moving", 0), 1.235) && eq(clips[2].value("moving", clips[2].at + clips[2].length / 2), 0.5)) << "a constant, to the millisecond";
        expect(clips[1].properties.empty() && clips[4].properties.empty()) << "not measured: no property";
        const auto read = tl::read_timeline(tl::write_timeline(show), "show.timeline.xdef.json");
        expect(read.has_value() && eq(read->tracks[0].clips[0].value("moving", 0), 1.235)) << "and read back";
        expect(eq(tl::write_timeline(tl::direct(history(), 1280, 800)), tl::write_timeline(tl::direct(history(), 1280, 800)))) << "the rest unchanged";
    };

    "its sound, when the rules give one: a score under the whole show, a cue on each visible beat's first frame"_test = [] {
        tl::Direction rules;
        rules.score = "score.ts";
        rules.cue = "step";
        const tl::Timeline show = tl::direct(history(), 1280, 800, rules);
        const auto& music = track(show, "music");
        expect(music.kind == tl::Kind::audio && music.clips.size() == 1 && music.clips[0].source == "score.ts" && music.clips[0].at == 0 &&
               music.clips[0].length == show.duration()) << "the score, start to end";
        const auto& states = track(show, "states").clips;
        const auto& cues = track(show, "sfx").clips;
        expect(eq(cues.size(), std::size_t{3})) << "beats 1, 3 and 4 change what is seen; 2 and 5 do not";
        if (cues.size() == 3) {
            expect(cues[0].at == states[0].at && cues[1].at == states[2].at && cues[2].at == states[3].at) << "on the beats' own frames";
            expect(cues[1].source == "sound:step" && cues[1].name == "beat 3" && frames(show, cues[1].length) == 1);
        }
        expect(eq(show.tracks[0].name, std::string("states"))) << "the picture's tracks first, as before";
        expect(std::ranges::none_of(tl::direct(history(), 1280, 800).tracks, [](const tl::Track& t) { return t.kind == tl::Kind::audio || t.name == "sfx"; }))
            << "no sound unless the rules give one";
        const auto read = tl::read_direction(R"({"$format":"direction@1","direction":{"score":"score.ts","cue":"step"}})", "main.direction.xdef.json");
        expect(read.has_value() && read->score == "score.ts" && read->cue == "step") << "read from the rules";
    };

    "a pure function: the same beats and rules, the same timeline to the bit — written, read back and written again"_test = [] {
        const auto beats = history();
        const std::string first = tl::write_timeline(tl::direct(beats, 1280, 800));
        expect(eq(first, tl::write_timeline(tl::direct(beats, 1280, 800))));
        const auto read = tl::read_timeline(first, "show.timeline.xdef.json");
        expect(read.has_value()) << (read ? std::string() : read.error().front().text());
        if (read) expect(eq(tl::write_timeline(*read), first)) << "the file is the show";
        mlibs::testing::Hash hash;
        hash.text(first);
        std::println("    timeline.direct {:016x}", hash.value());
        expect(eq(hash.value(), std::uint64_t{0xdde37ac81c80a308})) << "the same on every platform (GCC, LLVM and wasm)";
        tl::Direction abrupt;
        abrupt.fade = 0;
        mlibs::testing::Hash unfaded;
        unfaded.text(tl::write_timeline(tl::direct(beats, 1280, 800, abrupt)));
        expect(eq(unfaded.value(), std::uint64_t{0x64d6274d4172a078})) << "the fade is all the captions' coming and going adds";
        expect(tl::direct({}, 1280, 800).duration() == 0) << "no beats, no show";
    };

    "the rules are data: a key absent keeps its default, each problem at its place with the nearest right word"_test = [] {
        const auto none = tl::read_direction(R"({"$format": "direction@1", "direction": {}})", "show.direction.xdef.json");
        expect(none.has_value() && *none == tl::Direction{}) << "every default";
        const auto some = tl::read_direction(R"({"$format": "direction@1", "direction": {"still": 0.2, "appear": "rise_in", "rate": 30}})", "show.direction.xdef.json");
        expect(some.has_value() && some->still == 0.2 && some->appear == "rise_in" && some->rate.num == 30);
        const auto misspelt = tl::read_direction(R"({"$format": "direction@1", "direction": {"stil": 0.5}})", "show.direction.xdef.json");
        expect(!misspelt.has_value() && misspelt.error().size() == 1 && misspelt.error().front().hint.contains("still") &&
               misspelt.error().front().at == "/direction/stil")
            << (misspelt ? std::string() : misspelt.error().front().text());
        const auto backwards = tl::read_direction(R"({"$format": "direction@1", "direction": {"shortest": 3, "longest": 1}})", "show.direction.xdef.json");
        expect(!backwards.has_value()) << "the longest shorter than the shortest";
        const auto other = tl::read_direction(R"({"$format": "timeline@1", "direction": {}})", "show.direction.xdef.json");
        expect(!other.has_value()) << "another kind's file";
    };
}};

static UTest first_cuts{"timeline.first_cut", [] {
    "a shot a happening or several on top of one another; long stretches pressed; the film holds where the work went fast"_test = [] {
        const tl::Timeline cut = tl::first_cut(record(), 20, 1280, 800);
        expect(cut.width == 1280 && cut.height == 800 && cut.rate.num == 60 && cut.name == "cut");
        expect(tl::check(cut).empty()) << "a timeline that holds together";
        const auto& work = track(cut, "work");
        std::vector<std::string> names;
        std::vector<std::int64_t> lengths;
        std::vector<mlibs::time::Flicks> ins;
        for (const auto& clip : work.clips) names.push_back(clip.name), lengths.push_back(frames(cut, clip.length)), ins.push_back(clip.in);
        expect(names == std::vector<std::string>{"idle", "agent:ada, person:ana", "idle", "agent:bo", "agent:bo", "person:ana", "idle"}) << std::format("{}", names);
        // 2 s before the first: pressed to 0.3 s. The first shot: its changes at the record's pace (0.2 s), then held
        // until its 19 characters are read (63 frames in all). 3.95 s of nothing: pressed. A run of 5 s with nothing
        // to see: pressed; its end held 0.8 s over the 0.05 s of record before the next. 7.15 s at the end: pressed.
        expect(lengths == std::vector<std::int64_t>{18, 63, 18, 18, 48, 48, 18}) << std::format("{}", lengths);
        expect(ins == std::vector<mlibs::time::Flicks>{0, moment(2), moment(3.05), moment(7), moment(12), moment(12.05), moment(12.85)}) << std::format("{}", ins);
        if (work.clips.size() != 7) return;
        expect(work.clips[1].speed == 1.0 && work.clips[5].speed == 1.0) << "at the record's pace";
        expect(work.clips[0].speed > 6.6 && work.clips[4].speed < 0.07) << "pressed, and slower than the work";
        expect(cut.duration() == cut.rate.frame_time(231));
    };

    "a cut made with no places known gets the director's camera once they are"_test = [] {
        const auto blinded = [](std::vector<tl::Happening> happenings) {
            for (tl::Happening& what : happenings) what.regions.clear();
            return happenings;
        };
        std::vector<tl::Happening> seen = record();
        for (tl::Happening& what : seen) what.seen = 1;
        // Where the shots are the same with and without the places (no two joined by being on the same spot), the cut
        // framed afterwards is the cut made knowing them.
        std::vector<tl::Happening> apart = seen;
        apart.erase(apart.begin() + 2);
        const tl::Timeline cut = tl::first_cut(blinded(apart), 20, 1280, 800), known = tl::first_cut(apart, 20, 1280, 800);
        const tl::Timeline framed = tl::framed_on(cut, apart);
        expect(tl::write_timeline(cut) != tl::write_timeline(known)) << "the camera of no places stays on the whole frame";
        expect(tl::write_timeline(framed) == tl::write_timeline(known)) << "framed, the cut made knowing them:\n" << tl::write_timeline(framed);
        expect(tl::check(framed).empty());

        // Where the places would have joined two shots into one, the cut keeps its own beats and only its camera moves,
        // to what happens in each.
        const tl::Timeline more = tl::first_cut(blinded(seen), 20, 1280, 800);
        tl::Timeline moved = tl::framed_on(more, seen);
        expect(fatal(eq(moved.markers.size(), std::size_t{4})));
        const auto at = [&](tl::Timeline const& timeline, std::size_t beat, std::string_view property) {
            const mlibs::time::Flicks end = beat + 1 < timeline.markers.size() ? timeline.markers[beat + 1].at : timeline.duration();
            return track(timeline, "camera").clips.front().value(property, end - timeline.rate.frame_time(1));
        };
        expect(eq(at(moved, 0, "zoom"), 3.0) && std::abs(at(moved, 0, "x") - 1280.0 / 6) < 1e-9) << "on the title";
        expect(eq(at(moved, 1, "zoom"), 3.0)) << "and it stays for the small change in it";
        expect(eq(at(moved, 2, "zoom"), 1.0)) << "back to the whole frame for the run";
        expect(eq(at(moved, 3, "zoom"), 3.0) && at(moved, 3, "x") > 640) << "and in on the answer";
        std::erase_if(moved.tracks, [](const tl::Track& one) { return one.name == "camera"; });
        tl::Timeline rest = more;
        std::erase_if(rest.tracks, [](const tl::Track& one) { return one.name == "camera"; });
        expect(tl::write_timeline(moved) == tl::write_timeline(rest)) << "nothing else is touched";
    };

    "its camera, captions and markers are the director's: by shot"_test = [] {
        const tl::Timeline cut = tl::first_cut(record(), 20, 1280, 800);
        const auto& captions = track(cut, "captions").clips;
        expect(eq(captions.size(), std::size_t{3}) && eq(cut.markers.size(), std::size_t{3}));
        if (captions.size() != 3 || cut.markers.size() != 3) return;
        expect(eq(captions[0].name, std::string("Make the title blue")) && eq(captions[0].at, cut.rate.frame_time(18)) && frames(cut, captions[0].length) == 63);
        expect(eq(captions[1].name, std::string("Build the page")) && eq(captions[1].at, cut.rate.frame_time(99)) && frames(cut, captions[1].length) == 66);
        expect(eq(captions[2].name, std::string("Yes")) && eq(cut.markers[2].name, std::string("beat 3")) && eq(cut.markers[2].at, cut.rate.frame_time(165)));
        const auto& camera = track(cut, "camera").clips;
        if (camera.size() != 1) return;
        const auto at = [&](std::int64_t frame, std::string_view property) { return camera.front().value(property, cut.rate.frame_time(frame)); };
        expect(eq(at(0, "zoom"), 3.0) && std::abs(at(0, "x") - 1280.0 / 6) < 1e-9) << "on the first place from the start";
        expect(eq(at(164, "zoom"), 1.0)) << "back to the whole frame for the run";
        expect(eq(at(230, "zoom"), 3.0)) << "and in on the last";
    };

    "a cut at a chosen pace: as made the film is the record; as shown a change comes when the window showed it; evenly every shot is as long as the next"_test = [] {
        std::vector<tl::Happening> done{{.at = 1, .words = "one", .who = "a", .regions = {{100, 100, 40, 40}}},
                                        {.at = 2, .words = "two words here", .who = "b", .regions = {{900, 500, 40, 40}}},
                                        {.at = 20, .words = "three", .who = "a", .regions = {{500, 300, 40, 40}}}};
        done[0].shown = tl::Showing{1.5, 2};
        done[2].shown = tl::Showing{23, 24};
        expect(tl::parse_pace("real") == std::optional(tl::Pace::real) && tl::parse_pace("shown") == std::optional(tl::Pace::shown) &&
               tl::parse_pace("even") == std::optional(tl::Pace::even) && !tl::parse_pace("fast"));

        const tl::Timeline real = tl::first_cut(done, 22, 1280, 800, {}, tl::Pace::real);
        expect(tl::check(real).empty()) << std::format("{}", tl::check(real));
        for (const double at : {0.0, 0.5, 1.0, 2.0, 7.3, 19.99, 21.5}) expect(eq(tl::record_time(real, moment(at)).value_or(-1), moment(at))) << at;
        expect(eq(real.duration(), moment(22)));
        expect(eq(tl::moment_at(real, moment(1.2)).who, std::string_view("a")) && eq(tl::moment_at(real, moment(3)).who, std::string_view("b")));

        const tl::Timeline shown = tl::first_cut(done, 22, 1280, 800, {}, tl::Pace::shown);
        expect(tl::check(shown).empty()) << std::format("{}", tl::check(shown));
        expect(eq(tl::film_time(shown, moment(1)).value_or(-1), moment(1.5))) << "when it was first shown";
        expect(eq(tl::film_time(shown, moment(2)).value_or(-1), moment(2))) << "not measured: when it was made";
        expect(eq(tl::film_time(shown, moment(20)).value_or(-1), moment(23)));
        expect(eq(shown.duration(), moment(25))) << "the record's end after the last, as long after it as it was";

        const tl::Timeline even = tl::first_cut(done, 22, 1280, 800, {}, tl::Pace::even);
        expect(tl::check(even).empty()) << std::format("{}", tl::check(even));
        expect(fatal(eq(even.markers.size(), std::size_t{3})));
        const mlibs::time::Flicks beat = even.markers[1].at;
        expect(beat > 0 && even.markers[2].at == 2 * beat && even.duration() == 3 * beat) << "every beat as long as the next, nothing between";
        for (std::size_t index = 0; index < done.size(); ++index)
            expect(eq(tl::film_time(even, moment(done[index].at)).value_or(-1), even.markers[index].at)) << index;

        for (const tl::Timeline* cut : {&real, &shown, &even}) {
            const auto read = tl::read_timeline(tl::write_timeline(*cut), "paced.timeline.xdef.json");
            expect(fatal(read.has_value())) << (read ? "" : read.error().front().text());
            expect(tl::write_timeline(*read) == tl::write_timeline(*cut));
        }
    };

    "the two ways through the work: the record's time of a film moment, and back"_test = [] {
        const tl::Timeline cut = tl::first_cut(record(), 20, 1280, 800);
        const auto& work = track(cut, "work").clips;
        expect(eq(tl::film_time(cut, moment(2)).value_or(-1), cut.rate.frame_time(18))) << "the first change, as its shot starts";
        expect(eq(tl::film_time(cut, moment(7)).value_or(-1), cut.rate.frame_time(99)));
        expect(eq(tl::film_time(cut, moment(12)).value_or(-1), cut.rate.frame_time(117))) << "the run's end";
        expect(eq(tl::film_time(cut, moment(12.05)).value_or(-1), cut.rate.frame_time(165)));
        expect(eq(tl::record_time(cut, cut.rate.frame_time(48)).value_or(-1), moment(2.5))) << "at pace";
        mlibs::time::Flicks before = -1;
        std::size_t wrong = 0;
        for (const auto& clip : work)
            for (mlibs::time::Flicks film = clip.at; film < clip.end(); film += cut.rate.frame_length() / 7) {
                const auto there = tl::record_time(cut, film);
                if (!there || *there < before) { ++wrong; continue; }
                before = *there;
                const auto back = tl::film_time(cut, *there);
                // Film to record and back: the moment itself where the film is not slower than the record.
                if (!back || (clip.speed >= 1 ? *back != film : tl::record_time(cut, *back) != there)) ++wrong;
            }
        expect(eq(wrong, std::size_t{0}));
        // Record to film and back: the moment itself where the film is not faster than the record (the slowed clip).
        for (const mlibs::time::Flicks record_moment : {moment(12), moment(12) + 1, moment(12.02), moment(12.05) - 1}) {
            const auto film = tl::film_time(cut, record_moment);
            expect(film && tl::record_time(cut, *film) == std::optional(record_moment)) << record_moment;
        }
        expect(!tl::record_time(cut, cut.duration()) && !tl::record_time(cut, -1)) << "outside the film";
        expect(!tl::film_time(cut, moment(20)) && !tl::film_time(cut, -1)) << "outside the record";
        tl::Timeline edited = cut;
        auto& clips = std::ranges::find(edited.tracks, std::string("work"), &tl::Track::name)->clips;
        clips.erase(clips.begin() + 2);  // the pause between the first two shots
        expect(!tl::film_time(edited, moment(5)) && !tl::record_time(edited, cut.rate.frame_time(90))) << "a stretch cut out, and its place in the film";
        expect(tl::film_time(edited, moment(2)) == tl::film_time(cut, moment(2)));
    };

    "a burst of many changes is pressed and still watched, and says how many; one long run is pressed as a wait"_test = [] {
        const tl::Region value{900, 600, 80, 40};
        std::vector<tl::Happening> happened{{.at = 2, .lasts = 100, .who = "agent:bo", .regions = {value}, .times = 200}};
        const tl::Timeline many = tl::first_cut(happened, 110, 1280, 800);
        const auto& work = track(many, "work");
        expect(fatal(work.clips.size() >= 3u)) << work.clips.size();
        expect(work.clips[1].name == "agent:bo" && frames(many, work.clips[1].length) == 144 && work.clips[1].speed > 40) << "100 s in 2.4 s: " << frames(many, work.clips[1].length);
        const auto& words = track(many, "captions");
        expect(fatal(words.clips.size() == 1u));
        expect(words.clips[0].name == "×200") << words.clips[0].name;
        expect(frames(many, words.clips[0].length) >= 144) << "over all of it";
        happened[0].times = 1;
        const tl::Timeline one = tl::first_cut(happened, 110, 1280, 800);
        expect(frames(one, track(one, "work").clips[1].length) == 18) << "a run with nothing in it is a wait";
        expect(track(one, "captions").clips.empty());
    };

    "a happening that takes long to be seen holds the film as long as it says"_test = [] {
        auto happenings = record();
        happenings[2].seen = 2.0;  // the first shot's last
        happenings[4].seen = 0.2;  // less than the rules': the rules hold
        const tl::Timeline cut = tl::first_cut(happenings, 20, 1280, 800);
        const auto& work = track(cut, "work").clips;
        // The first shot: 12 frames of its changes at pace, then 120 held; the last as before.
        expect(eq(work.size(), std::size_t{7}) && frames(cut, work[1].length) == 132 && frames(cut, work[5].length) == 48)
            << std::format("{}", frames(cut, work[1].length));
    };

    "a moment of a cut, in any order: the record, the camera, the words and how much they are there, who"_test = [] {
        const tl::Timeline cut = tl::first_cut(record(), 20, 1280, 800);
        const auto at = [&](std::int64_t frame) { return tl::moment_at(cut, cut.rate.frame_time(frame)); };
        const tl::Moment shown = at(48);
        expect(shown.record == std::optional(moment(2.5)) && shown.speed == 1 && shown.who == "agent:ada, person:ana" && !shown.source);
        expect(shown.words == "Make the title blue" && shown.words_level == 1);
        expect(eq(shown.zoom, 3.0) && std::abs(shown.x - 1280.0 / 6) < 1e-9 && std::abs(shown.y - 800.0 / 6) < 1e-9);
        expect(at(18).words_level == 0 && at(23).words_level > 0 && at(23).words_level < 1 && at(80).words_level < 1) << "they come and go in 0.16 s";
        const tl::Moment idle = at(0);
        expect(idle.who.empty() && idle.words.empty() && idle.words_level == 0 && idle.speed > 6 && idle.record == std::optional(moment(0)));
        for (const tl::Moment& outside : {tl::moment_at(cut, -1), tl::moment_at(cut, cut.duration())})
            expect(!outside.record && outside.words.empty() && outside.x == 640 && outside.y == 400 && outside.zoom == 1);
        expect(at(48).record == shown.record && at(48).zoom == shown.zoom) << "asked again, after others";
        const tl::Region near = tl::framed(shown, 1280, 800);
        expect(near.x == 0 && near.y == 0 && std::abs(near.width - 1280.0 / 3) < 1e-9 && std::abs(near.height - 800.0 / 3) < 1e-9) << "kept inside the frame";
        const tl::Region whole = tl::framed(tl::moment_at(cut, -1), 1280, 800);
        expect(whole.x == 0 && whole.y == 0 && whole.width == 1280 && whole.height == 800);
    };

    "a design's show names what each moment shows"_test = [] {
        const tl::Timeline show = tl::direct(history(), 1280, 800);
        const tl::Moment first = tl::moment_at(show, 0);
        expect(first.source == std::optional<std::string_view>("design:site#1") && !first.record && first.who.empty() && first.words == "A page begins");
    };

    "with nothing done, the record with its long stretches pressed; with no record, nothing"_test = [] {
        const tl::Timeline nothing = tl::first_cut({}, 10, 1280, 800);
        expect(tl::check(nothing).empty() && nothing.duration() == nothing.rate.frame_time(18));
        expect(tl::first_cut({}, 0.5, 1280, 800).duration() == nothing.rate.frame_time(30));
        expect(tl::first_cut({}, 0, 1280, 800).duration() == 0);
        tl::Direction rules;
        rules.idle = 30;
        expect(tl::first_cut({}, 10, 1280, 800, rules).duration() == nothing.rate.frame_time(600)) << "nothing is long under a longer `idle`";
        const auto read = tl::read_direction(R"({"$format":"direction@1","direction":{"idle":2,"pause":0.5}})", "cut.direction.xdef.json");
        expect(read && read->idle == 2 && read->pause == 0.5);
        const auto still = tl::read_direction(R"({"$format":"direction@1","direction":{"fade":0}})", "cut.direction.xdef.json");
        expect(still && tl::first_cut(record(), 20, 1280, 800, *still).tracks[2].clips[0].fade.in == 0) << "no fade: the words there at once";
    };

    "a pure function: the same happenings and rules, the same cut to the bit — written, read back and written again"_test = [] {
        const std::string first = tl::write_timeline(tl::first_cut(record(), 20, 1280, 800));
        expect(eq(first, tl::write_timeline(tl::first_cut(record(), 20, 1280, 800))));
        auto shuffled = record();
        std::ranges::rotate(shuffled, shuffled.begin() + 3);
        expect(eq(first, tl::write_timeline(tl::first_cut(shuffled, 20, 1280, 800)))) << "by their times, not the list's order";
        const auto read = tl::read_timeline(first, "cut.timeline.xdef.json");
        expect(read.has_value()) << (read ? std::string() : read.error().front().text());
        if (read) expect(eq(tl::write_timeline(*read), first)) << "the file is the cut";
        mlibs::testing::Hash hash;
        hash.text(first);
        std::println("    timeline.first_cut {:016x}", hash.value());
        expect(eq(hash.value(), std::uint64_t{0x0d1bc90736b7d618})) << "the same on every platform (GCC, LLVM and wasm)";
    };
}};
