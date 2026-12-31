#include "terraingen.h"

namespace {

//Tunable parameters
const float GRASS_HILL_GRID = 48.f;
const float GRASS_DETAIL_GRID = 24.f;
const float GRASS_DETAIL_WEIGHT = 0.25f;
const float GRASS_VALLEY_WIDTH = 0.25f;
const float GRASS_MIN_HEIGHT = 130.f;
const float GRASS_MAX_HEIGHT = 165.f;

const float MOUNTAIN_GRID = 80.f;
const int MOUNTAIN_OCTAVES = 4;
const float MOUNTAIN_OCTAVE_GAIN = 0.4f;
const float MOUNTAIN_SHARPNESS = 2.5f;
const float MOUNTAIN_MIN_HEIGHT = 140.f;
const float MOUNTAIN_MAX_HEIGHT = 250.f;

const int SNOW_LAYER_STEP = 6;
//Mountain snow starts this many blocks lower in the coldest climate and this many higher in the hottest
const float SNOW_CLIMATE_SHIFT = 40.f;

const float BIOME_GRID = 200.f;
const float BIOME_EDGE_LOW = 0.52f;
const float BIOME_EDGE_HIGH = 0.72f;

const float CLIMATE_GRID = 260.f;
const int CLIMATE_OCTAVES = 2;
const glm::vec2 TEMPERATURE_OFFSET(71.3f, 18.9f);
const glm::vec2 MOISTURE_OFFSET(513.7f, 271.3f);
//Temperature runs from 0 to 1: below COLD_EDGE is cold, above HOT_EDGE is hot, between them is mild
const float COLD_EDGE = 0.44f;
const float HOT_EDGE = 0.56f;
//Moisture runs from 0 to 1: above WET_EDGE is wet, below it is dry
const float WET_EDGE = 0.5f;
//Half-width of the temperature or moisture range over which two neighbouring biomes blend
const float CLIMATE_BLEND = 0.04f;
//Random amount added to temperature and moisture when picking a column's surface blocks, so biome borders are ragged
const float BORDER_JITTER = 0.012f;

const float TUNDRA_GRID = 90.f;
const float TUNDRA_MIN_HEIGHT = 129.f;
const float TUNDRA_MAX_HEIGHT = 149.f;

const float TAIGA_GRID = 70.f;
const int TAIGA_OCTAVES = 3;
const float TAIGA_MIN_HEIGHT = 130.f;
const float TAIGA_MAX_HEIGHT = 178.f;

const float FOREST_GRID = 56.f;
const int FOREST_OCTAVES = 3;
const float FOREST_MIN_HEIGHT = 134.f;
const float FOREST_MAX_HEIGHT = 174.f;

const float DESERT_BASE_GRID = 140.f;
const float DESERT_MIN_HEIGHT = 141.f;
const float DESERT_BASE_RANGE = 6.f;
//Dunes are long ridges: the first number is their length and the second their spacing
const glm::vec2 DUNE_GRID(72.f, 26.f);
const float DUNE_HEIGHT = 10.f;
const glm::mat2 DUNE_ROTATION(0.8f, 0.6f, -0.6f, 0.8f);

const float SWAMP_GRID = 36.f;
const float SWAMP_MIN_HEIGHT = 131.f;
const float SWAMP_MAX_HEIGHT = 143.f;

const int SAND_DEPTH = 4;
//A height map column is this many blocks of its pixel's block type on top of stone
const int HEIGHT_MAP_TOP_DEPTH = 3;
const int TUNDRA_SNOW_DEPTH = 2;
//Plains and forest columns no higher than this many blocks above the water are beaches
const int BEACH_HEIGHT = 1;

//Average color of the grass in each biome, in the order of the Biome enum
const std::array<glm::vec3, TerrainGen::BIOME_COUNT> GRASS_COLORS = {
    glm::vec3(0.46f, 0.64f, 0.52f),
    glm::vec3(0.36f, 0.58f, 0.42f),
    glm::vec3(0.44f, 0.70f, 0.26f),
    glm::vec3(0.24f, 0.55f, 0.16f),
    glm::vec3(0.75f, 0.70f, 0.33f),
    glm::vec3(0.36f, 0.42f, 0.20f)
};

const glm::vec3 CAVE_GRID(32.f, 32.f, 32.f);
//Tunnels are carved where two 3D Perlin samples are both within this distance of zero
const float CAVE_TUNNEL_WIDTH = 0.11f;
const glm::vec3 CAVE_SECOND_SAMPLE_OFFSET(31.4f, 47.9f, 12.3f);
const glm::vec3 CAVERN_GRID(40.f, 24.f, 40.f);
//Caverns are carved where 3D Perlin noise is negative at LAVA_LEVEL and below,
//and become rarer with each block above it until they vanish this many blocks higher
const float CAVERN_FADE_HEIGHT = 60.f;

//Perlin noise with unit gradients peaks near +-0.7, so rescale it to about +-1
const float PERLIN_SCALE = 1.4f;

//Each octave is rotated and doubled in frequency so that the
//octaves' grids do not line up with each other or with the world axes
const glm::mat2 OCTAVE_TRANSFORM = 2.f * glm::mat2(0.8f, 0.6f, -0.6f, 0.8f);
const glm::vec2 OCTAVE_OFFSET(37.2f, 91.7f);

glm::vec2 random2(glm::vec2 p) {
    return glm::fract(glm::sin(glm::vec2(glm::dot(p, glm::vec2(127.1f, 311.7f)),
                                         glm::dot(p, glm::vec2(269.5f, 183.3f))))
                      * 43758.5453f);
}

float surflet(glm::vec2 p, glm::vec2 gridPoint) {
    glm::vec2 t = glm::abs(p - gridPoint);
    glm::vec2 falloff = glm::vec2(1.f) - 6.f * t * t * t * t * t
                        + 15.f * t * t * t * t - 10.f * t * t * t;
    glm::vec2 gradient = random2(gridPoint) * 2.f - glm::vec2(1.f);
    gradient = glm::dot(gradient, gradient) > 0.f ? glm::normalize(gradient) : glm::vec2(1.f, 0.f);
    glm::vec2 diff = p - gridPoint;
    return glm::dot(diff, gradient) * falloff.x * falloff.y;
}

glm::vec3 random3(glm::vec3 p) {
    return glm::fract(glm::sin(glm::vec3(glm::dot(p, glm::vec3(127.1f, 311.7f, 191.999f)),
                                         glm::dot(p, glm::vec3(269.5f, 183.3f, 765.54f)),
                                         glm::dot(p, glm::vec3(420.69f, 631.2f, 109.21f))))
                      * 43758.5453f);
}

float surflet(glm::vec3 p, glm::vec3 gridPoint) {
    glm::vec3 t = glm::abs(p - gridPoint);
    glm::vec3 falloff = glm::vec3(1.f) - 6.f * t * t * t * t * t
                        + 15.f * t * t * t * t - 10.f * t * t * t;
    glm::vec3 gradient = random3(gridPoint) * 2.f - glm::vec3(1.f);
    gradient = glm::dot(gradient, gradient) > 0.f ? glm::normalize(gradient) : glm::vec3(1.f, 0.f, 0.f);
    glm::vec3 diff = p - gridPoint;
    return glm::dot(diff, gradient) * falloff.x * falloff.y * falloff.z;
}

int clampHeight(float h) {
    return glm::clamp(static_cast<int>(glm::floor(h)), 0, 255);
}

float hills(glm::vec2 p, float grid, int octaves) {
    return TerrainGen::fbm(p / grid, octaves) * 0.5f + 0.5f;
}

float grasslandHeightAt(glm::vec2 p) {
    float hillShape = glm::smoothstep(GRASS_VALLEY_WIDTH, 1.f, 1.f - TerrainGen::worley(p / GRASS_HILL_GRID));
    float detail = hills(p, GRASS_DETAIL_GRID, 2);
    return glm::mix(GRASS_MIN_HEIGHT, GRASS_MAX_HEIGHT, glm::mix(hillShape, detail, GRASS_DETAIL_WEIGHT));
}

float mountainHeightAt(glm::vec2 p) {
    float n = glm::pow(TerrainGen::ridgedFbm(OCTAVE_TRANSFORM * p / (2.f * MOUNTAIN_GRID), MOUNTAIN_OCTAVES), MOUNTAIN_SHARPNESS);
    return glm::mix(MOUNTAIN_MIN_HEIGHT, MOUNTAIN_MAX_HEIGHT, n);
}

float lowlandHeightAt(TerrainGen::Biome biome, glm::vec2 p) {
    switch(biome) {
    case TerrainGen::TUNDRA:
        return glm::mix(TUNDRA_MIN_HEIGHT, TUNDRA_MAX_HEIGHT, hills(p, TUNDRA_GRID, 2));
    case TerrainGen::TAIGA:
        return glm::mix(TAIGA_MIN_HEIGHT, TAIGA_MAX_HEIGHT, hills(p, TAIGA_GRID, TAIGA_OCTAVES));
    case TerrainGen::PLAINS:
        return grasslandHeightAt(p);
    case TerrainGen::FOREST:
        return glm::mix(FOREST_MIN_HEIGHT, FOREST_MAX_HEIGHT, hills(p, FOREST_GRID, FOREST_OCTAVES));
    case TerrainGen::DESERT: {
        float ridge = 1.f - glm::abs(TerrainGen::perlin(DUNE_ROTATION * p / DUNE_GRID));
        return DESERT_MIN_HEIGHT + DESERT_BASE_RANGE * hills(p, DESERT_BASE_GRID, 2) + DUNE_HEIGHT * ridge * ridge;
    }
    default:
        return glm::mix(SWAMP_MIN_HEIGHT, SWAMP_MAX_HEIGHT, hills(p, SWAMP_GRID, 2));
    }
}

TerrainGen::BiomeWeights weightsFor(float temperature, float moisture) {
    float cold = 1.f - glm::smoothstep(COLD_EDGE - CLIMATE_BLEND, COLD_EDGE + CLIMATE_BLEND, temperature);
    float hot = glm::smoothstep(HOT_EDGE - CLIMATE_BLEND, HOT_EDGE + CLIMATE_BLEND, temperature);
    float mild = 1.f - cold - hot;
    float wet = glm::smoothstep(WET_EDGE - CLIMATE_BLEND, WET_EDGE + CLIMATE_BLEND, moisture);
    float dry = 1.f - wet;
    return {cold * dry, cold * wet, mild * dry, mild * wet, hot * dry, hot * wet};
}

int blendedHeight(glm::vec2 p, const TerrainGen::BiomeWeights &weights, float mountainBlend) {
    float lowland = 0.f;
    for(int i = 0; i < TerrainGen::BIOME_COUNT; ++i) {
        if(weights[i] > 0.f) {
            lowland += weights[i] * lowlandHeightAt(static_cast<TerrainGen::Biome>(i), p);
        }
    }
    if(mountainBlend <= 0.f) {
        return clampHeight(lowland);
    }
    return clampHeight(glm::mix(lowland, mountainHeightAt(p), mountainBlend));
}

int snowLevelFor(float temperature) {
    float warmth = glm::smoothstep(COLD_EDGE, HOT_EDGE, temperature);
    return TerrainGen::SNOW_LEVEL + static_cast<int>(glm::mix(-SNOW_CLIMATE_SHIFT, SNOW_CLIMATE_SHIFT, warmth));
}

}

namespace TerrainGen {

float perlin(glm::vec2 p) {
    glm::vec2 cell = glm::floor(p);
    float sum = 0.f;
    for(int dx = 0; dx <= 1; ++dx) {
        for(int dz = 0; dz <= 1; ++dz) {
            sum += surflet(p, cell + glm::vec2(dx, dz));
        }
    }
    return glm::clamp(sum * PERLIN_SCALE, -1.f, 1.f);
}

float fbm(glm::vec2 p, int octaves) {
    float sum = 0.f, amplitude = 0.5f, total = 0.f;
    for(int i = 0; i < octaves; ++i) {
        sum += amplitude * perlin(p);
        total += amplitude;
        p = OCTAVE_TRANSFORM * p + OCTAVE_OFFSET;
        amplitude *= 0.5f;
    }
    return sum / total;
}

float ridgedFbm(glm::vec2 p, int octaves) {
    float sum = 0.f, amplitude = 0.5f, total = 0.f;
    for(int i = 0; i < octaves; ++i) {
        sum += amplitude * (1.f - glm::abs(perlin(p)));
        total += amplitude;
        p = OCTAVE_TRANSFORM * p + OCTAVE_OFFSET;
        amplitude *= MOUNTAIN_OCTAVE_GAIN;
    }
    return sum / total;
}

float worley(glm::vec2 p) {
    glm::vec2 cell = glm::floor(p);
    float minDist = 1.f;
    for(int dx = -1; dx <= 1; ++dx) {
        for(int dz = -1; dz <= 1; ++dz) {
            glm::vec2 neighbor = cell + glm::vec2(dx, dz);
            glm::vec2 point = neighbor + random2(neighbor);
            minDist = glm::min(minDist, glm::distance(p, point));
        }
    }
    return minDist;
}

float perlin3D(glm::vec3 p) {
    glm::vec3 cell = glm::floor(p);
    float sum = 0.f;
    for(int dx = 0; dx <= 1; ++dx) {
        for(int dy = 0; dy <= 1; ++dy) {
            for(int dz = 0; dz <= 1; ++dz) {
                sum += surflet(p, cell + glm::vec3(dx, dy, dz));
            }
        }
    }
    return sum;
}

float temperature(glm::vec2 p) {
    return fbm(p / CLIMATE_GRID + TEMPERATURE_OFFSET, CLIMATE_OCTAVES) * 0.5f + 0.5f;
}

float moisture(glm::vec2 p) {
    return fbm(p / CLIMATE_GRID + MOISTURE_OFFSET, CLIMATE_OCTAVES) * 0.5f + 0.5f;
}

BiomeWeights biomeWeights(glm::vec2 p) {
    return weightsFor(temperature(p), moisture(p));
}

int grasslandHeight(int x, int z) {
    return clampHeight(grasslandHeightAt(glm::vec2(x, z)));
}

int mountainHeight(int x, int z) {
    return clampHeight(mountainHeightAt(glm::vec2(x, z)));
}

float biomeBlend(int x, int z) {
    float n = perlin(glm::vec2(x, z) / BIOME_GRID) * 0.5f + 0.5f;
    return glm::smoothstep(BIOME_EDGE_LOW, BIOME_EDGE_HIGH, n);
}

int terrainHeight(int x, int z) {
    glm::vec2 p(x, z);
    return blendedHeight(p, biomeWeights(p), biomeBlend(x, z));
}

int snowDepth(int height, int snowLevel) {
    if(height <= snowLevel) {
        return 0;
    }
    return 1 + (height - snowLevel) / SNOW_LAYER_STEP;
}

float caveDensity(int x, int y, int z) {
    glm::vec3 p = glm::vec3(x, y, z) / CAVE_GRID;
    float first = glm::abs(perlin3D(p));
    float tunnel = first - CAVE_TUNNEL_WIDTH;
    if(tunnel < 0.f) {
        float second = glm::abs(perlin3D(p + CAVE_SECOND_SAMPLE_OFFSET));
        tunnel = glm::length(glm::vec2(first, second)) - CAVE_TUNNEL_WIDTH;
    }
    float height = glm::max(0, y - LAVA_LEVEL) / CAVERN_FADE_HEIGHT;
    if(tunnel < 0.f || height >= 1.f) {
        return tunnel;
    }
    return glm::min(tunnel, perlin3D(glm::vec3(x, y, z) / CAVERN_GRID) + height);
}

Column columnAt(int x, int z) {
    glm::vec2 p(x, z);
    float t = temperature(p);
    float m = moisture(p);
    float mountainBlend = biomeBlend(x, z);

    Column column;
    column.height = blendedHeight(p, weightsFor(t, m), mountainBlend);

    glm::vec2 jitter = (random2(p) * 2.f - glm::vec2(1.f)) * BORDER_JITTER;
    BiomeWeights weights = weightsFor(t + jitter.x, m + jitter.y);
    int biome = 0;
    for(int i = 1; i < BIOME_COUNT; ++i) {
        if(weights[i] > weights[biome]) {
            biome = i;
        }
    }
    column.biome = static_cast<Biome>(biome);
    column.mountain = mountainBlend > 0.5f;
    column.frozen = column.biome == TUNDRA || column.biome == TAIGA;
    column.snowStart = column.height - snowDepth(column.height, snowLevelFor(t));
    return column;
}

BlockType blockAt(const Column &column, int y) {
    if(column.mountain) {
        if(y > column.snowStart) {
            return SNOW;
        }
        return column.biome == DESERT ? SANDSTONE : STONE;
    }
    int depth = column.height - y;
    bool underwater = column.height < WATER_LEVEL;
    switch(column.biome) {
    case DESERT:
        return depth < SAND_DEPTH ? SAND : SANDSTONE;
    case TUNDRA:
        return (depth < TUNDRA_SNOW_DEPTH && !underwater) ? SNOW : DIRT;
    case TAIGA:
        return (depth == 0 && !underwater) ? SNOWY_GRASS : DIRT;
    case SWAMP:
        return (depth == 0 && !underwater) ? GRASS : DIRT;
    default:
        if(column.height <= WATER_LEVEL + BEACH_HEIGHT) {
            return depth < SAND_DEPTH ? SAND : DIRT;
        }
        return depth == 0 ? GRASS : DIRT;
    }
}

BlockType heightMapBlock(BlockType top, int depth) {
    if(depth >= HEIGHT_MAP_TOP_DEPTH) {
        return STONE;
    }
    if(top == GRASS && depth > 0) {
        return DIRT;
    }
    return top;
}

bool isCaveOpening(int x, int z, int height) {
    return height >= CAVE_SURFACE_MIN_HEIGHT && caveDensity(x, height, z) < 0.f;
}

glm::vec3 grassColor(int x, int z) {
    BiomeWeights weights = biomeWeights(glm::vec2(x, z));
    glm::vec3 color(0.f);
    for(int i = 0; i < BIOME_COUNT; ++i) {
        color += weights[i] * GRASS_COLORS[i];
    }
    return color;
}

}
