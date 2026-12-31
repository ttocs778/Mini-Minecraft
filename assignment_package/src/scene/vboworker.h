#ifndef VBOWORKER_H
#define VBOWORKER_H
#include <QRunnable>
#include "chunk.h"

class Terrain;

// Builds one chunk's mesh on a worker thread, then gives it back to Terrain
class VBOWorker : public QRunnable
{
public:
    VBOWorker(Terrain* terrain, Chunk* chunk, NeighborMap neighbors);
    void run() override;

private:
    Terrain* mp_terrain;
    Chunk* mp_chunk;
    NeighborMap m_neighbors;  // copy made on main thread, never read m_neighbors directly
};

#endif // VBOWORKER_H
