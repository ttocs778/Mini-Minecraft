#pragma once
#include "chunk.h"

namespace TerrainGen {

constexpr int WATER_LEVEL = 138;
constexpr int STONE_LEVEL = 128;
constexpr int SNOW_LEVEL = 200;
constexpr int LAVA_LEVEL = 25;
//Columns whose surface is at least this high are carved all the way up, opening caves to the surface
constexpr int CAVE_SURFACE_MIN_HEIGHT = 144;

enum Biome { TUNDRA, TAIGA, PLAINS, FOREST, DESERT, SWAMP, BIOME_COUNT };
using BiomeWeights = std::array<float, BIOME_COUNT>;

struct Column {
    int height;
    Biome biome;
    bool mountain;
    bool frozen;
    int snowStart;
};

float perlin(glm::vec2 p);
float fbm(glm::vec2 p, int octaves);
float ridgedFbm(glm::vec2 p, int octaves);
float worley(glm::vec2 p);
float perlin3D(glm::vec3 p);

float temperature(glm::vec2 p);
float moisture(glm::vec2 p);
BiomeWeights biomeWeights(glm::vec2 p);

int grasslandHeight(int x, int z);
int mountainHeight(int x, int z);

float biomeBlend(int x, int z);

int terrainHeight(int x, int z);

int snowDepth(int height, int snowLevel);
float caveDensity(int x, int y, int z);

Column columnAt(int x, int z);
BlockType blockAt(const Column &column, int y);
bool isCaveOpening(int x, int z, int height);
glm::vec3 grassColor(int x, int z);

BlockType heightMapBlock(BlockType top, int depth);

}
