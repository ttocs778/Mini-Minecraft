#include "assets.h"
#include "terraingen.h"

namespace {

//Each kind of asset has its own grid of square cells this many blocks wide, with at most one asset per cell
const int TREE_CELL = 5;
const int SPIKE_CELL = 18;
const int PYRAMID_CELL = 96;
//How far an asset can reach sideways from its base, in blocks
const int TREE_REACH = 6;
const int SPIKE_REACH = 6;
const int PYRAMID_REACH = 18;

const unsigned int TREE_SEED = 1;
const unsigned int SPIKE_SEED = 2;
const unsigned int PYRAMID_SEED = 3;

//Chance that a tree cell grows a tree, per biome in the order of the Biome enum
const std::array<float, TerrainGen::BIOME_COUNT> TREE_DENSITY = {0.03f, 0.5f, 0.04f, 0.6f, 0.08f, 0.3f};
const float MAX_TREE_DENSITY = 0.6f;
//Plains trees gather in groves: where this noise is above the threshold the chance rises to GROVE_DENSITY
const float GROVE_GRID = 60.f;
const float GROVE_THRESHOLD = 0.2f;
const float GROVE_DENSITY = 0.45f;
const float BIG_OAK_CHANCE = 0.12f;
const float SPIKE_CHANCE = 0.3f;
const float PYRAMID_CHANCE = 0.7f;
//No assets where the terrain is blended this far toward mountains
const float MAX_MOUNTAIN_BLEND = 0.3f;
//Swamp trees can stand in water up to this deep
const int SWAMP_TREE_WATER_DEPTH = 3;

const int OAK_MIN_TRUNK = 4;
const int OAK_MAX_TRUNK = 6;
const int BIG_OAK_MIN_TRUNK = 8;
const int BIG_OAK_MAX_TRUNK = 12;
const float BIG_OAK_CROWN_RADIUS = 3.5f;
const float BIG_OAK_BRANCH_RADIUS = 2.5f;
//Chance that a block on the outer shell of a round canopy is left out
const float CANOPY_GAP_CHANCE = 0.3f;

const int SPRUCE_MIN_TRUNK = 7;
const int SPRUCE_MAX_TRUNK = 11;
//Radius of each layer of spruce leaves, from the top down
const std::array<int, 10> SPRUCE_RADII = {1, 2, 1, 2, 3, 2, 3, 2, 3, 2};

const int SWAMP_MIN_TRUNK = 5;
const int SWAMP_MAX_TRUNK = 8;
const float VINE_CHANCE = 0.35f;
const int VINE_MAX_LENGTH = 3;

const int CACTUS_MIN_HEIGHT = 2;
const int CACTUS_MAX_HEIGHT = 4;

const int SPIKE_MIN_HEIGHT = 9;
const int SPIKE_MAX_HEIGHT = 26;
//Base radius of an ice spike: a fixed part plus a part that grows with its height
const float SPIKE_BASE_RADIUS = 1.2f;
const float SPIKE_RADIUS_PER_HEIGHT = 0.07f;
//Most a spike can lean sideways for each block it rises
const float SPIKE_MAX_LEAN = 0.1f;
const int SPIKE_ROOT_DEPTH = 2;

//Half the width of a pyramid's base
const int PYRAMID_MIN_SIZE = 9;
const int PYRAMID_MAX_SIZE = 13;
const int PYRAMID_FOUNDATION_DEPTH = 4;
const int PYRAMID_GOLD_LAYERS = 2;
const int CHAMBER_HALF_WIDTH = 3;
const int CHAMBER_HEIGHT = 4;
const int CORRIDOR_HEIGHT = 2;
//The corridor is dug this many blocks past the pyramid's edge so that sand does not block the door
const int CORRIDOR_OVERSHOOT = 4;

class Random {
public:
    Random(int x, int z, unsigned int seed) {
        unsigned int h = static_cast<unsigned int>(x) * 374761393u
                         + static_cast<unsigned int>(z) * 668265263u
                         + seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        m_state = h ^ (h >> 16);
        unit();
    }

    float unit() {
        m_state = m_state * 1664525u + 1013904223u;
        return (m_state >> 8) / 16777216.f;
    }

    int range(int low, int high) {
        return glm::min(high, low + static_cast<int>(unit() * (high - low + 1)));
    }

private:
    unsigned int m_state;
};

struct Builder {
    int minX, minZ;
    std::vector<Assets::Block> blocks;

    void put(int x, int y, int z, BlockType type, bool replaces) {
        int localX = x - minX;
        int localZ = z - minZ;
        if(localX < 0 || localX >= CHUNK_WIDTH || localZ < 0 || localZ >= CHUNK_WIDTH
           || y < 1 || y >= CHUNK_HEIGHT) {
            return;
        }
        blocks.push_back({localX, y, localZ, type, replaces});
    }
};

struct Pyramid {
    glm::ivec3 base;
    int size;
    int doorSide;
};

int floorDiv(int a, int b) {
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

template <typename Function>
void forEachCell(const Builder &builder, int cell, int reach, Function function) {
    int lastX = floorDiv(builder.minX + CHUNK_WIDTH - 1 + reach, cell);
    int lastZ = floorDiv(builder.minZ + CHUNK_WIDTH - 1 + reach, cell);
    for(int cellX = floorDiv(builder.minX - reach, cell); cellX <= lastX; ++cellX) {
        for(int cellZ = floorDiv(builder.minZ - reach, cell); cellZ <= lastZ; ++cellZ) {
            function(cellX, cellZ);
        }
    }
}

void trunk(Builder &builder, glm::ivec3 base, int height, BlockType log) {
    for(int y = base.y; y < base.y + height; ++y) {
        builder.put(base.x, y, base.z, log, true);
    }
}

void canopy(Builder &builder, glm::ivec3 center, float radius, Random &random) {
    int reach = static_cast<int>(glm::ceil(radius));
    float inner = (radius - 1.f) * (radius - 1.f);
    for(int dx = -reach; dx <= reach; ++dx) {
        for(int dy = -reach; dy <= reach; ++dy) {
            for(int dz = -reach; dz <= reach; ++dz) {
                float distance = static_cast<float>(dx * dx + dy * dy + dz * dz);
                if(distance > radius * radius) {
                    continue;
                }
                if(distance > inner && random.unit() < CANOPY_GAP_CHANCE) {
                    continue;
                }
                builder.put(center.x + dx, center.y + dy, center.z + dz, OAK_LEAVES, false);
            }
        }
    }
}

void oak(Builder &builder, glm::ivec3 base, Random &random) {
    int height = random.range(OAK_MIN_TRUNK, OAK_MAX_TRUNK);
    int top = base.y + height;
    for(int y = top - 3; y <= top; ++y) {
        int radius = (y >= top - 1) ? 1 : 2;
        for(int dx = -radius; dx <= radius; ++dx) {
            for(int dz = -radius; dz <= radius; ++dz) {
                bool corner = glm::abs(dx) == radius && glm::abs(dz) == radius;
                if(corner && (y == top || random.unit() < 0.5f)) {
                    continue;
                }
                builder.put(base.x + dx, y, base.z + dz, OAK_LEAVES, false);
            }
        }
    }
    trunk(builder, base, height, OAK_LOG);
}

void bigOak(Builder &builder, glm::ivec3 base, Random &random) {
    int height = random.range(BIG_OAK_MIN_TRUNK, BIG_OAK_MAX_TRUNK);
    glm::ivec3 crown(base.x, base.y + height - 1, base.z);
    canopy(builder, crown, BIG_OAK_CROWN_RADIUS, random);

    int branches = random.range(2, 3);
    for(int i = 0; i < branches; ++i) {
        glm::ivec3 offset(random.range(-3, 3), -random.range(2, 4), random.range(-3, 3));
        canopy(builder, crown + offset, BIG_OAK_BRANCH_RADIUS, random);
        int steps = glm::max(glm::abs(offset.x), glm::abs(offset.z));
        for(int step = 1; step <= steps; ++step) {
            builder.put(crown.x + offset.x * step / steps, crown.y + offset.y,
                        crown.z + offset.z * step / steps, OAK_LOG, true);
        }
    }
    trunk(builder, base, height, OAK_LOG);
}

void spruce(Builder &builder, glm::ivec3 base, Random &random, bool snowy) {
    int height = random.range(SPRUCE_MIN_TRUNK, SPRUCE_MAX_TRUNK);
    int bare = random.range(1, 3);
    int top = base.y + height;
    BlockType exposed = snowy ? SNOWY_SPRUCE_LEAVES : SPRUCE_LEAVES;

    std::array<std::array<bool, 7>, 7> covered{};
    builder.put(base.x, top, base.z, exposed, false);
    covered[3][3] = true;
    for(int layer = 0; layer < static_cast<int>(SPRUCE_RADII.size()); ++layer) {
        int y = top - 1 - layer;
        if(y < base.y + bare) {
            break;
        }
        int radius = SPRUCE_RADII[layer];
        int limit = radius * radius + (radius > 1 ? 1 : 0);
        for(int dx = -radius; dx <= radius; ++dx) {
            for(int dz = -radius; dz <= radius; ++dz) {
                if(dx * dx + dz * dz > limit) {
                    continue;
                }
                bool &isCovered = covered[dx + 3][dz + 3];
                builder.put(base.x + dx, y, base.z + dz, isCovered ? SPRUCE_LEAVES : exposed, false);
                isCovered = true;
            }
        }
    }
    trunk(builder, base, height, SPRUCE_LOG);
}

void swampTree(Builder &builder, glm::ivec3 base, Random &random) {
    int height = random.range(SWAMP_MIN_TRUNK, SWAMP_MAX_TRUNK);
    int top = base.y + height;
    const std::array<int, 3> radii = {3, 2, 1};
    for(int layer = 0; layer < 3; ++layer) {
        int radius = radii[layer];
        int y = top - 1 + layer;
        for(int dx = -radius; dx <= radius; ++dx) {
            for(int dz = -radius; dz <= radius; ++dz) {
                int distance = dx * dx + dz * dz;
                if(distance > radius * radius + 1) {
                    continue;
                }
                builder.put(base.x + dx, y, base.z + dz, OAK_LEAVES, false);
                if(layer == 0 && distance >= 8 && random.unit() < VINE_CHANCE) {
                    int length = random.range(1, VINE_MAX_LENGTH);
                    for(int drop = 1; drop <= length; ++drop) {
                        builder.put(base.x + dx, y - drop, base.z + dz, OAK_LEAVES, false);
                    }
                }
            }
        }
    }
    trunk(builder, base, height, OAK_LOG);
}

void cactus(Builder &builder, glm::ivec3 base, Random &random) {
    int height = random.range(CACTUS_MIN_HEIGHT, CACTUS_MAX_HEIGHT);
    for(int y = base.y; y < base.y + height; ++y) {
        builder.put(base.x, y, base.z, CACTUS, false);
    }
}

void iceSpike(Builder &builder, glm::ivec3 base, Random &random) {
    int height = random.range(SPIKE_MIN_HEIGHT, SPIKE_MAX_HEIGHT);
    float baseRadius = SPIKE_BASE_RADIUS + SPIKE_RADIUS_PER_HEIGHT * height + 0.6f * random.unit();
    glm::vec2 lean = (glm::vec2(random.unit(), random.unit()) * 2.f - glm::vec2(1.f)) * SPIKE_MAX_LEAN;
    for(int dy = -SPIKE_ROOT_DEPTH; dy < height; ++dy) {
        float rise = static_cast<float>(glm::max(dy, 0));
        float radius = glm::max(0.75f, baseRadius * (1.f - rise / height));
        glm::vec2 center = glm::vec2(base.x + 0.5f, base.z + 0.5f) + lean * rise;
        glm::ivec2 low(glm::floor(center - glm::vec2(radius)));
        glm::ivec2 high(glm::floor(center + glm::vec2(radius)));
        for(int x = low.x; x <= high.x; ++x) {
            for(int z = low.y; z <= high.y; ++z) {
                if(glm::distance(glm::vec2(x + 0.5f, z + 0.5f), center) <= radius) {
                    builder.put(x, base.y + dy, z, ICE, true);
                }
            }
        }
    }
}

bool pyramidInCell(int cellX, int cellZ, Pyramid *pyramid) {
    Random random(cellX, cellZ, PYRAMID_SEED);
    if(random.unit() >= PYRAMID_CHANCE) {
        return false;
    }
    int size = random.range(PYRAMID_MIN_SIZE, PYRAMID_MAX_SIZE);
    int margin = size + CORRIDOR_OVERSHOOT + 1;
    int x = cellX * PYRAMID_CELL + random.range(margin, PYRAMID_CELL - 1 - margin);
    int z = cellZ * PYRAMID_CELL + random.range(margin, PYRAMID_CELL - 1 - margin);
    int doorSide = random.unit() < 0.5f ? -1 : 1;

    int floorY = CHUNK_HEIGHT;
    for(int dx = -size; dx <= size; dx += size) {
        for(int dz = -size; dz <= size; dz += size) {
            if(TerrainGen::biomeBlend(x + dx, z + dz) > MAX_MOUNTAIN_BLEND) {
                return false;
            }
            TerrainGen::Column column = TerrainGen::columnAt(x + dx, z + dz);
            if(column.biome != TerrainGen::DESERT) {
                return false;
            }
            floorY = glm::min(floorY, column.height);
        }
    }
    *pyramid = {glm::ivec3(x, floorY, z), size, doorSide};
    return true;
}

bool insidePyramid(int x, int z) {
    Pyramid pyramid;
    if(!pyramidInCell(floorDiv(x, PYRAMID_CELL), floorDiv(z, PYRAMID_CELL), &pyramid)) {
        return false;
    }
    int reach = pyramid.size + CORRIDOR_OVERSHOOT;
    return glm::abs(x - pyramid.base.x) <= reach && glm::abs(z - pyramid.base.z) <= reach;
}

void buildPyramid(Builder &builder, const Pyramid &pyramid) {
    glm::ivec3 base = pyramid.base;
    int size = pyramid.size;
    for(int dx = -size; dx <= size; ++dx) {
        for(int dz = -size; dz <= size; ++dz) {
            for(int y = base.y - PYRAMID_FOUNDATION_DEPTH + 1; y <= base.y; ++y) {
                builder.put(base.x + dx, y, base.z + dz, SANDSTONE, true);
            }
        }
    }
    for(int layer = 0; layer <= size; ++layer) {
        int half = size - layer;
        BlockType type = (layer > size - PYRAMID_GOLD_LAYERS) ? GOLD : SANDSTONE;
        for(int dx = -half; dx <= half; ++dx) {
            for(int dz = -half; dz <= half; ++dz) {
                builder.put(base.x + dx, base.y + 1 + layer, base.z + dz, type, true);
            }
        }
    }
    for(int dx = -CHAMBER_HALF_WIDTH; dx <= CHAMBER_HALF_WIDTH; ++dx) {
        for(int dz = -CHAMBER_HALF_WIDTH; dz <= CHAMBER_HALF_WIDTH; ++dz) {
            for(int y = base.y + 1; y <= base.y + CHAMBER_HEIGHT; ++y) {
                builder.put(base.x + dx, y, base.z + dz, EMPTY, true);
            }
        }
    }
    for(int distance = CHAMBER_HALF_WIDTH + 1; distance <= size + CORRIDOR_OVERSHOOT; ++distance) {
        for(int y = base.y + 1; y <= base.y + CORRIDOR_HEIGHT; ++y) {
            builder.put(base.x + pyramid.doorSide * distance, y, base.z, EMPTY, true);
        }
    }
    builder.put(base.x, base.y + 1, base.z, SANDSTONE, true);
    builder.put(base.x, base.y + 2, base.z, GOLD, true);
}

void placePyramids(Builder &builder) {
    forEachCell(builder, PYRAMID_CELL, PYRAMID_REACH, [&](int cellX, int cellZ) {
        Pyramid pyramid;
        if(pyramidInCell(cellX, cellZ, &pyramid)) {
            buildPyramid(builder, pyramid);
        }
    });
}

void placeSpikes(Builder &builder) {
    forEachCell(builder, SPIKE_CELL, SPIKE_REACH, [&](int cellX, int cellZ) {
        Random random(cellX, cellZ, SPIKE_SEED);
        int x = cellX * SPIKE_CELL + random.range(0, SPIKE_CELL - 1);
        int z = cellZ * SPIKE_CELL + random.range(0, SPIKE_CELL - 1);
        if(random.unit() >= SPIKE_CHANCE || TerrainGen::biomeBlend(x, z) > MAX_MOUNTAIN_BLEND) {
            return;
        }
        TerrainGen::Column column = TerrainGen::columnAt(x, z);
        if(column.biome != TerrainGen::TUNDRA || TerrainGen::isCaveOpening(x, z, column.height)) {
            return;
        }
        int ground = glm::max(column.height, TerrainGen::WATER_LEVEL);
        iceSpike(builder, glm::ivec3(x, ground + 1, z), random);
    });
}

void placeTrees(Builder &builder) {
    forEachCell(builder, TREE_CELL, TREE_REACH, [&](int cellX, int cellZ) {
        Random random(cellX, cellZ, TREE_SEED);
        int x = cellX * TREE_CELL + random.range(0, TREE_CELL - 2);
        int z = cellZ * TREE_CELL + random.range(0, TREE_CELL - 2);
        float roll = random.unit();
        if(roll >= MAX_TREE_DENSITY || TerrainGen::biomeBlend(x, z) > MAX_MOUNTAIN_BLEND) {
            return;
        }
        TerrainGen::Column column = TerrainGen::columnAt(x, z);
        float density = TREE_DENSITY[column.biome];
        if(column.biome == TerrainGen::PLAINS
           && TerrainGen::fbm(glm::vec2(x, z) / GROVE_GRID, 2) > GROVE_THRESHOLD) {
            density = GROVE_DENSITY;
        }
        if(roll >= density || TerrainGen::isCaveOpening(x, z, column.height)) {
            return;
        }

        BlockType ground = TerrainGen::blockAt(column, column.height);
        int waterDepth = TerrainGen::WATER_LEVEL - column.height;
        glm::ivec3 base(x, column.height + 1, z);
        switch(column.biome) {
        case TerrainGen::TUNDRA:
        case TerrainGen::TAIGA:
            if(ground == SNOWY_GRASS || ground == SNOW) {
                spruce(builder, base, random, true);
            }
            break;
        case TerrainGen::PLAINS:
            if(ground == GRASS) {
                oak(builder, base, random);
            }
            break;
        case TerrainGen::FOREST:
            if(ground == GRASS) {
                if(random.unit() < BIG_OAK_CHANCE) {
                    bigOak(builder, base, random);
                } else {
                    oak(builder, base, random);
                }
            }
            break;
        case TerrainGen::DESERT:
            if(ground == SAND && !insidePyramid(x, z)) {
                cactus(builder, base, random);
            }
            break;
        default:
            if(waterDepth <= SWAMP_TREE_WATER_DEPTH) {
                swampTree(builder, base, random);
            }
            break;
        }
    });
}

}

namespace Assets {

std::vector<Block> blocksInChunk(int minX, int minZ) {
    Builder builder{minX, minZ, {}};
    placePyramids(builder);
    placeSpikes(builder);
    placeTrees(builder);
    return builder.blocks;
}

}
