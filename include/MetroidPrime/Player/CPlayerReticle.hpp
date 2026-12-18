#ifndef _CPLAYERRETICLE
#define _CPLAYERRETICLE
#include "MetroidPrime/TGameTypes.hpp"
#include "Kyoto/Math/CTransform4f.hpp"
#include "Kyoto/Math/CMatrix4f.hpp"
#include "Kyoto/Math/CVector2f.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "Collision/CMaterialList.hpp"
//From The AI generated easy source interaction lookup table
class CStateManager;
struct SView{
    bool valid = false;
    CTransform4f xf = CTransform4f::Identity(); // no default constructor, so initialise it
    CMatrix4f proj = CMatrix4f::Identity();
    float fovDeg = 0.f;
    float aspect = 1.f;
    float nearZ = 0.f;
    int winW = 0;
    int winH = 0;

};
SView ReadView(const CStateManager& mgr, int playerIndex);
//From The AI generated easy source interaction lookup table
struct SHit {
  bool valid = false;
  CVector3f point = CVector3f::Zero();
  CVector3f normal = CVector3f::Zero();
  float distance = 0.f;
  TUniqueId id = kInvalidUniqueId; // no default constructor either
  CMaterialList materials;
};

SHit CastRay(const CStateManager& mgr, const CVector3f& origin,
                    const CVector3f& unitDir, float length);


class CPlayerReticle {
public:
  CPlayerReticle();

  ~CPlayerReticle();

  static CVector3f ProjectLocalRayNormal(const SView& v, const CVector2f& p_pos);

  static CVector2f ToScreenCoords(const SView& v,const CVector3f&pos);
  static CVector3f FromScreenCoords(const SView& v,const CVector2f&s,const float& length=0.2f);
    /**************************************************************************/
/*  camera3d.h                                                          */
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
/***************************************
*/
  static CVector3f ProjectRayNormal(const SView& v, const CVector2f& p_pos);
  static CVector3f ProjectRayOrigin(const SView& v);
  static bool Unproject(const SView& v, const CVector3f& world, float& ndcX, float& ndcY);
  static CVector3f Project(const SView& v, float ndcX, float ndcY, float distance,
                                CVector3f* dirOut = nullptr);
  // 
  void Reset(const CStateManager& mgr);
  void PhysicsProcess(const CStateManager& mgr,const float& rt);
  void UpdateRayHit(const CStateManager& mgr,const SView& v);
  void UpdateRayTarget(const SView& v);
  void MoveByMouse(const CStateManager& mgr,const SView& v,const float& dt,const CVector2f& mouse);
  static constexpr float rayLength =  50.0f;
  CVector3f targetPosition= CVector3f::Zero();
  CVector3f oldHeadPosition = CVector3f::Zero();
  CVector3f hitPos= CVector3f::Zero();
  CVector3f hitNorm= CVector3f::Up();
  float lastStep = -1.0f;
  CVector2f lastPointer = CVector2f::Zero();
  CVector2f ReadMouseTravel();
  bool IsBehindCamera(const CStateManager& mgr,const SView& v,const CVector3f&pos);
  CTransform4f globalTransform = CTransform4f::Identity();
  
};
//CHECK_SIZEOF(CPlayerReticle, 0x260)

#endif // _CPLAYERRETICLE
