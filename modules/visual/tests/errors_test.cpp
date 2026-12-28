// The bridge's error codes on the error contract (mlibs.cts:errors, RC2.19): each named in its domain, saying what
// went wrong and its way out.
import std;
import hanim.render.vector;
import mlibs.cts;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

UTest cases{"hanim.visual.cts.errors", [] {
    "every error code says what went wrong and its way out"_test = [] {
        mlibs::cts::against({.subject = "hanim"}, [] {
            mlibs::cts::errors::declare("hanim@1", hanim::vector_render::VectorError::recording_failed);
        });
    };
}};
