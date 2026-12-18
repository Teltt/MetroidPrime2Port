#include "MetroidPrime/Player/CPlayerReticle.hpp"
#include "Kyoto/Math/CMath.hpp"
#include "Kyoto/Math/CVector2f.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "MetroidPrime/CStateManager.hpp"
#include "MetroidPrime/Player/CPlayer.hpp"
#include "Kyoto/Math/CQuaternion.hpp"
#include "MetroidPrime/CCameraManager.hpp"
#include "MetroidPrime/Cameras/CGameCamera.hpp"
#include "Kyoto/Math/CRelAngle.hpp"
#include "Kyoto/Graphics/CGraphics.hpp"
#include "Collision/CMaterialFilter.hpp"
#include "Collision/CMaterialList.hpp"
#include "Collision/CRayCastResult.hpp"
#include "MetroidPrime/CActor.hpp"
#include "MetroidPrime/CCollisionActor.hpp"
#include "MetroidPrime/Player/CPlayer.hpp"
#include "MetroidPrime/Player/CPlayerState.hpp"
#include "MetroidPrime/TCastTo.hpp"
#include "MetroidPrime/TGameTypes.hpp"
#include "port_mouse.h"
namespace PortMouse { CPlayerReticle sReticle; }
CPlayerReticle::CPlayerReticle(){

};
CPlayerReticle::~CPlayerReticle(){

};
SHit CastRay(const CStateManager& mgr, const CVector3f& origin,
                    const CVector3f& unitDir, float length) {
  SHit hit;
  hit.distance = length;
  const CMaterialFilter filter = CMaterialFilter::MakeIncludeExclude(
      CMaterialList(kMT_Solid, kMT_Character, kMT_NonSolidDamageable),
      CMaterialList(kMT_ProjectilePassthrough, kMT_Player));
  rstl::reserved_vector< TUniqueId, 1024 > nearList;
  mgr.BuildNearList(nearList, origin, unitDir, length, filter, mgr.GetPlayer(0));
  TUniqueId hitId = kInvalidUniqueId;
  const CRayCastResult result =
      mgr.RayWorldIntersection(hitId, origin, unitDir, length, filter, nearList);
  if (result.IsValid()) {
    hit.valid = true;
    hit.point = result.GetPoint();
    hit.normal = result.GetPlane().GetNormal();
    hit.distance = result.GetTime();
    hit.id = hitId;
    hit.materials = result.GetMaterial();
  }
  return hit;
}
CVector3f CPlayerReticle::ProjectLocalRayNormal(const SView& v, const CVector2f& p_pos) {
    if (!v.valid) {
      return CVector3f(0.f, 1.f, 0.f);
    }
    const float halfH = v.nearZ * tanf(0.5f * v.fovDeg * (M_PI / 180.f));
    const float halfW = halfH * v.aspect;
    CVector3f ray(p_pos.GetX() * halfW, v.nearZ, -p_pos.GetY() * halfH);
    ray.Normalize();
    return ray;
}
CVector3f CPlayerReticle::ProjectRayNormal(const SView& v, const CVector2f& p_pos) {
    CVector3f ray = v.xf.Rotate(CPlayerReticle::ProjectLocalRayNormal(v, p_pos));
    ray.Normalize();
    return ray;
  }
CVector3f CPlayerReticle::ProjectRayOrigin(const SView& v) {
    
      return v.xf.GetTranslation();

  }
bool CPlayerReticle::Unproject(const SView& v, const CVector3f& world, float& ndcX, float& ndcY) {
    const CVector3f local = v.xf.TransposeMultiply(world);
		if (CMath::AbsF(local.GetY()) <= 1.e-4f){
			return false;
		}
    const CVector3f ndc = v.proj.MultiplyOneOverW(local);
		
    ndcX = ndc.GetX();
    ndcY = (-ndc.GetY());
    return true;
  }
CVector3f CPlayerReticle::Project(const SView& v, float ndcX, float ndcY, float distance,
                                CVector3f* dirOut) {
    const float tanY = tanf(CRelAngle::FromDegrees(v.fovDeg).AsRadians() * 0.5f);
    CVector3f local(ndcX * tanY * v.aspect, 1.f, -ndcY * tanY);
    local.Normalize();
    const CVector3f dir = v.xf.Rotate(local);
    if (dirOut != nullptr) {
      *dirOut = dir;
    }
    return v.xf.GetTranslation() + dir * distance;
  }
SView ReadView(const CStateManager& mgr, int playerIndex) {
    SView v;
    const CCameraManager* camMgr = mgr.GetCameraManager(playerIndex);
    const CGameCamera* cam = camMgr ? camMgr->GetCurrentCamera(mgr, true) : nullptr;
    if (cam == nullptr) {
      return v;
    }
    v.xf = camMgr->GetSimulationCameraTransform(mgr, true); // GetCurrentCameraTransform when drawing
    v.proj = cam->GetPerspectiveMatrix();
    v.fovDeg = cam->GetFov();
    v.aspect = cam->GetAspectRatio();
    v.nearZ = cam->GetNearClipDistance();
    v.winW = CGraphics::GetViewport().mWidth;
    v.winH = CGraphics::GetViewport().mHeight;
    if (v.winW <= 0 || v.winH <= 0) {
      v.winW = CGraphics::GetRenderMode().fbWidth;
      v.winH = CGraphics::GetRenderMode().xfbHeight;
    }
    v.valid = true;
    return v;
}
CVector2f CPlayerReticle::ToScreenCoords(const SView& v,const CVector3f&pos){
	float x = 0;
	float y = 0;
	if (CPlayerReticle::Unproject(v, pos, x, y)){

	}
	CVector2f vec2 = CVector2f(x,y);
	return vec2;
}
CVector3f CPlayerReticle::FromScreenCoords(const SView& v,const CVector2f&s,const float& length){
	CVector3f destination = CPlayerReticle::ProjectRayOrigin(v);
	CVector3f dest_norm = CPlayerReticle::ProjectRayNormal(v,s)*CMath::Max(v.nearZ+0.01f,length);
	return destination+dest_norm;
}
bool CPlayerReticle::IsBehindCamera(const CStateManager& mgr,const SView& v,const CVector3f&pos){
	CVector3f camera_offset = pos-v.xf.GetTranslation();
	CVector3f cam_forward = -v.xf.GetForward();
	const CPlayer* player = mgr.GetPlayer(0);
	CVector3f head_offset = CVector3f::Project(player->GetEyePosition()-v.xf.GetTranslation(),cam_forward);
	float DOT_80DEG =CVector2f::Dot(CVector2f::FromAngle(0),CVector2f::FromAngle(CMath::Deg2Rad(v.fovDeg)));
	bool plane_cond = CVector3f::ProjectPlane(camera_offset,cam_forward).Magnitude()<1.7f;
	bool length_cond = CVector3f::Project(camera_offset,cam_forward).Magnitude() <= head_offset.Magnitude()+0.4f;
	bool dot_cond = CVector3f::Dot((pos-player->GetEyePosition()).AsNormalizedSafe(),-cam_forward) <= DOT_80DEG;
	return plane_cond && length_cond && dot_cond;
}
void CPlayerReticle::UpdateRayHit(const CStateManager& mgr,const SView& v){
	const CPlayer* player = mgr.GetPlayer(0);
	CVector3f position_delta = player->GetEyePosition()-oldHeadPosition;
	oldHeadPosition =player->GetEyePosition();
	CVector3f origin = globalTransform.GetTranslation();
	const SHit hit = CastRay(mgr, origin, targetPosition.AsNormalizedSafe(), rayLength);
	if(hit.valid){
		if (!IsBehindCamera(mgr,v,hit.point)){
			CVector3f normal = (targetPosition).AsNormalizedSafe();
			float length = CVector3f::Project(hit.point-origin,(normal)).Magnitude();
			hitPos=origin+normal*(length);
			hitNorm =hit.normal;
		}else{
			hitPos = origin+(targetPosition.AsNormalizedSafe()*(hitPos-origin).Magnitude());
		}
	}else{
		hitPos =origin+(targetPosition);
		hitNorm = CVector3f::Zero();
	}
	hitPos+=position_delta;
}
void CPlayerReticle::UpdateRayTarget(const SView& v){
	float x = 0;
	float y = 0;
	if(CPlayerReticle::Unproject(v,globalTransform.GetTranslation(),x,y)){
		
	}
	CVector2f vec2 = CVector2f(x,y);
	targetPosition= CPlayerReticle::ProjectRayNormal(v,vec2)*rayLength;
}
CVector2f CPlayerReticle::ReadMouseTravel() {
  float px = 0.f;
  float py = 0.f;
  if (!PortMouse::AimTravel(px, py)) {
    lastPointer = CVector2f(0.f, 0.f);
    return CVector2f(0.f, 0.f);
  }
  return CVector2f(px,py);
}
void CPlayerReticle::MoveByMouse(const CStateManager& mgr,const SView& v,const float&dt,const CVector2f& mouse) {
	
	UpdateRayHit(mgr,v);
  const CPlayer*player = mgr.GetPlayer(0);
  uint orbitState = player->GetOrbitState();
  bool orbiting = (orbitState == CPlayer::kOS_OrbitObject || orbitState == CPlayer::kOS_ForcedOrbitObject||
  orbitState== CPlayer::kOS_OrbitPoint || orbitState== CPlayer::kOS_OrbitCarcass);
  if (orbiting){
    TUniqueId targetId = player->GetOrbitTargetId();
    if(targetId == kInvalidUniqueId){
      
    }else {
      const CActor* target= TCastToConstPtr<CActor>(mgr.GetObjectById(targetId));
      if (!target || !target->GetActive()){

      }else{
        CVector3f targetPos = target->GetAimPosition(mgr, dt);
        CVector3f offset = hitPos-targetPos;
        if (offset.Magnitude() > 0.01f){
          float offset_velocity = CMath::ReMap(offset.Magnitude(), 0.01f, 6.0f, dt*17.0f, dt*35.0f);
          offset = CVector3f::MoveToward(offset, offset.AsNormalizedSafe()*0.01f,offset_velocity);
        }
        hitPos = targetPos+offset;
      }
    }
  } 
  CVector2f aim_at = ToScreenCoords(v,hitPos)+CVector2f(mouse.GetX()*2.0f/v.winW,mouse.GetY() *2.0f/v.winH)*0.7f;
	globalTransform.SetTranslation(FromScreenCoords(v,aim_at));
	globalTransform.SetRotation(v.xf.GetRotation());
	UpdateRayTarget(v);
  PortMouse::SetPointerAimPosition(aim_at.GetX(),aim_at.GetY());
}
void CPlayerReticle::Reset(const CStateManager& mgr){
	const CPlayer* player = mgr.GetPlayer(0);
	SView v = ReadView(mgr,0);
	if (v.valid && player!=NULL){
  globalTransform = player->GetTransform();
  globalTransform.SetRotation(v.xf.GetRotation());
  globalTransform.SetTranslation(v.xf.GetTranslation() + v.xf.GetForward() * 0.2f);
	UpdateRayTarget(v);
  oldHeadPosition = player->GetEyePosition();
  hitPos= oldHeadPosition+v.xf.GetForward();
  hitNorm= -v.xf.GetForward();
	lastStep =0.0f;
  ReadMouseTravel();
	}

}
inline bool PortIsTeleport2(float dist2, float lastStep2) {
  return (dist2 > 16.f && dist2 > 9.f * lastStep2)||lastStep2 < 0.0f;
}
void CPlayerReticle::PhysicsProcess(const CStateManager& mgr,const float& dt){
	SView v = ReadView(mgr,0);
	const CPlayer* player = mgr.GetPlayer(0);
	if (player!=nullptr){
		const CVector3f centre = player->GetEyePosition();
		const float step = (centre - oldHeadPosition).MagSquared();
		if (PortIsTeleport2(step, lastStep)) {
			Reset(mgr);
			return;
		}
		lastStep = step;
	if(v.valid){
		CVector2f mouse = ReadMouseTravel();
		MoveByMouse(mgr,v,dt,mouse);
	}
	}
}
