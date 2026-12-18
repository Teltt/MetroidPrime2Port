// AI-GENERATED: this file and PortWallJumpProbe.hpp were written by an AI assistant (Claude) as a
// temporary debugging aid. It is not part of the port's own code. See the header for how to
// remove it.
//
// Read-only: every value arrives as an argument from a hook in the port's code. Nothing here
// changes what the player does.

#include "MetroidPrime/Player/PortWallJumpProbe.hpp"

#include "Collision/CCollisionInfo.hpp"
#include "Collision/CCollisionInfoList.hpp"
#include "MetroidPrime/Player/CPlayer.hpp"
#include "MetroidPrime/PortProbe.hpp"
#include "MetroidPrime/TGameTypes.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>

namespace PortWallJumpProbe {
namespace {
bool Enabled() {
  static const bool enabled = PortProbe::Enabled("wj");
  return enabled;
}

bool Finite(const CVector3f& v) {
  return std::isfinite(v.GetX()) && std::isfinite(v.GetY()) && std::isfinite(v.GetZ());
}

const char* StateName(int state) {
  switch (state) {
  case NPlayer::kMS_OnGround:
    return "OnGround";
  case NPlayer::kMS_Jump:
    return "Jump";
  case NPlayer::kMS_ApplyJump:
    return "ApplyJump";
  case NPlayer::kMS_Falling:
    return "Falling";
  case NPlayer::kMS_FallingMorphed:
    return "FallingMorphed";
  default:
    return "other";
  }
}

// Ticks are counted by Think, which the player's Think calls once per tick.
int sTick = 0;
int sContacts = 0;
int sContactsWall = 0;       // contacts whose raw normal is near horizontal (|z| < 0.5)
int sContactsHit = 0;        // contacts after which wallInfo.hit was set
int sInputs = 0;
int sPresses = 0;
int sPressesInAir = 0;
int sPressesAtWall = 0;      // presses that had a live wall latch
int sLaunches = 0;
int sClears = 0;
int sClearsUnread = 0;       // latch expiries with no JumpInput read after the last contact
int sReadsSinceContact = 0;
int sLastContactTick = -1000;
int sLastPrintTick = -1000;
bool sLastPrintHit = false;
CVector3f sLastPrintNorm = CVector3f::Zero();

std::chrono::steady_clock::time_point sLastSummary = std::chrono::steady_clock::now();

void Summary() {
  const auto now = std::chrono::steady_clock::now();
  if (std::chrono::duration< double >(now - sLastSummary).count() < 1.0) {
    return;
  }
  sLastSummary = now;
  if (sContacts == 0 && sPresses == 0 && sClears == 0) {
    return;
  }
  std::fprintf(stderr,
               "[wjprobe] 1s: contacts=%d (nearHorizontal=%d, hitAfter=%d) inputs=%d presses=%d "
               "(air=%d, withWallHit=%d) launches=%d | latch expiries=%d, of which expired before "
               "any JumpInput read=%d\n",
               sContacts, sContactsWall, sContactsHit, sInputs, sPresses, sPressesInAir,
               sPressesAtWall, sLaunches, sClears, sClearsUnread);
  sContacts = sContactsWall = sContactsHit = sInputs = sPresses = sPressesInAir =
      sPressesAtWall = sLaunches = sClears = sClearsUnread = 0;
}
} // namespace

void Contact(const CPlayer& player, const TUniqueId& id, const CCollisionInfoList& list,
             const CVector3f& rawNormal, const CVector3f& flatNormal, bool screwWallMaterial,
             bool wallMaterial, float hitAfterTimer, const CVector3f& normAfter) {
  if (!Enabled()) {
    return;
  }
  const bool hitAfter = hitAfterTimer > 0.f;
  ++sContacts;
  const bool nearHorizontal = std::fabs(rawNormal.GetZ()) < 0.5f;
  if (nearHorizontal) {
    ++sContactsWall;
  }
  if (hitAfter) {
    ++sContactsHit;
    sReadsSinceContact = 0;
    sLastContactTick = sTick;
  }

  // A floor contact every tick while standing would drown the log: only print contacts that are
  // not plain floor, and only when something changed or every half second.
  const bool changed = hitAfter != sLastPrintHit ||
                       (hitAfter && CVector3f::Dot(normAfter, sLastPrintNorm) < 0.99f);
  if ((nearHorizontal || hitAfter) && (changed || sTick - sLastPrintTick >= 15)) {
    sLastPrintTick = sTick;
    sLastPrintHit = hitAfter;
    sLastPrintNorm = normAfter;
    std::fprintf(stderr,
                 "[wjprobe] contact tick=%d src=%s entries=%d raw=(%.2f %.2f %.2f) |z|=%.2f "
                 "flat=(%.2f %.2f) horizShare=%.2f mat[wall=%d screwWall=%d] -> hit=%.2fs "
                 "norm=(%.2f %.2f) | vel=(%.1f %.1f %.1f) lastVel=(%.1f %.1f %.1f)%s\n",
                 sTick, id != kInvalidUniqueId ? "actor" : "world", list.GetCount(),
                 rawNormal.GetX(), rawNormal.GetY(), rawNormal.GetZ(), std::fabs(rawNormal.GetZ()),
                 flatNormal.GetX(), flatNormal.GetY(), CVector3f::Dot(rawNormal, flatNormal),
                 wallMaterial ? 1 : 0, screwWallMaterial ? 1 : 0, hitAfterTimer, normAfter.GetX(),
                 normAfter.GetY(), player.GetVelocityWR().GetX(), player.GetVelocityWR().GetY(),
                 player.GetVelocityWR().GetZ(), player.GetLastVelocity().GetX(),
                 player.GetLastVelocity().GetY(), player.GetLastVelocity().GetZ(),
                 hitAfter && std::fabs(rawNormal.GetZ()) >= 0.5f
                     ? "  <- accepted with a steep normal"
                     : "");
    for (int i = 0; i < list.GetCount() && i < 4; ++i) {
      const CVector3f& n = list[i].GetNormalLeft();
      const CVector3f& p = list[i].GetPoint();
      std::fprintf(stderr,
                   "[wjprobe]   entry %d normalLeft=(%.2f %.2f %.2f) point=(%.2f %.2f %.2f)\n", i,
                   n.GetX(), n.GetY(), n.GetZ(), p.GetX(), p.GetY(), p.GetZ());
    }
  }
  if (!Finite(rawNormal) || !Finite(flatNormal) || !Finite(normAfter)) {
    std::fprintf(stderr,
                 "[wjprobe] NON-FINITE contact normal tick=%d raw=(%f %f %f) flat=(%f %f %f) "
                 "norm=(%f %f %f) hit=%f\n",
                 sTick, rawNormal.GetX(), rawNormal.GetY(), rawNormal.GetZ(), flatNormal.GetX(),
                 flatNormal.GetY(), flatNormal.GetZ(), normAfter.GetX(), normAfter.GetY(),
                 normAfter.GetZ(), hitAfterTimer);
  }
}

void Input(const CPlayer& player, int moveState, bool jumpPressed, float hit,
           const CVector3f& norm, const CVector3f& stickWorld) {
  if (!Enabled()) {
    return;
  }
  ++sInputs;
  if (hit > 0.f) {
    ++sReadsSinceContact;
  }
  if (!Finite(player.GetVelocityWR())) {
    std::fprintf(stderr, "[wjprobe] player velocity is NOT FINITE: (%f %f %f)\n",
                 player.GetVelocityWR().GetX(), player.GetVelocityWR().GetY(),
                 player.GetVelocityWR().GetZ());
  }
  if (jumpPressed) {
    ++sPresses;
    const bool inAir = moveState == NPlayer::kMS_Jump || moveState == NPlayer::kMS_ApplyJump ||
                       moveState == NPlayer::kMS_Falling;
    if (inAir) {
      ++sPressesInAir;
    }
    if (hit > 0.f) {
      ++sPressesAtWall;
    }
    // Plain ground jumps away from walls are not interesting.
    if (inAir || hit > 0.f) {
      const float alongNorm = CVector3f::Dot(stickWorld, norm);
      // Mirrors the condition in JumpInput as of this edit: latch, stick not into the wall, spinJump.
      const bool wouldFire = hit > 0.f && alongNorm >= 0.f && player.spinJump;
      std::fprintf(stderr,
                   "[wjprobe] jump pressed tick=%d state=%s pos=(%.1f %.1f %.1f) hit=%.2fs "
                   "norm=(%.2f %.2f) stick=(%.2f %.2f) stick.norm=%.2f spinJump=%d "
                   "vel=(%.1f %.1f %.1f) lastContact=%d ticks ago, JumpInput reads since "
                   "contact=%d -> %s",
                   sTick, StateName(moveState), player.GetTranslation().GetX(),
                   player.GetTranslation().GetY(), player.GetTranslation().GetZ(), hit,
                   norm.GetX(), norm.GetY(), stickWorld.GetX(), stickWorld.GetY(), alongNorm,
                   player.spinJump ? 1 : 0, player.GetVelocityWR().GetX(),
                   player.GetVelocityWR().GetY(), player.GetVelocityWR().GetZ(),
                   sTick - sLastContactTick, sReadsSinceContact,
                   wouldFire ? "wall jump condition TRUE (hit > 0, stick.norm >= 0, spinJump)"
                             : "wall jump condition false:");
      if (!wouldFire) {
        if (hit <= 0.f) {
          std::fprintf(stderr, " [no wall latch: wallInfo.hit is %.2f]", hit);
        } else {
          std::fprintf(stderr, " [%s]",
                       alongNorm < 0.f ? "stick is pointing into the wall (stick.norm < 0)"
                                       : "spinJump is false (she fired, or took off without speed)");
        }
      }
      if (wouldFire && moveState == NPlayer::kMS_OnGround) {
        std::fprintf(stderr, " [on the ground: this wall jump is not gated on being airborne]");
      }
      std::fprintf(stderr, "\n");
    }
  }
  Summary();
}

void Launch(const CVector3f& dir, float wallSpeed, const CVector3f& velocityBefore,
            float jumpImpulse, float mass) {
  if (!Enabled()) {
    return;
  }
  ++sLaunches;
  const CVector3f impulse(dir.GetX() * wallSpeed - velocityBefore.GetX(),
                          dir.GetY() * wallSpeed - velocityBefore.GetY(),
                          jumpImpulse - velocityBefore.GetZ());
  std::fprintf(stderr,
               "[wjprobe] LAUNCH tick=%d dir=(%.2f %.2f) wallSpeed=%.2f velBefore=(%.1f %.1f %.1f) "
               "jumpImpulse=%.2f mass=%.1f => target velocity (%.1f %.1f %.1f)%s\n",
               sTick, dir.GetX(), dir.GetY(), wallSpeed, velocityBefore.GetX(),
               velocityBefore.GetY(), velocityBefore.GetZ(), jumpImpulse, mass,
               dir.GetX() * wallSpeed, dir.GetY() * wallSpeed, jumpImpulse,
               (Finite(dir) && std::isfinite(wallSpeed) && Finite(impulse))
                   ? ""
                   : "  <- NON-FINITE values going into the impulse");
}

void Think(float hit, const CVector3f& norm, float dt) {
  if (!Enabled()) {
    return;
  }
  ++sTick;
  // The latch runs out this tick: was it ever read by a JumpInput after its last refresh?
  if (hit > 0.f && hit - dt <= 0.f) {
    ++sClears;
    if (sReadsSinceContact == 0) {
      ++sClearsUnread;
      if (sClearsUnread <= 3 || sClearsUnread % 60 == 0) {
        std::fprintf(stderr,
                     "[wjprobe] wallInfo latch expired tick=%d norm=(%.2f %.2f) with NO JumpInput "
                     "read since the last contact (count this second: %d). If this repeats the "
                     "latch is shorter than the gap between the collision and the next input.\n",
                     sTick, norm.GetX(), norm.GetY(), sClearsUnread);
      }
    }
  }
  Summary();
}
} // namespace PortWallJumpProbe
