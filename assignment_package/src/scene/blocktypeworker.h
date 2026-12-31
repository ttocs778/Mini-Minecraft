#ifndef BLOCKTYPEWORKER_H
#define BLOCKTYPEWORKER_H
#include <QRunnable>
#include <vector>

class Terrain;
class Chunk;

// Fills one zone's 16 chunks on a worker thread, then gives them back to Terrain
class BlocktypeWorker : public QRunnable
{
public:
    BlocktypeWorker(Terrain* terrain, std::vector<Chunk*> chunks);
    void run() override;

private:
    Terrain* mp_terrain;
    std::vector<Chunk*> m_chunks;
};

#endif // BLOCKTYPEWORKER_H
