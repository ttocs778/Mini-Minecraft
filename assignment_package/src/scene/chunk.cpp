#include "chunk.h"
#include "terraingen.h"

namespace{

struct BlockFace
{
    Direction dir;
    glm::ivec3 neighborOffset;
    glm::vec4 normal;
    std::array<glm::vec4, 4> vertexOffsets;
};



const std::array<BlockFace, 6> FACES{{
    {ZPOS, {0, 0, 1}, {0, 0, 1, 0}, {glm::vec4(1.0f, 1.0f, 1.0f, 0.0f), glm::vec4(1.0f, 0.0f, 1.0f, 0.0f), glm::vec4(0.0f, 0.0f, 1.0f, 0.0f), glm::vec4(0.0f, 1.0f, 1.0f, 0.0f)}},
    {ZNEG, {0, 0, -1}, {0, 0, -1, 0}, {glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 0.0f), glm::vec4(1.0f, 0.0f, 0.0f, 0.0f), glm::vec4(1.0f, 1.0f, 0.0f, 0.0f)}},
    {XPOS, {1, 0, 0}, {1, 0, 0, 0}, {glm::vec4(1.0f, 1.0f, 0.0f, 0.0f), glm::vec4(1.0f, 0.0f, 0.0f, 0.0f), glm::vec4(1.0f, 0.0f, 1.0f, 0.0f), glm::vec4(1.0f, 1.0f, 1.0f, 0.0f)}},
    {XNEG, {-1, 0, 0}, {-1, 0, 0, 0}, {glm::vec4(0.0f, 1.0f, 1.0f, 0.0f), glm::vec4(0.0f, 0.0f, 1.0f, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f)}},
    {YPOS, {0, 1, 0}, {0, 1, 0, 0}, {glm::vec4(1.0f, 1.0f, 0.0f, 0.0f), glm::vec4(1.0f, 1.0f, 1.0f, 0.0f), glm::vec4(0.0f, 1.0f, 1.0f, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f)}},
    {YNEG, {0, -1, 0}, {0, -1, 0, 0}, {glm::vec4(1.0f, 0.0f, 1.0f, 0.0f), glm::vec4(1.0f, 0.0f, 0.0f,0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 0.0f), glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)}},
}};




// The texture atlas (textures/minecraft_textures_all.png) is a 16 x 16 grid
// of block faces. Squares are named by (column, row) counted from the
// image's top-left; the texture is uploaded flipped so v = 0 is the
// bottom of the image.
constexpr float ATLAS_CELL = 1.f / 16.f;

// Lower-left UV corner of the atlas square at (column, row)
glm::vec2 atlasCell(int column, int row)
{
    return glm::vec2(column, 15 - row) * ATLAS_CELL;
}

// Atlas square for one face of a block.
// WATER and LAVA use the first square of their animated rows (row 12 and
// row 14, columns 13-15); the shader slides the UVs across that row.
glm::vec2 faceUV(BlockType t, Direction dir)
{
    switch(t) {
    case GRASS:
        if(dir == YPOS) return atlasCell(0, 0);  // Grey GRASS TOP, colored by the shader
        if(dir == YNEG) return atlasCell(2, 0);  // DIRT
        return atlasCell(3, 0);                  // GRASS SIDE
    case DIRT:
        return atlasCell(2, 0);
    case STONE:
        return atlasCell(1, 0);
    case SNOW:
        return atlasCell(2, 4);
    case WATER:
        return atlasCell(13, 12);
    case LAVA:
        return atlasCell(13, 14);
    case BEDROCK:
        return atlasCell(1, 1);
    case SAND:
        return atlasCell(2, 1);
    case SANDSTONE:
        if(dir == YPOS) return atlasCell(0, 11);
        if(dir == YNEG) return atlasCell(0, 13);
        return atlasCell(0, 12);
    case ICE:
        return atlasCell(3, 4);
    case SNOWY_GRASS:
        if(dir == YPOS) return atlasCell(2, 4);
        if(dir == YNEG) return atlasCell(2, 0);
        return atlasCell(4, 4);
    case OAK_LOG:
        if(dir == YPOS || dir == YNEG) return atlasCell(5, 1);
        return atlasCell(4, 1);
    case OAK_LEAVES:
        return atlasCell(4, 3);
    case SPRUCE_LOG:
        if(dir == YPOS || dir == YNEG) return atlasCell(5, 1);
        return atlasCell(4, 7);
    case SPRUCE_LEAVES:
        return atlasCell(5, 3);
    case SNOWY_SPRUCE_LEAVES:
        if(dir == YPOS) return atlasCell(2, 4);
        return atlasCell(5, 3);
    case CACTUS:
        if(dir == YPOS) return atlasCell(5, 4);
        if(dir == YNEG) return atlasCell(7, 4);
        return atlasCell(6, 4);
    case GOLD:
        return atlasCell(7, 1);
    default:
        return atlasCell(12, 12);                // Magenta "missing" square
    }
}

// Whether the shader should animate this block's UVs
bool isAnimated(BlockType t)
{
    return t == WATER || t == LAVA;
}

// Blocks you can see through. Their faces go in the transparent VBO.
// LAVA is opaque, so it stays in the opaque VBO.
bool isTransparent(BlockType t)
{
    return t == WATER || t == ICE;
}

bool isOpaque(BlockType t)
{
    return t != EMPTY && !isTransparent(t);
}

// Whether the face of `self` that touches `neighbor` can be seen.
// Opaque blocks show a face against anything see-through, so the ground
// under water still renders. Transparent blocks only show a face against
// non-opaque blocks of a different type, so water touching water (or the
// side of an opaque block) adds no face.
bool isFaceVisible(BlockType self, BlockType neighbor)
{
    if(isOpaque(neighbor)) {
        return false;
    }
    if(self == WATER && neighbor == ICE) {
        return false;
    }
    return isOpaque(self) || neighbor != self;
}

// UV corner of each of a face's four vertices, in the order the vertices
// are listed in FACES. For the four side faces this keeps the texture
// upright (v = 1 at the top); top and bottom faces have no "up".
const std::array<glm::vec2, 4> CORNER_UVS = {
    glm::vec2(1.f, 1.f), glm::vec2(1.f, 0.f), glm::vec2(0.f, 0.f), glm::vec2(0.f, 1.f)
};


constexpr GLuint VERTS_PER_FACE = 4;

const std::array<GLuint, 6> QUAD_INDICES = {0, 1, 2, 0, 2, 3};

// Same quad split along the 1-3 diagonal instead of 0-2. Same winding order.
const std::array<GLuint, 6> QUAD_INDICES_FLIPPED = {0, 1, 3, 1, 2, 3};

constexpr float COVER_FADE_DEPTH = 8.f;

}


Chunk::Chunk(OpenGLContext* context, int x, int z) : Drawable(context), m_blocks(), minX(x), minZ(z), m_neighbors{{XPOS, nullptr}, {XNEG, nullptr}, {ZPOS, nullptr}, {ZNEG, nullptr}}, m_state(ChunkState::GENERATING)
{
    std::fill_n(m_blocks.begin(), 65536, EMPTY);
}

BlockType Chunk::getLocalBlockAt(unsigned int x, unsigned int y, unsigned int z) const {
    unsigned int idx = x + 16 * y + 16 * 256 * z;
    assert(idx < m_blocks.size()); // Optimized away when compiled in release mode
    return m_blocks[idx];
}

// Exists to get rid of compiler warnings about int -> unsigned int implicit conversion
BlockType Chunk::getLocalBlockAt(int x, int y, int z) const {
    return getLocalBlockAt(static_cast<unsigned int>(x), static_cast<unsigned int>(y), static_cast<unsigned int>(z));
}

void Chunk::setLocalBlockAt(unsigned int x, unsigned int y, unsigned int z, BlockType t) {
    unsigned int idx = x + 16 * y + 16 * 256 * z;
    assert(idx < m_blocks.size()); // Optimized away when compiled in release mode
    m_blocks[idx] = t;
}


const static std::unordered_map<Direction, Direction, EnumHash> oppositeDirection {
    {XPOS, XNEG},
    {XNEG, XPOS},
    {YPOS, YNEG},
    {YNEG, YPOS},
    {ZPOS, ZNEG},
    {ZNEG, ZPOS}
};

void Chunk::linkNeighbor(uPtr<Chunk> &neighbor, Direction dir) {
    if(neighbor != nullptr) {
        this->m_neighbors[dir] = neighbor.get();
        neighbor->m_neighbors[oppositeDirection.at(dir)] = this;
    }
}

// Copy of m_neighbors. Take it on main thread, then give it to a worker.
NeighborMap Chunk::neighbors() const
{
    return m_neighbors;
}

// Main thread only
void Chunk::setState(ChunkState s)
{
    m_state = s;
}

// Main thread only
ChunkState Chunk::getState() const
{
    return m_state;
}

// Block type next to a face. Inside this chunk, read our own blocks.
// Outside x/z, read the neighbor chunk from the copy. No neighbor = EMPTY.
BlockType Chunk::neighborType(glm::ivec3 localCoord, Direction dir, const NeighborMap& neighbors) const
{
    if(localCoord.y < 0 || localCoord.y >= CHUNK_HEIGHT)
    {
        return EMPTY;
    }
    if(localCoord.x < 0 || localCoord.x >= CHUNK_WIDTH || localCoord.z < 0 || localCoord.z >= CHUNK_WIDTH)
    {
        const Chunk* chunk = neighbors.at(dir);
        if(!chunk)
        {
            return EMPTY;
        }
        return chunk->getLocalBlockAt(((localCoord.x % CHUNK_WIDTH) + CHUNK_WIDTH) % CHUNK_WIDTH, localCoord.y, ((localCoord.z % CHUNK_WIDTH) + CHUNK_WIDTH) % CHUNK_WIDTH);
    }

    return getLocalBlockAt(localCoord.x, localCoord.y, localCoord.z);

}


// Build + upload in one go on main thread.
// Used when player breaks or places a block, needs to update right away.
void Chunk::createVBOdata()
{
    bufferVBOdata(buildVBOData(neighbors()));
}

// Loop every block, add a face only when isFaceVisible says so.
// Pure CPU, no GL, so VBOWorker can run it on another thread.
// Doesn't set data.chunk since this is const, caller sets it.
ChunkVBOData Chunk::buildVBOData(const NeighborMap& neighbors) const
{
    // One mesh for opaque blocks, one for transparent blocks
    ChunkVBOData data;
    GLuint opaqueFaceCount = 0, transparentFaceCount = 0;

    // Build Height Map
    std::array<std::array<int, CHUNK_WIDTH + 2>, CHUNK_WIDTH + 2> heightMap{};
    for(int x = -1 ; x  <= CHUNK_WIDTH; ++x)
    {
        for(int z = -1 ; z  <= CHUNK_WIDTH; ++z)
        {
            if((x < 0 || x >= CHUNK_WIDTH) && (z < 0 || z >= CHUNK_WIDTH)) continue;
            heightMap[x+1][z+1] = -1;
            for(int y = CHUNK_HEIGHT - 1; y >=0; --y)
            {
                if(isOpaque(blockTypeAt(glm::ivec3(x, y, z), neighbors)))
                {
                    heightMap[x+1][z+1] = y;
                    break;
                }


            }
        }
    }
    // Grass color at every block corner of the chunk. Faces of neighboring
    // blocks and chunks read the same corners, so the color has no seams.
    std::array<std::array<glm::vec3, CHUNK_WIDTH + 1>, CHUNK_WIDTH + 1> grassColors;
    for(int x = 0; x <= CHUNK_WIDTH; ++x)
    {
        for(int z = 0; z <= CHUNK_WIDTH; ++z)
        {
            grassColors[x][z] = TerrainGen::grassColor(minX + x, minZ + z);
        }
    }
    for(int z = 0; z < CHUNK_WIDTH; ++z)
    {
        for(int y = 0; y < CHUNK_HEIGHT; ++y)
        {
            for(int x = 0; x < CHUNK_WIDTH; ++x)
            {
                BlockType type = getLocalBlockAt(x, y, z);
                if(type == EMPTY)
                {
                    continue;
                }
                glm::vec4 blockOrigin(minX + x, y, minZ + z, 1.0f);
                bool transparent = isTransparent(type);
                std::vector<glm::vec4> &interleaved = transparent ? data.transparentVerts : data.opaqueVerts;
                std::vector<GLuint> &indices = transparent ? data.transparentIdx : data.opaqueIdx;
                GLuint &faceCount = transparent ? transparentFaceCount : opaqueFaceCount;
                float animated = isAnimated(type) ? 1.f : 0.f;
                // Water flag for lambert.vert/frag (4th UV component):
                // 0 = not water, 1 = water, 2 = water surface vertex (the top
                // edge of a water block open to the air above), which the
                // vertex shader moves up and down with the waves
                bool waterSurface = type == WATER
                    && (y + 1 >= CHUNK_HEIGHT || getLocalBlockAt(x, y + 1, z) == EMPTY);
                float waterFlag = type == WATER ? 1.f : 0.f;

                for(const BlockFace& face : FACES)
                {
                    glm::ivec3 neighborPos = glm::ivec3(x, y, z) + face.neighborOffset;
                    if(!isFaceVisible(type, neighborType(neighborPos, face.dir, neighbors)))
                    {
                        continue;
                    }
                    int highest = heightMap[neighborPos.x+1][neighborPos.z+1];
                    float cover = glm::clamp((highest - neighborPos.y) / COVER_FADE_DEPTH, 0.0f, 1.0f);
                    glm::vec2 cellUV = faceUV(type, face.dir);
                    bool tinted = type == GRASS && face.dir != YNEG;
                    std::array<float, 4> ao;
                    for (int v = 0; v < 4; ++v) {
                        glm::vec2 uv = cellUV + CORNER_UVS[v] * ATLAS_CELL;
                        glm::vec4 vertexPos = blockOrigin + face.vertexOffsets[v];
                        interleaved.push_back(vertexPos);
                        // Store AO value in normal w
                        glm::vec4 normalAO = getAoValueForVertex(neighborPos, face.normal, face.vertexOffsets[v], neighbors);
                        interleaved.push_back(normalAO);
                        ao[v] = normalAO.w;
                        // Top-edge vertices of side faces move too, so the
                        // sides stay attached to the wavy top surface
                        bool topVertex = face.vertexOffsets[v].y > 0.5f;
                        float flag = (waterSurface && topVertex) ? 2.f : waterFlag;
                        interleaved.push_back(glm::vec4(uv, animated, flag));
                        // x: how far the face is under cover from the sky, for cave fog.
                        // yzw: grass color on the top and sides of GRASS, zero elsewhere
                        glm::vec3 tint(0.f);
                        if(tinted)
                        {
                            tint = grassColors[x + static_cast<int>(face.vertexOffsets[v].x)][z + static_cast<int>(face.vertexOffsets[v].z)];
                        }
                        interleaved.push_back(glm::vec4(cover, tint));
                    }

                    const std::array<GLuint, 6>& quadIndices =
                        (ao[0] + ao[2] <= ao[1] + ao[3]) ? QUAD_INDICES : QUAD_INDICES_FLIPPED;
                    GLuint baseVertex = faceCount * VERTS_PER_FACE;
                    for (GLuint i : quadIndices) {
                        indices.push_back(baseVertex + i);
                    }
                    ++faceCount;
                }
            }
        }
    }

    return data;
}


glm::vec4 Chunk::getAoValueForVertex(glm::ivec3 neighborPos,  glm::vec4 normal, glm::vec4 vertexOffset, const NeighborMap& neighbors) const
{
    glm::ivec3 sideBlock1 = neighborPos;
    glm::ivec3 sideBlock2 = neighborPos;
    glm::ivec3 cornerBlock = neighborPos;
    glm::vec4 normalAO = normal;
    int axisNum = 0;
    int step = 1;
    for(int i = 0; i < 3; ++i)
    {
        if(normal[i] != 0 ) continue;

        if(vertexOffset[i] < 0.5f)
        {
            step = -1;
        }else
        {
            step = 1;
        }
        cornerBlock[i] += step;


        if(axisNum == 0)
        {
            sideBlock1[i] += step;
        }else
        {
            sideBlock2[i] += step;
        }

        axisNum++;

    }


    bool side1 = isOpaque(blockTypeAt(sideBlock1, neighbors));
    bool side2 = isOpaque(blockTypeAt(sideBlock2, neighbors));
    bool corner = isOpaque(blockTypeAt(cornerBlock, neighbors));

    if(side1 && side2)
    {
        normalAO.w = 3.0;
    }else
    {
        normalAO.w = side1 + side2 + corner;
    }

    return normalAO;

}




BlockType Chunk::blockTypeAt(glm::ivec3 pos, const NeighborMap& neighbors) const
{
    if(pos.y < 0 || pos.y >= CHUNK_HEIGHT)
    {
        return EMPTY;
    }

    else if((pos.x < 0 || pos.x >= CHUNK_WIDTH) && (pos.z < 0 || pos.z >= CHUNK_WIDTH))
    {
        return EMPTY;
    }

    else if(pos.x < 0 || pos.x >= CHUNK_WIDTH)
    {
        return neighborType(pos, pos.x < 0 ? XNEG : XPOS, neighbors);
    }

    else if(pos.z < 0 || pos.z >= CHUNK_WIDTH)
    {
        return neighborType(pos, pos.z < 0 ? ZNEG : ZPOS, neighbors);
    }

    else
    {
        return getLocalBlockAt(pos.x, pos.y, pos.z);
    }
}
// Send mesh to GPU. GL only works on main thread.
// After this the chunk has a VBO, so mark it READY to draw.
void Chunk::bufferVBOdata(const ChunkVBOData& data)
{
    destroyVBOdata();

    // Uploads one index buffer and its interleaved vertex buffer
    auto upload = [this](BufferType indexBuf, BufferType vertexBuf,
                         const std::vector<glm::vec4> &interleaved,
                         const std::vector<GLuint> &indices) {
        indexCounts[indexBuf] = static_cast<int>(indices.size());
        generateBuffer(indexBuf);
        bindBuffer(indexBuf);
        mp_context->glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint),
                                 indices.data(), GL_STATIC_DRAW);

        generateBuffer(vertexBuf);
        bindBuffer(vertexBuf);
        mp_context->glBufferData(GL_ARRAY_BUFFER, interleaved.size() * sizeof(glm::vec4),
                                 interleaved.data(), GL_STATIC_DRAW);
    };

    upload(INDEX, INTERLEAVED, data.opaqueVerts, data.opaqueIdx);
    upload(INDEX_TRANSPARENT, INTERLEAVED_TRANSPARENT, data.transparentVerts, data.transparentIdx);

    m_state = ChunkState::READY;
}
