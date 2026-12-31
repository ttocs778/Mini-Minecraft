#pragma once
#include "chunk.h"

namespace Assets {

struct Block {
    int x, y, z;
    BlockType type;
    bool replaces;
};

std::vector<Block> blocksInChunk(int minX, int minZ);

}
