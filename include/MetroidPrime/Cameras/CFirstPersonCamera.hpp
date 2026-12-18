#ifndef _CFIRSTPERSONCAMERA
#define _CFIRSTPERSONCAMERA

#include "Kyoto/Math/CTransform4f.hpp"
#include "Kyoto/Math/CQuaternion.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "MetroidPrime/Cameras/CGameCamera.hpp"
  class SpringArm3D {
/**************************************************************************/
/*  spring_arm_3d.h                                                       */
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

  public:
  bool first_person = false;
  CVector3f local_offset=CVector3f::Zero();
CVector3f clearshot_offset=CVector3f::Zero();
CVector3f drag_offset=CVector3f::Zero();
CTransform4f global_transform=CTransform4f::Identity();
CTransform4f child_transform=CTransform4f::Identity();
CTransform4f offset_transform=CTransform4f::Identity();
CVector3f last_outside_hit=CVector3f::Zero();// = Vector3.ZERO;
CVector3f old_camera_pos;// = camera_node.global_position;
CVector3f camera_hit_pos;// = actor.global_position+actor.global_basis.z;
float travel_factor = 1.0;
static constexpr float X_ROTATION_LIMIT = 0.40;
    float spring_length = 5.0;
    float current_spring_length = 0.001f;
    uint mask = 1;
    float margin = 0.01;
    void set_length(float p_length);
    float get_length() const;
    void set_mask(uint p_mask);
    uint get_mask();
    void clear_excluded_objects();
    float get_hit_length();
    void set_margin(float p_margin);
    float get_margin();
    void process_spring(CStateManager& mgr);
    void physics_process(float dt, CStateManager& mgr);
    void Reset(CTransform4f xf,CStateManager&mgr);
    void update_camera_hit_pos(float delta);
    void clamp_head_rotation();
    CVector3f head_cam_pos();
    float get_center_distance(CVector3f look_pos,CVector3f head_pos,CStateManager&mgr);
    void head_track_turn(float delta,float cen_dist,CQuaternion turn,bool cond);
    void head_track(float delta,CStateManager&mgr);
    CVector3f get_total_offset();
    void process_clearshot_offset(float delta,CStateManager&mgr);
    void process_offset(float delta,CStateManager&mgr);
    static bool DetectCollision(const CVector3f& from, const CVector3f& to, float radius,
                              float& distance, const CStateManager& mgr, int controllerIdx);

  };
class CFirstPersonCamera : public CGameCamera {
#ifdef TARGET_PC
  friend struct PortEntitySchema; // save-state field schema (platform/include/port_entity_schema.h)
#endif
public:
  CFirstPersonCamera(const TUniqueId& uid, const CTransform4f& xf, TUniqueId watchedId,
                     float orbitCameraSpeed, float fov, float nearZ, float farZ, float aspect,
                     int index, int controllerIdx);

  // CEntity
  ~CFirstPersonCamera() override;
  CEntity* TypesMatch(int typeId) const override;
  void PreThink(float dt, CStateManager& mgr) override;
  void Think(float dt, CStateManager& mgr) override;
  void AcceptScriptMsg(CStateManager& mgr, const CScriptMsg& msg) override;

  // CActor
  void Render(const CStateManager& mgr) const override;
  CVector3f GetScanObjectIndicatorPosition(const CStateManager& mgr) const override;

  // CGameCamera
  void ProcessInput(const CFinalInput& input, CStateManager& mgr) override;
  void Reset(const CTransform4f& xf, CStateManager& mgr) override;
  void UnkVtable84(TUniqueId fluidId, CStateManager& mgr) override;
  void UnkVtable88(TUniqueId fluidId, CStateManager& mgr) override;

  void UpdateElevation(CStateManager& mgr);
  void UpdateTransform(CStateManager& mgr, float dt);
  void SkipCinematic();
  void DeferBallTransitionProcessing() { mDeferBallTransitionProcessing = true; }
  void SetLockCamera(bool lock) { mLockCamera = lock; }
  const CTransform4f& GetGunFollowTransform() const;
  void UpdateFluidEffects(CStateManager& mgr); // Guessed name
  void SetScriptPitchId(TUniqueId uid);
  float GetPitch() const { return mPitch; }
  TUniqueId GetScriptPitchId() const { return mPitchId; }
  SpringArm3D springArm;

private:
  float mOrbitCameraSpeed;
  bool mLockCamera;
  CTransform4f mGunFollowXf;
  float mPitch;
  TUniqueId mPitchId;
  float mPitchTransitionTimer; // Guessed name
  TUniqueId mPendingFluidId;   // Guessed name
  CVector3f mCloseInVec;
  float mCloseInTimer;
  float mInitialFov; // Guessed name; initialized from the FOV argument, later use unresolved.
  bool mDeferBallTransitionProcessing : 1;
  bool mFluidEffectsPending : 1;
};
//CHECK_SIZEOF(CFirstPersonCamera, 0x260)

#endif // _CFIRSTPERSONCAMERA
