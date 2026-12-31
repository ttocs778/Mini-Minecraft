#pragma once
#include "chunk.h"
#include <QString>

struct HeightMap {
    int width = 0;
    int depth = 0;
    std::vector<int> heights;
    std::vector<BlockType> types;

    bool load(const QString &path);
};
