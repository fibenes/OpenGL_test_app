#pragma once
// Trackball: převádí pohyb myši na quaternion rotace.
#include "RubikTypes.h"
#include "quaternion_algebra.h"

class TrackballController {
public:
    // LMB pressed/released + pozice kurzoru + velikost viewportu.
    // Vrací delta rotaci (identity, když se nic nehýbe).
    Quaternion update(bool lmbDown, double mouseX, double mouseY, int w, int h);

private:
    bool dragging = false;
    Vec3 lastBall {0,0,1};
};
