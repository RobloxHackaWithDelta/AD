// ============================================================================
// Auto Deco - Geode mod (single file: put this at src/main.cpp)
// Target: Geode 6.x, Geometry Dash 2.2091.  Developer: FadingXY
// ============================================================================
// ============================================================================
// ENGINE (pure C++, no Geode types) - styles, level analysis, decoration
// generator, level-string writer, prompt parser, reference-image palette.
// ============================================================================
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <sstream>
#include <map>

namespace ad {

// ---- color channels used by the generated decoration ----------------------
constexpr int CH_DARK = 961;   // opaque, near-black silhouette
constexpr int CH_MID  = 962;   // opaque, mid tone
constexpr int CH_ACC  = 963;   // opaque, bright accent (neon outline)
constexpr int CH_GLOW = 964;   // accent, blending, translucent
constexpr int CH_SOFT = 965;   // mid/accent mix, blending, very soft
constexpr int CH_HI   = 966;   // near white highlight, blending

// ---- z layers (GD ZLayer values) ------------------------------------------
constexpr int Z_B4 = -3, Z_B3 = -1, Z_B2 = 1, Z_B1 = 3;

// ---- motifs ---------------------------------------------------------------
enum Motif {
    M_SPIKES, M_THORNS, M_CEIL, M_SHAPES, M_RINGS, M_GEARS, M_PARTICLES,
    M_SHINE, M_CHAINS, M_CLOUDS, M_GRASS, M_FIRE, M_HEX, M_COUNT
};
static const char* const kMotifKey[M_COUNT] = {
    "spikes", "thorns", "ceiling", "shapes", "rings", "gears", "particles",
    "shine", "chains", "clouds", "grass", "fire", "hex"
};
static const char* const kMotifLabel[M_COUNT] = {
    "Spikes", "Thorns", "Ceiling", "Shapes", "Rings", "Gears", "Particles",
    "Light", "Chains", "Clouds", "Grass", "Fire", "Hexagons"
};

// ---- small helpers --------------------------------------------------------
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (next() & 0xFFFFFF) / 16777216.0f; }
    float r(float a, float b) { return a + (b - a) * f(); }
    int i(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); }
    bool chance(float p) { return f() < p; }
};

inline unsigned packRGB(int r, int g, int b) {
    r = std::max(0, std::min(255, r)); g = std::max(0, std::min(255, g)); b = std::max(0, std::min(255, b));
    return ((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)b;
}
inline int cr(unsigned c) { return (int)((c >> 16) & 255); }
inline int cg(unsigned c) { return (int)((c >> 8) & 255); }
inline int cb(unsigned c) { return (int)(c & 255); }
inline unsigned lerpCol(unsigned a, unsigned b, float t) {
    return packRGB((int)std::lround(cr(a) + (cr(b) - cr(a)) * t),
                   (int)std::lround(cg(a) + (cg(b) - cg(a)) * t),
                   (int)std::lround(cb(a) + (cb(b) - cb(a)) * t));
}
inline unsigned fromHSV(float h, float s, float v) {
    h = std::fmod(h, 360.f); if (h < 0) h += 360.f;
    float c = v * s, x = c * (1.f - std::fabs(std::fmod(h / 60.f, 2.f) - 1.f)), m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; } else if (h < 120) { r = x; g = c; } else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; } else if (h < 300) { r = x; b = c; } else { r = c; b = x; }
    return packRGB((int)std::lround((r + m) * 255), (int)std::lround((g + m) * 255), (int)std::lround((b + m) * 255));
}
inline void toHSV(unsigned col, float& h, float& s, float& v) {
    float r = cr(col) / 255.f, g = cg(col) / 255.f, b = cb(col) / 255.f;
    float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), d = mx - mn;
    v = mx; s = mx <= 0 ? 0 : d / mx;
    if (d <= 1e-6f) { h = 0; return; }
    if (mx == r) h = 60.f * std::fmod((g - b) / d, 6.f);
    else if (mx == g) h = 60.f * ((b - r) / d + 2.f);
    else h = 60.f * ((r - g) / d + 4.f);
    if (h < 0) h += 360.f;
}
inline float lum(unsigned c) { return (0.299f * cr(c) + 0.587f * cg(c) + 0.114f * cb(c)) / 255.f; }

// ---- styles ---------------------------------------------------------------
struct Style {
    const char* name;
    unsigned bg, ground, dark, mid, accent;
    int w[M_COUNT];      // spikes thorns ceil shapes rings gears particles shine chains clouds grass fire hex
    float density, scale;
};

static const Style kStyles[] = {
 {"Slaughterhouse",0x12040A,0x1E0710,0x0A0205,0x5A0F1E,0xFF1A3C,{5,4,4,3,1,2,5,2,3,0,0,0,2},1.0f,1.0f},
 {"Neon Night",    0x0A0420,0x140836,0x05020F,0x3A1B8C,0x2BF5FF,{2,0,0,5,4,0,6,3,0,1,0,0,4},1.0f,1.0f},
 {"Cyber City",    0x050A18,0x0A1430,0x02050C,0x1E3A8A,0xFF2BD6,{3,0,0,3,3,2,4,2,0,0,0,0,3},1.0f,1.0f},
 {"Frostbite",     0x0B1C33,0x14304F,0x061223,0x2D6FA8,0xBDF3FF,{4,3,5,2,0,0,6,2,0,3,0,0,0},1.0f,1.0f},
 {"Overgrowth",    0x06140A,0x0C2414,0x020A05,0x1F6B33,0xA6FF4D,{2,3,0,0,0,0,4,2,2,1,6,0,0},1.0f,1.0f},
 {"Abyss",         0x00121F,0x03243A,0x000A12,0x0B5C7A,0x3DF2E0,{0,0,0,4,2,0,7,3,2,3,0,0,1},1.0f,1.0f},
 {"Inferno",       0x1A0500,0x2A0A00,0x0C0200,0x7A1D00,0xFF8A1F,{5,5,3,0,0,1,6,2,0,0,0,5,0},1.0f,1.0f},
 {"Voltage",       0x0C0A00,0x1A1600,0x050400,0x6B5A00,0xFFE81F,{0,0,0,3,5,3,5,2,0,0,0,0,4},1.0f,1.0f},
 {"Moonlit",       0x0C0F24,0x161C40,0x05071A,0x39407A,0xE6ECFF,{3,0,0,2,0,0,5,3,0,5,0,0,0},1.0f,1.0f},
 {"Candy Pop",     0x2A0B3A,0x3E1456,0x14041E,0xB02FBF,0xFF7AD9,{0,0,0,5,2,0,7,2,0,3,0,0,2},1.0f,1.0f},
 {"Deep Space",    0x03030F,0x0A0A24,0x010108,0x2A1B6B,0xB38CFF,{0,0,0,4,3,0,8,4,0,0,0,0,2},1.0f,1.0f},
 {"Gothic",        0x0A0A0F,0x14141C,0x020204,0x3A3A4A,0xD4AF37,{6,5,6,0,0,2,2,1,5,0,0,0,0},1.0f,1.0f},
 {"Factory",       0x14100C,0x241C14,0x070504,0x5C4A32,0xFFA01F,{2,0,3,0,1,6,3,0,4,0,0,0,0},1.0f,1.0f},
 {"Toxic",         0x07140A,0x0F2814,0x020A04,0x2D7A1F,0x7CFF2B,{3,4,3,3,0,0,5,1,0,2,0,0,2},1.0f,1.0f},
 {"Sunset",        0x2B0F2E,0x4A1A3E,0x120414,0xB5392F,0xFFC04D,{3,0,0,2,0,0,3,4,0,6,0,0,0},1.0f,1.0f},
 {"Crystal",       0x0A1230,0x142048,0x040818,0x3A6FE0,0x8CF0FF,{5,0,2,3,1,0,5,3,0,0,0,0,4},1.0f,1.0f},
 {"Void",          0x000000,0x0A0A0A,0x000000,0x1A1A1A,0xFFFFFF,{2,0,0,3,0,0,4,2,0,0,0,0,2},1.0f,1.0f},
 {"Royal Gold",    0x1A1000,0x2A1C00,0x090600,0x7A5A10,0xFFD34D,{2,0,2,0,3,3,4,3,3,0,0,0,0},1.0f,1.0f},
 {"Desert",        0x2B1608,0x44240C,0x120804,0x9A5A2A,0xFFC77A,{4,1,0,0,0,0,3,3,0,2,0,0,0},1.0f,1.0f},
 {"Aurora",        0x04121C,0x08243A,0x010A10,0x1F7A6B,0x66FFB2,{0,0,0,4,1,0,6,4,0,4,0,0,0},1.0f,1.0f},
 {"Blood Moon",    0x1A0505,0x2E0A0A,0x0A0202,0x6B1010,0xFF4D4D,{4,0,0,2,0,0,3,5,2,3,0,0,0},1.0f,1.0f},
 {"Matrix",        0x000A04,0x04180A,0x000402,0x0A5A22,0x1FFF6B,{0,0,0,2,3,1,7,0,0,0,0,0,3},1.0f,1.0f},
 {"Steel",         0x0F1218,0x1C222C,0x05070A,0x4A5568,0x8FD3FF,{0,0,0,0,2,5,2,0,3,0,0,0,3},1.0f,1.0f},
 {"Ember",         0x140A0A,0x261212,0x070303,0x5A2A1A,0xFF6A3D,{3,3,3,0,0,0,7,2,0,0,0,3,0},1.0f,1.0f},
};
constexpr int kStyleCount = (int)(sizeof(kStyles) / sizeof(kStyles[0]));

struct AccentPreset { const char* name; unsigned col; };
static const AccentPreset kAccents[] = {
    {"Style default", 0}, {"Red", 0xFF1A3C}, {"Orange", 0xFF8A1F}, {"Yellow", 0xFFE81F},
    {"Green", 0x39FF6B}, {"Cyan", 0x2BF5FF}, {"Blue", 0x3D7BFF}, {"Purple", 0xA64DFF},
    {"Pink", 0xFF4DC4}, {"White", 0xFFFFFF}
};
constexpr int kAccentCount = (int)(sizeof(kAccents) / sizeof(kAccents[0]));

// ---- spec = a fully resolved style the generator can run --------------------
struct Spec {
    std::string name = "Custom";
    unsigned bg = 0x12040A, ground = 0x1E0710, dark = 0x0A0205, mid = 0x5A0F1E, accent = 0xFF1A3C;
    int w[M_COUNT] = {0};
    float density = 1.f, scale = 1.f;
    unsigned seed = 1;
};

inline Spec specFromStyle(int idx) {
    idx = std::max(0, std::min(kStyleCount - 1, idx));
    const Style& s = kStyles[idx];
    Spec sp;
    sp.name = s.name; sp.bg = s.bg; sp.ground = s.ground; sp.dark = s.dark; sp.mid = s.mid; sp.accent = s.accent;
    for (int i = 0; i < M_COUNT; i++) sp.w[i] = s.w[i];
    sp.density = s.density; sp.scale = s.scale;
    return sp;
}

// re-tint a spec around a new accent color (keeps motifs)
inline void recolor(Spec& sp, unsigned accent) {
    float h, s, v; toHSV(accent, h, s, v);
    bool grey = s < 0.12f;
    float sat = grey ? 0.f : 1.f;
    sp.accent = accent;
    sp.bg     = fromHSV(h, 0.85f * sat, 0.07f + (grey ? 0.02f : 0.f));
    sp.ground = fromHSV(h, 0.80f * sat, 0.12f + (grey ? 0.03f : 0.f));
    sp.dark   = fromHSV(h, 0.90f * sat, 0.035f);
    sp.mid    = fromHSV(h, 0.75f * sat, grey ? 0.30f : 0.38f);
}

// ---- level analysis -------------------------------------------------------
struct Analysis {
    float minX = 0.f, maxX = 2400.f, topY = 270.f;
    bool hasLevel = false;
    std::vector<std::pair<float, float>> tops;   // x, y of exposed top surfaces
};

// ---- generated object -----------------------------------------------------
struct Obj {
    int id; float x, y, rot, sx, sy; bool fx, fy; int ch; int zl; int zo;
};

namespace detail {
    inline Obj mk(int id, float x, float y, float rot, float s, int ch, int zl, int zo) {
        return Obj{ id, x, y, rot, s, s, false, false, ch, zl, zo };
    }
    inline int pick(Rng& r, std::initializer_list<int> ids) {
        int n = (int)ids.size(); int k = r.i(0, n - 1); return *(ids.begin() + k);
    }
}

// Main generator. cap = maximum number of objects (phones: ~3000).
inline std::vector<Obj> generate(const Spec& sp, const Analysis& an, int cap) {
    using namespace detail;
    std::vector<Obj> out;
    Rng rng(sp.seed * 2654435761u + 12345u);

    const float x0 = an.minX - 150.f, x1 = an.maxX + 450.f;
    const float L = std::max(600.f, x1 - x0);
    const float H = std::max(an.topY + 180.f, 480.f);
    const float S = std::max(0.3f, sp.scale);

    // units of level length per object at weight 5, density 1
    static const float spacing[M_COUNT] = { 120, 140, 150, 380, 800, 480, 26, 900, 340, 420, 0, 360, 560 };
    static const float mult[M_COUNT]    = {   6,   3,   6,   1,   1,   2,  1,   1,   1,   1, 1,   1,   2 };

    double want[M_COUNT]; double est = 0;
    for (int m = 0; m < M_COUNT; m++) {
        want[m] = (m == M_GRASS || spacing[m] <= 0) ? 0.0 : (sp.w[m] / 5.0) * sp.density * (L / spacing[m]);
        est += want[m] * mult[m];
    }
    double grassBudget = sp.w[M_GRASS] > 0 ? std::min<double>(cap * 0.22, (sp.w[M_GRASS] / 6.0) * sp.density * (L / 40.0)) : 0.0;
    est += grassBudget;
    double k = est > cap ? cap / est : 1.0;
    for (int m = 0; m < M_COUNT; m++) want[m] *= k;
    grassBudget *= k;

    auto xs = [&](int n, int idx) {              // stratified x position
        float cell = L / std::max(1, n);
        return x0 + (idx + rng.r(0.08f, 0.92f)) * cell;
    };

    // ---------- neon-rimmed silhouette spikes (ground) ----------
    auto spikeCluster = [&](float cx, float baseY, bool down, float s, bool rim, int ch, int zl, int zo) {
        for (int j = -1; j <= 1; j++) {
            int id = (j == 0) ? 18 : pick(rng, {19, 19, 20});
            float ss = (j == 0) ? s : s * rng.r(0.52f, 0.78f);
            float off = j * s * rng.r(11.f, 15.f);
            float rot = (j == 0 ? rng.r(-4.f, 4.f) : j * rng.r(9.f, 17.f)) + (down ? 180.f : 0.f);
            float y = baseY + (down ? -1.f : 1.f) * 10.f * ss;
            float xx = cx + off;
            if (rim) out.push_back(mk(id, xx, y, rot, ss * 1.10f, CH_ACC, zl, zo - 1));
            out.push_back(mk(id, xx, y, rot, ss, ch, zl, zo));
        }
    };

    int nSp = (int)want[M_SPIKES];
    for (int i = 0; i < nSp; i++) {
        bool far = rng.chance(0.4f);
        float s = (far ? rng.r(1.6f, 3.0f) : rng.r(2.2f, 5.2f)) * S;
        float cx = xs(nSp, i);
        if (far) spikeCluster(cx, 0.f, false, s, false, CH_SOFT, Z_B4, -9);
        else     spikeCluster(cx, 0.f, false, s, true, CH_DARK, Z_B3, -5);
    }
    int nCe = (int)want[M_CEIL];
    for (int i = 0; i < nCe; i++) {
        float s = rng.r(2.0f, 4.8f) * S;
        spikeCluster(xs(nCe, i), H, true, s, true, CH_DARK, Z_B3, -5);
    }

    // ---------- thorns (ground) ----------
    int nTh = (int)want[M_THORNS];
    for (int i = 0; i < nTh; i++) {
        int id = pick(rng, {123, 124, 125, 126, 127, 128});
        float s = rng.r(1.3f, 3.0f) * S;
        float x = xs(nTh, i), rot = rng.r(-14.f, 14.f);
        bool up = rng.chance(0.75f);
        float y = up ? 12.f * s : H - 12.f * s;
        if (!up) rot += 180.f;
        out.push_back(mk(id, x, y, rot, s * 1.12f, CH_ACC, Z_B2, -3));
        out.push_back(mk(id, x, y, rot, s, CH_MID, Z_B2, -2));
    }

    // ---------- big background shapes ----------
    int nSh = (int)want[M_SHAPES];
    for (int i = 0; i < nSh; i++) {
        bool hollow = rng.chance(0.65f);
        int id = hollow ? pick(rng, {236, 236, 496, 51}) : pick(rng, {50, 497, 149, 53, 405});
        float s = rng.r(1.4f, 5.5f) * S;
        float rot = (id == 496 || id == 53 || id == 149) ? rng.r(0.f, 90.f) : 0.f;
        out.push_back(mk(id, xs(nSh, i), rng.r(70.f, H), rot, s, hollow ? CH_GLOW : CH_SOFT, Z_B4, rng.i(-12, -8)));
    }

    // ---------- rotating hexagons ----------
    int nHx = (int)want[M_HEX];
    for (int i = 0; i < nHx; i++) {
        int id = pick(rng, {394, 395, 396});
        float s = rng.r(1.2f, 4.0f) * S;
        out.push_back(mk(id, xs(nHx, i), rng.r(60.f, H), rng.r(0.f, 60.f), s, CH_GLOW, Z_B3, -9));
    }

    // ---------- pulsing rings ----------
    int nRi = (int)want[M_RINGS];
    for (int i = 0; i < nRi; i++) {
        int id = pick(rng, {1055, 1056, 1057});
        float s = rng.r(1.0f, 2.6f) * S;
        out.push_back(mk(id, xs(nRi, i), rng.r(90.f, H - 40.f), 0.f, s, CH_GLOW, Z_B3, -7));
    }

    // ---------- gears (neon rim + dark body) ----------
    int nGe = (int)want[M_GEARS];
    for (int i = 0; i < nGe; i++) {
        int id = pick(rng, {85, 86, 87, 97});
        float s = rng.r(1.1f, 3.3f) * S;
        float x = xs(nGe, i), y = rng.chance(0.5f) ? rng.r(20.f, 120.f) : rng.r(120.f, H - 30.f);
        float rot = rng.r(0.f, 360.f);
        out.push_back(mk(id, x, y, rot, s * 1.10f, CH_ACC, Z_B2, -4));
        out.push_back(mk(id, x, y, rot, s, rng.chance(0.4f) ? CH_MID : CH_DARK, Z_B2, -3));
    }

    // ---------- chains ----------
    int nCh = (int)want[M_CHAINS];
    for (int i = 0; i < nCh; i++) {
        int id = pick(rng, {41, 41, 106});
        float s = rng.r(1.0f, 1.9f) * S;
        out.push_back(mk(id, xs(nCh, i), H - 40.f * s + rng.r(-10.f, 10.f), 0.f, s, rng.chance(0.5f) ? CH_DARK : CH_MID, Z_B2, -4));
    }

    // ---------- clouds ----------
    int nCl = (int)want[M_CLOUDS];
    for (int i = 0; i < nCl; i++) {
        int id = pick(rng, {129, 130, 131, 222, 223, 224, 48, 49});
        float s = rng.r(1.5f, 4.2f) * S;
        out.push_back(mk(id, xs(nCl, i), rng.r(H * 0.5f, H + 70.f), 0.f, s, CH_SOFT, Z_B4, -13));
    }

    // ---------- light (rotating shine) ----------
    int nSn = (int)want[M_SHINE];
    for (int i = 0; i < nSn; i++) {
        int id = pick(rng, {1019, 1020, 1021});
        float s = rng.r(1.8f, 5.5f) * S;
        out.push_back(mk(id, xs(nSn, i), rng.r(H * 0.35f, H + 40.f), 0.f, s, CH_SOFT, Z_B4, -14));
    }

    // ---------- fire ----------
    int nFi = (int)want[M_FIRE];
    for (int i = 0; i < nFi; i++) {
        int id = pick(rng, {920, 920, 923});
        float s = rng.r(0.9f, 1.8f) * S;
        out.push_back(mk(id, xs(nFi, i), 22.f * s, 0.f, s, CH_GLOW, Z_B1, 1));
    }

    // ---------- grass / bushes on top surfaces and on the ground ----------
    if (grassBudget >= 1.0) {
        int budget = (int)grassBudget;
        float p = std::min(0.95f, 0.18f + sp.w[M_GRASS] * 0.1f);
        int placed = 0;
        for (auto& t : an.tops) {
            if (placed >= budget) break;
            if (!rng.chance(p)) continue;
            int id = rng.chance(0.18f) ? pick(rng, {908, 909, 939}) : pick(rng, {406, 407, 408, 414});
            float s = rng.r(0.7f, 1.2f) * S;
            out.push_back(mk(id, t.first + rng.r(-9.f, 9.f), t.second + 6.f * s, rng.r(-6.f, 6.f), s, rng.chance(0.6f) ? CH_MID : CH_ACC, Z_B1, 2));
            placed++;
        }
        for (float x = x0; x < x1 && placed < budget; x += 34.f) {
            if (!rng.chance(p)) continue;
            int id = rng.chance(0.15f) ? pick(rng, {907, 908, 909, 939}) : pick(rng, {406, 407, 408, 414});
            float s = rng.r(0.8f, 1.4f) * S;
            out.push_back(mk(id, x + rng.r(-10.f, 10.f), 5.f * s, rng.r(-6.f, 6.f), s, rng.chance(0.6f) ? CH_MID : CH_ACC, Z_B1, 2));
            placed++;
        }
    }

    // ---------- particles / sparkles (last, so they sit on top of the bg) ----------
    int nPa = (int)want[M_PARTICLES];
    for (int i = 0; i < nPa; i++) {
        int kind = rng.i(0, 9);
        int id = kind < 7 ? 50 : (kind < 9 ? 53 : 54);
        float s = (id == 50 ? rng.r(0.05f, 0.22f) : rng.r(0.14f, 0.38f)) * std::sqrt(S);
        int ch = rng.chance(0.28f) ? CH_HI : CH_GLOW;
        out.push_back(mk(id, xs(nPa, i), rng.r(14.f, H + 20.f), id == 50 ? 0.f : rng.r(0.f, 90.f), s, ch, Z_B1, rng.i(-2, 2)));
    }

    // sparkles on platform tops (only if particles are enabled)
    if (sp.w[M_PARTICLES] > 0 && !an.tops.empty()) {
        int n = std::min((int)an.tops.size() / 3, (int)(cap * 0.10));
        for (int i = 0; i < n; i++) {
            auto& t = an.tops[rng.i(0, (int)an.tops.size() - 1)];
            out.push_back(mk(rng.chance(0.5f) ? 53 : 50, t.first + rng.r(-12.f, 12.f), t.second + rng.r(6.f, 26.f), 0.f,
                             rng.r(0.08f, 0.22f), CH_HI, Z_B1, 3));
        }
    }

    if ((int)out.size() > cap) out.resize(cap);
    return out;
}

// ---- level-string writer --------------------------------------------------
inline void appendObj(std::string& s, const Obj& o) {
    char buf[320];
    std::snprintf(buf, sizeof buf, "1,%d,2,%.1f,3,%.1f,6,%.1f,21,%d,22,%d,24,%d,25,%d,128,%.3f,129,%.3f",
                  o.id, o.x, o.y, o.rot, o.ch, o.ch, o.zl, o.zo, o.sx, o.sy);
    s += buf;
    if (o.fx) s += ",4,1";
    if (o.fy) s += ",5,1";
    s += ';';
}
inline std::string toString(const std::vector<Obj>& v, size_t a, size_t b) {
    std::string s; s.reserve((b - a) * 90);
    for (size_t i = a; i < b && i < v.size(); i++) appendObj(s, v[i]);
    return s;
}
inline void appendColorTrigger(std::string& s, float x, float y, int channel, unsigned rgb, float opacity, bool blend) {
    char buf[256];
    std::snprintf(buf, sizeof buf, "1,899,2,%.1f,3,%.1f,36,1,7,%d,8,%d,9,%d,10,0,35,%.2f,23,%d%s;",
                  x, y, cr(rgb), cg(rgb), cb(rgb), opacity, channel, blend ? ",17,1" : "");
    s += buf;
}
// triggers that define the palette + background/ground/line colors. Placed behind the start.
inline std::string paletteTriggers(const Spec& sp, const Analysis& an) {
    std::string s;
    float x = std::min(an.minX, 0.f) - 120.f;
    float y = std::max(an.topY, 300.f) + 90.f;
    int i = 0;
    auto at = [&](int ch, unsigned c, float op, bool bl) { appendColorTrigger(s, x, y + 30.f * (i++), ch, c, op, bl); };
    at(CH_DARK, sp.dark, 1.f, false);
    at(CH_MID,  sp.mid, 1.f, false);
    at(CH_ACC,  sp.accent, 1.f, false);
    at(CH_GLOW, sp.accent, 0.50f, true);
    at(CH_SOFT, lerpCol(sp.mid, sp.accent, 0.35f), 0.30f, true);
    at(CH_HI,   lerpCol(sp.accent, 0xFFFFFF, 0.6f), 0.90f, true);
    at(1000, sp.bg, 1.f, false);
    at(1001, sp.ground, 1.f, false);
    at(1002, sp.accent, 1.f, false);
    return s;
}

// ---- text helpers ---------------------------------------------------------
inline std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}
inline bool parseHex(std::string s, unsigned& out) {
    s = trim(s);
    if (!s.empty() && s[0] == '#') s = s.substr(1);
    if (s.size() != 6) return false;
    for (char c : s) if (!std::isxdigit((unsigned char)c)) return false;
    out = (unsigned)std::strtoul(s.c_str(), nullptr, 16);
    return true;
}
inline bool contains(const std::string& hay, const char* needle) { return hay.find(needle) != std::string::npos; }

// ---- AI answer parser: "key=value" lines ------------------------------------
// keys: name bg ground dark mid accent density scale + motif keys (0-8)
inline bool parseSpecText(const std::string& txt, Spec& sp) {
    std::istringstream in(txt);
    std::string line; int got = 0;
    while (std::getline(in, line)) {
        size_t p = line.find('=');
        if (p == std::string::npos) p = line.find(':');
        if (p == std::string::npos) continue;
        std::string k = lower(trim(line.substr(0, p))), v = trim(line.substr(p + 1));
        while (!k.empty() && (k[0] == '-' || k[0] == '*' || k[0] == ' ')) k.erase(k.begin());
        unsigned c;
        if (k == "name") { if (!v.empty()) sp.name = v.substr(0, 24); got++; }
        else if (k == "bg" && parseHex(v, c)) { sp.bg = c; got++; }
        else if (k == "ground" && parseHex(v, c)) { sp.ground = c; got++; }
        else if (k == "dark" && parseHex(v, c)) { sp.dark = c; got++; }
        else if (k == "mid" && parseHex(v, c)) { sp.mid = c; got++; }
        else if (k == "accent" && parseHex(v, c)) { sp.accent = c; got++; }
        else if (k == "density") { sp.density = std::max(0.2f, std::min(2.5f, (float)std::atof(v.c_str()))); got++; }
        else if (k == "scale") { sp.scale = std::max(0.4f, std::min(2.5f, (float)std::atof(v.c_str()))); got++; }
        else {
            for (int m = 0; m < M_COUNT; m++)
                if (k == kMotifKey[m]) { sp.w[m] = std::max(0, std::min(8, std::atoi(v.c_str()))); got++; }
        }
    }
    return got >= 3;
}

// ---- offline prompt parser ---------------------------------------------------
// returns a human readable note about what was understood
inline std::string localPrompt(const std::string& promptRaw, Spec& sp) {
    std::string p = lower(promptRaw);
    struct Kw { const char* w; int style; };
    static const Kw themes[] = {
        {"slaughter", 0}, {"blood moon", 20}, {"bloodmoon", 20}, {"blood", 0}, {"horror", 0}, {"neon", 1}, {"cyber", 2}, {"city", 2}, {"ice", 3}, {"frozen", 3}, {"snow", 3},
        {"winter", 3}, {"forest", 4}, {"nature", 4}, {"jungle", 4}, {"grass", 4}, {"ocean", 5}, {"underwater", 5}, {"sea", 5},
        {"hell", 6}, {"lava", 6}, {"inferno", 6}, {"electric", 7}, {"volt", 7}, {"moon", 8}, {"night", 8}, {"candy", 9}, {"cute", 9},
        {"space", 10}, {"galaxy", 10}, {"star", 10}, {"gothic", 11}, {"castle", 11}, {"factory", 12}, {"industrial", 12}, {"machine", 12},
        {"toxic", 13}, {"acid", 13}, {"poison", 13}, {"sunset", 14}, {"sunrise", 14}, {"crystal", 15}, {"void", 16}, {"dark", 16},
        {"gold", 17}, {"royal", 17}, {"desert", 18}, {"sand", 18}, {"aurora", 19}, {"matrix", 21}, {"steel", 22}, {"metal", 22}, {"ember", 23}, {"fire", 23}
    };
    int style = -1;
    for (auto& t : themes) if (contains(p, t.w)) { style = t.style; break; }
    std::string note;
    if (style >= 0) { sp = specFromStyle(style); note = std::string("theme: ") + kStyles[style].name; }

    struct Cw { const char* w; float h; float s; };
    static const Cw colors[] = {
        {"red", 350, 1}, {"crimson", 348, 1}, {"orange", 25, 1}, {"yellow", 52, 1}, {"lime", 90, 1}, {"green", 125, 1},
        {"teal", 170, 1}, {"cyan", 185, 1}, {"aqua", 185, 1}, {"blue", 218, 1}, {"purple", 272, 1}, {"violet", 282, 1},
        {"magenta", 305, 1}, {"pink", 322, 0.85f}, {"white", 0, 0}, {"silver", 0, 0}, {"grey", 0, 0}, {"gray", 0, 0}
    };
    for (auto& c : colors) {
        if (contains(p, c.w)) {
            recolor(sp, fromHSV(c.h, c.s, 1.f));
            note += (note.empty() ? "" : ", "); note += std::string("color: ") + c.w;
            break;
        }
    }
    if (contains(p, "dense") || contains(p, "busy") || contains(p, "lots") || contains(p, "crazy") || contains(p, "detailed")) { sp.density *= 1.6f; note += ", denser"; }
    if (contains(p, "minimal") || contains(p, "simple") || contains(p, "clean") || contains(p, "sparse")) { sp.density *= 0.5f; note += ", sparser"; }
    if (contains(p, "huge") || contains(p, "giant") || contains(p, "big") || contains(p, "large")) { sp.scale *= 1.4f; note += ", bigger"; }
    if (contains(p, "tiny") || contains(p, "small")) { sp.scale *= 0.7f; note += ", smaller"; }
    struct Mw { const char* w; int m; };
    static const Mw motifs[] = {
        {"spike", M_SPIKES}, {"thorn", M_THORNS}, {"ceiling", M_CEIL}, {"gear", M_GEARS}, {"cog", M_GEARS}, {"ring", M_RINGS},
        {"particle", M_PARTICLES}, {"sparkle", M_PARTICLES}, {"dust", M_PARTICLES}, {"light", M_SHINE}, {"ray", M_SHINE},
        {"chain", M_CHAINS}, {"cloud", M_CLOUDS}, {"grass", M_GRASS}, {"fire", M_FIRE}, {"hexagon", M_HEX}, {"shape", M_SHAPES}
    };
    for (auto& m : motifs) if (contains(p, m.w) && sp.w[m.m] < 6) { sp.w[m.m] += 3; note += std::string(", more ") + kMotifKey[m.m]; }
    if (note.empty()) note = "no keywords found, kept current style";
    sp.density = std::max(0.2f, std::min(2.5f, sp.density));
    sp.scale = std::max(0.4f, std::min(2.5f, sp.scale));
    return note;
}

// ---- reference image -> palette --------------------------------------------
struct ImgPal { unsigned bg, dark, mid, accent; float brightness; };

// d = pixel data, comps = 3 or 4 bytes per pixel
inline bool paletteFromPixels(const unsigned char* d, int w, int h, int comps, ImgPal& out) {
    if (!d || w < 2 || h < 2 || (comps != 3 && comps != 4)) return false;
    struct B { double n = 0, r = 0, g = 0, b = 0; };
    std::map<int, B> buckets;
    int stepX = std::max(1, w / 80), stepY = std::max(1, h / 80);
    double total = 0, lsum = 0;
    for (int y = 0; y < h; y += stepY) {
        for (int x = 0; x < w; x += stepX) {
            const unsigned char* px = d + ((size_t)y * w + x) * comps;
            if (comps == 4 && px[3] < 16) continue;
            int r = px[0], g = px[1], b = px[2];
            int key = ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
            B& bk = buckets[key]; bk.n++; bk.r += r; bk.g += g; bk.b += b;
            total++; lsum += (0.299 * r + 0.587 * g + 0.114 * b) / 255.0;
        }
    }
    if (total < 16) return false;
    struct Pc { unsigned col; double n; float s, v; };
    std::vector<Pc> cols;
    for (auto& kv : buckets) {
        const B& bk = kv.second;
        unsigned c = packRGB((int)(bk.r / bk.n), (int)(bk.g / bk.n), (int)(bk.b / bk.n));
        float hh, s, v; toHSV(c, hh, s, v);
        cols.push_back({ c, bk.n, s, v });
    }
    std::sort(cols.begin(), cols.end(), [](const Pc& a, const Pc& b) { return a.n > b.n; });
    out.bg = cols[0].col;
    out.brightness = (float)(lsum / total);
    // accent: most saturated + bright colour that covers at least 0.3 percent of pixels
    double best = -1; unsigned acc = cols[0].col;
    for (auto& c : cols) {
        if (c.n < total * 0.003) continue;
        double score = c.s * 1.5 * (c.v > 0.45f ? 1.0 : c.v * 2.0) * std::sqrt(c.n / total);
        if (c.s < 0.12f) score = c.v * 0.4 * std::sqrt(c.n / total);   // greys only win on grey images
        if (score > best) { best = score; acc = c.col; }
    }
    out.accent = acc;
    float ah, as, av; toHSV(acc, ah, as, av);
    if (as > 0.12f && av < 0.85f) out.accent = fromHSV(ah, std::min(1.f, as + 0.1f), 1.f);   // brighten dull accents
    out.dark = lerpCol(out.bg, 0x000000, 0.65f);
    out.mid = lerpCol(out.bg, out.accent, 0.38f);
    if (lum(out.bg) > 0.45f) out.bg = lerpCol(out.bg, 0x000000, 0.55f);   // GD decos read best on dark bg
    return true;
}

inline int nearestStyle(unsigned accent) {
    float h, s, v; toHSV(accent, h, s, v);
    int best = 0; float bd = 1e9f;
    for (int i = 0; i < kStyleCount; i++) {
        float h2, s2, v2; toHSV(kStyles[i].accent, h2, s2, v2);
        float dh = std::fabs(h - h2); if (dh > 180.f) dh = 360.f - dh;
        float d = (s < 0.12f || s2 < 0.12f) ? std::fabs(s - s2) * 300.f + std::fabs(v - v2) * 60.f
                                           : dh + std::fabs(s - s2) * 40.f;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

inline Spec specFromImage(const ImgPal& ip, unsigned seed) {
    Spec sp = specFromStyle(nearestStyle(ip.accent));
    sp.name = "Reference";
    sp.bg = ip.bg; sp.ground = lerpCol(ip.bg, ip.mid, 0.35f); sp.dark = ip.dark; sp.mid = ip.mid; sp.accent = ip.accent;
    sp.seed = seed;
    return sp;
}

} // namespace ad

// ============================================================================
// GEODE GLUE - UI, editor integration, AI + image reference
// ============================================================================
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/Button.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/base64.hpp>
#include <Geode/utils/async.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <ctime>

using namespace geode::prelude;

// ---- AI endpoints / models (edit here if a provider renames a model) -------
static const char* const kProviderName[3] = { "OpenAI", "Claude", "ChatGPT" };
static const char* const kModel[3]        = { "gpt-4o-mini", "claude-sonnet-5-5", "gpt-4o" };
static const char* const kUrlClaude  = "https://api.anthropic.com/v1/messages";
static const char* const kUrlOpenAI  = "https://api.openai.com/v1/chat/completions";

static const char* const kSystemPrompt =
    "You design decoration styles for Geometry Dash levels. Reply with ONLY these lines and nothing else "
    "(no markdown, no commentary):\n"
    "name=<two or three words>\n"
    "bg=<RRGGBB very dark background>\n"
    "ground=<RRGGBB dark ground>\n"
    "dark=<RRGGBB near black silhouette color>\n"
    "mid=<RRGGBB mid tone>\n"
    "accent=<RRGGBB bright neon outline color>\n"
    "density=<0.4 to 2.0>\n"
    "scale=<0.6 to 1.8>\n"
    "then one line each, value 0 to 8, for: spikes thorns ceiling shapes rings gears particles shine chains clouds grass fire hex "
    "(example line: spikes=5).";

namespace {

// ============================================================================
// settings
// ============================================================================
int getInt(const char* k, int d) { return Mod::get()->getSavedValue<int>(k, d); }
void setInt(const char* k, int v) { Mod::get()->setSavedValue<int>(k, v); }
float getFloat(const char* k, float d) { return Mod::get()->getSavedValue<float>(k, d); }
void setFloat(const char* k, float v) { Mod::get()->setSavedValue<float>(k, v); }
std::string getKey() { return Mod::get()->getSavedValue<std::string>("apikey", std::string()); }
void setKey(std::string const& k) { Mod::get()->setSavedValue<std::string>("apikey", k); }

unsigned nextSeed() {
    static unsigned s = (unsigned)std::time(nullptr);
    s = s * 1664525u + 1013904223u;
    return s ? s : 1u;
}

void toast(std::string const& t, NotificationIcon icon = NotificationIcon::None) {
    Notification::create(t, icon)->show();
}

// ============================================================================
// reference image (kept in memory only)
// ============================================================================
struct RefImage {
    bool has = false;
    std::vector<uint8_t> bytes;
    std::string mime;
    ad::ImgPal pal{};
} g_ref;

bool loadReference(std::vector<uint8_t> bytes, std::string& err) {
    if (bytes.size() > 12u * 1024u * 1024u) { err = "Image is too big (max 12 MB)"; return false; }
    std::string mime;
    if (bytes.size() > 8 && bytes[0] == 0x89 && bytes[1] == 'P') mime = "image/png";
    else if (bytes.size() > 3 && bytes[0] == 0xFF && bytes[1] == 0xD8) mime = "image/jpeg";
    else { err = "Only PNG or JPG images work (for a clip, screenshot one frame)"; return false; }

    auto img = new CCImage();
    bool ok = img->initWithImageData(bytes.data(), (int)bytes.size());
    ad::ImgPal pal{};
    bool got = ok && ad::paletteFromPixels(img->getData(), img->getWidth(), img->getHeight(), img->hasAlpha() ? 4 : 3, pal);
    img->release();
    if (!got) { err = "Could not read that image"; return false; }

    g_ref.has = true;
    g_ref.bytes = std::move(bytes);
    g_ref.mime = mime;
    g_ref.pal = pal;
    return true;
}

void pickReference(std::function<void(bool, std::string)> done) {
    async::spawn(
        file::pick(file::PickMode::OpenFile, file::FilePickOptions {
            .filters = { file::FilePickOptions::Filter {
                .description = "Images",
                .files = { "*.png", "*.jpg", "*.jpeg" }
            } }
        }),
        [done = std::move(done)](Result<std::optional<asp::fs::Path>> r) {
            if (!r.isOk()) { done(false, "Could not open the file picker"); return; }
            auto opt = std::move(r).unwrap();
            if (!opt.has_value()) { done(false, ""); return; }
            auto data = file::readBinary(*opt);
            if (!data.isOk()) { done(false, "Could not read that file"); return; }
            std::string err;
            if (!loadReference(std::move(data).unwrap(), err)) { done(false, err); return; }
            done(true, "");
        }
    );
}

// ============================================================================
// AI request (OpenAI / ChatGPT / Claude). Text in, "key=value" lines out.
// ============================================================================
std::string jsonEscape(std::string const& s) {
    std::string o; o.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
                else o += (char)c;
        }
    }
    return o;
}

// first string value for "key": "..." in a JSON body (unescaped)
std::string jsonField(std::string const& body, std::string const& key) {
    std::string pat = "\"" + key + "\":";
    size_t p = body.find(pat);
    if (p == std::string::npos) return "";
    p += pat.size();
    while (p < body.size() && std::isspace((unsigned char)body[p])) p++;
    if (p >= body.size() || body[p] != '"') return "";
    p++;
    std::string out;
    while (p < body.size()) {
        char c = body[p++];
        if (c == '"') break;
        if (c == '\\' && p < body.size()) {
            char n = body[p++];
            switch (n) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': break;
                case 'u':
                    if (p + 4 <= body.size()) {
                        unsigned v = (unsigned)std::strtoul(body.substr(p, 4).c_str(), nullptr, 16);
                        p += 4;
                        out += v < 128 ? (char)v : '?';
                    }
                    break;
                default: out += n;
            }
        } else out += c;
    }
    return out;
}

void askAI(std::string const& prompt, std::function<void(bool, std::string)> cb) {
    int ai = std::max(0, std::min(2, getInt("ai", 1)));
    bool claude = ai == 1;
    std::string key = getKey();

    std::string sys = kSystemPrompt;
    bool sendImg = g_ref.has && !g_ref.bytes.empty() && g_ref.bytes.size() <= 3600000;
    if (sendImg) sys += " A reference image is attached: copy its color palette, mood and structure as exactly as you can.";
    std::string user = prompt.empty() ? std::string("Decorate in the style of the reference image.") : prompt;

    std::string b64;
    if (sendImg) {
        b64 = utils::base64::encode(
            std::span<uint8_t const>(g_ref.bytes.data(), g_ref.bytes.size()),
            utils::base64::Base64Variant::Normal);
    }

    std::string body, url;
    if (claude) {
        url = kUrlClaude;
        body = std::string("{\"model\":\"") + kModel[ai] + "\",\"max_tokens\":500,\"system\":\"" + jsonEscape(sys) +
               "\",\"messages\":[{\"role\":\"user\",\"content\":[";
        if (sendImg) body += "{\"type\":\"image\",\"source\":{\"type\":\"base64\",\"media_type\":\"" + g_ref.mime + "\",\"data\":\"" + b64 + "\"}},";
        body += "{\"type\":\"text\",\"text\":\"" + jsonEscape(user) + "\"}]}]}";
    } else {
        url = kUrlOpenAI;
        body = std::string("{\"model\":\"") + kModel[ai] + "\",\"messages\":[{\"role\":\"system\",\"content\":\"" + jsonEscape(sys) +
               "\"},{\"role\":\"user\",\"content\":[{\"type\":\"text\",\"text\":\"" + jsonEscape(user) + "\"}";
        if (sendImg) body += ",{\"type\":\"image_url\",\"image_url\":{\"url\":\"data:" + g_ref.mime + ";base64," + b64 + "\"}}";
        body += "]}]}";
    }

    web::WebRequest req;
    req.header("Content-Type", "application/json");
    if (claude) {
        req.header("x-api-key", key);
        req.header("anthropic-version", "2023-06-01");
    } else {
        req.header("Authorization", "Bearer " + key);
    }
    req.bodyString(body);

    async::spawn(req.post(url), [cb = std::move(cb), claude](web::WebResponse res) {
        std::string text;
        auto sr = res.string();
        if (sr.isOk()) text = std::move(sr).unwrap();
        if (!res.ok()) {
            std::string msg = jsonField(text, "message");
            if (msg.empty()) msg = "HTTP " + std::to_string(res.code());
            cb(false, msg.substr(0, 90));
            return;
        }
        std::string out = jsonField(text, claude ? "text" : "content");
        if (out.empty()) { cb(false, "empty answer"); return; }
        cb(true, out);
    });
}

// ============================================================================
// level analysis
// ============================================================================
ad::Analysis analyze(LevelEditorLayer* lel) {
    ad::Analysis an;
    std::set<std::pair<int, int>> solid;
    std::vector<std::pair<int, int>> cells;
    bool any = false;
    for (auto obj : CCArrayExt<GameObject*>(lel->m_objects)) {
        if (!obj) continue;
        auto t = obj->m_objectType;
        if (t != GameObjectType::Solid && t != GameObjectType::Hazard) continue;
        CCPoint p = obj->getPosition();
        if (!any) { an.minX = an.maxX = p.x; an.topY = p.y; any = true; }
        an.minX = std::min(an.minX, p.x);
        an.maxX = std::max(an.maxX, p.x);
        an.topY = std::max(an.topY, p.y);
        if (t == GameObjectType::Solid) {
            std::pair<int, int> c((int)std::floor(p.x / 30.f), (int)std::floor(p.y / 30.f));
            if (solid.insert(c).second) cells.push_back(c);
        }
    }
    an.hasLevel = any;
    if (!any) { an.minX = 0.f; an.maxX = 2400.f; an.topY = 270.f; }
    size_t stride = std::max<size_t>(1, cells.size() / 2500);
    for (size_t i = 0; i < cells.size(); i += stride) {
        auto c = cells[i];
        if (solid.count({ c.first, c.second + 1 })) continue;
        an.tops.push_back({ c.first * 30.f + 15.f, (c.second + 1) * 30.f });
    }
    return an;
}

// ============================================================================
// controller state
// ============================================================================
struct ChanSnap { int ch; ccColor3B col; float op; bool blend; bool existed; };

struct Ctl {
    ad::Spec spec;
    int styleIdx = 0;
    bool busy = false;
    bool preview = false;
    std::vector<Ref<GameObject>> created;
    std::vector<Ref<GameObject>> kept;
    std::vector<ChanSnap> snap;
    Ref<CCNode> bar;
} gCtl;

const int kChannels[] = { ad::CH_DARK, ad::CH_MID, ad::CH_ACC, ad::CH_GLOW, ad::CH_SOFT, ad::CH_HI, 1000, 1001, 1002 };

void collect(CCArray* arr) {
    if (!arr) return;
    for (auto o : CCArrayExt<GameObject*>(arr)) {
        if (o) gCtl.created.push_back(Ref<GameObject>(o));
    }
}

void removeList(LevelEditorLayer* lel, std::vector<Ref<GameObject>>& list) {
    if (!lel) { list.clear(); return; }
    for (auto& o : list) {
        if (o && o->getParent()) lel->removeObject(o, true);
    }
    list.clear();
}

std::vector<GJEffectManager*> effectManagers(LevelEditorLayer* lel) {
    std::vector<GJEffectManager*> v;
    if (lel->m_effectManager) v.push_back(lel->m_effectManager);
    if (lel->m_levelSettings && lel->m_levelSettings->m_effectManager && lel->m_levelSettings->m_effectManager != lel->m_effectManager)
        v.push_back(lel->m_levelSettings->m_effectManager);
    return v;
}

void setChannel(GJEffectManager* em, int ch, unsigned rgb, float op, bool blend) {
    if (!em) return;
    ColorAction* a = em->getColorAction(ch);
    if (!a) {
        a = ColorAction::create();
        a->m_colorID = ch;
        em->setColorAction(a, ch);
    }
    ccColor3B c = { (GLubyte)ad::cr(rgb), (GLubyte)ad::cg(rgb), (GLubyte)ad::cb(rgb) };
    a->m_color = c; a->m_fromColor = c; a->m_toColor = c;
    a->m_currentOpacity = op; a->m_fromOpacity = op; a->m_toOpacity = op;
    a->m_blending = blend;
}

void snapshotChannels(LevelEditorLayer* lel) {
    gCtl.snap.clear();
    auto ems = effectManagers(lel);
    if (ems.empty()) return;
    for (int ch : kChannels) {
        ColorAction* a = ems[0]->getColorAction(ch);
        if (a) gCtl.snap.push_back({ ch, a->m_color, a->m_currentOpacity, a->m_blending, true });
        else gCtl.snap.push_back({ ch, ccColor3B{ 255, 255, 255 }, 1.f, false, false });
    }
}

void restoreChannels(LevelEditorLayer* lel) {
    for (auto em : effectManagers(lel)) {
        for (auto& s : gCtl.snap) {
            ColorAction* a = em->getColorAction(s.ch);
            if (!a) continue;
            a->m_color = s.col; a->m_fromColor = s.col; a->m_toColor = s.col;
            a->m_currentOpacity = s.op; a->m_fromOpacity = s.op; a->m_toOpacity = s.op;
            a->m_blending = s.blend;
        }
    }
    gCtl.snap.clear();
}

// make the editor show the palette (color triggers only run while playing)
void applyChannelDefaults(LevelEditorLayer* lel, ad::Spec const& sp) {
    for (auto em : effectManagers(lel)) {
        setChannel(em, ad::CH_DARK, sp.dark, 1.f, false);
        setChannel(em, ad::CH_MID, sp.mid, 1.f, false);
        setChannel(em, ad::CH_ACC, sp.accent, 1.f, false);
        setChannel(em, ad::CH_GLOW, sp.accent, 0.50f, true);
        setChannel(em, ad::CH_SOFT, ad::lerpCol(sp.mid, sp.accent, 0.35f), 0.30f, true);
        setChannel(em, ad::CH_HI, ad::lerpCol(sp.accent, 0xFFFFFF, 0.6f), 0.90f, true);
        setChannel(em, 1000, sp.bg, 1.f, false);
        setChannel(em, 1001, sp.ground, 1.f, false);
        setChannel(em, 1002, sp.accent, 1.f, false);
    }
}

// user level tweaks on top of any spec: density percent + forced on/off motifs
void finalizeSpec(ad::Spec& sp) {
    int off = getInt("moff", 0), on = getInt("mon", 0);
    for (int m = 0; m < ad::M_COUNT; m++) {
        if ((off >> m) & 1) sp.w[m] = 0;
        else if (((on >> m) & 1) && sp.w[m] < 3) sp.w[m] = 3;
    }
    sp.density *= getInt("density", 100) / 100.f;
    sp.density = std::max(0.2f, std::min(3.0f, sp.density));
}

ad::Spec buildSpec(int styleIdx) {
    ad::Spec sp = ad::specFromStyle(styleIdx);
    int c = getInt("color", 0);
    if (c > 0 && c < ad::kAccentCount) ad::recolor(sp, ad::kAccents[c].col);
    sp.seed = nextSeed();
    finalizeSpec(sp);
    return sp;
}

// ============================================================================
// DecoRunner - creates the objects a few hundred per frame with a progress bar
// ============================================================================
class DecoRunner : public CCNode {
    LevelEditorLayer* m_lel = nullptr;
    std::vector<ad::Obj> m_objs;
    std::string m_trig;
    size_t m_i = 0;
    bool m_started = false;
    CCLayerColor* m_fill = nullptr;
    CCLabelBMFont* m_label = nullptr;
    float m_w = 220.f;
    std::function<void()> m_done;

public:
    static DecoRunner* create(LevelEditorLayer* lel, std::vector<ad::Obj> objs, std::string trig, std::function<void()> done) {
        auto r = new DecoRunner();
        if (r->init(lel, std::move(objs), std::move(trig), std::move(done))) { r->autorelease(); return r; }
        delete r;
        return nullptr;
    }

    bool init(LevelEditorLayer* lel, std::vector<ad::Obj> objs, std::string trig, std::function<void()> done) {
        if (!CCNode::init()) return false;
        m_lel = lel; m_objs = std::move(objs); m_trig = std::move(trig); m_done = std::move(done);
        auto ws = CCDirector::get()->getWinSize();
        this->setPosition({ ws.width / 2.f, ws.height - 40.f });

        auto bg = CCLayerColor::create({ 0, 0, 0, 180 }, m_w + 10.f, 26.f);
        bg->setPosition({ -(m_w + 10.f) / 2.f, -13.f });
        this->addChild(bg);
        auto trough = CCLayerColor::create({ 40, 40, 50, 255 }, m_w, 8.f);
        trough->setPosition({ -m_w / 2.f, -9.f });
        this->addChild(trough);
        m_fill = CCLayerColor::create({ 60, 255, 110, 255 }, 1.f, 8.f);
        m_fill->setPosition({ -m_w / 2.f, -9.f });
        this->addChild(m_fill);
        m_label = CCLabelBMFont::create("Decorating 0%", "bigFont.fnt");
        m_label->setScale(0.32f);
        m_label->setPosition({ 0.f, 5.f });
        this->addChild(m_label);

        this->scheduleUpdate();
        return true;
    }

    void update(float) override {
        if (!m_lel) { finish(); return; }
        if (!m_started) {
            m_started = true;
            collect(m_lel->createObjectsFromString(m_trig, true, true));
            return;
        }
        size_t n = std::min<size_t>(m_objs.size() - m_i, 200);
        if (n > 0) {
            std::string s = ad::toString(m_objs, m_i, m_i + n);
            collect(m_lel->createObjectsFromString(s, true, true));
            m_i += n;
        }
        float pct = m_objs.empty() ? 1.f : (float)m_i / (float)m_objs.size();
        m_fill->setContentSize({ std::max(1.f, m_w * pct), 8.f });
        m_label->setString(("Decorating " + std::to_string((int)(pct * 100.f)) + "%").c_str());
        if (m_i >= m_objs.size()) finish();
    }

    void finish() {
        this->unscheduleUpdate();
        auto cb = std::move(m_done);
        this->removeFromParent();
        if (cb) cb();
    }
};

// ============================================================================
// forward declarations
// ============================================================================
void startApply(ad::Spec spec, bool preview);
void showBar();

// ============================================================================
// apply / keep / cancel / undo
// ============================================================================
void removeBar() {
    if (gCtl.bar) { gCtl.bar->removeFromParent(); gCtl.bar = nullptr; }
}

void refreshColors(LevelEditorLayer* lel) {
    if (lel && lel->m_objects) lel->updateObjectColors(lel->m_objects);
}

void keepPreview() {
    auto lel = LevelEditorLayer::get();
    size_t n = gCtl.created.size();
    gCtl.kept = std::move(gCtl.created);
    gCtl.created.clear();
    gCtl.snap.clear();
    gCtl.preview = false;
    removeBar();
    refreshColors(lel);
    toast("Decorated! " + std::to_string(n) + " objects added (Undo Deco is in the menu)", NotificationIcon::Success);
}

void cancelPreview() {
    auto ui = EditorUI::get();
    auto lel = LevelEditorLayer::get();
    if (ui) ui->deselectAll();
    removeList(lel, gCtl.created);
    if (lel) { restoreChannels(lel); refreshColors(lel); }
    gCtl.snap.clear();
    gCtl.preview = false;
    removeBar();
}

void undoKept() {
    auto ui = EditorUI::get();
    auto lel = LevelEditorLayer::get();
    if (gCtl.kept.empty()) { toast("Nothing to undo", NotificationIcon::Warning); return; }
    if (ui) ui->deselectAll();
    removeList(lel, gCtl.kept);
    toast("Last deco removed", NotificationIcon::Success);
}

void onApplied(bool preview) {
    gCtl.busy = false;
    auto lel = LevelEditorLayer::get();
    refreshColors(lel);
    if (preview) {
        gCtl.preview = true;
        showBar();
    } else {
        keepPreview();
    }
}

void startApply(ad::Spec spec, bool preview) {
    auto ui = EditorUI::get();
    auto lel = LevelEditorLayer::get();
    if (!ui || !lel) return;
    if (gCtl.busy) { toast("Still decorating...", NotificationIcon::Warning); return; }

    ui->deselectAll();
    removeList(lel, gCtl.created);
    if (gCtl.snap.empty()) snapshotChannels(lel);

    gCtl.spec = spec;
    ad::Analysis an = analyze(lel);
    auto objs = ad::generate(spec, an, 3000);
    std::string trig = ad::paletteTriggers(spec, an);
    applyChannelDefaults(lel, spec);

    gCtl.busy = true;
    auto runner = DecoRunner::create(lel, std::move(objs), std::move(trig), [preview]() { onApplied(preview); });
    if (!runner) { gCtl.busy = false; return; }
    ui->addChild(runner, 600);
}

// ============================================================================
// small UI helpers
// ============================================================================
CCLayerColor* mkRect(CCNode* parent, ccColor4B c, CCPoint pos, CCSize sz, int z = 0) {
    auto r = CCLayerColor::create(c, sz.width, sz.height);
    r->setPosition(pos);
    parent->addChild(r, z);
    return r;
}

CCLabelBMFont* mkLabel(CCNode* parent, std::string const& txt, const char* font, float scale, CCPoint pos, float anchorX = 0.5f) {
    auto l = CCLabelBMFont::create(txt.c_str(), font);
    l->setScale(scale);
    l->setAnchorPoint({ anchorX, 0.5f });
    l->setPosition(pos);
    parent->addChild(l, 2);
    return l;
}

template <class F>
Button* mkBtn(CCNode* parent, const char* text, const char* tex, float scale, CCPoint pos, F&& cb) {
    auto spr = ButtonSprite::create(text, "goldFont.fnt", tex, 0.8f);
    auto b = Button::createWithNode(spr, std::forward<F>(cb));
    b->setScale(scale);
    b->setScaleMultiplier(1.12f);
    b->setPosition(pos);
    parent->addChild(b, 3);
    return b;
}

template <class F>
Button* mkSpriteBtn(CCNode* parent, const char* frame, float scale, CCPoint pos, F&& cb, bool flip = false) {
    auto spr = CCSprite::createWithSpriteFrameName(frame);
    if (flip) spr->setFlipX(true);
    auto b = Button::createWithNode(spr, std::forward<F>(cb));
    b->setScale(scale);
    b->setScaleMultiplier(1.15f);
    b->setPosition(pos);
    parent->addChild(b, 3);
    return b;
}

ccColor4B c4(unsigned rgb, int a = 255) { return ccColor4B{ (GLubyte)ad::cr(rgb), (GLubyte)ad::cg(rgb), (GLubyte)ad::cb(rgb), (GLubyte)a }; }
ccColor4F c4f(unsigned rgb, float a = 1.f) { return ccColor4F{ ad::cr(rgb) / 255.f, ad::cg(rgb) / 255.f, ad::cb(rgb) / 255.f, a }; }

// thumbnail of a style: gradient + little neon spikes
CCNode* styleThumb(int idx, bool selected) {
    auto const& st = ad::kStyles[idx];
    auto n = CCNode::create();
    n->setContentSize({ 124.f, 58.f });
    auto grad = CCLayerGradient::create(c4(ad::lerpCol(st.bg, st.mid, 0.55f)), c4(st.bg));
    grad->setContentSize({ 124.f, 58.f });
    n->addChild(grad);

    auto d = CCDrawNode::create();
    ad::Rng rng((unsigned)(idx * 977 + 13));
    for (int i = 0; i < 6; i++) {
        float x = 10.f + i * 21.f + rng.r(-4.f, 4.f), h = rng.r(10.f, 26.f), w = rng.r(7.f, 11.f);
        CCPoint v[3] = { { x - w, 2.f }, { x + w, 2.f }, { x, 2.f + h } };
        d->drawPolygon(v, 3, c4f(st.dark), 1.2f, c4f(st.accent));
    }
    for (int i = 0; i < 9; i++) d->drawDot({ rng.r(4.f, 120.f), rng.r(20.f, 52.f) }, rng.r(0.6f, 1.6f), c4f(st.accent, 0.8f));
    n->addChild(d, 1);

    auto l = CCLabelBMFont::create(st.name, "bigFont.fnt");
    l->setPosition({ 62.f, 47.f });
    l->limitLabelWidth(112.f, 0.34f, 0.12f);
    n->addChild(l, 2);

    if (selected) {
        ccColor4B w = { 255, 255, 255, 255 };
        mkRect(n, w, { 0.f, 0.f }, { 124.f, 2.f }, 5);
        mkRect(n, w, { 0.f, 56.f }, { 124.f, 2.f }, 5);
        mkRect(n, w, { 0.f, 0.f }, { 2.f, 58.f }, 5);
        mkRect(n, w, { 122.f, 0.f }, { 2.f, 58.f }, 5);
    }
    return n;
}

// ============================================================================
// PreviewBar - the "use this style / cancel" bar shown after a preview
// ============================================================================
class PreviewBar : public CCNode {
    CCLabelBMFont* m_name = nullptr;
public:
    static PreviewBar* create() {
        auto r = new PreviewBar();
        if (r->init()) { r->autorelease(); return r; }
        delete r;
        return nullptr;
    }

    bool init() {
        if (!CCNode::init()) return false;
        auto ws = CCDirector::get()->getWinSize();
        float w = std::min(ws.width - 20.f, 470.f);
        this->setContentSize({ w, 34.f });
        this->setAnchorPoint({ 0.5f, 0.5f });
        this->ignoreAnchorPointForPosition(false);
        this->setPosition({ ws.width / 2.f, ws.height - 56.f });

        mkRect(this, c4(0x2B1850, 235), { 0.f, 0.f }, { w, 34.f }, 0);
        mkRect(this, c4(0x6B3FD1, 255), { 0.f, 0.f }, { w, 2.f }, 1);

        mkSpriteBtn(this, "GJ_arrow_01_001.png", 0.5f, { 20.f, 17.f }, [](Button*) { cycle(-1); });
        mkSpriteBtn(this, "GJ_arrow_01_001.png", 0.5f, { 150.f, 17.f }, [](Button*) { cycle(1); }, true);

        m_name = mkLabel(this, gCtl.spec.name, "goldFont.fnt", 0.5f, { 85.f, 17.f });
        mkSpriteBtn(this, "GJ_updateBtn_001.png", 0.38f, { 182.f, 17.f }, [](Button*) {
            auto sp = gCtl.spec;
            sp.seed = nextSeed();
            startApply(sp, true);
        });
        mkBtn(this, "USE THIS STYLE", "GJ_button_01.png", 0.5f, { w - 150.f, 17.f }, [](Button*) { keepPreview(); });
        mkBtn(this, "CANCEL", "GJ_button_06.png", 0.5f, { w - 45.f, 17.f }, [](Button*) { cancelPreview(); });
        return true;
    }

    void setName(std::string const& n) {
        m_name->setString(n.c_str());
        m_name->limitLabelWidth(110.f, 0.5f, 0.2f);
    }

    static void cycle(int dir) {
        int n = ad::kStyleCount;
        gCtl.styleIdx = ((gCtl.styleIdx + dir) % n + n) % n;
        setInt("style", gCtl.styleIdx);
        startApply(buildSpec(gCtl.styleIdx), true);
    }
};

void showBar() {
    auto ui = EditorUI::get();
    if (!ui) return;
    if (!gCtl.bar) {
        auto bar = PreviewBar::create();
        if (!bar) return;
        ui->addChild(bar, 590);
        gCtl.bar = bar;
    }
    if (auto bar = static_cast<PreviewBar*>(gCtl.bar.data())) bar->setName(gCtl.spec.name);
}

// ============================================================================
// DragButton - the draggable circle that opens the menu
// ============================================================================
class DecoPopup;
void openMenu();

class DragButton : public CCLayer {
    CCPoint m_start, m_origin;
    bool m_down = false, m_drag = false;
public:
    static DragButton* create() {
        auto r = new DragButton();
        if (r->init()) { r->autorelease(); return r; }
        delete r;
        return nullptr;
    }

    bool init() {
        if (!CCLayer::init()) return false;
        this->ignoreAnchorPointForPosition(false);
        this->setContentSize({ 0.f, 0.f });
        auto ws = CCDirector::get()->getWinSize();
        this->setPosition({ getFloat("btnx", 34.f), getFloat("btny", ws.height - 92.f) });

        auto d = CCDrawNode::create();
        d->drawDot({ 0.f, 0.f }, 19.f, c4f(0xFFFFFF, 0.95f));
        d->drawDot({ 0.f, 0.f }, 16.5f, c4f(0x4B2A9B, 1.f));
        d->drawDot({ -4.f, 5.f }, 6.f, c4f(0x7B52E0, 0.8f));
        this->addChild(d);
        auto l = CCLabelBMFont::create("AD", "goldFont.fnt");
        l->setScale(0.5f);
        this->addChild(l, 1);

        this->setTouchEnabled(true);
        return true;
    }

    void registerWithTouchDispatcher() override {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -400, true);
    }

    bool ccTouchBegan(CCTouch* t, CCEvent*) override {
        if (!this->getParent() || !this->isVisible()) return false;
        CCPoint p = this->getParent()->convertTouchToNodeSpace(t);
        if (ccpDistance(p, this->getPosition()) > 22.f) return false;
        m_down = true; m_drag = false; m_start = p; m_origin = this->getPosition();
        return true;
    }

    void ccTouchMoved(CCTouch* t, CCEvent*) override {
        if (!m_down) return;
        CCPoint p = this->getParent()->convertTouchToNodeSpace(t);
        if (!m_drag && ccpDistance(p, m_start) > 8.f) m_drag = true;
        if (m_drag) {
            auto ws = CCDirector::get()->getWinSize();
            CCPoint np = m_origin + (p - m_start);
            np.x = std::max(22.f, std::min(ws.width - 22.f, np.x));
            np.y = std::max(22.f, std::min(ws.height - 22.f, np.y));
            this->setPosition(np);
        }
    }

    void ccTouchEnded(CCTouch*, CCEvent*) override {
        if (!m_down) return;
        m_down = false;
        if (m_drag) {
            setFloat("btnx", this->getPositionX());
            setFloat("btny", this->getPositionY());
        } else {
            openMenu();
        }
    }

    void ccTouchCancelled(CCTouch*, CCEvent*) override { m_down = false; }
};

// ============================================================================
// FirstRunPopup - "which AI?" shown once
// ============================================================================
class FirstRunPopup : public Popup {
    int m_sel = 1;
public:
    static FirstRunPopup* create() {
        auto r = new FirstRunPopup();
        if (r->init()) { r->autorelease(); return r; }
        delete r;
        return nullptr;
    }

    bool init() {
        if (!Popup::init(300.f, 210.f, "square01_001.png")) return false;
        m_sel = std::max(0, std::min(2, getInt("ai", 1)));
        this->build();
        return true;
    }

    void build() {
        auto host = CCNode::create();
        host->setContentSize(m_mainLayer->getContentSize());
        m_mainLayer->addChild(host, 5);
        m_host = host;
        float w = 300.f;
        mkLabel(host, "Which AI do you want to deco with?", "goldFont.fnt", 0.55f, { w / 2.f, 188.f });
        static const char* names[3] = { "1  OpenAI", "2  Claude (BEST)", "3  ChatGPT" };
        for (int i = 0; i < 3; i++) {
            float y = 140.f - i * 36.f;
            bool on = (i == m_sel);
            mkSpriteBtn(host, on ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png", 0.9f, { 60.f, y }, [this, i](Button*) {
                m_sel = i;
                Ref<FirstRunPopup> keep(this);
                queueInMainThread([keep]() { keep->rebuild(); });
            });
            mkLabel(host, names[i], "bigFont.fnt", 0.5f, { 85.f, y }, 0.f);
        }
        mkLabel(host, "Add an API key later in the menu (Settings tab).", "chatFont.fnt", 0.42f, { w / 2.f, 52.f });
        mkLabel(host, "No key? It still works offline.", "chatFont.fnt", 0.42f, { w / 2.f, 38.f });
        mkBtn(host, "Done", "GJ_button_01.png", 0.8f, { w / 2.f, 18.f }, [this](Button*) {
            setInt("ai", m_sel);
            Mod::get()->setSavedValue<bool>("seen", true);
            Ref<FirstRunPopup> keep(this);
            queueInMainThread([keep]() { keep->onClose(nullptr); });
        });
    }

    void rebuild() {
        if (m_host) m_host->removeFromParent();
        this->build();
    }

private:
    CCNode* m_host = nullptr;
};

// ============================================================================
// DecoPopup - the main menu (styles / AI / settings / colours / structure)
// ============================================================================
class DecoPopup : public Popup {
    static constexpr float W = 540.f, H = 300.f;
    CCNode* m_page = nullptr;
    int m_tab = 0, m_grid = 0, m_style = 0;
    std::string m_prompt;
    TextInput* m_input = nullptr;
    TextInput* m_keyInput = nullptr;
    CCLabelBMFont* m_status = nullptr;
    CCLabelBMFont* m_counter = nullptr;
    bool m_busy = false, m_alive = true;

public:
    static DecoPopup* create() {
        auto r = new DecoPopup();
        if (r->init()) { r->autorelease(); return r; }
        delete r;
        return nullptr;
    }

    bool init() {
        if (!Popup::init(W, H, "square01_001.png")) return false;
        m_style = std::max(0, std::min(ad::kStyleCount - 1, getInt("style", 0)));
        m_grid = m_style / 12;
        if (m_bgSprite) m_bgSprite->setVisible(false);

        mkRect(m_mainLayer, c4(0x2B1850, 248), { 0.f, 0.f }, { W, H }, -2);
        mkRect(m_mainLayer, c4(0x3E2275, 255), { 0.f, H - 34.f }, { W, 34.f }, -1);
        mkRect(m_mainLayer, c4(0x6B3FD1, 255), { 0.f, H - 36.f }, { W, 2.f }, -1);
        mkLabel(m_mainLayer, "AUTO DECO", "goldFont.fnt", 0.7f, { 90.f, H - 17.f }, 0.f);

        mkBtn(m_mainLayer, "STYLES", "GJ_button_04.png", 0.5f, { W - 150.f, H - 17.f }, [this](Button*) { goTab(0); });
        mkBtn(m_mainLayer, "AI", "GJ_button_04.png", 0.5f, { W - 95.f, H - 17.f }, [this](Button*) { goTab(1); });
        mkBtn(m_mainLayer, "SETTINGS", "GJ_button_04.png", 0.5f, { W - 42.f, H - 17.f }, [this](Button*) { goTab(2); });

        this->showTab(0);
        this->scheduleUpdate();
        return true;
    }

    void onClose(CCObject* s) override {
        m_alive = false;
        Popup::onClose(s);
    }

    void update(float) override {
        if (m_input && m_counter) {
            m_counter->setString((std::to_string(m_input->getString().size()) + "/1000").c_str());
        }
    }

    // ---- navigation (always deferred: never destroy a button inside its own callback) ----
    void goTab(int t) {
        Ref<DecoPopup> keep(this);
        queueInMainThread([keep, t]() { keep->showTab(t); });
    }
    void refresh() { goTab(m_tab); }

    void showTab(int t) {
        if (m_input) m_prompt = m_input->getString();
        m_input = nullptr; m_keyInput = nullptr; m_status = nullptr; m_counter = nullptr;
        if (m_page) m_page->removeFromParent();
        m_page = CCNode::create();
        m_page->setContentSize({ W, H });
        m_mainLayer->addChild(m_page, 5);
        m_tab = t;
        switch (t) {
            case 0: buildStyles(); break;
            case 1: buildAI(); break;
            case 2: buildSettings(); break;
            case 3: buildColours(); break;
            default: buildStructure(); break;
        }
    }

    // ---- styles tab ----
    void buildStyles() {
        const int per = 12;
        int pages = (ad::kStyleCount + per - 1) / per;
        m_grid = std::max(0, std::min(pages - 1, m_grid));

        for (int k = 0; k < per; k++) {
            int idx = m_grid * per + k;
            if (idx >= ad::kStyleCount) break;
            int col = k % 4, row = k / 4;
            float cx = 14.f + 62.f + col * 130.f;
            float cy = H - 34.f - 10.f - 29.f - row * 66.f;
            auto btn = Button::createWithNode(styleThumb(idx, idx == m_style), [this, idx](Button*) {
                m_style = idx;
                setInt("style", idx);
                refresh();
            });
            btn->setPosition({ cx, cy });
            m_page->addChild(btn, 2);
        }

        // pager (header, left of the tabs)
        mkSpriteBtn(m_page, "GJ_arrow_01_001.png", 0.45f, { 262.f, H - 17.f }, [this](Button*) { m_grid = std::max(0, m_grid - 1); refresh(); });
        mkSpriteBtn(m_page, "GJ_arrow_01_001.png", 0.45f, { 330.f, H - 17.f }, [this, pages](Button*) { m_grid = std::min(pages - 1, m_grid + 1); refresh(); }, true);
        mkLabel(m_page, std::to_string(m_grid + 1) + "/" + std::to_string(pages), "bigFont.fnt", 0.4f, { 296.f, H - 17.f });

        // bottom bar
        mkRect(m_page, c4(0x1E1038, 255), { 0.f, 0.f }, { W, 54.f }, 0);
        mkBtn(m_page, "COLOURS", "GJ_button_02.png", 0.5f, { 46.f, 27.f }, [this](Button*) { goTab(3); });
        mkBtn(m_page, "STRUCTURE", "GJ_button_02.png", 0.5f, { 128.f, 27.f }, [this](Button*) { goTab(4); });

        int dens = getInt("density", 100);
        mkSpriteBtn(m_page, "edit_leftBtn_001.png", 0.7f, { 196.f, 27.f }, [this](Button*) {
            setInt("density", std::max(25, getInt("density", 100) - 25)); refresh(); });
        mkLabel(m_page, std::to_string(dens) + "%", "bigFont.fnt", 0.45f, { 236.f, 27.f });
        mkSpriteBtn(m_page, "edit_rightBtn_001.png", 0.7f, { 276.f, 27.f }, [this](Button*) {
            setInt("density", std::min(200, getInt("density", 100) + 25)); refresh(); });
        mkLabel(m_page, "DENSITY", "chatFont.fnt", 0.4f, { 236.f, 44.f });

        mkBtn(m_page, "UNDO", "GJ_button_06.png", 0.5f, { 326.f, 27.f }, [](Button*) { undoKept(); });
        mkBtn(m_page, "PREVIEW", "GJ_button_02.png", 0.55f, { 400.f, 27.f }, [this](Button*) { applyChosen(true); });
        mkBtn(m_page, "DECORATE", "GJ_button_01.png", 0.55f, { 486.f, 27.f }, [this](Button*) { applyChosen(false); });
    }

    void applyChosen(bool preview) {
        int style = m_style;
        Ref<DecoPopup> keep(this);
        queueInMainThread([keep, style, preview]() {
            gCtl.styleIdx = style;
            ad::Spec sp = buildSpec(style);
            keep->onClose(nullptr);
            startApply(sp, preview);
        });
    }

    // ---- AI tab ----
    void buildAI() {
        mkLabel(m_page, "WHAT SHALL WE MAKE?", "goldFont.fnt", 0.85f, { W / 2.f, H - 88.f });
        auto sub = mkLabel(m_page, "Describe a style (red neon spikes, frozen cave...) or add a reference image", "chatFont.fnt", 0.5f, { W / 2.f, H - 116.f });
        sub->limitLabelWidth(W - 40.f, 0.5f, 0.2f);

        std::string refTxt = g_ref.has ? "Reference image loaded - palette will be matched" : "No reference image";
        mkLabel(m_page, refTxt, "chatFont.fnt", 0.45f, { W / 2.f, 112.f });
        int ai = std::max(0, std::min(2, getInt("ai", 1)));
        std::string mode = getKey().empty() ? "Offline mode (add an API key in Settings for real AI)"
                                            : std::string("AI: ") + kProviderName[ai];
        mkLabel(m_page, mode, "chatFont.fnt", 0.42f, { W / 2.f, 96.f });
        m_status = mkLabel(m_page, "", "chatFont.fnt", 0.5f, { W / 2.f, 76.f });

        mkRect(m_page, c4(0x1E1038, 255), { 0.f, 0.f }, { W, 56.f }, 0);
        mkSpriteBtn(m_page, "GJ_plusBtn_001.png", 0.65f, { 30.f, 28.f }, [this](Button*) { onAttach(); });
        m_input = TextInput::create(300.f, "Describe your style...", "chatFont.fnt");
        m_input->setMaxCharCount(1000);
        m_input->setString(m_prompt);
        m_input->setPosition({ 215.f, 28.f });
        m_page->addChild(m_input, 3);
        m_counter = mkLabel(m_page, std::to_string(m_prompt.size()) + "/1000", "bigFont.fnt", 0.28f, { 392.f, 28.f }, 0.f);
        mkBtn(m_page, "SEND", "GJ_button_01.png", 0.6f, { 455.f, 28.f }, [this](Button*) { onSend(); });
        mkSpriteBtn(m_page, "GJ_trashBtn_001.png", 0.6f, { 510.f, 28.f }, [this](Button*) {
            g_ref = RefImage();
            m_prompt.clear();
            if (m_input) m_input->setString("");
            refresh();
        });
    }

    void setStatus(std::string const& t) {
        if (!m_status) return;
        m_status->setString(t.c_str());
        m_status->limitLabelWidth(W - 40.f, 0.5f, 0.2f);
    }

    void onAttach() {
        setStatus("Pick a PNG or JPG (for a clip, screenshot one frame)");
        Ref<DecoPopup> keep(this);
        pickReference([keep](bool ok, std::string err) {
            if (!keep->m_alive) return;
            if (ok) { toast("Reference loaded", NotificationIcon::Success); keep->refresh(); }
            else if (!err.empty()) keep->setStatus(err);
        });
    }

    void onSend() {
        if (m_busy) return;
        std::string prompt = m_input ? m_input->getString() : m_prompt;
        m_prompt = prompt;
        if (prompt.empty() && !g_ref.has) { setStatus("Type something or add a reference image first"); return; }
        m_busy = true;
        if (getKey().empty()) {
            setStatus("Offline mode: reading your keywords...");
            finishPrompt(false, "", prompt);
        } else {
            int ai = std::max(0, std::min(2, getInt("ai", 1)));
            setStatus(std::string("Asking ") + kProviderName[ai] + "...");
            Ref<DecoPopup> keep(this);
            askAI(prompt, [keep, prompt](bool ok, std::string text) {
                if (!keep->m_alive) return;
                keep->finishPrompt(ok, text, prompt);
            });
        }
    }

    void finishPrompt(bool ok, std::string const& text, std::string const& prompt) {
        m_busy = false;
        ad::Spec base = g_ref.has ? ad::specFromImage(g_ref.pal, nextSeed()) : buildSpec(m_style);
        ad::Spec sp = base;
        std::string note;
        if (ok && ad::parseSpecText(text, sp)) {
            note = "AI style: " + sp.name;
        } else {
            sp = base;
            note = ad::localPrompt(prompt, sp);
            if (g_ref.has) {   // reference palette always wins over keyword themes
                sp.bg = base.bg; sp.ground = base.ground; sp.dark = base.dark; sp.mid = base.mid; sp.accent = base.accent;
            }
            if (!ok && !text.empty()) note = "AI error (" + text + ") - " + note;
        }
        sp.seed = nextSeed();
        finalizeSpec(sp);
        setStatus(note);
        gCtl.styleIdx = m_style;
        Ref<DecoPopup> keep(this);
        queueInMainThread([keep, sp]() {
            keep->onClose(nullptr);
            startApply(sp, true);
        });
    }

    // ---- settings tab ----
    void buildSettings() {
        mkLabel(m_page, "AI PROVIDER", "goldFont.fnt", 0.5f, { 30.f, H - 62.f }, 0.f);
        int ai = std::max(0, std::min(2, getInt("ai", 1)));
        static const char* labels[3] = { "OpenAI", "Claude (BEST)", "ChatGPT" };
        for (int i = 0; i < 3; i++) {
            float x = 40.f + i * 165.f, y = H - 92.f;
            mkSpriteBtn(m_page, i == ai ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png", 0.8f, { x, y }, [this, i](Button*) {
                setInt("ai", i); refresh(); });
            mkLabel(m_page, labels[i], "bigFont.fnt", 0.42f, { x + 20.f, y }, 0.f);
        }

        mkLabel(m_page, "API KEY", "goldFont.fnt", 0.5f, { 30.f, H - 132.f }, 0.f);
        m_keyInput = TextInput::create(330.f, "paste your key here (optional)", "chatFont.fnt");
        m_keyInput->setString(getKey());
        m_keyInput->setPosition({ 215.f, H - 160.f });
        m_page->addChild(m_keyInput, 3);
        mkBtn(m_page, "SAVE KEY", "GJ_button_01.png", 0.55f, { 455.f, H - 160.f }, [this](Button*) {
            if (m_keyInput) { setKey(m_keyInput->getString()); toast("Key saved", NotificationIcon::Success); }
        });
        auto note = mkLabel(m_page, "No key? Auto Deco still works offline from keywords and reference palettes.", "chatFont.fnt", 0.42f, { W / 2.f, H - 190.f });
        note->limitLabelWidth(W - 40.f, 0.42f, 0.2f);

        mkBtn(m_page, "ACCENT COLOUR", "GJ_button_02.png", 0.6f, { 110.f, 40.f }, [this](Button*) { goTab(3); });
        mkBtn(m_page, "STRUCTURE", "GJ_button_02.png", 0.6f, { 250.f, 40.f }, [this](Button*) { goTab(4); });
        mkBtn(m_page, "SHOW INTRO AGAIN", "GJ_button_04.png", 0.5f, { 410.f, 40.f }, [](Button*) {
            Mod::get()->setSavedValue<bool>("seen", false); toast("Intro shows next time you open the editor"); });
    }

    // ---- colours tab ----
    void buildColours() {
        mkLabel(m_page, "ACCENT COLOUR", "goldFont.fnt", 0.6f, { W / 2.f, H - 56.f });
        int cur = getInt("color", 0);
        for (int i = 0; i < ad::kAccentCount; i++) {
            int col = i % 5, row = i / 5;
            float cx = 56.f + col * 107.f, cy = H - 110.f - row * 78.f;
            auto n = CCNode::create();
            n->setContentSize({ 92.f, 56.f });
            if (i == 0) mkRect(n, c4(0x3A2A66), { 0.f, 0.f }, { 92.f, 56.f });
            else mkRect(n, c4(ad::kAccents[i].col), { 0.f, 0.f }, { 92.f, 56.f });
            auto l = CCLabelBMFont::create(ad::kAccents[i].name, "bigFont.fnt");
            l->setPosition({ 46.f, 28.f });
            l->limitLabelWidth(84.f, 0.4f, 0.15f);
            if (i == 0 || i == 3 || i == 9) l->setColor({ 20, 20, 30 });
            if (i == 0) l->setColor({ 255, 255, 255 });
            n->addChild(l, 2);
            if (i == cur) {
                ccColor4B w = { 255, 255, 255, 255 };
                mkRect(n, w, { 0.f, 0.f }, { 92.f, 3.f }, 5);
                mkRect(n, w, { 0.f, 53.f }, { 92.f, 3.f }, 5);
                mkRect(n, w, { 0.f, 0.f }, { 3.f, 56.f }, 5);
                mkRect(n, w, { 89.f, 0.f }, { 3.f, 56.f }, 5);
            }
            auto btn = Button::createWithNode(n, [this, i](Button*) { setInt("color", i); refresh(); });
            btn->setPosition({ cx, cy });
            m_page->addChild(btn, 2);
        }
        mkBtn(m_page, "BACK", "GJ_button_01.png", 0.7f, { W / 2.f, 30.f }, [this](Button*) { goTab(0); });
    }

    // ---- structure tab ----
    void buildStructure() {
        mkLabel(m_page, "STRUCTURE - pick what gets built", "goldFont.fnt", 0.55f, { W / 2.f, H - 56.f });
        ad::Spec base = ad::specFromStyle(m_style);
        int off = getInt("moff", 0), on = getInt("mon", 0);
        for (int m = 0; m < ad::M_COUNT; m++) {
            int col = m % 3, row = m / 3;
            float x = 40.f + col * 175.f, y = H - 92.f - row * 34.f;
            bool eff = ((off >> m) & 1) ? false : (((on >> m) & 1) ? true : base.w[m] > 0);
            mkSpriteBtn(m_page, eff ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png", 0.7f, { x, y }, [this, m, eff](Button*) {
                int o = getInt("moff", 0), n = getInt("mon", 0);
                if (eff) { o |= (1 << m); n &= ~(1 << m); }
                else     { n |= (1 << m); o &= ~(1 << m); }
                setInt("moff", o); setInt("mon", n);
                refresh();
            });
            mkLabel(m_page, ad::kMotifLabel[m], "bigFont.fnt", 0.4f, { x + 18.f, y }, 0.f);
        }
        mkBtn(m_page, "RESET", "GJ_button_06.png", 0.6f, { 150.f, 30.f }, [this](Button*) {
            setInt("moff", 0); setInt("mon", 0); refresh(); });
        mkBtn(m_page, "BACK", "GJ_button_01.png", 0.7f, { 390.f, 30.f }, [this](Button*) { goTab(0); });
    }
};

void openMenu() {
    auto p = DecoPopup::create();
    if (p) p->show();
}

} // namespace

// ============================================================================
// editor hook
// ============================================================================
#include <Geode/modify/EditorUI.hpp>

class $modify(AutoDecoEditorUI, EditorUI) {
    bool init(LevelEditorLayer* lel) {
        if (!EditorUI::init(lel)) return false;

        gCtl.created.clear();
        gCtl.kept.clear();
        gCtl.snap.clear();
        gCtl.bar = nullptr;
        gCtl.busy = false;
        gCtl.preview = false;

        if (auto btn = DragButton::create()) this->addChild(btn, 900);

        if (!Mod::get()->getSavedValue<bool>("seen", false)) {
            queueInMainThread([]() {
                if (auto p = FirstRunPopup::create()) p->show();
            });
        }
        return true;
    }
};
