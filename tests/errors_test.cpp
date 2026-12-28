// hanim's error codes on the error contract (mlibs.cts:errors, RC2.19): each named in its domain, saying what
// went wrong and its way out. The core's, the engine's and the timeline's; the bridge to mrender's are in
// modules/visual.
import std;
import hanim.core;
import hanim.object;
import hanim.library;
import hanim.program;
import hanim.engine;
import hanim.effect;
import hanim.timeline;
import mlibs.cts;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

UTest cases{"hanim.cts.errors", [] {
    "every error code says what went wrong and its way out"_test = [] {
        mlibs::cts::against({.subject = "hanim"}, [] {
            mlibs::cts::errors::declare("hanim@1", hanim::ObjectError::invalid_path);
            mlibs::cts::errors::declare("hanim@1", hanim::MorphError::route_budget);
            mlibs::cts::errors::declare("hanim@1", hanim::ProgramError::nested_time_map);
            mlibs::cts::errors::declare("hanim@1", hanim::EngineError::constraint_cycle);
            mlibs::cts::errors::declare("hanim@1", hanim::EffectError::buffer_too_small);
        });
    };
    "the core's error codes too"_test = [] {
        mlibs::cts::against({.subject = "hanim.core"}, [] {
            mlibs::cts::errors::declare("hanim.core@1", hanim::ShapeMorphError::invalid_segment);
            mlibs::cts::errors::declare("hanim.core@1", hanim::PresenceError::invalid_ease);
        });
    };
    "the timeline's error codes too"_test = [] {
        mlibs::cts::against({.subject = "hanim.timeline"}, [] {
            mlibs::cts::errors::declare("hanim.timeline@1", hanim::timeline::EditError::unknown_step);
        });
    };
}};
