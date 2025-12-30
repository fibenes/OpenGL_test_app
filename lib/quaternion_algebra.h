#pragma once
// Jednoduchá matematika pro vektory a quaterniony.

struct Color { float r, g, b; };
struct Vec3 { float x, y, z; };

// Ořez hodnoty do rozsahu.
static float clampf(float v, float lo, float hi);

// Základní vektorové operace.
Vec3 normalize(Vec3 v);
float length(const Vec3& v);
Vec3 cross(Vec3 a, Vec3 b);
float dot(Vec3 a, Vec3 b);
float clampf(float v, float lo, float hi);

// ===============================
// Quaternion
// ===============================

struct Quaternion {
    // (x,y,z) = vektorová část, w = skalár
    float x, y, z, w;

    // jednotkový quaternion
    static Quaternion identity();

    // osa + úhel (v radiánech)
    static Quaternion fromAxisAngle(Vec3 axis, float angleRad);

    // normalizovaný quaternion
    Quaternion normalized() const;

    // skládání rotací: qNew * qOld
    friend Quaternion operator*(const Quaternion& a, const Quaternion& b);

    // quaternion -> 4x4 matice (column-major, OpenGL)
    void toMatrix(float m[16]) const;
};

// ===============================
// Trackball helpers
// ===============================

// Mapuje kurzor (pixely) na jednotkovou virtuální kouli.
Vec3 mapToTrackball(int w, int h, double mx, double my);

// Rotace z v0 -> v1 po trackballu.
Quaternion quatFromBallPoints(Vec3 v0, Vec3 v1);
