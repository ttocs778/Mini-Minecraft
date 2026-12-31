#pragma once
#include "smartpointerhelp.h"
#include "glm_includes.h"
#include <array>
#include <unordered_map>
#include <vector>
#include <cstddef>
#include "drawable.h"

//using namespace std;

// C++ 11 allows us to define the size of an enum. This lets us use only one byte
// of memory to store our different block types. By default, the size of a C++ enum
// is that of an int (so, usually four bytes). This *does* limit us to only 256 different
// block types, but in the scope of this project we'll never get anywhere near that many.
enum BlockType : unsigned char
{
    EMPTY, GRASS, DIRT, STONE, WATER, SNOW, LAVA, BEDROCK,
    SAND, SANDSTONE, ICE, SNOWY_GRASS, OAK_LOG, OAK_LEAVES,
    SPRUCE_LOG, SPRUCE_LEAVES, SNOWY_SPRUCE_LEAVES, CACTUS, GOLD
};

// The six cardinal directions in 3D space
enum Direction : unsigned char
{
    XPOS, XNEG, YPOS, YNEG, ZPOS, ZNEG
};

// Chunk state for multithreading. Only main thread touches it, so no lock.
// GENERATING:   created, BlocktypeWorker still filling blocks. Don't read it.
// BLOCKS_READY: blocks done, waiting for a VBOWorker.
// MESHING:      VBOWorker building the mesh. Don't send another one.
// READY:        VBO on the GPU, can draw.
enum class ChunkState : unsigned char {
    GENERATING, BLOCKS_READY, MESHING, READY
};
// Lets us use any enum class as the key of a
// std::unordered_map
struct EnumHash {
    template <typename T>
    size_t operator()(T t) const {
        return static_cast<size_t>(t);
    }
};


// Const chunk size
constexpr int CHUNK_WIDTH = 16;
constexpr int CHUNK_HEIGHT = 256;
// One Chunk is a 16 x 256 x 16 section of the world,
// containing all the Minecraft blocks in that area.
// We divide the world into Chunks in order to make
// recomputing its VBO data faster by not having to
// render all the world at once, while also not having
// to render the world block by block.
class Chunk;

// Neighbor pointers by direction. nullptr = no chunk there yet.
using NeighborMap = std::unordered_map<Direction, Chunk*, EnumHash>;

// Mesh result of one chunk. Worker builds it, main thread uploads it.
// chunk tells main thread which chunk this data belongs to.
struct ChunkVBOData {
    Chunk* chunk = nullptr;
    std::vector<glm::vec4> opaqueVerts;
    std::vector<GLuint>    opaqueIdx;
    std::vector<glm::vec4> transparentVerts;
    std::vector<GLuint>    transparentIdx;
};

class Chunk : public Drawable {
private:
    // All of the blocks contained within this Chunk
    std::array<BlockType, 65536> m_blocks;
    // The coordinates of the chunk's lower-left corner in world space
    int minX, minZ;
    // This Chunk's four neighbors to the north, south, east, and west
    // The third input to this map just lets us use a Direction as
    // a key for this map.
    // These allow us to properly determine
    NeighborMap m_neighbors;
    BlockType neighborType(glm::ivec3 localCoord, Direction dir, const NeighborMap& neighbors) const;
    ChunkState m_state;

public:
    Chunk(OpenGLContext* context, int x, int z);
    BlockType getLocalBlockAt(unsigned int x, unsigned int y, unsigned int z) const;
    BlockType getLocalBlockAt(int x, int y, int z) const;
    void setLocalBlockAt(unsigned int x, unsigned int y, unsigned int z, BlockType t);
    void linkNeighbor(uPtr<Chunk>& neighbor, Direction dir);
    // Builds this chunk's meshes and uploads them (buildVBOData + bufferVBOdata)
    void createVBOdata() override;
    // Build mesh on CPU only, no GL. Runs on worker thread.
    // Uses the neighbors copy passed in, never m_neighbors.
    // Builds one mesh for opaque blocks and one for transparent blocks
    // (WATER). Each vertex is four vec4s:
    // position | normal | (u, v, animated flag, water flag) | (cover, grass color rgb)
    ChunkVBOData buildVBOData(const NeighborMap& neighbors) const;
    // Upload both meshes to GPU: opaque to INDEX / INTERLEAVED, transparent
    // to INDEX_TRANSPARENT / INTERLEAVED_TRANSPARENT.
    // Main thread only. Sets state to READY.
    void bufferVBOdata(const ChunkVBOData& data);

    // Returns a copy, safe to hand to a worker
    NeighborMap neighbors() const;
    ChunkState getState() const;
    void setState(ChunkState s);
    int getMinX() const { return minX; }
    int getMinZ() const { return minZ; }

    glm::vec4 getAoValueForVertex(glm::ivec3 neighborPos,  glm::vec4 normal, glm::vec4 vertexPos, const NeighborMap& neighbors) const;
    BlockType blockTypeAt(glm::ivec3 pos, const NeighborMap &neighbors) const;
};
