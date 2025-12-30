#include "OrbitCamera.h"
#include <algorithm>

// Omezí vzdálenost do rozumného rozsahu.
void OrbitCamera::setDistance(float d)
{
    distanceZ = std::clamp(d, 0.0f, 100.0f);
}
