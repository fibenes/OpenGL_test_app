#include <quaternion_algebra.h>
#include <algorithm>
// Implementace vektorové a quaternionové matematiky.


// Ořez hodnoty do rozsahu.
float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

// Normalizace vektoru (na délku 1).
Vec3 normalize(Vec3 v) {
    float len = std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z);
    if (len > 0.0f) { v.x /= len; v.y /= len; v.z /= len; }
    return v;
    
}

// Délka vektoru.
float length(const Vec3& v)
{
    return std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z);
}

// Vektorový součin.
Vec3 cross(Vec3 a, Vec3 b) {
    return { a.y*b.z - a.z*b.y,
             a.z*b.x - a.x*b.z,
             a.x*b.y - a.y*b.x };
}

// Skalární součin.
float dot(Vec3 a, Vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }

// Jednotkový quaternion (bez rotace).
Quaternion Quaternion::identity()
{
    return {0.0f, 0.0f, 0.0f, 1.0f};
}

// Quaternion z osy a úhlu (radiány).
Quaternion Quaternion::fromAxisAngle(Vec3 axis, float angleRad)
{
    axis = normalize(axis);
    float s = std::sin(angleRad * 0.5f);
    return {
        axis.x * s,
        axis.y * s,
        axis.z * s,
        std::cos(angleRad * 0.5f)
    };
}

// Normalizace quaternionu.
Quaternion Quaternion::normalized() const
{
    float len = std::sqrt(x*x + y*y + z*z + w*w);
    if (len <= 0.0f)
        return identity();

    return { x/len, y/len, z/len, w/len };
}

// Skládání rotací (qNew * qOld).
Quaternion operator*(const Quaternion& a, const Quaternion& b)
{
    return {
        a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
        a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
        a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
        a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z
    };
}

// Převod quaternionu na 4x4 matici (OpenGL column-major).
void Quaternion::toMatrix(float m[16]) const
{
    Quaternion q = this->normalized();

    float xx = q.x*q.x, yy = q.y*q.y, zz = q.z*q.z;
    float xy = q.x*q.y, xz = q.x*q.z, yz = q.y*q.z;
    float wx = q.w*q.x, wy = q.w*q.y, wz = q.w*q.z;

    // column-major (OpenGL)
    m[0]  = 1.0f - 2.0f*(yy + zz);
    m[1]  = 2.0f*(xy + wz);
    m[2]  = 2.0f*(xz - wy);
    m[3]  = 0.0f;

    m[4]  = 2.0f*(xy - wz);
    m[5]  = 1.0f - 2.0f*(xx + zz);
    m[6]  = 2.0f*(yz + wx);
    m[7]  = 0.0f;

    m[8]  = 2.0f*(xz + wy);
    m[9]  = 2.0f*(yz - wx);
    m[10] = 1.0f - 2.0f*(xx + yy);
    m[11] = 0.0f;

    m[12] = 0.0f;
    m[13] = 0.0f;
    m[14] = 0.0f;
    m[15] = 1.0f;
}

// ===============================
// Trackball
// ===============================

// Mapování kurzoru na trackball kouli.
Vec3 mapToTrackball(int w, int h, double mx, double my)
{
    float x =  (2.0f * (float)mx - (float)w) / (float)w;
    float y = -(2.0f * (float)my - (float)h) / (float)h;

    float d = x*x + y*y;
    float z = 0.0f;

    if (d <= 1.0f) {
        z = std::sqrt(1.0f - d);
    } else {
        float invLen = 1.0f / std::sqrt(d);
        x *= invLen;
        y *= invLen;
        z = 0.0f;
    }

    return { x, y, z };
}

// Quaternion rotace z bodu v0 na v1 po trackballu.
Quaternion quatFromBallPoints(Vec3 v0, Vec3 v1)
{
    v0 = normalize(v0);
    v1 = normalize(v1);

    Vec3 axis = cross(v0, v1);
    float d = clampf(dot(v0, v1), -1.0f, 1.0f);
    float angle = std::acos(d);
    angle *= 1.2f; // citlivost trackballu

    float axisLen = std::sqrt(axis.x*axis.x + axis.y*axis.y + axis.z*axis.z);
    if (axisLen < 1e-6f || angle < 1e-6f)
        return Quaternion::identity();

    return Quaternion::fromAxisAngle(axis, angle).normalized();
}
