#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace meshy {

constexpr float kPi = 3.14159265358979323846f;
constexpr float radians(float degrees) { return degrees * (kPi / 180.0f); }
constexpr float degrees(float radiansValue) { return radiansValue * (180.0f / kPi); }

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(float xValue, float yValue, float zValue)
        : x(xValue), y(yValue), z(zValue) {}

    constexpr Vec3 operator+(Vec3 rhs) const { return {x + rhs.x, y + rhs.y, z + rhs.z}; }
    constexpr Vec3 operator-(Vec3 rhs) const { return {x - rhs.x, y - rhs.y, z - rhs.z}; }
    constexpr Vec3 operator-() const { return {-x, -y, -z}; }
    constexpr Vec3 operator*(float scalar) const { return {x * scalar, y * scalar, z * scalar}; }
    constexpr Vec3 operator/(float scalar) const { return {x / scalar, y / scalar, z / scalar}; }
    Vec3& operator+=(Vec3 rhs) { x += rhs.x; y += rhs.y; z += rhs.z; return *this; }
    Vec3& operator-=(Vec3 rhs) { x -= rhs.x; y -= rhs.y; z -= rhs.z; return *this; }
    Vec3& operator*=(float scalar) { x *= scalar; y *= scalar; z *= scalar; return *this; }
};

inline constexpr Vec3 operator*(float scalar, Vec3 value) { return value * scalar; }
inline constexpr float dot(Vec3 a, Vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline constexpr Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}
inline float lengthSquared(Vec3 value) { return dot(value, value); }
inline float length(Vec3 value) { return std::sqrt(lengthSquared(value)); }
inline Vec3 normalized(Vec3 value) {
    const float magnitude = length(value);
    return magnitude > 1.0e-8f ? value / magnitude : Vec3{};
}
inline Vec3 componentMin(Vec3 a, Vec3 b) {
    return {std::min(a.x,b.x), std::min(a.y,b.y), std::min(a.z,b.z)};
}
inline Vec3 componentMax(Vec3 a, Vec3 b) {
    return {std::max(a.x,b.x), std::max(a.y,b.y), std::max(a.z,b.z)};
}

struct Quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

inline Quat normalized(Quat q) {
    const float m = std::sqrt(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w);
    if (m <= 1.0e-8f) return {};
    return {q.x/m, q.y/m, q.z/m, q.w/m};
}
inline Quat operator*(Quat a, Quat b) {
    return {
        a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
        a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
        a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
        a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z
    };
}
inline Quat quaternionFromEuler(Vec3 eulerDegrees) {
    const float hx = radians(eulerDegrees.x) * 0.5f;
    const float hy = radians(eulerDegrees.y) * 0.5f;
    const float hz = radians(eulerDegrees.z) * 0.5f;
    const Quat qx{std::sin(hx), 0, 0, std::cos(hx)};
    const Quat qy{0, std::sin(hy), 0, std::cos(hy)};
    const Quat qz{0, 0, std::sin(hz), std::cos(hz)};
    return normalized(qz * qy * qx);
}

struct Mat4 {
    // Column-major, matching OpenGL's matrix layout.
    std::array<float, 16> data{};

    static Mat4 identity() {
        Mat4 result;
        result.data[0] = result.data[5] = result.data[10] = result.data[15] = 1.0f;
        return result;
    }
    float* values() { return data.data(); }
    const float* values() const { return data.data(); }
    float& at(std::size_t row, std::size_t column) { return data[column*4 + row]; }
    float at(std::size_t row, std::size_t column) const { return data[column*4 + row]; }
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 result{};
    for (std::size_t column = 0; column < 4; ++column) {
        for (std::size_t row = 0; row < 4; ++row) {
            for (std::size_t k = 0; k < 4; ++k) {
                result.at(row,column) += a.at(row,k) * b.at(k,column);
            }
        }
    }
    return result;
}

inline Mat4 translationMatrix(Vec3 position) {
    Mat4 result = Mat4::identity();
    result.at(0,3) = position.x;
    result.at(1,3) = position.y;
    result.at(2,3) = position.z;
    return result;
}

inline Mat4 scaleMatrix(Vec3 scale) {
    Mat4 result = Mat4::identity();
    result.at(0,0) = scale.x;
    result.at(1,1) = scale.y;
    result.at(2,2) = scale.z;
    return result;
}

inline Mat4 rotationMatrix(Quat input) {
    const Quat q = normalized(input);
    const float xx=q.x*q.x, yy=q.y*q.y, zz=q.z*q.z;
    const float xy=q.x*q.y, xz=q.x*q.z, yz=q.y*q.z;
    const float wx=q.w*q.x, wy=q.w*q.y, wz=q.w*q.z;
    Mat4 result = Mat4::identity();
    result.at(0,0) = 1.0f - 2.0f*(yy+zz);
    result.at(0,1) = 2.0f*(xy-wz);
    result.at(0,2) = 2.0f*(xz+wy);
    result.at(1,0) = 2.0f*(xy+wz);
    result.at(1,1) = 1.0f - 2.0f*(xx+zz);
    result.at(1,2) = 2.0f*(yz-wx);
    result.at(2,0) = 2.0f*(xz-wy);
    result.at(2,1) = 2.0f*(yz+wx);
    result.at(2,2) = 1.0f - 2.0f*(xx+yy);
    return result;
}

inline Mat4 compose(Vec3 position, Vec3 eulerDegrees, Vec3 scale) {
    return translationMatrix(position) * rotationMatrix(quaternionFromEuler(eulerDegrees)) * scaleMatrix(scale);
}

inline Mat4 perspectiveMatrix(float fovDegrees, float aspect, float nearPlane, float farPlane) {
    const float safeAspect = std::max(aspect, 1.0e-5f);
    const float safeNear = std::max(nearPlane, 1.0e-4f);
    const float safeFar = std::max(farPlane, safeNear + 1.0e-3f);
    const float f = 1.0f / std::tan(radians(fovDegrees) * 0.5f);
    Mat4 result{};
    result.at(0,0) = f / safeAspect;
    result.at(1,1) = f;
    result.at(2,2) = (safeFar + safeNear) / (safeNear - safeFar);
    result.at(2,3) = (2.0f * safeFar * safeNear) / (safeNear - safeFar);
    result.at(3,2) = -1.0f;
    return result;
}

inline Mat4 lookAtMatrix(Vec3 eye, Vec3 target, Vec3 up) {
    const Vec3 forward = normalized(target - eye);
    Vec3 side = normalized(cross(forward, up));
    if (lengthSquared(side) < 1.0e-8f) side = {1,0,0};
    const Vec3 correctedUp = cross(side, forward);
    Mat4 result = Mat4::identity();
    result.at(0,0)=side.x; result.at(0,1)=side.y; result.at(0,2)=side.z;
    result.at(1,0)=correctedUp.x; result.at(1,1)=correctedUp.y; result.at(1,2)=correctedUp.z;
    result.at(2,0)=-forward.x; result.at(2,1)=-forward.y; result.at(2,2)=-forward.z;
    result.at(0,3)=-dot(side,eye);
    result.at(1,3)=-dot(correctedUp,eye);
    result.at(2,3)=dot(forward,eye);
    return result;
}

inline Vec3 transformPoint(const Mat4& matrix, Vec3 point) {
    const float x = matrix.at(0,0)*point.x + matrix.at(0,1)*point.y + matrix.at(0,2)*point.z + matrix.at(0,3);
    const float y = matrix.at(1,0)*point.x + matrix.at(1,1)*point.y + matrix.at(1,2)*point.z + matrix.at(1,3);
    const float z = matrix.at(2,0)*point.x + matrix.at(2,1)*point.y + matrix.at(2,2)*point.z + matrix.at(2,3);
    const float w = matrix.at(3,0)*point.x + matrix.at(3,1)*point.y + matrix.at(3,2)*point.z + matrix.at(3,3);
    return std::abs(w) > 1.0e-8f ? Vec3{x/w,y/w,z/w} : Vec3{x,y,z};
}

} // namespace meshy
