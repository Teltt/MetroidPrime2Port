#include "MetroidPrime/Cameras/CFirstPersonCamera.hpp"

#include "Kyoto/Audio/CSfxManager.hpp"
#include "Kyoto/Math/CMath.hpp"
#include "Kyoto/Math/CQuaternion.hpp"
#include "Kyoto/Math/CRelAngle.hpp"
#include "Kyoto/Math/CTransform4f.hpp"
#include "Kyoto/Math/CUnitVector3f.hpp"
#include "Kyoto/Math/CVector2f.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "Kyoto/Math/CloseEnough.hpp"
#include "Kyoto/Particles/CGenDescription.hpp"
#include "MetroidPrime/CCameraManager.hpp"
#include "MetroidPrime/CMain.hpp"
#include "MetroidPrime/CStateManager.hpp"
#include "MetroidPrime/Player/CPlayer.hpp"
#include "MetroidPrime/Player/CPlayerCameraBob.hpp"
#include "MetroidPrime/Player/CPlayerReticle.hpp"
#include "MetroidPrime/Player/CPlayerState.hpp"
#include "MetroidPrime/ScriptObjects/CHUDBillboardEffect.hpp"
#include "MetroidPrime/ScriptObjects/CScriptCameraPitch.hpp"
#include "MetroidPrime/ScriptObjects/CScriptGrapplePoint.hpp"
#include "MetroidPrime/ScriptObjects/CScriptWater.hpp"
#include "MetroidPrime/TCastTo.hpp"
#include "MetroidPrime/Tweaks/CTweakPlayer.hpp"
#include "MetroidPrime/Tweaks/CTweakPlayerControls.hpp"
#include "MetroidPrime/CPhysicsActor.hpp"
#include "MetroidPrime/CCollisionActor.hpp"
#include "MetroidPrime/CGameCollision.hpp"
#include "WorldFormat/CMetroidAreaCollider.hpp"
#include "Collision/CCollidableSphere.hpp"
#include "Collision/CCollisionInfo.hpp"
#include "Collision/CMaterialFilter.hpp"
#include "Collision/CRayCastResult.hpp"
#include "MetroidPrime/Player/CPlayerReticle.hpp"
#include <cmath>

#ifdef TARGET_PC
#include "port_mouse.h"

namespace {
// MP1 #169: the pitch an empty lock-on holds under direct aim, taken from the view when it began.
// Stored as the view's rise and level length.
bool sPortLockPitchHeld = false;
float sPortLockPitchSin = 0.f;
float sPortLockPitchCos = 1.f;
} // namespace
#endif

CFirstPersonCamera::CFirstPersonCamera(const TUniqueId& uid, const CTransform4f& xf,
                                       TUniqueId watchedId, float orbitCameraSpeed, float fov,
                                       float nearZ, float farZ, float aspect, int index,
                                       int controllerIdx)
: CGameCamera(uid, rstl::string_l("First Person Camera"),
              CEntityInfo(kInvalidAreaId, NullConnectionList, true), xf, fov, nearZ, farZ, aspect,
              watchedId, index, controllerIdx)
, mOrbitCameraSpeed(orbitCameraSpeed)
, mLockCamera(false)
, mGunFollowXf(xf)
, mPitch(0.f)
, mPitchId(kInvalidUniqueId)
, mPitchTransitionTimer(0.f)
, mPendingFluidId(kInvalidUniqueId)
, mCloseInVec(CVector3f::Zero())
, mCloseInTimer(0.f)
, mInitialFov(fov)
, mDeferBallTransitionProcessing(false)
, mFluidEffectsPending(false) {}

CFirstPersonCamera::~CFirstPersonCamera() {}

void CFirstPersonCamera::ProcessInput(const CFinalInput& input, CStateManager& mgr) {}

void CFirstPersonCamera::UpdateElevation(CStateManager& mgr) {
  mPitch = 0.f;
  if (GetCameraManager(mgr).IsInCinematicCamera()) {
    return;
  }
  CPlayer* player =
      TCastToPtr< CPlayer >(const_cast< CEntity* >(mgr.GetObjectById(GetWatchedObject())));
  if (player && mPitchId != kInvalidUniqueId) {
    if (CScriptCameraPitch* pitch =
            TCastToPtr< CScriptCameraPitch >(const_cast< CEntity* >(mgr.GetObjectById(mPitchId)))) {
      mPitch = CRelAngle::FromDegrees(pitch->GetPitch(player->GetTransform())).AsRadians();
    }
  }
}

void CFirstPersonCamera::UpdateTransform(CStateManager& mgr, float dt) {
  if (gpMain->IsMaxSpeed()) {
    return;
  }
  CPlayer* player = TCastToPtr< CPlayer >(mgr.ObjectById(GetWatchedObject()));
  if (player == nullptr) {
    SetTransform(CTransform4f::Identity());
    return;
  }

  CTweakPlayer* tweak = player->GetTweakPlayer();
  const CTransform4f playerXf = player->GetTransform();
  float sinPitch = sinf(mPitch);
  sinPitch = CMath::Limit(sinPitch, 1.f);
  float cosPitch = cosf(mPitch);
  cosPitch = CMath::Limit(cosPitch, 1.f);
  CVector3f lookDir = playerXf.Rotate(CVector3f(0.f, cosPitch, sinPitch));
#ifndef TARGET_PC
  if (player->IsInFreeLook()) {
    const float freeLookPitch = player->GetFreeLookAngleX();
    float angle = mPitch + freeLookPitch;
    if (!CMath::IsEpsilon(freeLookPitch, 0.f, 0.00001f)) {
      if (freeLookPitch > 0.f) {
        angle = (tweak->GetVerticalFreeLookAngleVel() - mPitch) *
                    (freeLookPitch / tweak->GetVerticalFreeLookAngleVel()) +
                mPitch;
      } else {
        angle = (mPitch + tweak->GetVerticalFreeLookAngleVel()) *
                    (freeLookPitch / tweak->GetVerticalFreeLookAngleVel()) +
                mPitch;
      }
    }
    const float maxAngle = tweak->GetVerticalFreeLookAngleVel();
    if (CMath::AbsF(angle) > maxAngle) {
      angle = maxAngle * CMath::Sign(angle);
    }
    CVector3f freeLookDir(sinf(-player->GetFreeLookAngleZ()) * cosf(angle),
                          cosf(-player->GetFreeLookAngleZ()) * cosf(angle), sinf(angle));
    if (player->GetTweakPlayerControls()->GetFreeLookTurnsPlayer()) {
      freeLookDir[kDX] = 0.f;
      if (!close_enough(freeLookDir, CVector3f::Zero())) {
        freeLookDir.Normalize();
      }
    }
    lookDir = playerXf.Rotate(freeLookDir);
  }
#endif

#ifdef TARGET_PC
  // Mouse aim replaces the view direction outright, and does not go through the free-look
  // clamps above (the mouse is not a stick, and the retail limits on the C-stick's travel
  // would cap it). The body has already been turned to the same yaw by CPlayer::UpdateMouseAim,
  // so the two agree; while something else owns the view, track that direction instead. The
  // touch overlay's drag-to-aim is the same source through the same state, so it asks the
  // same question here - without this the body would turn and the view would not follow.
  const bool portLockPitch = player->PortEmptyLockKeepsPitch();
  if (portLockPitch && !sPortLockPitchHeld) {
    CVector3f forward = GetTransform().GetForward();
    if (forward.IsMagnitudeSafe()) {
      forward.Normalize();
      sPortLockPitchSin = forward.GetZ();
      forward[kDZ] = 0.f;
      sPortLockPitchCos = forward.Magnitude();
    } else {
      sPortLockPitchSin = 0.f;
      sPortLockPitchCos = 1.f;
    }
  }
  sPortLockPitchHeld = portLockPitch;
  if ((PortMouse::Enabled() || PortMouse::StickEnabled() || PortMouse::TouchEnabled()) &&
      !portLockPitch) {
    if (PortMouse::Aiming() && PortMouse::Initialized()) {
      const float aimYaw = PortMouse::Yaw();
      const float aimPitch = PortMouse::Pitch();
      lookDir = CVector3f(sinf(-aimYaw) * cosf(aimPitch), cosf(-aimYaw) * cosf(aimPitch),
                          sinf(aimPitch));
    } else {
      PortMouse::Synchronize(lookDir.GetX(), lookDir.GetY(), lookDir.GetZ());
    }
  }
#endif

  CVector3f eyePos = player->GetEyePosition();
  if (mCloseInTimer > 0.f) {
    eyePos += CMath::Clamp(0.f, mCloseInTimer / 2.f, 1.f) * mCloseInVec;
    CPlayerCameraBob* bob = player->CameraBobObject();
    bob->ResetCameraBobTime();
    bob->SetCameraBobTransform(CTransform4f::Identity());
  }

#ifndef TARGET_PC
  switch (player->GetOrbitState()) {
  case CPlayer::kOS_OrbitObject:
  case CPlayer::kOS_ForcedOrbitObject: {
    const CActor* actor = TCastToConstPtr< CActor >(mgr.GetObjectById(player->GetOrbitTargetId()));
    if (actor != nullptr && actor->GetMaterialList().HasMaterial(kMT_Orbit)) {
      CVector3f orbitDir = player->GetOrbitPoint() - eyePos;
      if (orbitDir.IsMagnitudeSafe()) {
        orbitDir.Normalize();
      }
      lookDir = orbitDir;
    } else {
      lookDir = player->GetOrbitPoint() - eyePos;
    }
    break;
  }
  case CPlayer::kOS_OrbitPoint:
  case CPlayer::kOS_OrbitCarcass:
    if (!player->IsLookButtonHeld()) {
      lookDir = player->GetOrbitPoint() - eyePos;
#ifdef TARGET_PC
      // MP1 #169: yaw follows the orbit point, the pitch stays where the lock began.
      if (portLockPitch && player->GetOrbitState() == CPlayer::kOS_OrbitPoint) {
        CVector3f flatDir = lookDir;
        flatDir[kDZ] = 0.f;
        if (flatDir.IsMagnitudeSafe()) {
          flatDir.Normalize();
          lookDir = CVector3f(flatDir.GetX() * sPortLockPitchCos,
                              flatDir.GetY() * sPortLockPitchCos, sPortLockPitchSin);
        }
      }
#endif
    }
    break;
  case CPlayer::kOS_NoOrbit:
    if (player->GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
        !player->IsInFreeLook() && mPitchId == kInvalidUniqueId
#ifdef TARGET_PC
        // The mouse is not a stick: do not drag the view down for a jump or a fall.
        && !(PortMouse::Aiming() && PortMouse::Initialized())
#endif
    ) {
      if (player->GetJumpCameraTimer() > 0.f) {
        float t = (player->GetJumpCameraTimer() - tweak->GetJumpCameraPitchDownStart()) /
                  tweak->GetJumpCameraPitchDownFull();
        t = CMath::Clamp(0.f, t, 1.f);
        float angle = t * tweak->GetJumpCameraPitchDownAngle();
        angle += mPitch;
        lookDir = CVector3f(0.f, cosf(angle), -sinf(angle));
        lookDir = playerXf.Rotate(lookDir);
      } else if (player->GetFallCameraTimer() > 0.f) {
        float t = (player->GetFallCameraTimer() - tweak->GetFallCameraPitchDownStart()) /
                  tweak->GetFallCameraPitchDownFull();
        t = CMath::Clamp(0.f, t, 1.f);
        const float angle = t * tweak->GetFallCameraPitchDownAngle();
        lookDir = CVector3f(0.f, cosf(angle), -sinf(angle));
        lookDir = playerXf.Rotate(lookDir);
      }
    }
    break;
  case CPlayer::kOS_Grapple:
  default:
    break;
  }
#endif

  if (lookDir.IsMagnitudeSafe()) {
    lookDir.Normalize();
  }
  CQuaternion gunRotation = CQuaternion::NoRotation();
  CTransform4f gunXf = mGunFollowXf;
#ifdef TARGET_PC
  if (portLockPitch) {
    // The aim follows the held view, so releasing the lock hands it back without a snap.
    PortMouse::Synchronize(lookDir.GetX(), lookDir.GetY(), lookDir.GetZ());
    gunXf = CTransform4f::LookAt(CVector3f::Zero(), lookDir);
  } else if (PortMouse::Aiming() && PortMouse::Initialized()) {
    // Pixel deltas get no controller-style easing, and the gun-follow basis lands in the same
    // tick as the camera, so the view is immediate and the shot goes where the crosshair is.
    gunXf = CTransform4f::LookAt(CVector3f::Zero(), lookDir);
  } else
#endif
  if (!player->IsInFreeLook()) {
    switch (player->GetOrbitState()) {
    default: {
      CVector3f gunFront = mGunFollowXf.GetForward();
      gunFront[kDZ] = 0.f;
      if (gunFront.IsMagnitudeSafe()) {
        gunFront.Normalize();
      }
      CVector3f flatLookDir = lookDir;
      flatLookDir[kDZ] = 0.f;
      if (flatLookDir.IsMagnitudeSafe()) {
        flatLookDir.Normalize();
      }
      const CQuaternion yawRotation =
          CQuaternion::LookAt(gunFront, flatLookDir, CRelAngle::FromRadians(M_2PIF));
      gunXf = yawRotation.BuildTransform4f() * mGunFollowXf.GetRotation();
      CVector3f newFront = gunXf.GetForward();
      if (newFront.IsMagnitudeSafe()) {
        newFront.Normalize();
      }
      float angularStep = dt * tweak->GetFirstPersonCameraSpeed();
      if (mPitchTransitionTimer > 0.f) {
        angularStep *= 0.2f;
      }
      float angle = CMath::Limit(CVector3f::Dot(newFront, lookDir), 1.f);
      const float t = CMath::Clamp(0.f, acosf(angle) / angularStep, 1.f);
      gunRotation = CQuaternion::LookAt(newFront, lookDir, CRelAngle::FromRadians(angularStep * t));
      break;
    }
    case CPlayer::kOS_Grapple: {
      CVector3f gunFront = mGunFollowXf.GetForward();
      gunFront[kDZ] = 0.f;
      if (gunFront.IsMagnitudeSafe()) {
        gunFront.Normalize();
      }
      CVector3f flatLookDir = lookDir;
      flatLookDir[kDZ] = 0.f;
      if (flatLookDir.IsMagnitudeSafe()) {
        flatLookDir.Normalize();
      }
      const CQuaternion yawRotation =
          CQuaternion::LookAt(gunFront, flatLookDir, CRelAngle::FromRadians(M_2PIF));
      gunXf = yawRotation.BuildTransform4f() * mGunFollowXf.GetRotation();
      CVector3f newFront = gunXf.GetForward();
      if (newFront.IsMagnitudeSafe()) {
        newFront.Normalize();
      }
      const float angularStep = dt * tweak->GetGrappleCameraSpeed();
      float angle = CMath::Limit(CVector3f::Dot(newFront, lookDir), 1.f);
      const float t = CMath::Clamp(0.f, acosf(angle) / angularStep, 1.f);
      gunRotation = CQuaternion::LookAt(newFront, lookDir, CRelAngle::FromRadians(angularStep * t));
      break;
    }
    case CPlayer::kOS_OrbitPoint:
    case CPlayer::kOS_OrbitCarcass: {
      CVector3f gunFront = mGunFollowXf.GetForward();
      gunFront[kDZ] = 0.f;
      if (gunFront.IsMagnitudeSafe()) {
        gunFront.Normalize();
      }
      CVector3f flatLookDir = lookDir;
      flatLookDir[kDZ] = 0.f;
      if (flatLookDir.IsMagnitudeSafe()) {
        flatLookDir.Normalize();
      }
      const CQuaternion yawRotation =
          CQuaternion::LookAt(gunFront, flatLookDir, CRelAngle::FromRadians(M_2PIF));
      gunXf = yawRotation.BuildTransform4f() * mGunFollowXf.GetRotation();
      CVector3f newFront = gunXf.GetForward();
      if (newFront.IsMagnitudeSafe()) {
        newFront.Normalize();
      }
      float angularStep = dt * tweak->GetOrbitCameraSpeed() * 0.25f;
      if (player->GetPlayerState()->GetCurrentVisor() == CPlayerState::kPV_Scan) {
        angularStep = dt * tweak->GetScanCameraSpeed();
      }
      float angle = CMath::Limit(CVector3f::Dot(newFront, lookDir), 1.f);
      const float t = CMath::Clamp(0.f, acosf(angle) / angularStep, 1.f);
      gunRotation = CQuaternion::LookAt(newFront, lookDir, CRelAngle::FromRadians(angularStep * t));
      break;
    }
    case CPlayer::kOS_ForcedOrbitObject:
    case CPlayer::kOS_OrbitObject: {
      CVector3f gunFront = mGunFollowXf.GetForward();
      if (gunFront.IsMagnitudeSafe()) {
        gunFront.Normalize();
      }
      float angularStep = dt * tweak->GetOrbitCameraSpeed();
      if (player->GetPlayerState()->GetCurrentVisor() == CPlayerState::kPV_Scan) {
        angularStep = dt * tweak->GetScanCameraSpeed();
      }
      float angle = CMath::Limit(CVector3f::Dot(gunFront, lookDir), 1.f);
      float t = CMath::Clamp(0.f, acosf(angle) / angularStep, 1.f);
      if (angle > 0.9999f || mLockCamera || player->GetOrbitLockAcquired()) {
        gunRotation = CQuaternion::LookAt(gunFront, lookDir, CRelAngle::FromRadians(M_2PIF));
      } else {
        gunRotation =
            CQuaternion::LookAt(gunFront, lookDir, CRelAngle::FromRadians(angularStep * t));
      }

      const CScriptGrapplePoint* grapple =
          TCastToConstPtr< CScriptGrapplePoint >(mgr.GetObjectById(player->GetOrbitTargetId()));
      if (grapple != nullptr && player->GetFallCameraTimer() > 0.f) {
        CVector3f flatGunFront = mGunFollowXf.GetForward();
        flatGunFront[kDZ] = 0.f;
        if (flatGunFront.IsMagnitudeSafe()) {
          flatGunFront.Normalize();
        }
        CVector3f flatLookDir = lookDir;
        flatLookDir[kDZ] = 0.f;
        if (flatLookDir.IsMagnitudeSafe()) {
          flatLookDir.Normalize();
        }
        const CQuaternion yawRotation =
            CQuaternion::LookAt(flatGunFront, flatLookDir, CRelAngle::FromRadians(M_2PIF));
        gunXf = yawRotation.BuildTransform4f() * mGunFollowXf.GetRotation();
        CVector3f newFront = gunXf.GetForward();
        if (newFront.IsMagnitudeSafe()) {
          newFront.Normalize();
        }
        // Retail evaluates this interpolation even though it uses a full rotation below.
        float grappleDt = dt * tweak->GetGrappleCameraSpeed();
        float grappleAngle = CMath::Limit(CVector3f::Dot(newFront, lookDir), 1.f);
        float grappleT = acosf(grappleAngle) / grappleDt;
        t = CMath::Clamp(0.f, grappleT, 1.f);
        gunRotation = CQuaternion::LookAt(newFront, flatLookDir, CRelAngle::FromRadians(M_2PIF));
      }
      break;
    }
    }
  } else {
    CVector3f gunFront = mGunFollowXf.GetForward();
    gunFront[kDZ] = 0.f;
    if (gunFront.IsMagnitudeSafe()) {
      gunFront.Normalize();
    }
    CVector3f flatLookDir = lookDir;
    flatLookDir[kDZ] = 0.f;
    if (flatLookDir.IsMagnitudeSafe()) {
      flatLookDir.Normalize();
    }
    const CQuaternion yawRotation =
        CQuaternion::LookAt(gunFront, flatLookDir, CRelAngle::FromRadians(M_2PIF));
    gunXf = yawRotation.BuildTransform4f() * mGunFollowXf.GetRotation();
    CVector3f newFront = gunXf.GetForward();
    if (newFront.IsMagnitudeSafe()) {
      newFront.Normalize();
    }
    const float angularStep = dt * tweak->GetFreeLookSpeed();
    float angle = CMath::Limit(CVector3f::Dot(newFront, lookDir), 1.f);
    if (CMath::AbsF(angle) < 0.999999f) {
      const float damping =
          CMath::EaseInOut(1.f - angle, CMath::kET_Quadratic, 0.f, 0.8f, 0.4f, 2.f, 4.f);
      gunRotation =
          CQuaternion::LookAt(newFront, lookDir, CRelAngle::FromRadians(angularStep * damping));
    }
  }

  CPlayerCameraBob* bob = player->CameraBobObject();
  CTransform4f bobXf = bob->GetCameraBobTransformation();
  if (player->GetMorphballTransitionState() == CPlayer::kMS_Morphed ||
      player->GetOrbitState() == CPlayer::kOS_Grapple ||
      player->GetGrappleState() != CPlayer::kGS_None ||
      mgr.GetGameState() == CStateManager::kGS_SoftPaused ||
      GetCameraManager(mgr).IsInCinematicCamera() || mCloseInTimer > 0.f) {
    bobXf = CTransform4f::Identity();
    bob->SetCameraBobTransform(bobXf);
  }
  mGunFollowXf = gunRotation.BuildTransform4f() * gunXf;
#ifdef TARGET_PC
  SetTransform(mGunFollowXf);
  mGunFollowXf.SetTranslation(eyePos);
  SetTranslation(eyePos);
#else
  SetTransform(mGunFollowXf * bobXf.GetRotation());
  mGunFollowXf.SetTranslation(eyePos);
  SetTranslation(eyePos + player->GetTransform().Rotate(bobXf.GetTranslation()));
#endif
  mGunFollowXf.Orthonormalize();
}

void CFirstPersonCamera::PreThink(float dt, CStateManager& mgr) {}

void CFirstPersonCamera::Render(const CStateManager& mgr) const {}

void CFirstPersonCamera::Reset(const CTransform4f& xf, CStateManager& mgr) {
  SetTransform(xf);
  #ifdef TARGET_PC
  springArm.Reset(xf, mgr);
  #endif
  SetTranslation(GetPlayer(mgr).GetEyePosition());
  mGunFollowXf = GetTransform();
  mPitchId = kInvalidUniqueId;
  mPitchTransitionTimer = 0.f;
}

void CFirstPersonCamera::SkipCinematic() {
  mCloseInVec = CVector3f::Zero();
  mCloseInTimer = 0.f;
}

void CFirstPersonCamera::Think(float dt, CStateManager& mgr) {
  CPlayer* player = TCastToPtr< CPlayer >(mgr.ObjectById(GetWatchedObject()));
  if (!player || (player && player->GetHealthInfo()->GetHP() <= 0.f)) {
        PortMouse::sReticle.Reset(mgr);
    return;
  }
  if (mFluidEffectsPending) {
    UpdateFluidEffects(mgr);
    mFluidEffectsPending = false;
  }
  if (!mDeferBallTransitionProcessing) {
    if (player->GetMorphballTransitionState() == CPlayer::kMS_Morphed) {
      if (player->GetCameraState() != CPlayer::kCS_Spawned) {
        PortMouse::sReticle.Reset(mgr);
        return;

      }
      SetTransform(player->CreateTransformFromMovementDirection());
      SetTranslation(player->GetEyePosition());
        PortMouse::sReticle.Reset(mgr);
      return;
    }
    if (player->GetMorphballTransitionState() != CPlayer::kMS_Unmorphed) {
      if (player->GetMorphballTransitionState() != CPlayer::kMS_Unmorphing ||
          !CMath::IsEpsilon(player->GetMorphBallTransitionFactor(), 1.f, 0.00001f)) {
        PortMouse::sReticle.Reset(mgr);
        return;
      }
    }
  } else {
    mDeferBallTransitionProcessing = false;
  }
  if (mPitchTransitionTimer > 0.f) {
    mPitchTransitionTimer -= dt;
  }
  const CTransform4f previous = GetTransform();
  UpdateElevation(mgr);
  UpdateTransform(mgr, dt);
  #ifdef TARGET_PC
    springArm.physics_process(dt, mgr);
    SetTransform(springArm.child_transform);
	PortMouse::sReticle.PhysicsProcess(mgr,dt);
  #endif
  //SetTransform(ValidateCameraTransform(GetTransform(), previous, dt));
  if (mCloseInTimer > 0.f) {
    mCloseInTimer -= dt;
  }
  if (player->GetTurretState() == CPlayer::kTS_Entering) {
    CTransform4f turret = player->GetTurretTransform(mgr);
    const float t = 1.f - CMath::Clamp(0.f, player->GetTurretTimer() / 0.5f, 1.f);
    turret.SetTranslation(turret.GetTranslation() +
                          t * (GetTranslation() - turret.GetTranslation()));
    SetTransform(turret);
  } else if (player->GetTurretState() == CPlayer::kTS_Active) {
    SetTransform(player->GetTurretTransform(mgr));
  }
  CActor::Think(dt, mgr);
}

const CTransform4f& CFirstPersonCamera::GetGunFollowTransform() const { return mGunFollowXf; }

void CFirstPersonCamera::AcceptScriptMsg(CStateManager& mgr, const CScriptMsg& msg) {
  CGameCamera::AcceptScriptMsg(mgr, msg);
  switch (msg.GetMessage()) {
  case kSM_AreaLoaded:
    mPitchId = kInvalidUniqueId;
    break;
  default:
    break;
  }
}

CVector3f CFirstPersonCamera::GetScanObjectIndicatorPosition(const CStateManager& mgr) const {
  return GetTranslation() + 5.f * GetTransform().GetForward();
}

void CFirstPersonCamera::UnkVtable84(TUniqueId fluidId, CStateManager& mgr) {}

void CFirstPersonCamera::UnkVtable88(TUniqueId fluidId, CStateManager& mgr) {
  mFluidEffectsPending = true;
  mPendingFluidId = fluidId;
}

void CFirstPersonCamera::UpdateFluidEffects(CStateManager& mgr) {
  const CScriptWater* water = TCastToConstPtr< CScriptWater >(mgr.GetObjectById(mPendingFluidId));
  if ((GetPlayer(mgr).GetMorphballTransitionState() == CPlayer::kMS_Unmorphing ||
       GetPlayer(mgr).GetMorphballTransitionState() == CPlayer::kMS_Morphed) &&
      water) {
    // The original checks the visor effect before using the unmorph effect here.
    if (water->GetVisorRunoffEffect()) {
      mgr.AddObject(rs_new CHUDBillboardEffect(
          rstl::optional_object< TToken< CGenDescription > >(*water->GetUnmorphVisorRunoffEffect()),
          rstl::optional_object_null(), mgr.AllocateUniqueId(), true, rstl::string_l("WaterSheets"),
          CHUDBillboardEffect::GetNearClipDistance(mgr, GetControllerNumber()),
          CHUDBillboardEffect::GetScaleForPOV(mgr), GetControllerNumber(), CColor::White(),
          CVector3f::One(), CVector3f::Zero(), false));
    }
    Player(mgr).ApplySubmergedPitchBend(CSfxManager::SfxStart(
        water->GetUnmorphVisorRunoffSfx(), 127, GetPlayer(mgr).GetSoundPan(CPlayer::kMSP_4),
        CSfxManager::kAllAreas, false, false, CSfxManager::kMedPriority));
  }
  if (GetPlayer(mgr).GetMorphballTransitionState() == CPlayer::kMS_Unmorphed && water) {
    if (water->GetVisorRunoffEffect()) {
      mgr.AddObject(rs_new CHUDBillboardEffect(
          rstl::optional_object< TToken< CGenDescription > >(*water->GetVisorRunoffEffect()),
          rstl::optional_object_null(), mgr.AllocateUniqueId(), true, rstl::string_l("WaterSheets"),
          CHUDBillboardEffect::GetNearClipDistance(mgr, GetControllerNumber()),
          CHUDBillboardEffect::GetScaleForPOV(mgr), GetControllerNumber(), CColor::White(),
          CVector3f::One(), CVector3f::Zero(), false));
    }
    Player(mgr).ApplySubmergedPitchBend(CSfxManager::SfxStart(
        water->GetVisorRunoffSfx(), 127, GetPlayer(mgr).GetSoundPan(CPlayer::kMSP_4),
        CSfxManager::kAllAreas, false, false, CSfxManager::kMedPriority));
  }
  mPendingFluidId = kInvalidUniqueId;
}

void CFirstPersonCamera::SetScriptPitchId(TUniqueId uid) {
  mPitchId = uid;
  mPitchTransitionTimer = 1.f;
}
/**************************************************************************/
/*  spring_arm_3d.cpp                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/


float SpringArm3D::get_length() const {
	return spring_length;
}

void SpringArm3D::set_length(float p_length) {


	spring_length = p_length;
}




void SpringArm3D::set_mask(uint32_t p_mask) {
	mask = p_mask;
}

uint32_t SpringArm3D::get_mask() {
	return mask;
}

float SpringArm3D::get_margin() {
	return margin;
}

void SpringArm3D::set_margin(float p_margin) {
	margin = p_margin;
}



float SpringArm3D::get_hit_length() {
	return current_spring_length;
}

bool SpringArm3D::DetectCollision(const CVector3f& from, const CVector3f& to, float radius,
                                  float& distance, const CStateManager& mgr, int controllerIdx) {
  CVector3f delta = to - from;
  float length = delta.Magnitude();
  const float invLength = 1.f / length;
  CVector3f direction = delta * invLength;
  bool clear = true;

  if (length > 1.1920929e-6f) {
    float margin = 2.f * radius;
    CAABox bounds = CAABox::MakeMaxInvertedBox();
    bounds.AccumulateBounds(from);
    bounds.AccumulateBounds(to);
    bounds = CAABox(bounds.GetMinPoint() - CVector3f(margin, margin, margin),
                    bounds.GetMaxPoint() + CVector3f(margin, margin, margin));
    rstl::reserved_vector< TUniqueId, 1024 > nearList;
    mgr.BuildColliderList(nearList, *mgr.GetPlayer(controllerIdx), bounds);
    CAreaCollisionCache cache(bounds);
    CGameCollision::BuildAreaCollisionCache(mgr, cache);
    if (cache.HasCacheOverflowed()) {
      clear = false;
    }
    if (CGameCollision::DetectCollisionBoolean_Cached(
            mgr, cache,
            CCollidableSphere(CSphere(CVector3f::Zero(), radius), CMaterialList(kMT_Solid)),
            CTransform4f::Translate(from),
            CMaterialFilter::MakeIncludeExclude(
                CMaterialList(kMT_Solid), CMaterialList(kMT_ProjectilePassthrough, kMT_Player,
                                                        kMT_Character, kMT_CameraPassthrough)),
            nearList)) {
      distance = -1.f;
      return true;
    }

    TUniqueId hitId = kInvalidUniqueId;
    if (clear) {
      const CCollidableSphere sphere(CSphere(CVector3f::Zero(), radius), CMaterialList(kMT_Solid));
      const CMaterialFilter filter = CMaterialFilter::MakeIncludeExclude(
          CMaterialList(kMT_Solid), CMaterialList(kMT_ProjectilePassthrough, kMT_Player,
                                                  kMT_Character, kMT_CameraPassthrough));
      CTransform4f testTransform = CTransform4f::Translate(from);
      const int stepCount = static_cast< uint >(CMath::Max((length / 0.5f),1.0f));
      const float stepScale = 1.f / stepCount;
      const CVector3f step = stepScale * delta;
      for (int i = 0; i < stepCount; ++i) {
        CCollisionInfo hitInfo;
        double hitDistance = step.Magnitude();
        if (CGameCollision::DetectCollision_Cached_Moving(mgr, cache, sphere, testTransform, filter,
                                                          nearList, direction, hitId, hitInfo,
                                                          hitDistance)) {
          clear = false;
          distance = float(hitDistance + i * step.Magnitude());
          break;
        }
        testTransform.SetTranslation(testTransform.GetTranslation() + step);
      }
    }
  }
  return !clear;
}

void SpringArm3D::process_spring(CStateManager& mgr) {
  const CPlayer* player = mgr.GetPlayer(0);
  if (player == nullptr){
    return;
  }
  if (spring_length <= 0){
    spring_length = 0.001f;
  }
  global_transform.SetTranslation(player->GetEyePosition());
	// From
	float motion_delta(1);
	float motion_delta_unsafe(1);

	CVector3f motion;
	const CVector3f cast_direction(-get_total_offset().AsNormalizedSafe());

	motion = CVector3f(cast_direction * (spring_length));

  float distance = 0.0f;
  CVector3f from = global_transform.GetTranslation();
  CVector3f to = global_transform.GetTranslation() + motion;
  bool intersected =DetectCollision(from, to, 0.2f, distance, mgr, 0);


  float dist = distance;
  dist -= margin;
  dist = CMath::Max(0.001f, dist);
  motion_delta = dist / (spring_length);

if (intersected && distance >= 0){
	current_spring_length = spring_length * motion_delta;
}
else{
  current_spring_length = spring_length;
}
	child_transform.SetTranslation(global_transform.GetTranslation() + cast_direction * (current_spring_length));
  child_transform.SetRotation(global_transform.GetRotation());

}
    void SpringArm3D::physics_process(float dt, CStateManager& mgr){
      const CPlayer*player = mgr.GetPlayer(0);
      if (player == nullptr){
        return;
      }
      	update_camera_hit_pos(dt);
	child_transform.SetRotation(global_transform.GetRotation());
	process_offset(dt,mgr);
	process_clearshot_offset(dt,mgr);
	CVector3f total_offset =get_total_offset();
	float offset_length = total_offset.Magnitude();
	if (offset_length > 0){
		
		if (get_hit_length() < offset_length and get_hit_length() != spring_length){
			spring_length = CMath::Max(CMath::MoveToward(spring_length,get_hit_length(),dt*10.0f)
    ,0.001f);
    }
		else{
			spring_length = CMath::Max(
				CMath::MoveToward(spring_length,offset_length,dt*10.f),0.001f);
      }
    }
      process_spring(mgr);
	child_transform.SetRotation(global_transform.GetRotation());
	old_camera_pos = player->GetTranslation();
	head_track(dt,mgr);
    };
    void SpringArm3D::Reset(CTransform4f xf,CStateManager&mgr){
      old_camera_pos = mgr.GetPlayer(0)->GetBoundingBox().GetCenterPoint()+mgr.GetPlayer(0)->GetTransform().GetForward();
      camera_hit_pos=old_camera_pos;
	    last_outside_hit =mgr.GetPlayer(0)->GetTransform().GetUp();
      global_transform.SetRotation(xf.GetRotation());
      global_transform.SetTranslation(mgr.GetPlayer(0)->GetBoundingBox().GetCenterPoint());
      drag_offset = CVector3f::Zero();
      clearshot_offset = CVector3f::Up();
      spring_length = 5.0;

    };
    void SpringArm3D::update_camera_hit_pos(float delta){
      CVector3f head_global_position= global_transform.GetTranslation();
      camera_hit_pos = camera_hit_pos-head_global_position;
      camera_hit_pos = CQuaternion::ShortestRotationArcClamped(camera_hit_pos.AsNormalizedSafe(),
      (PortMouse::sReticle.hitPos-head_global_position).AsNormalizedSafe(),CRelAngle::FromDegrees(120.0f*delta)).BuildTransform4f().Rotate(camera_hit_pos);
      if (camera_hit_pos.IsEqu(CVector3f::Zero())){
        camera_hit_pos = PortMouse::sReticle.hitPos-head_global_position;
      }
      camera_hit_pos+=head_global_position;
      camera_hit_pos = CVector3f::MoveToward(camera_hit_pos,PortMouse::sReticle.hitPos, delta*20);
    };
    void SpringArm3D::clamp_head_rotation(){
      CVector3f limit = CVector3f(X_ROTATION_LIMIT*0.85,4,0)*-M_PIF;
      CVector3f rotation = global_transform.GetRotation().get_euler();
      rotation=(CVector3f::Max(rotation,limit));
      rotation=(CVector3f::Min(rotation,-limit));
      global_transform.set_euler(rotation);
    };
    CVector3f SpringArm3D::head_cam_pos(){
      CVector3f head_global_position= global_transform.GetTranslation();

      CVector3f head_backward= -global_transform.GetForward();
      CVector3f local_pos = child_transform.GetInverse()*(head_global_position-head_backward*0.01);
	    return child_transform.GetRotation()*(local_pos*CVector3f(0,1,0));
    };
    float SpringArm3D::get_center_distance(CVector3f look_pos,CVector3f head_pos,CStateManager&mgr){
      SView view = ReadView(mgr,0);  
      view.xf.SetTranslation(view.xf.GetTranslation() - clearshot_offset);
	    float head_x, head_y;
      head_x = 0;
      head_y = 0;
  CPlayerReticle::Unproject(view,look_pos,head_x,head_y);  
	    float my_x, my_y;
      my_x = 0;
      my_y = 0;
  CPlayerReticle::Unproject(view,head_pos,my_x,my_y);
	return (CVector2f(head_x,head_y/view.aspect)-CVector2f(my_x,my_y/view.aspect)).Magnitude()*0.5f;

    };
    void SpringArm3D::head_track(float delta,CStateManager&mgr){
        CVector3f from = head_cam_pos();
        CVector3f to = camera_hit_pos-(child_transform.GetTranslation()-clearshot_offset);
        CQuaternion turn = CQuaternion::ShortestRotationArc(from,to);
        float cen_dist = get_center_distance(camera_hit_pos,
        from+(child_transform.GetTranslation()-clearshot_offset),mgr);
        cen_dist = CMath::Min((global_transform.GetTranslation()-camera_hit_pos).Magnitude()*0.051f,cen_dist);
          CVector2f mouse = PortMouse::sReticle.ReadMouseTravel();
          SView view = ReadView(mgr,0);
          mouse=CVector2f(mouse.GetX(),mouse.GetY());
          bool cond = (mouse.Magnitude() > 4.0);
        if (cen_dist > 0.02f){
          head_track_turn(delta,cen_dist,turn,cond);
        }

    };
    void SpringArm3D::head_track_turn(float delta,float cen_dist,CQuaternion turn,bool cond){
        if (std::isnan(turn.GetVector().GetX()) || turn.AngleFrom(CQuaternion::NoRotation()).AsRadians() <= 0.0){
            return;
        }
          travel_factor = cond ? 0.95 : CMath::MoveToward(travel_factor, 1.0,delta*5);
          CVector3f turn_euler = turn.BuildTransform4f().get_euler();
          turn_euler.SetX(turn_euler.GetX() *CMath::Clamp(CMath::ReMap(
            CMath::AbsF(turn_euler.GetX())
            ,0.0f,M_PIF*X_ROTATION_LIMIT,1.0f,3.0f),
            1.0f,2.0f
            ));
          turn_euler.SetY(turn_euler.GetY()*0.5);
          CTransform4f pretend = CTransform4f::Identity();
          pretend.set_euler(turn_euler);
          CQuaternion turn2 = CQuaternion::FromMatrix(pretend);
          if (turn2.AngleFrom(CQuaternion::NoRotation()).AsRadians() <= 0.0){
            return;
          }
          float turn_delta = powf(cen_dist,1.25)*24*delta*travel_factor;
          float turn_angle = CMath::AbsF(CMath::AngleDifference(turn2.AngleFrom(CQuaternion::NoRotation()).AsRadians(),0));
          turn_delta = CMath::Min(turn_delta,turn_angle);
          turn2=CQuaternion::Slerp(CQuaternion::NoRotation(),turn2,turn_delta/turn_angle);
          global_transform.set_quaternion(turn2*CQuaternion::FromMatrix(global_transform.GetRotation()));
          clearshot_offset = turn2.Transform(clearshot_offset);
          clamp_head_rotation();
      
    };
    CVector3f SpringArm3D::get_total_offset(){
      	CVector3f return_offset = -clearshot_offset+drag_offset+global_transform.GetForward()*7-local_offset;
	      return return_offset;
    };
    void SpringArm3D::process_clearshot_offset(float delta,CStateManager&mgr){
        const CPlayer* player = mgr.GetPlayer(0);
        float radius_offset =player->GetBoundingBox().GetWidth()*1.0f*1.5;
        CVector3f pos = player->GetTranslation();
        float player_radius = radius_offset;
        CVector3f current_hit = camera_hit_pos-pos;
        current_hit = CVector3f::ProjectPlane(current_hit,global_transform.GetForward());
        CVector3f head_to_feet =(player->GetTransform().GetUp()).AsNormalizedSafe();
        CVector3f line = CVector3f::Project(current_hit,head_to_feet);
        float line_length = line.Magnitude();
        if (line_length > player->GetBoundingBox().GetHeight()-0.25f){
          line = line.AsNormalizedSafe()*(player->GetBoundingBox().GetHeight()-0.25f);
        }
        CVector3f target_outside = (
          current_hit-line).AsNormalizedSafe()*(
          player_radius)+line;
        if((current_hit-line).Magnitude()<=player_radius){
          target_outside = last_outside_hit;
        }else{
          last_outside_hit = target_outside;
          last_outside_hit.SetZ(CMath::Max(last_outside_hit.GetZ(),radius_offset*3.0f));
        }
          
        clearshot_offset = CVector3f::MoveToward(clearshot_offset,last_outside_hit.AsNormalizedSafe()*1.0+head_to_feet*0.5,delta*7);
    };
    void SpringArm3D::process_offset(float delta,CStateManager&mgr){
      const CPlayer* player = mgr.GetPlayer(0);
        CVector3f z = -global_transform.GetForward();
	      CVector3f goal = CVector3f::ProjectPlane(player->GetLastVelocity(),z)*0.005;
	      goal -= CVector3f::Project(player->GetLastVelocity(),z).AsNormalizedSafe()*CVector3f::SignedLength(player->GetLastVelocity(),z)*0.1;
	      drag_offset = CVector3f::MoveToward(drag_offset,goal,delta*10);
    };
