// Attention cues and idle loops defined once (hanim.core:cue): each one's course from rest and back, sampled through it,
// its defaults, options over them, and what is refused.
import std;
import mlibs.error;
import hanim.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace hanim;

namespace {

bool at_rest(const PresencePose& pose) { return pose == PresencePose{}; }

}  // namespace

static UTest cases{"hanim.cue", [] {

    "every cue leaves rest and comes back to it, and is somewhere else between"_test = [] {
        expect(eq(cue_names().size(), std::size_t{15}));
        for (const std::string_view name : cue_names()) {
            const auto made = cue(name);
            expect(made.has_value()) << std::string(name);
            if (!made) continue;
            double share = 0;
            for (std::size_t index = 0; index < made->count; ++index) share += made->legs[index].share;
            expect(std::abs(share - 1) < 1e-12) << std::format("{}: its legs are {} of a round", name, share);
            expect(at_rest(made->pose(0)) && made->opacity(0) == 1) << std::format("{} begins at rest", name);
            const PresencePose end = made->pose(1);
            // A whole turn is rest again.
            expect((at_rest(end) || (name == "spin" && end.rotation == 2 * std::numbers::pi)) && made->opacity(1) == 1) << std::format("{} ends at rest", name);
            bool away = false;
            for (int step = 1; step < 16; ++step) away = away || !at_rest(made->pose(step / 16.0)) || made->opacity(step / 16.0) < 1;
            expect(away) << std::format("{} is seen", name);
        }
    };

    "a shake goes to one side, to the other, and back; its size is an option"_test = [] {
        const auto shake = *cue("shake", {.offset = Vec2{4, 0}});
        expect(shake.pose(0.25).offset == Vec2{4, 0} && shake.pose(0.75).offset == Vec2{-4, 0} && std::abs(shake.pose(0.5).offset.x) < 1e-12);
        expect(shake.pose(0.1).offset.x > 0 && shake.pose(0.1).offset.x < 4 && shake.pose(0.9).offset.x < 0);
    };

    "a pulse at its fullest half-way, a flash gone twice, a bounce lower the second time"_test = [] {
        expect(cue("pulse")->pose(0.5).scale == Vec2{1.08, 1.08});
        const auto flash = *cue("flash");
        expect(flash.rounds == 2u && flash.opacity(0.25) == 0 && flash.opacity(0.5) == 1 && flash.opacity(0.75) == 0 && flash.duration == seconds(.6));
        const auto bounce = *cue("bounce", {.distance = 30, .ease = ease::linear});
        expect(bounce.pose(0.3).offset.y == -30 && std::abs(bounce.pose(0.8).offset.y + 10) < 1e-12);
        expect(bounce.legs[0].ease == ease::out_quad) << "thrown up and falling is what a bounce is, whatever the ease";
    };

    "a loop goes on round after round, one that ends stays at rest"_test = [] {
        const auto breathe = *cue("breathe");
        expect(breathe.loops && breathe.pose(0.25).scale == breathe.pose(3.25).scale);
        expect(!cue("nudge")->loops && at_rest(cue("nudge")->pose(1.5)));
    };

    "a recipe by its name and one number: entrances come, exits go, cues are there throughout, a line is written and unwritten"_test = [] {
        for (const std::string_view name : presence_names()) {
            const auto recipe = Recipe::named(name);
            expect(fatal(recipe.has_value())) << std::string(name);
            const RecipePose first = recipe->at(seconds(0)), last = recipe->at(recipe->duration());
            const RecipePose &rest = recipe->comes() ? last : first, &away = recipe->comes() ? first : last;
            expect(recipe->comes() != recipe->goes());
            expect(at_rest(rest.pose) && rest.opacity == 1 && rest.from == 0 && rest.to == 1) << std::format("{}: whole and in its place at its {}", name, recipe->comes() ? "end" : "start");
            expect(!at_rest(away.pose) || away.opacity == 0 || away.to - away.from == 0) << std::format("{}: elsewhere, clear or undrawn at the other", name);
        }
        for (const std::string_view name : cue_names()) {
            const auto recipe = Recipe::named(name);
            expect(fatal(recipe.has_value())) << std::string(name);
            expect(!recipe->comes() && !recipe->goes() && recipe->loops() == cue(name)->loops);
        }
        expect(Recipe::named("rise_in", 8)->at(seconds(0)).pose.offset == Vec2{0, 8});
        expect(Recipe::named("flash", 1, seconds(0.4))->at(seconds(0.2)).opacity == 0);
        const auto written = Recipe::named("write_in", 0, seconds(1));
        expect(written->at(seconds(0.5)).to == 0.5 && written->at(seconds(9)).to == 1 && Recipe::named("unwrite", 0, seconds(1))->at(seconds(0.5)).from == 0.5);
        expect(!Recipe::named("dance") && Recipe().at(seconds(1)).opacity == 1);
    };

    "what is refused: no such cue, no length, no size to come back from"_test = [] {
        expect(!cue("dance") && cue("dance").error() == PresenceError::unknown_presence);
        expect(!cue("pulse", {.duration = seconds(-1)}) && !cue("spin", {.duration = seconds(0)}));
        expect(!cue("pulse", {.scale = Vec2{0, 1}}) && !cue("flash", {.times = 0}));
        expect(!cue("shake", {.offset = Vec2{std::numeric_limits<double>::quiet_NaN(), 0}}));
    };
}};
