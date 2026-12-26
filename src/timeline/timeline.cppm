// hanim.timeline — the timeline every editor shares (D-86): a video
// editor's, a sequencer's, an animation editor's, gongfu.studio's.
//
// Time is exact: flicks, 1/705,600,000 of a second, which every common frame
// rate (24, 25, 30, 48, 50, 60, 90, 100, 120 and the NTSC 1000/1001 ones)
// and sample rate (44.1, 48, 96 kHz) divides — a frame or a sample is a whole
// number of them, so an edit never drifts and two machines agree.
//
//   :model  time, tracks, clips, keyed properties, markers; what plays when
//   :markers the marker track: markers by kind, found by time, steps aligned to them (HA6)
//   :edit   changes made of three steps, each change giving back its inverse
//   :file   a timeline's JSON read (every problem at its place), written back
//           and written back as itself
//   :direct a show's timeline directed from what each step of a history
//           changed (FE4): a pure function, its rules data (`direction@1`)
//   :define the kinds a data module imports from "hanim/define" and their
//           TypeScript declarations
export module hanim.timeline;

export import :model;
export import :markers;
export import :edit;
export import :file;
export import :direct;
export import :define;
