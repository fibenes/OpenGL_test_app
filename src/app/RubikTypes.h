#pragma once
// Zobecněná rubikova kostka.
#include <array>
#include "quaternion_algebra.h"

// Používáme typy z quaternion_algebra.h:
// Color (barva), Vec3 (vektor), Quaternion (rotace).

// Pořadí stěn kostky.
enum Face : int { Front = 0, Back, Left, Right, Up, Down };

// 3x3 mřížka barev pro jednu stěnu.
using FaceGrid3x3 = std::array<std::array<Color, 3>, 3>;

// Barvy všech šesti stěn kostky.
struct RubikColors {
    FaceGrid3x3 front, back, left, right, up, down;
};

// Základní transformace (pozice, rotace, měřítko).
struct Transform {
    Vec3 position {0,0,0};
    Quaternion rotation = Quaternion::identity();
    Vec3 scale {1,1,1};
};

// Jedna instance kostky ve scéně.
struct CubeInstance {
    int id = 0;
    Transform T;
    RubikColors colors;

    // Stav animace rotace (zatím jednoduché otáčení).
    bool spinning = false;
    Vec3 angularVelocity = {0,1,0}; // osa * rychlost (rad/s)
};
