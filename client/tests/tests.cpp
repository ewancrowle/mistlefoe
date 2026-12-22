// Native checks of the portable code: rules shared with the server, and that
// every model builds.
#include <cstdio>

#include "core/data.h"
#include "gfx/models.h"
#include "world/village.h"

using namespace mf;
static int failures = 0;
#define CHECK(x) ((x) ? void() : (void)(++failures, std::printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x)))

int main() {
  auto& g = gameData();
  Village v = Village::load();
  CHECK(g.props.size() == 23 && g.taunts.size() == 6 && g.upgrades.size() == 8);
  for (bool seeker : {false, true})
    for (int s = 0; s < 4; s++) CHECK(g.tool(seeker, s));

  // Same facts as server/test/mistlefoe_test.exs.
  CHECK(v.blocked(-18, 0, -12, 0.3f));
  CHECK(!v.blocked(4, 0, 1, 0.3f));
  RayHit wall = v.raycast({0, 1, 3}, {0, 0, -1}, 15);
  CHECK(wall.any && wall.prop == -1 && wall.t < 2);

  // Random walks never end up inside anything.
  Rng rng(3);
  for (int walk = 0; walk < 200; walk++) {
    V3 p{4, 0, 1};
    float a = rng.range(0, 6.28f);
    for (int i = 0; i < 400; i++) {
      if (rng.chance(0.03f)) a = rng.range(0, 6.28f);
      p = v.slide(p, std::cos(a) * 0.1f, std::sin(a) * 0.1f, g.radius);
      if (v.blocked(p.x, p.y, p.z, g.radius * 0.8f)) { CHECK(!"walked into something"); break; }
    }
  }

  for (size_t i = 0; i < g.props.size(); i++) {
    MeshBuilder m;
    buildProp(m, g.props[i].id);
    V3 c; float r = 0;
    m.bounds(c, r);
    float top = 0;
    for (auto& x : m.verts) top = std::max(top, x.y);
    if (m.verts.empty() || std::fabs(top - g.props[i].h) > 0.3f) { std::printf("%s model is %.2f high, data says %.2f\n", g.props[i].id.c_str(), top, g.props[i].h); failures++; }
  }
  for (auto& b : v.buildings) {
    MeshBuilder m;
    buildBuilding(m, b);
    CHECK(m.verts.size() > 1000);
    for (uint32_t i : m.indices) if (i >= m.verts.size()) { CHECK(!"index out of range"); break; }
  }
  std::printf(failures ? "%d failed\n" : "all passed\n", failures);
  return failures != 0;
}
