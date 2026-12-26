#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace caligo {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kEpsilon = 1.0e-6f;

struct Vec2 {
  float x = 0.0f;
  float y = 0.0f;
};

inline constexpr Vec2 operator+(const Vec2& a, const Vec2& b) { return {a.x + b.x, a.y + b.y}; }
inline constexpr Vec2 operator-(const Vec2& a, const Vec2& b) { return {a.x - b.x, a.y - b.y}; }
inline constexpr Vec2 operator*(const Vec2& a, float s) { return {a.x * s, a.y * s}; }
inline constexpr Vec2& operator+=(Vec2& a, const Vec2& b) { a.x += b.x; a.y += b.y; return a; }

struct Vec3 {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;

  constexpr Vec3() = default;
  constexpr Vec3(float px, float py, float pz) : x(px), y(py), z(pz) {}

  float& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
  float operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
};

inline constexpr Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline constexpr Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline constexpr Vec3 operator-(const Vec3& a) { return {-a.x, -a.y, -a.z}; }
inline constexpr Vec3 operator*(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline constexpr Vec3 operator*(float s, const Vec3& a) { return {a.x * s, a.y * s, a.z * s}; }
inline constexpr Vec3 operator/(const Vec3& a, float s) { return {a.x / s, a.y / s, a.z / s}; }
inline constexpr Vec3 operator*(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline constexpr Vec3& operator+=(Vec3& a, const Vec3& b) { a.x += b.x; a.y += b.y; a.z += b.z; return a; }
inline constexpr Vec3& operator-=(Vec3& a, const Vec3& b) { a.x -= b.x; a.y -= b.y; a.z -= b.z; return a; }
inline constexpr Vec3& operator*=(Vec3& a, float s) { a.x *= s; a.y *= s; a.z *= s; return a; }

inline constexpr float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline constexpr Vec3 Cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline constexpr float LengthSq(const Vec3& a) { return Dot(a, a); }
inline float Length(const Vec3& a) { return std::sqrt(LengthSq(a)); }
inline Vec3 Normalize(const Vec3& a) {
  const float len = Length(a);
  return len > 1.0e-12f ? a / len : Vec3{0.0f, 1.0f, 0.0f};
}
inline constexpr Vec3 Lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline constexpr Vec3 MinVec(const Vec3& a, const Vec3& b) {
  return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
}
inline constexpr Vec3 MaxVec(const Vec3& a, const Vec3& b) {
  return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
}
inline constexpr float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline constexpr int ClampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

struct Quat {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
  float w = 1.0f;
};

inline Quat QuatIdentity() { return {0.0f, 0.0f, 0.0f, 1.0f}; }

inline Quat QuatFromAxisAngle(const Vec3& axis, float radians) {
  const Vec3 n = Normalize(axis);
  const float half = radians * 0.5f;
  const float s = std::sin(half);
  return {n.x * s, n.y * s, n.z * s, std::cos(half)};
}

inline Quat QuatMultiply(const Quat& a, const Quat& b) {
  return {
      a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
      a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
      a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
      a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
  };
}

inline Quat QuatNormalize(const Quat& q) {
  const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (len < 1.0e-12f) return QuatIdentity();
  return {q.x / len, q.y / len, q.z / len, q.w / len};
}

inline Quat QuatSlerp(Quat a, Quat b, float t) {
  a = QuatNormalize(a);
  b = QuatNormalize(b);
  float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
  if (dot < 0.0f) { b = {-b.x, -b.y, -b.z, -b.w}; dot = -dot; }
  if (dot > 0.9995f) return QuatNormalize({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                                            a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t});
  const float angle = std::acos(Clamp(dot, -1.0f, 1.0f));
  const float inv = 1.0f / std::sin(angle);
  const float wa = std::sin((1.0f - t) * angle) * inv;
  const float wb = std::sin(t * angle) * inv;
  return {a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb};
}

inline Vec3 QuatRotate(const Quat& q, const Vec3& v) {
  const Vec3 u{q.x, q.y, q.z};
  const Vec3 t = Cross(u, v) * 2.0f;
  return v + t * q.w + Cross(u, t);
}

struct Mat4 {
  // Column-major: m[col * 4 + row].
  float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

inline Mat4 Mat4Identity() { return Mat4{}; }

inline Mat4 Mat4Multiply(const Mat4& a, const Mat4& b) {
  Mat4 r;
  for (int c = 0; c < 4; ++c) {
    for (int row = 0; row < 4; ++row) {
      float sum = 0.0f;
      for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + row] * b.m[c * 4 + k];
      r.m[c * 4 + row] = sum;
    }
  }
  return r;
}

inline Mat4 Mat4FromTRS(const Vec3& position, const Quat& rotation, const Vec3& scale) {
  const Quat q = QuatNormalize(rotation);
  Mat4 r;
  r.m[0] = (1.0f - 2.0f * (q.y * q.y + q.z * q.z)) * scale.x;
  r.m[1] = (2.0f * (q.x * q.y + q.z * q.w)) * scale.x;
  r.m[2] = (2.0f * (q.x * q.z - q.y * q.w)) * scale.x;
  r.m[4] = (2.0f * (q.x * q.y - q.z * q.w)) * scale.y;
  r.m[5] = (1.0f - 2.0f * (q.x * q.x + q.z * q.z)) * scale.y;
  r.m[6] = (2.0f * (q.y * q.z + q.x * q.w)) * scale.y;
  r.m[8] = (2.0f * (q.x * q.z + q.y * q.w)) * scale.z;
  r.m[9] = (2.0f * (q.y * q.z - q.x * q.w)) * scale.z;
  r.m[10] = (1.0f - 2.0f * (q.x * q.x + q.y * q.y)) * scale.z;
  r.m[12] = position.x; r.m[13] = position.y; r.m[14] = position.z;
  return r;
}

inline Mat4 Mat4Perspective(float fovYRadians, float aspect, float nearZ, float farZ) {
  Mat4 r;
  for (float& v : r.m) v = 0.0f;
  const float f = 1.0f / std::tan(fovYRadians * 0.5f);
  r.m[0] = f / (aspect > 1.0e-5f ? aspect : 1.0f);
  r.m[5] = f;
  r.m[10] = (farZ + nearZ) / (nearZ - farZ);
  r.m[11] = -1.0f;
  r.m[14] = (2.0f * farZ * nearZ) / (nearZ - farZ);
  return r;
}

inline Mat4 Mat4Ortho(float left, float right, float bottom, float top, float nearZ, float farZ) {
  Mat4 r;
  for (float& v : r.m) v = 0.0f;
  r.m[0] = 2.0f / (right - left);
  r.m[5] = 2.0f / (top - bottom);
  r.m[10] = -2.0f / (farZ - nearZ);
  r.m[12] = -(right + left) / (right - left);
  r.m[13] = -(top + bottom) / (top - bottom);
  r.m[14] = -(farZ + nearZ) / (farZ - nearZ);
  r.m[15] = 1.0f;
  return r;
}

inline Mat4 Mat4LookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
  const Vec3 f = Normalize(center - eye);
  const Vec3 s = Normalize(Cross(f, up));
  const Vec3 u = Cross(s, f);
  Mat4 r;
  r.m[0] = s.x;
  r.m[1] = u.x;
  r.m[2] = -f.x;
  r.m[3] = 0.0f;
  r.m[4] = s.y;
  r.m[5] = u.y;
  r.m[6] = -f.y;
  r.m[7] = 0.0f;
  r.m[8] = s.z;
  r.m[9] = u.z;
  r.m[10] = -f.z;
  r.m[11] = 0.0f;
  r.m[12] = -Dot(s, eye);
  r.m[13] = -Dot(u, eye);
  r.m[14] = Dot(f, eye);
  r.m[15] = 1.0f;
  return r;
}

struct Vec4 {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
  float w = 1.0f;
};

inline Vec4 Mat4MulVec4(const Mat4& m, const Vec4& v) {
  return {
      m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z + m.m[12] * v.w,
      m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z + m.m[13] * v.w,
      m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14] * v.w,
      m.m[3] * v.x + m.m[7] * v.y + m.m[11] * v.z + m.m[15] * v.w,
  };
}

inline Vec3 TransformPoint(const Vec3& position, const Quat& rotation, const Vec3& scale, const Vec3& p) {
  return position + QuatRotate(rotation, p * scale);
}

inline Vec3 TransformVector(const Quat& rotation, const Vec3& scale, const Vec3& v) {
  return QuatRotate(rotation, v * scale);
}

}  // namespace caligo
