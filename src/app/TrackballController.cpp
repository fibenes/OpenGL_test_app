#include "TrackballController.h"
#include "quaternion_algebra.h"

// Výpočet delta rotace z pohybu myši po virtuální kouli.
Quaternion TrackballController::update(bool lmbDown, double mouseX, double mouseY, int w, int h)
{
    if (!lmbDown) {
        dragging = false;
        return Quaternion::identity();
    }

    Vec3 curBall = mapToTrackball(w, h, mouseX, mouseY);

    if (!dragging) {
        dragging = true;
        lastBall = curBall;
        return Quaternion::identity();
    }

    Quaternion dq = quatFromBallPoints(lastBall, curBall);
    lastBall = curBall;
    return dq;
}
