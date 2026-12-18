#include "Kyoto/Math/CVector3f.hpp"

#include "Kyoto/Math/CMath.hpp"
#include "Kyoto/Math/CRelAngle.hpp"
#include "Kyoto/Math/CloseEnough.hpp"
#include "Kyoto/Streams/CInputStream.hpp"
#include "Kyoto/Streams/COutputStream.hpp"
#include "types.h"

#ifndef __MWERKS__
// TODO
#define __HI(x) (*(int*)&x)
#endif

CVector3f CVector3f::sZeroVector(0.f, 0.f, 0.f);
CUnitVector3f CVector3f::sUpVector(0.f, 0.f, 1.f);
CUnitVector3f CVector3f::sDownVector(0.f, 0.f, -1.f);
CUnitVector3f CVector3f::sLeftVector(-1.f, 0.f, 0.f);
CUnitVector3f CVector3f::sRightVector(1.f, 0.f, 0.f);
CUnitVector3f CVector3f::sForwardVector(0.f, 1.f, 0.f);
CUnitVector3f CVector3f::sBackVector(0.f, -1.f, 0.f);
CVector3f CVector3f::sOneVector(1.f, 1.f, 1.f);

#ifdef TARGET_PC
// Port: disc data is big-endian; retail's raw 12-byte copy is already host order on the PPC.
CVector3f::CVector3f(CInputStream& in) {
  mX = in.ReadFloat();
  mY = in.ReadFloat();
  mZ = in.ReadFloat();
}
#else
CVector3f::CVector3f(CInputStream& in) { in.Get(this, sizeof(CVector3f)); }
#endif

void CVector3f::PutTo(COutputStream& out) const {
  out.WriteReal32(mX);
  out.WriteReal32(mY);
  out.WriteReal32(mZ);
}

CVector3f CVector3f::Slerp(const CVector3f& a, const CVector3f& b, const CRelAngle& angle) {
  CVector3f axb = CVector3f::Cross(a, b).AsNormalized();
  CVector3f crs = CVector3f::Cross(axb, a);
  float asin = sine(angle);
  float acos = cosine(angle);
  return acos * a + asin * crs;
}

CVector3f& CVector3f::Normalize() {
  float mag = 1.f / Magnitude();
  mX *= mag;
  mY *= mag;
  mZ *= mag;
  return *this;
}

float CVector3f::Magnitude() const {
  float mag = mX * mX;
  mag += mY * mY;
  mag += mZ * mZ;
  return CMath::SqrtF(mag);
}
  CVector3f CVector3f::Max(CVector3f a, CVector3f b){
    return CVector3f(
      CMath::Max(a.GetX(),b.GetX()),
      CMath::Max(a.GetY(),b.GetY()),
      CMath::Max(a.GetZ(),b.GetZ())
    );
  };
  CVector3f CVector3f::Min(CVector3f a, CVector3f b){
    return CVector3f(
      CMath::Min(a.GetX(),b.GetX()),
      CMath::Min(a.GetY(),b.GetY()),
      CMath::Min(a.GetZ(),b.GetZ())
    );
  };

CVector3f CVector3f::AsNormalized() const {
  float mag = 1.f / Magnitude();
  float x = mX * mag;
  float y = mY * mag;
  float z = mZ * mag;
  return CVector3f(x, y, z);
}
CVector3f CVector3f::AsNormalizedSafe() const {
  float mag = Magnitude();
  if (mag > 0){
    mag = 1.0f/mag;
  float x = mX * mag;
  float y = mY * mag;
  float z = mZ * mag;
  return CVector3f(x, y, z);
  }
  return CVector3f::Zero();
}
bool CVector3f::IsNotInf() const {
  int x = __HI(mX);
  int y = __HI(mY);
  int z = __HI(mZ);
  if ((x & 0x7f800000) == 0x7f800000 || (y & 0x7f800000) == 0x7f800000 ||
      (z & 0x7f800000) == 0x7f800000) {
    return false;
  }

  return true;
}

bool CVector3f::IsMagnitudeSafe() const { return IsNotInf() && MagSquared() >= 9.99999943e-29f; }

bool CVector3f::CanBeNormalized() const {
  int x = __HI(mX);
  int y = __HI(mY);
  int z = __HI(mZ);
  if ((x & 0x7f800000) == 0x7f800000 || (y & 0x7f800000) == 0x7f800000 ||
      (z & 0x7f800000) == 0x7f800000) {
    return false;
  }

  if (CMath::AbsF(mX) < FLT_EPSILON && CMath::AbsF(mY) < FLT_EPSILON &&
      CMath::AbsF(mZ) < FLT_EPSILON) {
    return false;
  }

  return true;
}

float CVector3f::GetAngleDiff(const CVector3f& a, const CVector3f& b) {
  float mag1 = a.Magnitude();
  float mag2 = b.Magnitude();

  float ret = 0.f;
  if (mag1 > FLT_EPSILON && mag2 > FLT_EPSILON) {
    float dist = CVector3f::Dot(a, b) / (mag1 * mag2);
    if (dist < -1.f) {
      dist = -1.f;
    } else if (dist > 1.f) {
      dist = 1.f;
    }
    ret = CMath::ArcCosineR(dist);
  }
  return ret;
}

bool CVector3f::IsEqu(const CVector3f& vec, float epsilon) const {
  return CMath::AbsF(mX - vec.mX) <= epsilon && CMath::AbsF(mY - vec.mY) <= epsilon &&
         CMath::AbsF(mZ - vec.mZ) <= epsilon;
}
