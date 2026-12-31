#include "vboworker.h"
#include "terrain.h"

VBOWorker::VBOWorker(Terrain* terrain, Chunk* chunk, NeighborMap neighbors)
    : QRunnable(), mp_terrain(terrain), mp_chunk(chunk), m_neighbors(std::move(neighbors))
{}

// Runs on a pool thread. Build mesh, tag which chunk it's for, push to box B.
void VBOWorker::run()
{
    ChunkVBOData data = mp_chunk->buildVBOData(m_neighbors);
    data.chunk = mp_chunk;
    mp_terrain->pushVBOData(std::move(data));
}
