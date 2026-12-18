#ifndef _CTRANSFORM4F
#define _CTRANSFORM4F

#include "types.h"

#include "Kyoto/Math/CMath.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "rstl/construct.hpp"

typedef const float (*ConstMtxPtr)[4];

class CInputStream;
class CMatrix3f;
class CRelAngle;
class CUnitVector3f;
class CQuaternion;

class CTransform4f {
public:
  CTransform4f(const float _m00, const float _m01, const float _m02, const float _m03,
               const float _m10, const float _m11, const float _m12, const float _m13,
               const float _m20, const float _m21, const float _m22, const float _m23)
  : m00(_m00)
  , m01(_m01)
  , m02(_m02)
  , m03(_m03)
  , m10(_m10)
  , m11(_m11)
  , m12(_m12)
  , m13(_m13)
  , m20(_m20)
  , m21(_m21)
  , m22(_m22)
  , m23(_m23) {}

  CTransform4f(CInputStream& in);
  CTransform4f(const CMatrix3f& rotation, const CVector3f& translation);
  CTransform4f(const CTransform4f& other);
  CTransform4f& operator=(const CTransform4f& other);

  CVector3f GetTranslation() const { return CVector3f(m03, m13, m23); }
  CVector3f GetRight() const { return CVector3f(m00, m10, m20); }
  const CVector3f GetForward() const { return CVector3f(m01, m11, m21); }
  CVector3f GetUp() const { return CVector3f(m02, m12, m22); }
  ConstMtxPtr GetCStyleMatrix() const { return reinterpret_cast< ConstMtxPtr >(this); }
  void set_quaternion(const CQuaternion &p_quaternion);


  CMatrix3f BuildMatrix3f() const;
  const float Get00() const { return m00; }
  const float Get01() const { return m01; }
  const float Get02() const { return m02; }
  const float Get03() const { return m03; }
  const float Get10() const { return m10; }
  const float Get11() const { return m11; }
  const float Get12() const { return m12; }
  const float Get13() const { return m13; }
  const float Get20() const { return m20; }
  const float Get21() const { return m21; }
  const float Get22() const { return m22; }
  const float Get23() const { return m23; }
  const CVector3f GetColumn(EDimX dim) const { return CVector3f(m00, m10, m20); }
  void SetColumn(EDimX dim, const CVector3f& col) {
    m00 = col.GetX();
    m10 = col.GetY();
    m20 = col.GetZ();
  }

  void SetColumn(EDimY dim, const CVector3f& col) {
    m01 = col.GetX();
    m11 = col.GetY();
    m21 = col.GetZ();
  }

  void SetColumn(EDimZ dim, const CVector3f& col) {
    m02 = col.GetX();
    m12 = col.GetY();
    m22 = col.GetZ();
  }
/**************************************************************************/
/*  basis.cpp                                                             */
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
  CVector3f get_euler() const {
	// This epsilon value results in angles within a +/- 0.04 degree range being simplified/truncated.
	// Based on testing, this is the largest the epsilon can be without the angle truncation becoming
	// visually noticeable.
	const float epsilon = 0.00000025;

			CVector3f euler;

			float m12 = -Get21();

			if (m12 < (1 - epsilon)) {
				if (m12 > -(1 - epsilon)) {
					// is this a pure X rotation?
					if (Get10() == 0 && Get01() == 0 && Get02() == 0 && Get20() == 0 && Get00() == 1) {
						euler.SetX( std::atan2(-m12, Get22()));
						euler.SetY(0);
						euler.SetZ(0);
					} else {
						euler.SetX( std::asin(-m12));
						euler.SetY(std::atan2(-Get01(), Get11()));
						euler.SetZ(std::atan2(Get20(), Get22()));
					}
				} else { // m12 == -1
					euler.SetX(M_PIF * 0.5f);
					euler.SetY(std::atan2(Get02(), Get00()));
					euler.SetZ(0);
				}
			} else { // m12 == 1
				euler.SetX(-M_PIF * 0.5f);
				euler.SetY(-std::atan2(Get02(), Get00()));
				euler.SetZ(0);
			}

			return euler;

	return CVector3f::Zero();
}

void set_euler(const CVector3f &p_euler) {
	float c, s;

	c = CMath::SlowCosineR(p_euler.GetX());
	s = CMath::SlowSineR(p_euler.GetX());
	CTransform4f xmat(1, 0, 0,0, 0, c,-s,0, 0, s, c,0);

	c = CMath::SlowCosineR(p_euler.GetY());
	s = CMath::SlowSineR(p_euler.GetY());
	CTransform4f ymat(c,-s, 0,0, s, c, 0,0, 0, 0, 1,0);

	c = CMath::SlowCosineR(p_euler.GetZ());
	s = CMath::SlowSineR(p_euler.GetZ());
	CTransform4f zmat(c, 0,-s,0, 0, 1, 0,0, s, 0, c,0);
  SetRotation(ymat * xmat * zmat);
		
}
  void orthonormalize() {

    CVector3f x = GetColumn(kDX);
    CVector3f y = GetColumn(kDY);
    CVector3f z = GetColumn(kDZ);

    x.Normalize();
    y = (y - x * (CVector3f::Dot(x,y)));
    y.Normalize();
    z = (z - x * (CVector3f::Dot(x,z)) - y * (CVector3f::Dot(y,z)));
    z.Normalize();

    SetColumn(kDX, x);
    SetColumn(kDY, y);
    SetColumn(kDZ, z);
  }
  float determinant() const {
	return Get00() * (Get11() * Get22() - Get21() * Get12()) -
			Get10() * (Get01() * Get22() - Get21() * Get02()) +
			Get20() * (Get01() * Get12() - Get11() * Get02());
  }
  CVector3f get_euler_normalized() const {
	// Assumes that the matrix can be decomposed into a proper rotation and scaling matrix as M = R.S,
	// and returns the Euler angles corresponding to the rotation part, complementing get_scale().
	// See the comment in get_scale() for further information.
  CTransform4f m = this->GetRotation();
	m.orthonormalize();
	float det = m.determinant();
	if (det < 0) {
		// Ensure that the determinant is 1, such that result is a proper rotation matrix which can be represented by Euler angles.
		m=m.Scale(CVector3f(-1, -1, -1));
	}

	return m.get_euler();
}
  const CVector3f GetColumn(EDimY dim) const { return CVector3f(m01, m11, m21); }
  const CVector3f GetColumn(EDimZ dim) const { return CVector3f(m02, m12, m22); }
  CVector3f GetColumn(int column) const {
    switch (column) {
    case 0:
      return GetColumn(kDX);
    case 1:
      return GetColumn(kDY);
    case 2:
      return GetColumn(kDZ);
    case 3:
      return GetTranslation();
    default:
      return CVector3f::Zero();
    }
  }
  void ScaleBy(const float scale);
  // GetCStyleMatrix__12CTransform4fCFv
  CTransform4f GetInverse() const;
  CTransform4f GetQuickInverse() const;
  CTransform4f GetRotation() const;
  inline const CVector3f& GetRow(EDimX dim) const {
    return *reinterpret_cast< const CVector3f* >(&m00);
  }
  inline const CVector3f& GetRow(EDimY dim) const {
    return *reinterpret_cast< const CVector3f* >(&m10);
  }
  inline const CVector3f& GetRow(EDimZ dim) const {
    return *reinterpret_cast< const CVector3f* >(&m20);
  }
  inline const CVector3f& GetRow(int i) const {
    return *(reinterpret_cast< const CVector3f* >(reinterpret_cast< const float* >(&m00) + i * 4));
  }
  // GetUp__12CTransform4fCFv
  static CTransform4f LookAt(const CVector3f& pos, const CVector3f& lookPos,
                             const CVector3f& up = CVector3f::Up());
  static CTransform4f MakeRotationsBasedOnY(const CUnitVector3f& yRot);
  CTransform4f MultiplyIgnoreTranslation(const CTransform4f& other) const;
  void Orthonormalize();
  CVector3f Rotate(const CVector3f& in) const;
  void RotateLocalX(const CRelAngle& angle);
  void RotateLocalY(const CRelAngle& angle);
  void RotateLocalZ(const CRelAngle& angle);
  static CTransform4f RotateX(const CRelAngle&);
  // Guessed name
  static CTransform4f Shear(float xy, float xz, float yx, float yz, float zx, float zy);
  static CTransform4f RotateY(const CRelAngle&);
  static CTransform4f RotateZ(const CRelAngle&);
  static CTransform4f Scale(float);
  static CTransform4f Scale(float, float, float);
  static CTransform4f Scale(const CVector3f&);
  // SetRotation__12CTransform4fFRC12CTransform4f
  void SetRotation(const CMatrix3f& rotation);
  void SetRotation(const CTransform4f& rotation);
  CVector3f TransposeMultiply(const CVector3f& in) const {
    float x = in.GetX();
    float y = in.GetY();
    float z = in.GetZ();
    return TransposeRotate(CVector3f(x - m03, y - m13, z - m23));
  }
  CVector3f TransposeRotate(const CVector3f& in) const;

  void SetTranslation(const CVector3f& vec) {
    m03 = vec.GetX();
    m13 = vec.GetY();
    m23 = vec.GetZ();
  }
  void AddTranslation(const CVector3f& vec) {
    m03 += vec.GetX();
    m13 += vec.GetY();
    m23 += vec.GetZ();
  }
  void AddTranslationX(float x) { m03 += x; }
  void AddTranslationY(float y) { m13 += y; }
  void AddTranslationZ(float z) { m23 += z; }

  CTransform4f& operator*=(const CTransform4f& other) {
    *this = *this * other;
    return *this;
  }
  CTransform4f operator*(const CTransform4f& vec) const;
  CVector3f operator*(const CVector3f& vec) const;

  static CTransform4f FromRows(const CVector3f&, const CVector3f&, const CVector3f&,
                               const CVector3f&);
  static CTransform4f FromColumns(const CVector3f&, const CVector3f&, const CVector3f&,
                                  const CVector3f&);
  static CTransform4f Translate(float x, float y, float z);
  static CTransform4f Translate(const CVector3f& vec);

  static const CTransform4f& Identity() { return sIdentity; }

private:
  float m00;
  float m01;
  float m02;
  float m03;
  float m10;
  float m11;
  float m12;
  float m13;
  float m20;
  float m21;
  float m22;
  float m23;

  static const CTransform4f sIdentity;
};

bool operator==(const CTransform4f& lhs, const CTransform4f& rhs);

CHECK_SIZEOF(CTransform4f, 0x30)

namespace rstl {
RSTL_DECLARE_TRIVIALLY_DESTRUCTIBLE(CTransform4f)
RSTL_DECLARE_BITWISE_CONSTRUCTION(CTransform4f)
} // namespace rstl

#endif // _CTRANSFORM4F
