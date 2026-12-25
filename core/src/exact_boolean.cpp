#include "caligo/scene.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <numeric>
#include <utility>
#include <vector>

namespace caligo {
namespace {

// Positive-magnitude arbitrary precision integer in base 2^32 with a sign.
// The boolean solver only needs exact ring operations, comparison and division
// for normalization, so this stays self contained and works on every NDK ABI.
class BigInt {
 public:
  BigInt() = default;
  BigInt(int64_t value) { AssignSigned(value); }

  static BigInt FromU64(uint64_t value) {
    BigInt out;
    if (value == 0) return out;
    out.sign_ = 1;
    out.mag_.push_back(static_cast<uint32_t>(value & 0xFFFFFFFFull));
    if ((value >> 32) != 0) out.mag_.push_back(static_cast<uint32_t>(value >> 32));
    return out;
  }

  bool IsZero() const { return mag_.empty(); }
  int Sign() const { return sign_; }
  bool IsNegative() const { return sign_ < 0; }
  size_t LimbCount() const { return mag_.size(); }
  uint32_t Limb(size_t index) const { return mag_[index]; }

  BigInt Abs() const {
    BigInt out = *this;
    if (!out.mag_.empty()) out.sign_ = 1;
    return out;
  }

  BigInt Negated() const {
    BigInt out = *this;
    out.sign_ = -out.sign_;
    return out;
  }

  int Compare(const BigInt& other) const {
    if (sign_ != other.sign_) return sign_ < other.sign_ ? -1 : 1;
    if (sign_ == 0) return 0;
    const int magnitude = CompareMagnitude(mag_, other.mag_);
    return sign_ > 0 ? magnitude : -magnitude;
  }

  BigInt ShlBits(uint32_t bits) const {
    if (IsZero() || bits == 0) return *this;
    const uint32_t limbShift = bits / 32u;
    const uint32_t bitShift = bits % 32u;
    BigInt out;
    out.sign_ = sign_;
    out.mag_.assign(mag_.size() + limbShift + (bitShift != 0 ? 1u : 0u), 0u);
    uint64_t carry = 0;
    for (size_t i = 0; i < mag_.size(); ++i) {
      const uint64_t current = (static_cast<uint64_t>(mag_[i]) << bitShift) | carry;
      out.mag_[i + limbShift] = static_cast<uint32_t>(current & 0xFFFFFFFFull);
      carry = current >> 32;
    }
    if (bitShift != 0) out.mag_[mag_.size() + limbShift] = static_cast<uint32_t>(carry);
    out.Trim();
    return out;
  }

  BigInt ShrBits(uint32_t bits) const {
    if (IsZero() || bits == 0) return *this;
    const uint32_t limbShift = bits / 32u;
    const uint32_t bitShift = bits % 32u;
    if (limbShift >= mag_.size()) return BigInt();
    BigInt out;
    out.sign_ = sign_;
    const size_t remaining = mag_.size() - limbShift;
    out.mag_.assign(remaining, 0u);
    for (size_t i = 0; i < remaining; ++i) {
      const size_t source = i + limbShift;
      uint32_t value = mag_[source] >> bitShift;
      if (bitShift != 0 && source + 1 < mag_.size()) value |= mag_[source + 1] << (32u - bitShift);
      out.mag_[i] = value;
    }
    out.Trim();
    return out;
  }

  uint32_t TrailingZeroBits() const {
    if (IsZero()) return 0;
    uint32_t count = 0;
    for (uint32_t limb : mag_) {
      if (limb == 0) {
        count += 32u;
        continue;
      }
      uint32_t low = limb;
      uint32_t zeros = 0;
      while ((low & 1u) == 0u) {
        low >>= 1;
        ++zeros;
      }
      return count + zeros;
    }
    return count;
  }

  // Divides a non-negative value by a single 32-bit limb.
  BigInt DivSmall(uint32_t divisor) const {
    BigInt out;
    if (IsZero() || divisor == 0) return out;
    out.sign_ = sign_;
    out.mag_.assign(mag_.size(), 0u);
    uint64_t remainder = 0;
    for (size_t i = mag_.size(); i-- > 0;) {
      const uint64_t current = (remainder << 32) | mag_[i];
      out.mag_[i] = static_cast<uint32_t>(current / divisor);
      remainder = current % divisor;
    }
    out.Trim();
    return out;
  }

  long double ToLongDouble() const {
    long double value = 0.0L;
    for (size_t i = mag_.size(); i-- > 0;) {
      value = value * 4294967296.0L + static_cast<long double>(mag_[i]);
    }
    return sign_ < 0 ? -value : value;
  }

  bool FitsU64() const { return mag_.size() <= 2; }
  uint64_t ToU64() const {
    uint64_t value = 0;
    if (!mag_.empty()) value = mag_[0];
    if (mag_.size() > 1) value |= static_cast<uint64_t>(mag_[1]) << 32;
    return value;
  }

  BigInt operator-() const { return Negated(); }

  friend BigInt operator+(const BigInt& a, const BigInt& b) {
    if (a.IsZero()) return b;
    if (b.IsZero()) return a;
    if (a.sign_ == b.sign_) {
      BigInt out = AddMagnitude(a, b);
      out.sign_ = a.sign_;
      return out;
    }
    const int order = CompareMagnitude(a.mag_, b.mag_);
    if (order == 0) return BigInt();
    if (order > 0) {
      BigInt out = SubMagnitude(a, b);
      out.sign_ = a.sign_;
      return out;
    }
    BigInt out = SubMagnitude(b, a);
    out.sign_ = b.sign_;
    return out;
  }

  friend BigInt operator-(const BigInt& a, const BigInt& b) { return a + b.Negated(); }

  friend BigInt operator*(const BigInt& a, const BigInt& b) {
    BigInt out;
    if (a.IsZero() || b.IsZero()) return out;
    out.sign_ = a.sign_ * b.sign_;
    out.mag_.assign(a.mag_.size() + b.mag_.size(), 0u);
    for (size_t i = 0; i < a.mag_.size(); ++i) {
      uint64_t carry = 0;
      for (size_t j = 0; j < b.mag_.size(); ++j) {
        // Two 32-bit limbs plus the carried limb always fit in uint64_t, so the
        // same code works on 32-bit ABIs such as armeabi-v7a without __int128.
        const uint64_t current = static_cast<uint64_t>(a.mag_[i]) * b.mag_[j] + out.mag_[i + j] + carry;
        out.mag_[i + j] = static_cast<uint32_t>(current & 0xFFFFFFFFull);
        carry = current >> 32;
      }
      out.mag_[i + b.mag_.size()] = static_cast<uint32_t>(carry);
    }
    out.Trim();
    return out;
  }

  friend bool operator==(const BigInt& a, const BigInt& b) { return a.Compare(b) == 0; }
  friend bool operator!=(const BigInt& a, const BigInt& b) { return a.Compare(b) != 0; }
  friend bool operator<(const BigInt& a, const BigInt& b) { return a.Compare(b) < 0; }
  friend bool operator>(const BigInt& a, const BigInt& b) { return a.Compare(b) > 0; }

 private:
  int sign_ = 0;
  std::vector<uint32_t> mag_;

  void AssignSigned(int64_t value) {
    if (value == 0) return;
    uint64_t magnitude = 0;
    if (value < 0) {
      sign_ = -1;
      magnitude = static_cast<uint64_t>(-(value + 1)) + 1ull;
    } else {
      sign_ = 1;
      magnitude = static_cast<uint64_t>(value);
    }
    mag_.push_back(static_cast<uint32_t>(magnitude & 0xFFFFFFFFull));
    if ((magnitude >> 32) != 0) mag_.push_back(static_cast<uint32_t>(magnitude >> 32));
  }

  void Trim() {
    while (!mag_.empty() && mag_.back() == 0) mag_.pop_back();
    if (mag_.empty()) sign_ = 0;
  }

  static int CompareMagnitude(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    for (size_t i = a.size(); i-- > 0;) {
      if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    return 0;
  }

  static BigInt AddMagnitude(const BigInt& a, const BigInt& b) {
    BigInt out;
    const size_t count = std::max(a.mag_.size(), b.mag_.size());
    out.mag_.assign(count + 1, 0u);
    uint64_t carry = 0;
    for (size_t i = 0; i < count; ++i) {
      const uint64_t av = i < a.mag_.size() ? a.mag_[i] : 0u;
      const uint64_t bv = i < b.mag_.size() ? b.mag_[i] : 0u;
      const uint64_t sum = av + bv + carry;
      out.mag_[i] = static_cast<uint32_t>(sum & 0xFFFFFFFFull);
      carry = sum >> 32;
    }
    out.mag_[count] = static_cast<uint32_t>(carry);
    out.Trim();
    return out;
  }

  static BigInt SubMagnitude(const BigInt& a, const BigInt& b) {
    BigInt out;
    out.mag_.assign(a.mag_.size(), 0u);
    int64_t borrow = 0;
    for (size_t i = 0; i < a.mag_.size(); ++i) {
      const int64_t av = a.mag_[i];
      const int64_t bv = i < b.mag_.size() ? b.mag_[i] : 0;
      int64_t diff = av - bv - borrow;
      if (diff < 0) {
        diff += 4294967296ll;
        borrow = 1;
      } else {
        borrow = 0;
      }
      out.mag_[i] = static_cast<uint32_t>(diff);
    }
    out.Trim();
    return out;
  }

  static std::vector<uint32_t> MulSmall(const std::vector<uint32_t>& a, uint32_t m) {
    std::vector<uint32_t> out(a.size() + 1, 0u);
    if (m == 0 || a.empty()) return {};
    uint64_t carry = 0;
    for (size_t i = 0; i < a.size(); ++i) {
      const uint64_t current = static_cast<uint64_t>(a[i]) * m + carry;
      out[i] = static_cast<uint32_t>(current & 0xFFFFFFFFull);
      carry = current >> 32;
    }
    out[a.size()] = static_cast<uint32_t>(carry);
    while (!out.empty() && out.back() == 0) out.pop_back();
    return out;
  }

  static bool MagnitudeLeq(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
    return CompareMagnitude(a, b) <= 0;
  }

  static void DivModMagnitude(const BigInt& a, const BigInt& b, BigInt& quotient, BigInt& remainder) {
    quotient = BigInt();
    remainder = BigInt();
    if (b.IsZero()) return;
    const std::vector<uint32_t>& av = a.mag_;
    const std::vector<uint32_t>& bv = b.mag_;
    if (CompareMagnitude(av, bv) < 0) {
      remainder = a.Abs();
      return;
    }
    std::vector<uint32_t> rem;
    std::vector<uint32_t> qDigits;  // Most significant first while scanning.
    for (size_t idx = av.size(); idx-- > 0;) {
      rem.insert(rem.begin(), av[idx]);
      while (!rem.empty() && rem.back() == 0) rem.pop_back();
      uint32_t low = 0;
      uint32_t high = 0xFFFFFFFFu;
      while (low < high) {
        const uint32_t mid = low + static_cast<uint32_t>((static_cast<uint64_t>(high) - low + 1ull) / 2ull);
        const std::vector<uint32_t> product = MulSmall(bv, mid);
        if (MagnitudeLeq(product, rem)) {
          low = mid;
        } else {
          high = mid - 1;
        }
      }
      qDigits.push_back(low);
      if (low != 0) {
        const std::vector<uint32_t> product = MulSmall(bv, low);
        // rem -= product
        int64_t borrow = 0;
        if (rem.size() < product.size()) rem.resize(product.size(), 0u);
        for (size_t i = 0; i < rem.size(); ++i) {
          const int64_t rv = rem[i];
          const int64_t pv = i < product.size() ? product[i] : 0;
          int64_t diff = rv - pv - borrow;
          if (diff < 0) {
            diff += 4294967296ll;
            borrow = 1;
          } else {
            borrow = 0;
          }
          rem[i] = static_cast<uint32_t>(diff);
        }
        while (!rem.empty() && rem.back() == 0) rem.pop_back();
      }
    }
    std::reverse(qDigits.begin(), qDigits.end());
    while (!qDigits.empty() && qDigits.back() == 0) qDigits.pop_back();
    quotient.mag_ = std::move(qDigits);
    quotient.sign_ = quotient.mag_.empty() ? 0 : 1;
    remainder.mag_ = std::move(rem);
    remainder.sign_ = remainder.mag_.empty() ? 0 : 1;
  }

 public:
  friend BigInt operator/(const BigInt& a, const BigInt& b) {
    BigInt q;
    BigInt r;
    DivModMagnitude(a.Abs(), b.Abs(), q, r);
    if (!q.IsZero()) q.sign_ = a.sign_ * b.sign_;
    return q;
  }

  friend BigInt operator%(const BigInt& a, const BigInt& b) {
    BigInt q;
    BigInt r;
    DivModMagnitude(a.Abs(), b.Abs(), q, r);
    if (!r.IsZero()) r.sign_ = a.sign_;
    return r;
  }
};

BigInt GcdBig(BigInt a, BigInt b) {
  a = a.Abs();
  b = b.Abs();
  if (a.IsZero()) return b;
  if (b.IsZero()) return a;
  if (a.FitsU64() && b.FitsU64()) {
    return BigInt::FromU64(std::gcd(a.ToU64(), b.ToU64()));
  }
  const uint32_t aZeros = a.TrailingZeroBits();
  const uint32_t bZeros = b.TrailingZeroBits();
  const uint32_t commonZeros = std::min(aZeros, bZeros);
  a = a.ShrBits(aZeros);
  b = b.ShrBits(bZeros);
  while (!b.IsZero()) {
    b = b.ShrBits(b.TrailingZeroBits());
    if (a.Compare(b) > 0) std::swap(a, b);
    b = b - a;
  }
  return a.ShlBits(commonZeros);
}

BigInt GcdFour(const BigInt& a, const BigInt& b, const BigInt& c, const BigInt& d) {
  BigInt g;
  const BigInt* values[4] = {&a, &b, &c, &d};
  for (const BigInt* value : values) {
    if (value->IsZero()) continue;
    if (g.IsZero()) {
      g = value->Abs();
    } else {
      g = GcdBig(g, *value);
    }
    if (g == BigInt(1)) break;
  }
  return g;
}

struct HPoint {
  BigInt x;
  BigInt y;
  BigInt z;
  BigInt w;
};

void NormalizeHPoint(HPoint& p) {
  if (p.w.IsNegative()) {
    p.x = p.x.Negated();
    p.y = p.y.Negated();
    p.z = p.z.Negated();
    p.w = p.w.Negated();
  }
  BigInt g = GcdFour(p.x, p.y, p.z, p.w);
  if (g.IsZero() || g == BigInt(1)) return;
  if (g.FitsU64() && g.LimbCount() == 1) {
    const uint32_t divisor = g.Limb(0);
    p.x = p.x.DivSmall(divisor);
    p.y = p.y.DivSmall(divisor);
    p.z = p.z.DivSmall(divisor);
    p.w = p.w.DivSmall(divisor);
  } else {
    p.x = p.x / g;
    p.y = p.y / g;
    p.z = p.z / g;
    p.w = p.w / g;
  }
}

HPoint PointFromFloat(const Vec3& point) {
  float coordinates[3] = {point.x, point.y, point.z};
  bool negative[3] = {false, false, false};
  uint32_t mantissa[3] = {0u, 0u, 0u};
  int exponent[3] = {0, 0, 0};
  int baseExp = 0;
  for (int i = 0; i < 3; ++i) {
    uint32_t bits = 0;
    std::memcpy(&bits, &coordinates[i], sizeof(bits));
    const uint32_t rawExp = (bits >> 23) & 0xFFu;
    const uint32_t fraction = bits & 0x7FFFFFu;
    if (rawExp == 0xFFu) {
      // Non-finite input is treated as zero; meshes coming from importers and
      // modifiers only carry finite positions.
      mantissa[i] = 0;
      exponent[i] = 0;
      continue;
    }
    if (rawExp == 0 && fraction == 0) {
      mantissa[i] = 0;
      exponent[i] = 0;
      continue;
    }
    negative[i] = (bits >> 31) != 0;
    if (rawExp == 0) {
      mantissa[i] = fraction;
      exponent[i] = -149;
    } else {
      mantissa[i] = fraction | 0x800000u;
      exponent[i] = static_cast<int>(rawExp) - 127 - 23;
    }
    if (exponent[i] < baseExp) baseExp = exponent[i];
  }
  HPoint out;
  out.w = BigInt(1).ShlBits(static_cast<uint32_t>(-baseExp));
  BigInt axis[3];
  for (int i = 0; i < 3; ++i) {
    if (mantissa[i] == 0) continue;
    const uint32_t shift = static_cast<uint32_t>(exponent[i] - baseExp);
    BigInt value = BigInt(static_cast<int64_t>(mantissa[i])).ShlBits(shift);
    if (negative[i]) value = value.Negated();
    axis[i] = value;
  }
  out.x = axis[0];
  out.y = axis[1];
  out.z = axis[2];
  NormalizeHPoint(out);
  return out;
}

Vec3 FloatFromPoint(const HPoint& p) {
  const long double denominator = p.w.ToLongDouble();
  if (denominator == 0.0L) return Vec3{0.0f, 0.0f, 0.0f};
  return Vec3{static_cast<float>(p.x.ToLongDouble() / denominator),
              static_cast<float>(p.y.ToLongDouble() / denominator),
              static_cast<float>(p.z.ToLongDouble() / denominator)};
}

BigInt Det3(const BigInt& a, const BigInt& b, const BigInt& c, const BigInt& d, const BigInt& e, const BigInt& f,
            const BigInt& g, const BigInt& h, const BigInt& i) {
  return a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
}

struct ExactPlane {
  BigInt a;
  BigInt b;
  BigInt c;
  BigInt d;

  bool IsZero() const { return a.IsZero() && b.IsZero() && c.IsZero() && d.IsZero(); }

  ExactPlane Negated() const { return {a.Negated(), b.Negated(), c.Negated(), d.Negated()}; }
};

void NormalizePlane(ExactPlane& plane) {
  BigInt g = GcdFour(plane.a, plane.b, plane.c, plane.d);
  if (g.IsZero() || g == BigInt(1)) return;
  if (g.FitsU64() && g.LimbCount() == 1) {
    const uint32_t divisor = g.Limb(0);
    plane.a = plane.a.DivSmall(divisor);
    plane.b = plane.b.DivSmall(divisor);
    plane.c = plane.c.DivSmall(divisor);
    plane.d = plane.d.DivSmall(divisor);
  } else {
    plane.a = plane.a / g;
    plane.b = plane.b / g;
    plane.c = plane.c / g;
    plane.d = plane.d / g;
  }
}

ExactPlane PlaneFromPoints(const HPoint& p0, const HPoint& p1, const HPoint& p2) {
  ExactPlane plane;
  plane.a = Det3(p0.y, p0.z, p0.w, p1.y, p1.z, p1.w, p2.y, p2.z, p2.w);
  plane.b = -Det3(p0.x, p0.z, p0.w, p1.x, p1.z, p1.w, p2.x, p2.z, p2.w);
  plane.c = Det3(p0.x, p0.y, p0.w, p1.x, p1.y, p1.w, p2.x, p2.y, p2.w);
  plane.d = -Det3(p0.x, p0.y, p0.z, p1.x, p1.y, p1.z, p2.x, p2.y, p2.z);
  NormalizePlane(plane);
  return plane;
}

BigInt PlaneEval(const ExactPlane& plane, const HPoint& p) {
  return plane.a * p.x + plane.b * p.y + plane.c * p.z + plane.d * p.w;
}

HPoint IntersectSegmentPlane(const HPoint& p0, const HPoint& p1, const BigInt& s0, const BigInt& s1) {
  HPoint out;
  out.x = s0 * p1.x - s1 * p0.x;
  out.y = s0 * p1.y - s1 * p0.y;
  out.z = s0 * p1.z - s1 * p0.z;
  out.w = s0 * p1.w - s1 * p0.w;
  NormalizeHPoint(out);
  return out;
}

struct ExactPolygon {
  std::vector<HPoint> verts;
  ExactPlane plane;
};

bool ExactPlaneFromVerts(const std::vector<HPoint>& verts, ExactPlane* plane) {
  if (verts.size() < 3) return false;
  const ExactPlane candidate = PlaneFromPoints(verts[0], verts[1], verts[2]);
  if (candidate.IsZero()) return false;
  *plane = candidate;
  return true;
}

void PushTriangle(const Mesh& mesh, int a, int b, int c, std::vector<ExactPolygon>& polygons) {
  if (a < 0 || b < 0 || c < 0 || a >= mesh.VertexCount() || b >= mesh.VertexCount() || c >= mesh.VertexCount()) {
    return;
  }
  ExactPolygon polygon;
  polygon.verts = {PointFromFloat(mesh.positions[static_cast<size_t>(a)]),
                   PointFromFloat(mesh.positions[static_cast<size_t>(b)]),
                   PointFromFloat(mesh.positions[static_cast<size_t>(c)])};
  if (!ExactPlaneFromVerts(polygon.verts, &polygon.plane)) return;
  polygons.push_back(std::move(polygon));
}

std::vector<ExactPolygon> MeshToExactPolygons(const Mesh& mesh) {
  std::vector<ExactPolygon> polygons;
  for (int faceIndex = 0; faceIndex < mesh.FaceCount(); ++faceIndex) {
    const Face& face = mesh.faces[static_cast<size_t>(faceIndex)];
    const int count = static_cast<int>(face.v.size());
    if (count < 3) continue;
    // Keep convex planar n-gons whole so shared edges split identically in the
    // BSP and the result stays free of T-junctions. Concave or non-planar faces
    // fall back to triangles.
    bool convexPlanar = true;
    Vec3 normal{0.0f, 0.0f, 0.0f};
    for (int i = 0; i < count && convexPlanar; ++i) {
      const int a = face.v[static_cast<size_t>(i)];
      const int b = face.v[static_cast<size_t>((i + 1) % count)];
      if (a < 0 || b < 0 || a >= mesh.VertexCount() || b >= mesh.VertexCount()) {
        convexPlanar = false;
      }
    }
    if (convexPlanar) {
      const Vec3& p0 = mesh.positions[static_cast<size_t>(face.v[0])];
      for (int i = 1; i + 1 < count; ++i) {
        const Vec3& p1 = mesh.positions[static_cast<size_t>(face.v[static_cast<size_t>(i)])];
        const Vec3& p2 = mesh.positions[static_cast<size_t>(face.v[static_cast<size_t>(i + 1)])];
        normal = normal + Cross(p1 - p0, p2 - p0);
      }
      const float normalLength = Length(normal);
      if (normalLength < 1.0e-12f) {
        convexPlanar = false;
      } else {
        normal = normal / normalLength;
        for (int i = 0; i < count && convexPlanar; ++i) {
          const Vec3& a = mesh.positions[static_cast<size_t>(face.v[static_cast<size_t>(i)])];
          const Vec3& b = mesh.positions[static_cast<size_t>(face.v[static_cast<size_t>((i + 1) % count)])];
          const Vec3& c = mesh.positions[static_cast<size_t>(face.v[static_cast<size_t>((i + 2) % count)])];
          if (Dot(Cross(b - a, c - b), normal) <= 1.0e-10f) convexPlanar = false;
          if (std::fabs(Dot(c - p0, normal)) > 1.0e-4f) convexPlanar = false;
        }
      }
    }
    if (convexPlanar) {
      ExactPolygon polygon;
      for (int v : face.v) polygon.verts.push_back(PointFromFloat(mesh.positions[static_cast<size_t>(v)]));
      if (ExactPlaneFromVerts(polygon.verts, &polygon.plane)) {
        bool onPlane = true;
        for (const HPoint& p : polygon.verts) {
          if (!PlaneEval(polygon.plane, p).IsZero()) {
            onPlane = false;
            break;
          }
        }
        if (onPlane) {
          polygons.push_back(std::move(polygon));
          continue;
        }
      }
    }
    const auto triangles = TriangulateFace(mesh, faceIndex);
    for (const auto& tri : triangles) PushTriangle(mesh, tri[0], tri[1], tri[2], polygons);
  }
  return polygons;
}

enum ExactSide { kCoplanar = 0, kFront = 1, kBack = 2, kSpanning = 3 };

void ExactSplitPolygon(const ExactPlane& splitPlane, const ExactPolygon& polygon,
                       std::vector<ExactPolygon>& coplanarFront, std::vector<ExactPolygon>& coplanarBack,
                       std::vector<ExactPolygon>& front, std::vector<ExactPolygon>& back) {
  const int count = static_cast<int>(polygon.verts.size());
  std::vector<int> types(static_cast<size_t>(count), kCoplanar);
  std::vector<BigInt> signs(static_cast<size_t>(count));
  int combined = 0;
  for (int i = 0; i < count; ++i) {
    signs[static_cast<size_t>(i)] = PlaneEval(splitPlane, polygon.verts[static_cast<size_t>(i)]);
    const int sign = signs[static_cast<size_t>(i)].Sign();
    const int type = sign < 0 ? kBack : (sign > 0 ? kFront : kCoplanar);
    types[static_cast<size_t>(i)] = type;
    combined |= type;
  }
  if (combined == kCoplanar) {
    const BigInt facing = splitPlane.a * polygon.plane.a + splitPlane.b * polygon.plane.b +
                          splitPlane.c * polygon.plane.c;
    (facing.Sign() > 0 ? coplanarFront : coplanarBack).push_back(polygon);
    return;
  }
  if (combined == kFront) {
    front.push_back(polygon);
    return;
  }
  if (combined == kBack) {
    back.push_back(polygon);
    return;
  }
  std::vector<HPoint> f;
  std::vector<HPoint> b;
  f.reserve(static_cast<size_t>(count) + 1);
  b.reserve(static_cast<size_t>(count) + 1);
  for (int i = 0; i < count; ++i) {
    const int j = (i + 1) % count;
    const int ti = types[static_cast<size_t>(i)];
    const int tj = types[static_cast<size_t>(j)];
    const HPoint& vi = polygon.verts[static_cast<size_t>(i)];
    const HPoint& vj = polygon.verts[static_cast<size_t>(j)];
    if (ti != kBack) f.push_back(vi);
    if (ti != kFront) b.push_back(vi);
    if ((ti | tj) == kSpanning) {
      HPoint hit = IntersectSegmentPlane(vi, vj, signs[static_cast<size_t>(i)], signs[static_cast<size_t>(j)]);
      f.push_back(hit);
      b.push_back(hit);
    }
  }
  if (f.size() >= 3) {
    ExactPolygon poly;
    poly.verts = std::move(f);
    poly.plane = polygon.plane;
    front.push_back(std::move(poly));
  }
  if (b.size() >= 3) {
    ExactPolygon poly;
    poly.verts = std::move(b);
    poly.plane = polygon.plane;
    back.push_back(std::move(poly));
  }
}

struct ExactCsgNode {
  bool hasPlane = false;
  ExactPlane plane;
  std::unique_ptr<ExactCsgNode> front;
  std::unique_ptr<ExactCsgNode> back;
  std::vector<ExactPolygon> polygons;

  void Build(const std::vector<ExactPolygon>& input) {
    if (input.empty()) return;
    if (!hasPlane) {
      hasPlane = true;
      plane = input[0].plane;
    }
    std::vector<ExactPolygon> f;
    std::vector<ExactPolygon> b;
    for (const ExactPolygon& polygon : input) {
      ExactSplitPolygon(plane, polygon, polygons, polygons, f, b);
    }
    if (!f.empty()) {
      if (!front) front = std::make_unique<ExactCsgNode>();
      front->Build(f);
    }
    if (!b.empty()) {
      if (!back) back = std::make_unique<ExactCsgNode>();
      back->Build(b);
    }
  }

  void ClipPolygons(const std::vector<ExactPolygon>& input, std::vector<ExactPolygon>& out) const {
    if (!hasPlane) {
      out.insert(out.end(), input.begin(), input.end());
      return;
    }
    std::vector<ExactPolygon> f;
    std::vector<ExactPolygon> b;
    for (const ExactPolygon& polygon : input) {
      ExactSplitPolygon(plane, polygon, f, b, f, b);
    }
    if (front) {
      front->ClipPolygons(f, out);
    } else {
      out.insert(out.end(), f.begin(), f.end());
    }
    if (back) back->ClipPolygons(b, out);
  }

  void ClipTo(const ExactCsgNode& other) {
    std::vector<ExactPolygon> clipped;
    other.ClipPolygons(polygons, clipped);
    polygons = std::move(clipped);
    if (front) front->ClipTo(other);
    if (back) back->ClipTo(other);
  }

  void Invert() {
    for (ExactPolygon& polygon : polygons) {
      polygon.plane = polygon.plane.Negated();
      std::reverse(polygon.verts.begin(), polygon.verts.end());
    }
    plane = plane.Negated();
    if (front) front->Invert();
    if (back) back->Invert();
    std::swap(front, back);
  }

  void AllPolygons(std::vector<ExactPolygon>& out) const {
    out.insert(out.end(), polygons.begin(), polygons.end());
    if (front) front->AllPolygons(out);
    if (back) back->AllPolygons(out);
  }
};

// Splits face edges at vertices that lie on them. Independent BSP clipping
// leaves T-junctions where one face was cut by a plane and its coplanar
// neighbor was not, so this pass restores a conforming watertight surface.
void RepairTJunctions(Mesh& mesh, float tolerance) {
  if (mesh.faces.empty() || mesh.positions.empty()) return;
  const float tol = tolerance > 1.0e-6f ? tolerance : 1.0e-5f;
  const float tolSq = tol * tol;
  const int vertexCount = mesh.VertexCount();
  for (Face& face : mesh.faces) {
    if (face.v.size() < 3) continue;
    std::vector<int> rebuilt;
    rebuilt.reserve(face.v.size() + 2);
    const int sides = static_cast<int>(face.v.size());
    for (int i = 0; i < sides; ++i) {
      const int a = face.v[static_cast<size_t>(i)];
      const int b = face.v[static_cast<size_t>((i + 1) % sides)];
      rebuilt.push_back(a);
      if (a < 0 || b < 0 || a >= vertexCount || b >= vertexCount || a == b) continue;
      const Vec3& pa = mesh.positions[static_cast<size_t>(a)];
      const Vec3& pb = mesh.positions[static_cast<size_t>(b)];
      const Vec3 d = pb - pa;
      const float lenSq = Dot(d, d);
      if (lenSq < tolSq) continue;
      const float minX = std::min(pa.x, pb.x) - tol, maxX = std::max(pa.x, pb.x) + tol;
      const float minY = std::min(pa.y, pb.y) - tol, maxY = std::max(pa.y, pb.y) + tol;
      const float minZ = std::min(pa.z, pb.z) - tol, maxZ = std::max(pa.z, pb.z) + tol;
      std::vector<std::pair<float, int>> hits;
      for (int v = 0; v < vertexCount; ++v) {
        if (v == a || v == b) continue;
        const Vec3& p = mesh.positions[static_cast<size_t>(v)];
        if (p.x < minX || p.x > maxX || p.y < minY || p.y > maxY || p.z < minZ || p.z > maxZ) continue;
        const Vec3 ap = p - pa;
        const float t = Dot(ap, d) / lenSq;
        if (t <= 1.0e-5f || t >= 1.0f - 1.0e-5f) continue;
        const Vec3 closest = pa + d * t;
        const Vec3 delta = p - closest;
        if (Dot(delta, delta) > tolSq) continue;
        hits.push_back({t, v});
      }
      if (hits.empty()) continue;
      std::sort(hits.begin(), hits.end(),
                [](const std::pair<float, int>& lhs, const std::pair<float, int>& rhs) {
                  return lhs.first < rhs.first;
                });
      for (const auto& hit : hits) {
        if (rebuilt.back() != hit.second) rebuilt.push_back(hit.second);
      }
    }
    std::vector<int> cleaned;
    cleaned.reserve(rebuilt.size());
    for (int v : rebuilt) {
      if (std::find(cleaned.begin(), cleaned.end(), v) == cleaned.end()) cleaned.push_back(v);
    }
    face.v = std::move(cleaned);
  }
}

Mesh ExactPolygonsToMesh(const std::vector<ExactPolygon>& polygons, float tolerance) {
  Mesh out;
  for (const ExactPolygon& polygon : polygons) {
    if (polygon.verts.size() < 3) continue;
    Face face;
    std::vector<Vec3> points;
    points.reserve(polygon.verts.size());
    for (const HPoint& point : polygon.verts) {
      const Vec3 value = FloatFromPoint(point);
      if (!points.empty() && LengthSq(points.back() - value) < 1.0e-16f) continue;
      points.push_back(value);
    }
    if (points.size() >= 2 && LengthSq(points.front() - points.back()) < 1.0e-16f) points.pop_back();
    if (points.size() < 3) continue;
    const int base = static_cast<int>(out.positions.size());
    for (const Vec3& value : points) {
      face.v.push_back(base + static_cast<int>(face.v.size()));
      out.positions.push_back(value);
    }
    out.faces.push_back(std::move(face));
  }
  WeldVertices(out, tolerance > 1.0e-6f ? tolerance : 1.0e-5f);
  RepairTJunctions(out, tolerance);
  out.faces.erase(
      std::remove_if(out.faces.begin(), out.faces.end(),
                     [&](const Face& face) {
                       if (face.v.size() < 3) return true;
                       Vec3 areaNormal{0.0f, 0.0f, 0.0f};
                       const Vec3& origin = out.positions[static_cast<size_t>(face.v[0])];
                       for (size_t i = 1; i + 1 < face.v.size(); ++i) {
                         const Vec3& b = out.positions[static_cast<size_t>(face.v[i])];
                         const Vec3& c = out.positions[static_cast<size_t>(face.v[i + 1])];
                         areaNormal = areaNormal + Cross(b - origin, c - origin);
                       }
                       return LengthSq(areaNormal) < 1.0e-14f;
                     }),
      out.faces.end());
  return out;
}

}  // namespace

Mesh BooleanMeshExact(const Mesh& a, const Mesh& b, int operation, float tolerance) {
  if (a.faces.empty()) return operation == 0 ? b : a;
  if (b.faces.empty()) return operation == 2 ? Mesh{} : a;
  ExactCsgNode nodeA;
  ExactCsgNode nodeB;
  nodeA.Build(MeshToExactPolygons(a));
  nodeB.Build(MeshToExactPolygons(b));
  if (operation == 0) {
    nodeA.ClipTo(nodeB);
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    std::vector<ExactPolygon> extra;
    nodeB.AllPolygons(extra);
    nodeA.Build(extra);
  } else if (operation == 1) {
    nodeA.Invert();
    nodeA.ClipTo(nodeB);
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    std::vector<ExactPolygon> extra;
    nodeB.AllPolygons(extra);
    nodeA.Build(extra);
    nodeA.Invert();
  } else {
    nodeA.Invert();
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    nodeA.ClipTo(nodeB);
    nodeB.ClipTo(nodeA);
    std::vector<ExactPolygon> extra;
    nodeB.AllPolygons(extra);
    nodeA.Build(extra);
    nodeA.Invert();
  }
  std::vector<ExactPolygon> result;
  nodeA.AllPolygons(result);
  return ExactPolygonsToMesh(result, tolerance);
}

}  // namespace caligo
