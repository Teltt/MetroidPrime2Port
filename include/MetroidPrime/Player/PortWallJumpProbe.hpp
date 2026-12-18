#ifndef _PORTWALLJUMPPROBE
#define _PORTWALLJUMPPROBE

// AI-GENERATED: this file and PortWallJumpProbe.cpp were written by an AI assistant (Claude) as a
// temporary debugging aid. It is not part of the port's own code.
//
// Reports why the unmorphed wall jump does or does not fire: every contact the player's collision
// delivers to CPlayer::SetWallInfo, what JumpInput sees when the jump button is pressed in the air,
// the launch it computes, and whether the wallInfo latch expires before JumpInput ever reads it.
// Read-only: it takes its values as arguments and never touches player state.
// Enabled with MP2_PROBE=wj (or all). Output lines start with "[wjprobe]" on stderr.
//
// NOTE: the calls below are currently NOT in the game code (they were taken out and the probe was
// left in the tree). Put them back at the sites listed to use the probe again.
//
// Call sites in the port's own code (they carry no comment there, so find them here):
//   - src/MetroidPrime/Player/CPlayer.cpp, CPlayer::SetWallInfo: PortWallJumpProbe::Contact(...)
//     as the last statement, and CPlayer::Think: PortWallJumpProbe::Think(...) once per tick just
//     before `wallInfo.hit -= dt`. It counts how many JumpInput reads happened between a contact
//     and the latch running out, so keep it before the decrement, unconditionally.
//   - src/MetroidPrime/Player/CPlayerDynamics.cpp, CPlayer::JumpInput: PortWallJumpProbe::Input(...)
//     just before the wall-jump `if (JumpPressed(input) && wallInfo.hit ...)`, and
//     PortWallJumpProbe::Launch(...) right after that block's ApplyImpulseWR.
//   - each call is inside #ifdef TARGET_PC, and the include of this header sits beside them.
// To remove: delete this header and PortWallJumpProbe.cpp, the PORT_ONLY entry in
// tools/gen_files_cmake.py (and the matching line in files.cmake), and the calls and includes above.

#include "Kyoto/Math/CVector3f.hpp"

class CPlayer;
class CCollisionInfoList;
struct TUniqueId;

namespace PortWallJumpProbe {
// One call per CPlayer::CollidedWith that reaches SetWallInfo. `rawNormal` is the summed contact
// normal, `flatNormal` its horizontal part, `hitAfter` / `normAfter` wallInfo after the call
// (hit is the latch timer in seconds, 0 when no wall).
void Contact(const CPlayer& player, const TUniqueId& id, const CCollisionInfoList& list,
             const CVector3f& rawNormal, const CVector3f& flatNormal, bool screwWallMaterial,
             bool wallMaterial, float hitAfter, const CVector3f& normAfter);

// Every JumpInput that gets as far as the jump-state checks. `moveState` is mMovementState.
void Input(const CPlayer& player, int moveState, bool jumpPressed, float hit,
           const CVector3f& norm, const CVector3f& stickWorld);

// The wall jump has just been applied. The probe recomputes the impulse from these.
void Launch(const CVector3f& dir, float wallSpeed, const CVector3f& velocityBefore,
            float jumpImpulse, float mass);

// Once per tick from CPlayer::Think, before the latch is decremented by `dt`.
void Think(float hit, const CVector3f& norm, float dt);
} // namespace PortWallJumpProbe

#endif // _PORTWALLJUMPPROBE
