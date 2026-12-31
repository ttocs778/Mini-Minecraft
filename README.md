# Mini Minecraft

A Minecraft-style world in C++ and OpenGL that keeps generating as you walk. It has six biomes, mountains, caves, water, and a day/night cycle.

**[Full write-up with videos](https://scott-tang.com/portfolio/mini-minecraft)**

This was a team project for CIS 5600 at Penn.

![Sunset in our world](images/cover.jpg)

## Who did what

- **Scott Tang:** chunk meshes, multithreaded generation, shadows, ambient occlusion, distance fog
- **Alan Wu:** terrain, biomes, caves, trees, pyramids
- **Luke Shen:** player movement and collision, textures, water, sky

## My part

**Chunk meshes.** Each chunk is one mesh with only the faces you can see. This 48 × 48 piece of the world goes from 2,051,280 faces to 7,081.

![Every face on the left, only the visible faces on the right](images/compare-faces.jpg)

**Multithreading.** Worker threads generate the blocks and build the meshes. The longest frame in our flight test went from 326 ms to 18.5 ms. The clip is another run of the same flight.

![The same flight with one thread and with worker threads](images/threading.gif)

**Shadows.** Shadow mapping with PCF, and a bias that changes with the angle of the light.

![The same view without and with shadows](images/compare-shadows.jpg)

**Ambient occlusion.** Calculated per vertex when the mesh is built.

![Normal view and AO debug view](images/compare-ao.jpg)

**Distance fog.** Fades into the sky color, with a darker color for caves.

![Cave color without and with the fade](images/compare-fog.jpg)

## Built with

C++, OpenGL, GLSL, Qt 6

The code is in `assignment_package`. Open `miniMinecraft.pro` in Qt Creator to build it. The textures aren't included, and the build needs these two files in a `textures` folder next to `assignment_package`:

- `minecraft_textures_all.png`: block texture atlas, 16 × 16 tiles
- `steve_simple.png`: player skin
