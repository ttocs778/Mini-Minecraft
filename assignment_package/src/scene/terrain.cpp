#include "terrain.h"
#include "terraingen.h"
#include "assets.h"
#include <stdexcept>
#include <iostream>
#include "blocktypeworker.h"
#include "vboworker.h"
#include <QThreadPool>

Terrain::Terrain(OpenGLContext *context)
    : m_chunks(), m_generatedTerrain(),
     mp_context(context)
{}

// Wait for all workers to finish before chunks get deleted,
// otherwise a worker could still be writing into a dead chunk.
Terrain::~Terrain()
{
    QThreadPool::globalInstance()->waitForDone();
}

// Combine two 32-bit ints into one 64-bit int
// where the upper 32 bits are X and the lower 32 bits are Z
int64_t toKey(int x, int z) {
    int64_t xz = 0xffffffffffffffff;
    int64_t x64 = x;
    int64_t z64 = z;

    // Set all lower 32 bits to 1 so we can & with Z later
    xz = (xz & (x64 << 32)) | 0x00000000ffffffff;

    // Set all upper 32 bits to 1 so we can & with XZ
    z64 = z64 | 0xffffffff00000000;

    // Combine
    xz = xz & z64;
    return xz;
}

glm::ivec2 toCoords(int64_t k) {
    // Z is lower 32 bits
    int64_t z = k & 0x00000000ffffffff;
    // If the most significant bit of Z is 1, then it's a negative number
    // so we have to set all the upper 32 bits to 1.
    // Note the 8    V
    if(z & 0x0000000080000000) {
        z = z | 0xffffffff00000000;
    }
    int64_t x = (k >> 32);

    return glm::ivec2(x, z);
}

glm::ivec2 zoneOriginAt(glm::vec3 worldPos) {
    glm::vec2 posXZ(worldPos.x, worldPos.z);
    return ZONE_WIDTH * glm::ivec2(glm::floor(posXZ / static_cast<float>(ZONE_WIDTH)));
}

// Surround calls to this with try-catch if you don't know whether
// the coordinates at x, y, z have a corresponding Chunk
BlockType Terrain::getGlobalBlockAt(int x, int y, int z) const
{
    if(hasChunkAt(x, z)) {
        // Just disallow action below or above min/max height,
        // but don't crash the game over it.
        if(y < 0 || y >= 256) {
            return EMPTY;
        }
        const uPtr<Chunk> &c = getChunkAt(x, z);
        glm::vec2 chunkOrigin = glm::vec2(floor(x / 16.f) * 16, floor(z / 16.f) * 16);
        return c->getLocalBlockAt(static_cast<unsigned int>(x - chunkOrigin.x),
                                  static_cast<unsigned int>(y),
                                  static_cast<unsigned int>(z - chunkOrigin.y));
    }
    else {
        throw std::out_of_range("Coordinates " + std::to_string(x) +
                                " " + std::to_string(y) + " " +
                                std::to_string(z) + " have no Chunk!");
    }
}

BlockType Terrain::getGlobalBlockAt(glm::vec3 p) const {
    return getGlobalBlockAt(p.x, p.y, p.z);
}

bool Terrain::hasChunkAt(int x, int z) const {
    // Map x and z to their nearest Chunk corner
    // By flooring x and z, then multiplying by 16,
    // we clamp (x, z) to its nearest Chunk-space corner,
    // then scale back to a world-space location.
    // Note that floor() lets us handle negative numbers
    // correctly, as floor(-1 / 16.f) gives us -1, as
    // opposed to (int)(-1 / 16.f) giving us 0 (incorrect!).
    int xFloor = static_cast<int>(glm::floor(x / 16.f));
    int zFloor = static_cast<int>(glm::floor(z / 16.f));
    return m_chunks.find(toKey(16 * xFloor, 16 * zFloor)) != m_chunks.end();
}


uPtr<Chunk>& Terrain::getChunkAt(int x, int z) {
    int xFloor = static_cast<int>(glm::floor(x / 16.f));
    int zFloor = static_cast<int>(glm::floor(z / 16.f));
    return m_chunks[toKey(16 * xFloor, 16 * zFloor)];
}


const uPtr<Chunk>& Terrain::getChunkAt(int x, int z) const {
    int xFloor = static_cast<int>(glm::floor(x / 16.f));
    int zFloor = static_cast<int>(glm::floor(z / 16.f));
    return m_chunks.at(toKey(16 * xFloor, 16 * zFloor));
}

void Terrain::setGlobalBlockAt(int x, int y, int z, BlockType t)
{
    if(hasChunkAt(x, z)) {
        uPtr<Chunk> &c = getChunkAt(x, z);
        glm::vec2 chunkOrigin = glm::vec2(floor(x / 16.f) * 16, floor(z / 16.f) * 16);
        c->setLocalBlockAt(static_cast<unsigned int>(x - chunkOrigin.x),
                           static_cast<unsigned int>(y),
                           static_cast<unsigned int>(z - chunkOrigin.y),
                           t);
    }
    else {
        throw std::out_of_range("Coordinates " + std::to_string(x) +
                                " " + std::to_string(y) + " " +
                                std::to_string(z) + " have no Chunk!");
    }
}

Chunk* Terrain::instantiateChunkAt(int x, int z) {
    uPtr<Chunk> chunk = mkU<Chunk>(mp_context, x, z);
    Chunk *cPtr = chunk.get();
    m_chunks[toKey(x, z)] = std::move(chunk);
    // Set the neighbor pointers of itself and its neighbors
    if(hasChunkAt(x, z + 16)) {
        auto &chunkNorth = m_chunks[toKey(x, z + 16)];
        cPtr->linkNeighbor(chunkNorth, ZPOS);
    }
    if(hasChunkAt(x, z - 16)) {
        auto &chunkSouth = m_chunks[toKey(x, z - 16)];
        cPtr->linkNeighbor(chunkSouth, ZNEG);
    }
    if(hasChunkAt(x + 16, z)) {
        auto &chunkEast = m_chunks[toKey(x + 16, z)];
        cPtr->linkNeighbor(chunkEast, XPOS);
    }
    if(hasChunkAt(x - 16, z)) {
        auto &chunkWest = m_chunks[toKey(x - 16, z)];
        cPtr->linkNeighbor(chunkWest, XNEG);
    }
    return cPtr;
}

// Draw every READY chunk in the range. Skip the rest, they have no VBO yet.
// Two passes: every chunk's opaque mesh first, then every chunk's
// transparent mesh, so water is blended over terrain that is already
// in the frame buffer.

// For shadow pass, add drawTransparent to allow only draw untransparent meshes
void Terrain::draw(int minX, int maxX, int minZ, int maxZ, ShaderProgram *shaderProgram, bool drawTransparent = true)
{
    for (bool transparent : {false, true}) {
        if(transparent && !drawTransparent) continue;
        for (int x = minX; x < maxX; x += CHUNK_WIDTH) {
            for (int z = minZ; z < maxZ; z += CHUNK_WIDTH) {
                if (!hasChunkAt(x, z)) continue;
                Chunk* chunk = getChunkAt(x, z).get();
                if (chunk->getState() != ChunkState::READY) continue;
                shaderProgram->drawInterleaved(*chunk, transparent);
            }
        }
    }
}

// Every frame:
// 1. Any zone in 5x5 not generated yet -> generateZone sends a worker
// 2. Pick up filled chunks from box A
// 3. Send VBOWorkers for chunks that can be meshed
// 4. Pick up meshes from box B and upload
// Main thread always keep working.
void Terrain::expandTerrain(glm::vec3 playerPos)
{
    glm::ivec2 currentZone = zoneOriginAt(playerPos);

    for(int dx = -TERRAIN_GEN_RADIUS; dx <= TERRAIN_GEN_RADIUS; ++dx)
    {
        for(int dz = -TERRAIN_GEN_RADIUS; dz <= TERRAIN_GEN_RADIUS; ++dz)
        {
            glm::ivec3 zoneOrigin(currentZone.x + dx * ZONE_WIDTH, 0, currentZone.y + dz * ZONE_WIDTH);
            if(!m_generatedTerrain.count(toKey(zoneOrigin.x, zoneOrigin.z)))
            {
                generateZone(zoneOrigin);
            }
        }
    }

    drainBlockData();
    meshReadyChunks(currentZone);
    drainVBOData();
}

// Main thread only makes the chunks (m_chunks isn't thread safe),
// the heavy block filling goes to a BlocktypeWorker.
void Terrain::generateZone(glm::ivec3 zoneOrigin)
{
    std::vector<Chunk*> zoneChunks;
    for(int chunkX = zoneOrigin.x; chunkX < zoneOrigin.x + ZONE_WIDTH; chunkX += CHUNK_WIDTH)
    {
        for(int chunkZ = zoneOrigin.z; chunkZ < zoneOrigin.z + ZONE_WIDTH; chunkZ += CHUNK_WIDTH)
        {
            zoneChunks.push_back(instantiateChunkAt(chunkX, chunkZ));
        }
    }

    // Mark the zone now, not when the worker is done, or next frame sends it again
    m_generatedTerrain.emplace(toKey(zoneOrigin.x, zoneOrigin.z));
    QThreadPool::globalInstance()->start(new BlocktypeWorker(this, std::move(zoneChunks)));
}

void Terrain::generateChunkToZone(Chunk *chunk)
{
    for(unsigned int x = 0; x < CHUNK_WIDTH; ++x) {
        for(unsigned int z = 0; z < CHUNK_WIDTH; ++z) {
            int worldX = chunk->getMinX() + static_cast<int>(x);
            int worldZ = chunk->getMinZ() + static_cast<int>(z);
            TerrainGen::Column column = TerrainGen::columnAt(worldX, worldZ);
            int height = column.height;

            chunk->setLocalBlockAt(x, 0, z, BEDROCK);
            for(int y = 1; y <= TerrainGen::STONE_LEVEL; ++y) {
                chunk->setLocalBlockAt(x, y, z, STONE);
            }

            for(int y = TerrainGen::STONE_LEVEL + 1; y <= height; ++y) {
                chunk->setLocalBlockAt(x, y, z, TerrainGen::blockAt(column, y));
            }

            for(int y = glm::max(height, TerrainGen::STONE_LEVEL) + 1; y <= TerrainGen::WATER_LEVEL; ++y) {
                bool isIce = column.frozen && y == TerrainGen::WATER_LEVEL;
                chunk->setLocalBlockAt(x, y, z, isIce ? ICE : WATER);
            }

            int caveTop = (height >= TerrainGen::CAVE_SURFACE_MIN_HEIGHT) ? height : TerrainGen::STONE_LEVEL;
            for(int y = 1; y <= caveTop; ++y) {
                if(TerrainGen::caveDensity(worldX, y, worldZ) < 0.f) {
                    chunk->setLocalBlockAt(x, y, z, y < TerrainGen::LAVA_LEVEL ? LAVA : EMPTY);
                }
            }
        }
    }

    for(const Assets::Block &block : Assets::blocksInChunk(chunk->getMinX(), chunk->getMinZ())) {
        if(block.replaces || chunk->getLocalBlockAt(block.x, block.y, block.z) == EMPTY) {
            chunk->setLocalBlockAt(block.x, block.y, block.z, block.type);
        }
    }
}

// Wait for the workers first so that no chunk is being written or meshed,
// then send every changed chunk and its neighbors back through meshing.
void Terrain::applyHeightMap(int minX, int minZ, int width, int depth,
                             const std::vector<int> &heights, const std::vector<BlockType> &types)
{
    QThreadPool::globalInstance()->waitForDone();
    drainBlockData();
    drainVBOData();

    std::unordered_set<int64_t> changed;
    for(int j = 0; j < depth; ++j) {
        for(int i = 0; i < width; ++i) {
            int x = minX + i;
            int z = minZ + j;
            if(!hasChunkAt(x, z)) {
                continue;
            }
            Chunk *chunk = getChunkAt(x, z).get();
            int height = glm::clamp(heights[i + j * width], TerrainGen::STONE_LEVEL + 1, CHUNK_HEIGHT - 1);
            BlockType top = types[i + j * width];
            for(int y = TerrainGen::STONE_LEVEL + 1; y < CHUNK_HEIGHT; ++y) {
                BlockType t = EMPTY;
                if(y <= height) {
                    t = TerrainGen::heightMapBlock(top, height - y);
                }
                chunk->setLocalBlockAt(x - chunk->getMinX(), y, z - chunk->getMinZ(), t);
            }
            for(glm::ivec2 offset : {glm::ivec2(0, 0), glm::ivec2(CHUNK_WIDTH, 0), glm::ivec2(-CHUNK_WIDTH, 0),
                                     glm::ivec2(0, CHUNK_WIDTH), glm::ivec2(0, -CHUNK_WIDTH)}) {
                if(hasChunkAt(x + offset.x, z + offset.y)) {
                    Chunk *neighbor = getChunkAt(x + offset.x, z + offset.y).get();
                    changed.insert(toKey(neighbor->getMinX(), neighbor->getMinZ()));
                }
            }
        }
    }
    for(int64_t key : changed) {
        m_chunks.at(key)->setState(ChunkState::BLOCKS_READY);
    }
}

// BlocktypeWorker calls this. Lock, put chunks in box A, unlock.
void Terrain::pushBlockData(const std::vector<Chunk*>& chunks)
{
    std::lock_guard<std::mutex> lock(m_blockDataMutex);
    m_chunksWithBlockData.insert(m_chunksWithBlockData.end(), chunks.begin(), chunks.end());
}

// Take everything out of box A and mark it BLOCKS_READY.
// Swap inside the lock so workers only wait for the swap.
// Box empty is normal, just means nothing finished this frame.
void Terrain::drainBlockData()
{
    std::vector<Chunk*> ready;
    {
        std::lock_guard<std::mutex> lock(m_blockDataMutex);
        ready.swap(m_chunksWithBlockData);
    }
    for (Chunk* chunk : ready) {
        chunk->setState(ChunkState::BLOCKS_READY);
    }
}

// VBOWorker calls this. Move the mesh into box B, no copy.
void Terrain::pushVBOData(ChunkVBOData data)
{
    std::lock_guard<std::mutex> lock(m_vboDataMutex);
    m_chunksWithVBOData.push_back(std::move(data));
}

// Take everything out of box B and upload to GPU.
// Upload is outside the lock since it's the slow part.
void Terrain::drainVBOData()
{
    std::vector<ChunkVBOData> ready;
    {
        std::lock_guard<std::mutex> lock(m_vboDataMutex);
        ready.swap(m_chunksWithVBOData);
    }
    for (const ChunkVBOData& data : ready) {
        data.chunk->bufferVBOdata(data);
    }
}

// Scan every chunk in the 5x5 zones. Send a VBOWorker if:
// chunk exists, it's BLOCKS_READY, and all 4 neighbors exist and are filled.
// Set MESHING first so the same chunk isn't sent twice.
void Terrain::meshReadyChunks(glm::ivec2 currentZone)
{
    const int minX = currentZone.x - TERRAIN_GEN_RADIUS * ZONE_WIDTH;
    const int maxX = currentZone.x + (TERRAIN_GEN_RADIUS + 1) * ZONE_WIDTH;
    const int minZ = currentZone.y - TERRAIN_GEN_RADIUS * ZONE_WIDTH;
    const int maxZ = currentZone.y + (TERRAIN_GEN_RADIUS + 1) * ZONE_WIDTH;

    for(int chunkX = minX; chunkX < maxX; chunkX += CHUNK_WIDTH)
    {
        for(int chunkZ = minZ; chunkZ < maxZ; chunkZ += CHUNK_WIDTH)
        {
            if(!hasChunkAt(chunkX, chunkZ)) continue;
            Chunk* chunk = getChunkAt(chunkX, chunkZ).get();
            if(chunk->getState() != ChunkState::BLOCKS_READY) continue;
            if(!neighborsFilled(chunk)) continue;

            chunk->setState(ChunkState::MESHING);
            QThreadPool::globalInstance()->start(new VBOWorker(this, chunk, chunk->neighbors()));
        }
    }
}

// Mesh reads neighbor blocks for border faces. GENERATING neighbor is
// still being written by a worker, can't read it yet.
// nullptr neighbor also waits: meshing would treat that side as EMPTY and
// leave see-through walls inside water. Only chunks on the outer rim of the
// generated area are missing one. They are inside the drawn 5x5 zones, so
// MyGL's FOG_END stops one chunk short of the edge to hide them.
bool Terrain::neighborsFilled(const Chunk* chunk)
{
    for(const auto& neighbor : chunk->neighbors())
    {
        if(!neighbor.second || neighbor.second->getState() == ChunkState::GENERATING)
        {
            return false;
        }
    }
    return true;
}

