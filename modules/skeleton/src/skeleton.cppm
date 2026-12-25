// hanim.skeleton — skeletal animation as hanim's channels (the foundation plan's M6.4 and §9.4; D-93: hanim owns
// general animation): a skeleton (joints, their parents, the rest pose); clips whose channels are each joint's
// translation, rotation and scale, sampled at any time as a pure function of it, and compressed by ACL within an
// error said and measured; blending (a mix, a mix by joint, an added difference); root motion as a channel; the
// step that chooses the next pose as a stage that plugs in (one built in: a state machine whose states play clips or
// blend spaces, faded or gone over to by inertia); limbs, chains and heads put where they are asked to be, and feet
// that stand on the ground; and what a renderer consumes — the joints in the model's space and the skin's matrices.
//
//     auto skeleton = Skeleton::make({{"hips", -1, rest_hips}, {"spine", 0, rest_spine}});
//     auto rig = std::make_shared<Rig>(Rig{*skeleton, {walk, run}});
//     rig->clips[0].compress(rig->skeleton);                     // ACL, 0.1 mm at 3 cm from each joint
//     Character hero(rig, MachineStage(machine, *compile(*machine, *rig)));
//     hero.stage.set("speed", 3.2f);                             // the machine fades from walk to run
//     hero.step(1.0f / 60);
//     draw(hero.player.skin());                                  // joint world × inverse bind, one a joint
//
// Determinism: no contraction of a*b+c and no fast math here and in ACL (scalar, no SIMD intrinsics); a crowd
// steps its characters on any number of workers to the same bits; a character's state saves, restores and
// branches to the same bits.
export module hanim.skeleton;

export import mlibs.math;
export import hanim.core;
export import :clip;
export import :reach;
export import :standing;
export import :player;
export import :machine;
export import :matching;
export import :going;
export import :performance;
export import :flat;
