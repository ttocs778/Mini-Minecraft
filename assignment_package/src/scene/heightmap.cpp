#include "heightmap.h"
#include <QImage>

namespace {

//Images larger than this on either side are scaled down, so the map always fits inside the generated terrain
const int MAX_SIZE = 256;
//Black pixels become columns of the first height and white pixels columns of the second
const int MIN_HEIGHT = 129;
const int MAX_HEIGHT = 250;

//A pixel's brightness already sets its height, so blocks are matched mostly by hue:
//a difference in brightness counts only this much compared with a difference in hue
const float BRIGHTNESS_WEIGHT = 0.3f;

struct PaletteEntry {
    BlockType type;
    glm::vec3 color;
};

//Each pixel becomes the block whose color here is closest to the pixel's color
const std::array<PaletteEntry, 12> PALETTE = {{
    {GRASS, glm::vec3(0.44f, 0.70f, 0.26f)},
    {DIRT, glm::vec3(0.53f, 0.38f, 0.26f)},
    {STONE, glm::vec3(0.49f, 0.49f, 0.49f)},
    {SNOW, glm::vec3(0.94f, 0.98f, 0.98f)},
    {SAND, glm::vec3(0.86f, 0.83f, 0.63f)},
    {WATER, glm::vec3(0.16f, 0.33f, 0.85f)},
    {LAVA, glm::vec3(0.85f, 0.35f, 0.05f)},
    {OAK_LOG, glm::vec3(0.40f, 0.32f, 0.19f)},
    {OAK_LEAVES, glm::vec3(0.10f, 0.36f, 0.10f)},
    {ICE, glm::vec3(0.49f, 0.68f, 1.f)},
    {BEDROCK, glm::vec3(0.20f, 0.20f, 0.20f)},
    {GOLD, glm::vec3(0.98f, 0.90f, 0.30f)}
}};

glm::vec4 colorKey(glm::vec3 color) {
    float brightness = glm::max(color.r, glm::max(color.g, color.b));
    glm::vec3 hue = brightness > 0.f ? color / brightness : glm::vec3(1.f);
    return glm::vec4(hue, brightness * BRIGHTNESS_WEIGHT);
}

BlockType closestBlock(QRgb pixel) {
    glm::vec4 key = colorKey(glm::vec3(qRed(pixel), qGreen(pixel), qBlue(pixel)) / 255.f);
    BlockType closest = PALETTE[0].type;
    float closestDistance = glm::distance(key, colorKey(PALETTE[0].color));
    for(const PaletteEntry &entry : PALETTE) {
        float distance = glm::distance(key, colorKey(entry.color));
        if(distance < closestDistance) {
            closestDistance = distance;
            closest = entry.type;
        }
    }
    return closest;
}

}

bool HeightMap::load(const QString &path) {
    QImage image(path);
    if(image.isNull()) {
        return false;
    }
    if(image.width() > MAX_SIZE || image.height() > MAX_SIZE) {
        image = image.scaled(MAX_SIZE, MAX_SIZE, Qt::KeepAspectRatio);
    }
    image = image.convertToFormat(QImage::Format_RGB32);

    width = image.width();
    depth = image.height();
    heights.resize(width * depth);
    types.resize(width * depth);
    for(int j = 0; j < depth; ++j) {
        for(int i = 0; i < width; ++i) {
            QRgb pixel = image.pixel(i, j);
            heights[i + j * width] = MIN_HEIGHT + qGray(pixel) * (MAX_HEIGHT - MIN_HEIGHT) / 255;
            types[i + j * width] = closestBlock(pixel);
        }
    }
    return true;
}
