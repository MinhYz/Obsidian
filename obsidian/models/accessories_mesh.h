#pragma once
#include "imgui.h"
#include <cmath>
#include <cstdint>
#include <vector>

// High-Fidelity Procedural 3D Head Accessories Generator (8 Distinct Styles)
// Coordinate system: X = lateral, Y = backward (-Y is front / face), Z = up (origin = crown of head)
namespace AccessoriesMesh {

struct Vertex3D {
  float x, y, z;
  float nx, ny, nz;
  float u, v;
};

struct Triangle3D {
  uint16_t i0, i1, i2;
  float normal_z;
  uint32_t color_override; // 0 = use user head_acc color, else 0xAARRGGBB
};

inline void PushTri(std::vector<Triangle3D> &t, uint16_t a, uint16_t b, uint16_t c, uint32_t col = 0) {
  t.push_back({ a, b, c, 1.0f, col });
}

inline void PushOcta(std::vector<Vertex3D> &v, std::vector<Triangle3D> &t,
                     float cx, float cy, float cz, float rx, float ry, float rz, uint32_t col) {
  uint16_t b = (uint16_t)v.size();
  v.push_back({ cx, cy, cz + rz, 0, 0, 1, 1.0f, 0.0f }); // 0 top
  v.push_back({ cx, cy, cz - rz, 0, 0, -1, 1.0f, 1.0f }); // 1 bot
  v.push_back({ cx + rx, cy, cz, 1, 0, 0, 1.0f, 0.5f }); // 2 +x
  v.push_back({ cx - rx, cy, cz, -1, 0, 0, 1.0f, 0.5f }); // 3 -x
  v.push_back({ cx, cy + ry, cz, 0, 1, 0, 1.0f, 0.5f }); // 4 +y
  v.push_back({ cx, cy - ry, cz, 0, -1, 0, 1.0f, 0.5f }); // 5 -y
  PushTri(t, b + 0, b + 2, b + 4, col); PushTri(t, b + 0, b + 4, b + 3, col);
  PushTri(t, b + 0, b + 3, b + 5, col); PushTri(t, b + 0, b + 5, b + 2, col);
  PushTri(t, b + 1, b + 4, b + 2, col); PushTri(t, b + 1, b + 3, b + 4, col);
  PushTri(t, b + 1, b + 5, b + 3, col); PushTri(t, b + 1, b + 2, b + 5, col);
}

inline void PushTubeRing(std::vector<Vertex3D> &v, std::vector<Triangle3D> &t,
                         float r_major, float r_minor, float z_off, int ring_pts, int tube_pts, uint32_t col = 0) {
  uint16_t base = (uint16_t)v.size();
  for (int i = 0; i < ring_pts; i++) {
    float u = (float)i * (6.2831853f / ring_pts);
    float cu = std::cos(u), su = std::sin(u);
    for (int j = 0; j < tube_pts; j++) {
      float vv = (float)j * (6.2831853f / tube_pts);
      float cv = std::cos(vv), sv = std::sin(vv);
      float rr = r_major + cv * r_minor;
      v.push_back({ cu * rr, su * rr, z_off + sv * r_minor, cu * cv, su * cv, sv, (float)i / ring_pts, (float)j / tube_pts });
    }
  }
  for (int i = 0; i < ring_pts; i++) {
    int ni = (i + 1) % ring_pts;
    for (int j = 0; j < tube_pts; j++) {
      int nj = (j + 1) % tube_pts;
      uint16_t i0 = base + (uint16_t)(i * tube_pts + j);
      uint16_t i1 = base + (uint16_t)(ni * tube_pts + j);
      uint16_t i2 = base + (uint16_t)(ni * tube_pts + nj);
      uint16_t i3 = base + (uint16_t)(i * tube_pts + nj);
      PushTri(t, i0, i1, i2, col);
      PushTri(t, i0, i2, i3, col);
    }
  }
}

// 1. Authentic Conical Rice Hat (Nón Lá) — 5 woven bamboo rings + outer hoop rim
inline void GenerateNonLa(float hat_size, float hat_height,
                          std::vector<Vertex3D> &out_v,
                          std::vector<Triangle3D> &out_t) {
  out_v.clear(); out_t.clear();
  const float r = hat_size * 0.72f + 6.0f;
  const float h = hat_height * 0.65f + 5.5f;
  const int seg = 48;
  const int rings = 5;
  const uint32_t kStrawA = 0xFFE6CFA0;
  const uint32_t kStrawB = 0xFFCDB17C;
  const uint32_t kRim    = 0xFF8C6B3C;

  out_v.push_back({ 0.0f, 0.0f, h, 0, 0, 1, 0.5f, 0.0f }); // 0 apex
  for (int ri = 1; ri <= rings; ri++) {
    float frac = (float)ri / rings;
    float rr = r * frac;
    // Slight organic conical droop
    float zz = h * (1.0f - std::pow(frac, 0.90f)) - 1.5f;
    for (int i = 0; i < seg; i++) {
      float a = (float)i * (6.2831853f / seg);
      out_v.push_back({ std::cos(a) * rr, std::sin(a) * rr, zz, std::cos(a) * 0.6f, std::sin(a) * 0.6f, 0.8f, (float)i / seg, frac });
    }
  }
  for (int i = 0; i < seg; i++) {
    int ni = (i + 1) % seg;
    PushTri(out_t, 0, (uint16_t)(1 + i), (uint16_t)(1 + ni), kStrawA);
  }
  for (int ri = 1; ri < rings; ri++) {
    uint16_t row0 = (uint16_t)(1 + (ri - 1) * seg);
    uint16_t row1 = (uint16_t)(1 + ri * seg);
    uint32_t band_col = (ri % 2 == 0) ? kStrawA : kStrawB;
    for (int i = 0; i < seg; i++) {
      int ni = (i + 1) % seg;
      PushTri(out_t, row0 + i, row1 + i, row1 + ni, band_col);
      PushTri(out_t, row0 + i, row1 + ni, row0 + ni, band_col);
    }
  }
  PushTubeRing(out_v, out_t, r, 0.55f, -1.5f, seg, 6, kRim);
}

// 2. Celestial Angel Halo — Dual torus rings + 4 orbiting 3D star diamonds
inline void GenerateHalo(float radius, float height_offset, float float_time,
                         std::vector<Vertex3D> &out_v,
                         std::vector<Triangle3D> &out_t) {
  out_v.clear(); out_t.clear();
  float r_major = radius * 0.36f + 4.8f;
  float z = 5.5f + height_offset * 0.35f + std::sin(float_time * 2.4f) * 1.1f;

  PushTubeRing(out_v, out_t, r_major, 0.95f, z, 48, 10, 0);
  PushTubeRing(out_v, out_t, r_major * 0.72f, 0.38f, z - 0.5f, 36, 6, 0xFFFFF2C6);
  for (int k = 0; k < 4; k++) {
    float a = float_time * 1.3f + (float)k * 1.5707963f;
    float ox = std::cos(a) * (r_major + 2.4f);
    float oy = std::sin(a) * (r_major + 2.4f);
    float oz = z + std::sin(float_time * 3.0f + k) * 0.9f;
    PushOcta(out_v, out_t, ox, oy, oz, 0.85f, 0.85f, 1.45f, 0xFFFFF8DC);
  }
}

// 3. Swept-Back Demon Horns — Ridged S-curved tapered horns (obsidian base -> glowing tip via v.u)
inline void GenerateDevilHorns(float horn_size,
                               std::vector<Vertex3D> &out_v,
                               std::vector<Triangle3D> &out_t) {
  out_v.clear(); out_t.clear();
  const float sc = horn_size * 0.042f + 0.45f;
  const int rings = 14, seg = 10;

  for (int side = -1; side <= 1; side += 2) {
    float s = (float)side;
    uint16_t base = (uint16_t)out_v.size();
    for (int ri = 0; ri <= rings; ri++) {
      float t = (float)ri / rings;
      float cx = s * (3.6f + t * 5.2f + std::sin(t * 2.6f) * 1.4f) * sc;
      float cy = (-2.6f + t * 8.2f) * sc; // sweeps back toward +Y
      float cz = (t * 10.5f - t * t * 1.6f + std::sin(t * 3.14f) * 2.0f) * sc - 1.0f;
      float rad = (1.9f * (1.0f - t * 0.90f) + 0.14f * std::sin(t * 22.0f)) * sc;
      if (rad < 0.08f) rad = 0.08f;
      for (int i = 0; i < seg; i++) {
        float a = (float)i * (6.2831853f / seg);
        float vx = cx + std::cos(a) * rad;
        float vy = cy + std::sin(a) * rad * 0.85f;
        float vz = cz + std::sin(a) * rad * 0.45f;
        out_v.push_back({ vx, vy, vz, std::cos(a), std::sin(a), 0.25f, t, (float)i / seg });
      }
    }
    for (int ri = 0; ri < rings; ri++) {
      for (int i = 0; i < seg; i++) {
        int ni = (i + 1) % seg;
        uint16_t i0 = base + (uint16_t)(ri * seg + i);
        uint16_t i1 = base + (uint16_t)(ri * seg + ni);
        uint16_t i2 = base + (uint16_t)((ri + 1) * seg + ni);
        uint16_t i3 = base + (uint16_t)((ri + 1) * seg + i);
        PushTri(out_t, i0, i1, i2, 0);
        PushTri(out_t, i0, i2, i3, 0);
      }
    }
  }
}

// 4. Royal Gothic Crown — Sculpted band + 8 pointed spires + crimson jewel diamonds + dark velvet cap
inline void GenerateCrown(float crown_size, float crown_height,
                          std::vector<Vertex3D> &out_v,
                          std::vector<Triangle3D> &out_t) {
  out_v.clear(); out_t.clear();
  const float r = crown_size * 0.24f + 4.4f;
  const float bh = 2.6f;
  const float sh = crown_height * 0.26f + 4.2f;
  const int pts = 24;
  const uint32_t kVelvet = 0xFF4A1228;
  const uint32_t kRuby   = 0xFFFF3652;
  const uint32_t kSapph  = 0xFF4AA8FF;

  // Inner velvet cushion
  uint16_t vc = (uint16_t)out_v.size();
  out_v.push_back({ 0, 0, bh + 0.8f, 0, 0, 1, 0.5f, 0.5f });
  for (int i = 0; i < pts; i++) {
    float a = (float)i * (6.2831853f / pts);
    out_v.push_back({ std::cos(a) * (r * 0.90f), std::sin(a) * (r * 0.90f), 0.2f, 0, 0, 1, 0.5f, 0.5f });
  }
  for (int i = 0; i < pts; i++)
    PushTri(out_t, vc, (uint16_t)(vc + 1 + i), (uint16_t)(vc + 1 + (i + 1) % pts), kVelvet);

  // Outer sculpted crown band with 8 tall spires
  uint16_t bb = (uint16_t)out_v.size();
  for (int i = 0; i < pts; i++) {
    float a = (float)i * (6.2831853f / pts);
    float ca = std::cos(a), sa = std::sin(a);
    float top_z = (i % 3 == 0) ? (bh + sh) : (bh + (i % 3 == 1 ? 0.5f : 0.5f));
    float top_r = (i % 3 == 0) ? (r * 1.12f) : r;
    out_v.push_back({ ca * r, sa * r, -0.5f, ca, sa, 0, (float)i / pts, 0.0f });
    out_v.push_back({ ca * top_r, sa * top_r, top_z, ca, sa, 0.2f, (float)i / pts, 1.0f });
  }
  for (int i = 0; i < pts; i++) {
    int ni = (i + 1) % pts;
    uint16_t b0 = bb + i * 2, t0 = b0 + 1, b1 = bb + ni * 2, t1 = b1 + 1;
    PushTri(out_t, b0, b1, t1, 0);
    PushTri(out_t, b0, t1, t0, 0);
  }
  // 8 jewel diamonds at spire tips + band gems
  for (int k = 0; k < 8; k++) {
    float a = (float)(k * 3) * (6.2831853f / pts);
    float ca = std::cos(a), sa = std::sin(a);
    PushOcta(out_v, out_t, ca * r * 1.12f, sa * r * 1.12f, bh + sh + 0.45f, 0.72f, 0.72f, 0.95f, (k % 2 == 0) ? kRuby : kSapph);
    PushOcta(out_v, out_t, ca * (r + 0.35f), sa * (r + 0.35f), 1.0f, 0.45f, 0.45f, 0.65f, (k % 2 == 0) ? kSapph : kRuby);
  }
}

// 5. Cat Ears — Curved headband + sculpted 3D pointed ears with recessed pink inner shell
inline void GenerateCatEars(float size,
                            std::vector<Vertex3D> &out_v,
                            std::vector<Triangle3D> &out_t) {
  out_v.clear(); out_t.clear();
  const float sc = size * 0.032f + 0.48f;
  const uint32_t kPink = 0xFFFF88B4;
  const uint32_t kBand = 0xFF202430;

  // Curved headband arc over top of head
  const int arc = 18;
  for (int i = 0; i < arc; i++) {
    float t0 = -1.25f + 2.50f * (float)i / arc;
    float t1 = -1.25f + 2.50f * (float)(i + 1) / arc;
    float x0 = std::sin(t0) * 6.8f * sc, z0 = std::cos(t0) * 5.2f * sc - 3.6f * sc;
    float x1 = std::sin(t1) * 6.8f * sc, z1 = std::cos(t1) * 5.2f * sc - 3.6f * sc;
    uint16_t b = (uint16_t)out_v.size();
    out_v.push_back({ x0, -0.8f * sc, z0, 0, -1, 0, 0, 0 });
    out_v.push_back({ x0,  0.8f * sc, z0, 0,  1, 0, 0, 1 });
    out_v.push_back({ x1,  0.8f * sc, z1, 0,  1, 0, 1, 1 });
    out_v.push_back({ x1, -0.8f * sc, z1, 0, -1, 0, 1, 0 });
    PushTri(out_t, b, b + 1, b + 2, kBand);
    PushTri(out_t, b, b + 2, b + 3, kBand);
  }
  // Sculpted ears
  for (int side = -1; side <= 1; side += 2) {
    float s = (float)side;
    float bx = s * 4.4f * sc, bz = 0.2f * sc;
    float tip_x = s * 6.8f * sc, tip_y = -0.3f * sc, tip_z = 8.4f * sc;
    float out_x = s * 7.8f * sc, out_z = -0.8f * sc;
    float in_x  = s * 2.0f * sc, in_z  = 1.2f * sc;
    uint16_t b = (uint16_t)out_v.size();
    out_v.push_back({ in_x,  -1.1f * sc, in_z,  0, -1, 0, 0, 0 }); // 0 inner front
    out_v.push_back({ out_x, -0.9f * sc, out_z, 0, -1, 0, 1, 0 }); // 1 outer front
    out_v.push_back({ tip_x,  tip_y,     tip_z, 0,  0, 1, 1, 1 }); // 2 tip
    out_v.push_back({ bx,     2.6f * sc, bz,    0,  1, 0, 0.5f, 0.3f }); // 3 back center
    PushTri(out_t, b + 0, b + 3, b + 2, 0);
    PushTri(out_t, b + 3, b + 1, b + 2, 0);
    PushTri(out_t, b + 0, b + 1, b + 3, 0);
    // Recessed pink inner triangle facing front (-Y)
    uint16_t p = (uint16_t)out_v.size();
    out_v.push_back({ (in_x * 0.8f + bx * 0.2f),  -1.22f * sc, in_z + 0.4f * sc, 0, -1, 0, 0, 0 });
    out_v.push_back({ (out_x * 0.78f + bx * 0.22f), -1.02f * sc, out_z + 0.9f * sc, 0, -1, 0, 1, 0 });
    out_v.push_back({ (tip_x * 0.88f + bx * 0.12f), tip_y - 0.15f * sc, tip_z - 1.1f * sc, 0, -1, 0, 1, 1 });
    PushTri(out_t, p, p + 1, p + 2, kPink);
  }
}

// 6. Samurai Kabuto (NEW) — Dark armored helmet dome + flared shikoro neck guard + golden Kuwagata crescent horns
inline void GenerateSamuraiKabuto(float size, float height_off,
                                  std::vector<Vertex3D> &out_v,
                                  std::vector<Triangle3D> &out_t) {
  out_v.clear(); out_t.clear();
  const float sc = size * 0.032f + 0.55f;
  const float z0 = height_off * 0.12f - 2.6f;
  const uint32_t kSteel = 0xFF282D38;
  const uint32_t kTrim  = 0xFF424A5C;
  const uint32_t kGold  = 0xFFFFCA46;
  const int seg = 24, stacks = 6;

  // Armored dome
  uint16_t db = (uint16_t)out_v.size();
  for (int si = 0; si <= stacks; si++) {
    float v = (float)si / stacks;
    float phi = v * 1.5707963f;
    float rr = std::cos(phi) * 7.8f * sc;
    float zz = z0 + std::sin(phi) * 6.2f * sc;
    for (int i = 0; i < seg; i++) {
      float a = (float)i * (6.2831853f / seg);
      out_v.push_back({ std::cos(a) * rr, std::sin(a) * rr, zz, std::cos(a) * std::cos(phi), std::sin(a) * std::cos(phi), std::sin(phi), (float)i / seg, v });
    }
  }
  for (int si = 0; si < stacks; si++) {
    for (int i = 0; i < seg; i++) {
      int ni = (i + 1) % seg;
      uint16_t i0 = db + (uint16_t)(si * seg + i);
      uint16_t i1 = db + (uint16_t)(si * seg + ni);
      uint16_t i2 = db + (uint16_t)((si + 1) * seg + ni);
      uint16_t i3 = db + (uint16_t)((si + 1) * seg + i);
      uint32_t col = (si == 0) ? kTrim : ((i % 3 == 0) ? kTrim : kSteel);
      PushTri(out_t, i0, i1, i2, col);
      PushTri(out_t, i0, i2, i3, col);
    }
  }
  // Flared shikoro neck guard (wraps sides & back: -0.25*pi .. 1.25*pi)
  const int nseg = 16;
  for (int layer = 0; layer < 2; layer++) {
    float r_in = (7.9f + layer * 1.4f) * sc;
    float r_out = (9.6f + layer * 1.8f) * sc;
    float zt = z0 - layer * 2.2f * sc;
    float zb = zt - 2.6f * sc;
    uint16_t sb = (uint16_t)out_v.size();
    for (int i = 0; i <= nseg; i++) {
      float a = -0.35f + (3.84f) * (float)i / nseg; // leaves front (-Y) open for face!
      float ca = std::cos(a), sa = std::sin(a);
      out_v.push_back({ ca * r_in, sa * r_in, zt, ca, sa, 0.4f, (float)i / nseg, 0 });
      out_v.push_back({ ca * r_out, sa * r_out, zb, ca, sa, 0.4f, (float)i / nseg, 1 });
    }
    for (int i = 0; i < nseg; i++) {
      uint16_t i0 = sb + i * 2;
      PushTri(out_t, i0, i0 + 2, i0 + 3, layer == 0 ? kSteel : kTrim);
      PushTri(out_t, i0, i0 + 3, i0 + 1, layer == 0 ? kSteel : kTrim);
    }
  }
  // Iconic golden crescent Kuwagata horns on forehead (-Y)
  for (int side = -1; side <= 1; side += 2) {
    float s = (float)side;
    const int hseg = 10;
    uint16_t hb = (uint16_t)out_v.size();
    for (int i = 0; i <= hseg; i++) {
      float t = (float)i / hseg;
      float x = s * (1.2f + t * 11.5f) * sc;
      float y = (-7.6f - std::sin(t * 2.0f) * 1.2f) * sc;
      float z = (z0 + 2.8f + t * t * 11.2f) * sc;
      float w = (1.35f * (1.0f - t * 0.78f)) * sc;
      out_v.push_back({ x - s * w * 0.25f, y, z + w, 0, -1, 0, t, 0 });
      out_v.push_back({ x + s * w * 0.25f, y, z - w, 0, -1, 0, t, 1 });
    }
    for (int i = 0; i < hseg; i++) {
      uint16_t i0 = hb + i * 2;
      PushTri(out_t, i0, i0 + 2, i0 + 3, kGold);
      PushTri(out_t, i0, i0 + 3, i0 + 1, kGold);
    }
  }
  // Forehead emblem jewel (user color!)
  PushOcta(out_v, out_t, 0.0f, -8.3f * sc, z0 + 2.6f * sc, 1.4f * sc, 0.75f * sc, 1.4f * sc, 0);
}

// 7. Kitsune Mask (NEW) — White ceramic fox mask tilted on brow (-Y) with crimson cheek/ear markings
inline void GenerateKitsuneMask(float size, float height_off,
                                std::vector<Vertex3D> &out_v,
                                std::vector<Triangle3D> &out_t) {
  out_v.clear(); out_t.clear();
  const float sc = size * 0.032f + 0.56f;
  const float cy = -6.8f * sc;
  const float cz = 1.8f * sc + height_off * 0.12f;
  const uint32_t kWhite = 0xFFF4F1EC;
  const uint32_t kRed   = 0xFFE83244;
  const uint32_t kInk   = 0xFF1A1820;

  // Sculpted fox face shield (slanted slightly backward as worn on forehead)
  auto face_pt = [&](float lx, float lz, float depth, uint32_t& dummy) -> Vertex3D {
    (void)dummy;
    float y = cy - depth * sc + lz * 0.32f; // tilted upward on forehead
    float z = cz + lz * sc;
    return { lx * sc, y, z, lx * 0.1f, -0.95f, 0.3f, 0.5f, 0.5f };
  };
  uint32_t d = 0;
  uint16_t b = (uint16_t)out_v.size();
  out_v.push_back(face_pt( 0.0f, -4.6f, 2.6f, d)); // 0 snout tip
  out_v.push_back(face_pt( 0.0f,  0.5f, 1.9f, d)); // 1 nose bridge
  out_v.push_back(face_pt(-5.6f,  0.2f, 0.4f, d)); // 2 left cheek
  out_v.push_back(face_pt( 5.6f,  0.2f, 0.4f, d)); // 3 right cheek
  out_v.push_back(face_pt(-4.8f,  4.6f, 0.2f, d)); // 4 left brow
  out_v.push_back(face_pt( 4.8f,  4.6f, 0.2f, d)); // 5 right brow
  out_v.push_back(face_pt( 0.0f,  5.0f, 1.0f, d)); // 6 forehead center
  PushTri(out_t, b + 0, b + 2, b + 1, kWhite);
  PushTri(out_t, b + 0, b + 1, b + 3, kWhite);
  PushTri(out_t, b + 1, b + 2, b + 4, kWhite);
  PushTri(out_t, b + 1, b + 4, b + 6, kWhite);
  PushTri(out_t, b + 1, b + 6, b + 5, kWhite);
  PushTri(out_t, b + 1, b + 5, b + 3, kWhite);

  // Dark slanted fox eye slits + crimson cheek stripes + pointed ears
  for (int side = -1; side <= 1; side += 2) {
    float s = (float)side;
    uint16_t e = (uint16_t)out_v.size();
    out_v.push_back(face_pt(s * 1.4f, 1.5f, 1.95f, d));
    out_v.push_back(face_pt(s * 3.8f, 2.3f, 1.45f, d));
    out_v.push_back(face_pt(s * 3.4f, 1.5f, 1.45f, d));
    PushTri(out_t, e, e + 1, e + 2, kInk);

    uint16_t st = (uint16_t)out_v.size();
    out_v.push_back(face_pt(s * 2.2f, -0.4f, 1.75f, d));
    out_v.push_back(face_pt(s * 4.8f,  0.4f, 0.90f, d));
    out_v.push_back(face_pt(s * 4.1f, -0.9f, 1.05f, d));
    PushTri(out_t, st, st + 1, st + 2, kRed);

    // Tall pointed fox ear with crimson inner accent
    uint16_t er = (uint16_t)out_v.size();
    out_v.push_back(face_pt(s * 1.8f, 4.7f, 0.7f, d));
    out_v.push_back(face_pt(s * 4.9f, 4.5f, 0.2f, d));
    out_v.push_back(face_pt(s * 4.6f, 10.6f, 0.1f, d));
    PushTri(out_t, er, er + 1, er + 2, kWhite);

    uint16_t ei = (uint16_t)out_v.size();
    out_v.push_back(face_pt(s * 2.4f, 5.1f, 0.85f, d));
    out_v.push_back(face_pt(s * 4.3f, 5.0f, 0.45f, d));
    out_v.push_back(face_pt(s * 4.2f, 9.2f, 0.35f, d));
    PushTri(out_t, ei, ei + 1, ei + 2, 0); // user accent color inside ears!
  }
  // Crimson forehead diamond mark
  PushOcta(out_v, out_t, 0.0f, cy - 1.55f * sc + 3.4f * 0.32f, cz + 3.4f * sc, 0.95f * sc, 0.35f * sc, 1.15f * sc, kRed);
}

// 8. Cyber Visor (NEW) — Futuristic glowing wrap-around visor lens at eye level + dark metallic temples
inline void GenerateCyberVisor(float size, float height_off,
                               std::vector<Vertex3D> &out_v,
                               std::vector<Triangle3D> &out_t) {
  out_v.clear(); out_t.clear();
  const float sc = size * 0.032f + 0.56f;
  const float z_mid = -4.2f + height_off * 0.18f;
  const float r = 6.2f * sc;
  const float hh = 1.65f * sc;
  const uint32_t kFrame = 0xFF1E222E;
  const int seg = 16;

  // Glowing front visor wrap (-1.15..1.15 rad around -Y)
  uint16_t vb = (uint16_t)out_v.size();
  for (int i = 0; i <= seg; i++) {
    float a = -1.5707963f + (-1.05f + 2.10f * (float)i / seg);
    float ca = std::cos(a), sa = std::sin(a);
    float dip = 0.45f * std::cos((-1.05f + 2.10f * (float)i / seg) * 1.4f) * sc;
    out_v.push_back({ ca * r, sa * r - 1.0f, z_mid + hh - dip * 0.2f, ca, sa, 0, (float)i / seg, 1 });
    out_v.push_back({ ca * r, sa * r - 1.0f, z_mid - hh - dip * 0.5f, ca, sa, 0, (float)i / seg, 0 });
  }
  for (int i = 0; i < seg; i++) {
    uint16_t i0 = vb + i * 2;
    PushTri(out_t, i0, i0 + 2, i0 + 3, 0); // user visor glow color
    PushTri(out_t, i0, i0 + 3, i0 + 1, 0);
  }
  // Upper & lower slim dark metallic rim strips
  for (int edge = 0; edge < 2; edge++) {
    float zs = (edge == 0) ? (hh + 0.35f * sc) : -(hh + 0.35f * sc);
    float ze = (edge == 0) ? hh : -hh;
    uint16_t rb = (uint16_t)out_v.size();
    for (int i = 0; i <= seg; i++) {
      float a = -1.5707963f + (-1.12f + 2.24f * (float)i / seg);
      float ca = std::cos(a), sa = std::sin(a);
      out_v.push_back({ ca * (r + 0.25f), sa * (r + 0.25f) - 1.0f, z_mid + zs, ca, sa, 0, 0, 0 });
      out_v.push_back({ ca * (r + 0.25f), sa * (r + 0.25f) - 1.0f, z_mid + ze, ca, sa, 0, 0, 1 });
    }
    for (int i = 0; i < seg; i++) {
      uint16_t i0 = rb + i * 2;
      PushTri(out_t, i0, i0 + 2, i0 + 3, kFrame);
      PushTri(out_t, i0, i0 + 3, i0 + 1, kFrame);
    }
  }
  // Side temple arms wrapping back behind ears
  for (int side = -1; side <= 1; side += 2) {
    float s = (float)side;
    uint16_t tb = (uint16_t)out_v.size();
    out_v.push_back({ s * 5.6f * sc, -4.0f * sc, z_mid + 0.6f * sc, s, 0, 0, 0, 0 });
    out_v.push_back({ s * 5.6f * sc, -4.0f * sc, z_mid - 0.6f * sc, s, 0, 0, 0, 1 });
    out_v.push_back({ s * 5.2f * sc,  2.8f * sc, z_mid - 0.3f * sc, s, 0, 0, 1, 1 });
    out_v.push_back({ s * 5.2f * sc,  2.8f * sc, z_mid + 0.7f * sc, s, 0, 0, 1, 0 });
    PushTri(out_t, tb, tb + 1, tb + 2, kFrame);
    PushTri(out_t, tb, tb + 2, tb + 3, kFrame);
  }
}

} // namespace AccessoriesMesh
