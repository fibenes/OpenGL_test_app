#pragma once
// Jednoduchá orbitální kamera: vzdálenost + orientace.
#include "RubikTypes.h"
#include "quaternion_algebra.h"

class OrbitCamera {
public:
    // Nastavení vzdálenosti kamery od středu scény.
    void setDistance(float d);
    float getDistance() const { return distanceZ; }

    // Přístup k orientaci (quaternion).
    Quaternion& orientationRef() { return orientation; }
    const Quaternion& orientationRef() const { return orientation; }

private:
    float distanceZ = 15.0f;
    Quaternion orientation = Quaternion::identity();
};
