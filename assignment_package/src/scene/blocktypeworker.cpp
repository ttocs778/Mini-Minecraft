#include "blocktypeworker.h"
#include "terrain.h"

BlocktypeWorker::BlocktypeWorker(Terrain* terrain, std::vector<Chunk*> chunks)
    : QRunnable(), mp_terrain(terrain), m_chunks(std::move(chunks))
{}

// Runs on a pool thread. Fill all 16 chunks, then push once.
void BlocktypeWorker::run()
{
    for(Chunk* chunk : m_chunks)
    {
        Terrain::generateChunkToZone(chunk);
    }
    mp_terrain->pushBlockData(m_chunks);
}
