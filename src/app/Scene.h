#pragma once
// Datový popis scény: seznam kostek a stav výběru.
#include <vector>
#include "RubikTypes.h"

// Scéna jako nadmnožina všech zobrazených objektů (aktuálně rubikovky a případně výjimka primitivní kostka).
class Scene {
public:
    std::vector<CubeInstance> cubes;
    bool wireCubeOnly = false;

    // Příprava na případné příští tríčky...
    int hoveredId = -1;
    int selectedId = -1;
};
