#pragma once
#include <string>

#include "gfx/mesh.h"
#include "world/village.h"

namespace mf {

namespace pal {
constexpr Rgb wood = hex(0x8a5636), woodDark = hex(0x573424), woodPale = hex(0xb27a4a), beam = hex(0x74452c);
constexpr Rgb plaster = hex(0xe9d8bb), stone = hex(0x908a96), stoneDark = hex(0x6a6676), iron = hex(0x4a4757);
constexpr Rgb snow = hex(0xf0f1f7), snowShade = hex(0xdde3f0), ice = hex(0xbfe0f2);
constexpr Rgb red = hex(0xc93a3c), redDark = hex(0x94292f), green = hex(0x3f7a4a), fir = hex(0x2f6145), firLight = hex(0x4c8a56);
constexpr Rgb gold = hex(0xf0b440), cream = hex(0xf7ead2), blue = hex(0x5a6fc9), window = hex(0xffcb66), pane = hex(0x2c2a40);
}  // namespace pal

// One model per entry of game.json "props", in the same order.
void buildProp(MeshBuilder& m, const std::string& id);
void buildTree(MeshBuilder& m, int variant);
void buildGrassTuft(MeshBuilder& m, int variant);
void buildPlayer(MeshBuilder& m);       // tinted pyramid with a sphere on top
void buildSeekerHat(MeshBuilder& m);
void buildSnowball(MeshBuilder& m);
void buildSpark(MeshBuilder& m);        // unit cube for particles, fully tinted
void buildStar(MeshBuilder& m);
void buildNote(MeshBuilder& m);
void buildWindmillSails(MeshBuilder& m);
void buildPinwheel(MeshBuilder& m);

void buildBuilding(MeshBuilder& m, const Building& b);  // in building space, front to +z
void buildVillageTree(MeshBuilder& m);
void buildStall(MeshBuilder& m, int color, uint32_t seed);
void buildFence(MeshBuilder& m, const Fence& f, uint32_t seed);
void buildWell(MeshBuilder& m);
void buildGarland(MeshBuilder& m, const Garland& g, uint32_t seed);
void buildSnowBank(MeshBuilder& m, float w, float d, float h);

// Helpers shared by props and buildings.
void snowOn(MeshBuilder& m, float x, float y, float z, float sx, float sz, float thick = 0.07f);
void wreath(MeshBuilder& m, float x, float y, float z, float r);
void lanternBody(MeshBuilder& m, float x, float y, float z, float s);
Rgb bulbColor(int i);

}  // namespace mf
