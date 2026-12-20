#!/usr/bin/env python3
"""
Extract real CS:S player model (t_phoenix), skeletal animations (cs_player_shared),
world weapon model (w_rif_ak47), and VTF vertex colors from the local VPK archives
into obsidian/models/player_anim_data.h.
"""

import math
import os
import struct
import sys

# Game cstrike folder: first CLI arg, then CSS_DIR env, else the original local path
GAME_DIR = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("CSS_DIR", "/Users/minhg/Downloads/Counter-Strike Source/cstrike")
VPK_DIR = os.path.join(GAME_DIR, "cstrike_pak_dir.vpk")
VPK_BASE = os.path.join(GAME_DIR, "cstrike_pak_{:03d}.vpk")
OUT_PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "obsidian", "models", "player_anim_data.h")

STUDIO_ANIM_RAWPOS  = 0x01
STUDIO_ANIM_RAWROT  = 0x02
STUDIO_ANIM_ANIMPOS = 0x04
STUDIO_ANIM_ANIMROT = 0x08
STUDIO_ANIM_DELTA   = 0x10
STUDIO_ANIM_RAWROT2 = 0x20


def read_vpk_index():
    entries = {}
    with open(VPK_DIR, "rb") as f:
        sig, ver, tree_sz = struct.unpack("<III", f.read(12))
        if sig != 0x55AA1234:
            raise RuntimeError(f"Bad VPK signature: 0x{sig:x}")
        if ver == 2:
            f.read(16)

        def rstr():
            b = bytearray()
            while True:
                c = f.read(1)
                if not c or c == b"\x00":
                    break
                b += c
            return b.decode("latin1")

        while True:
            ext = rstr()
            if not ext:
                break
            while True:
                path = rstr()
                if not path:
                    break
                while True:
                    name = rstr()
                    if not name:
                        break
                    crc, preload, arch, off, ln, term = struct.unpack("<IHHIIH", f.read(18))
                    pre = f.read(preload) if preload else b""
                    full = f"{path}/{name}.{ext}".lower()
                    entries[full] = (arch, off, ln, pre)
    return entries


def load_vpk_file(entries, path):
    key = path.lower().replace("\\", "/").lstrip("/")
    if key not in entries:
        raise FileNotFoundError(f"VPK entry not found: {key}")
    arch, off, ln, pre = entries[key]
    if ln == 0:
        return pre
    if arch == 0x7FFF:
        raise RuntimeError(f"Inline VPK archive not supported for {key}")
    with open(VPK_BASE.format(arch), "rb") as af:
        af.seek(off)
        return pre + af.read(ln)


def cstr(buf, off):
    end = buf.index(b"\x00", off)
    return buf[off:end].decode("latin1")


# -------------------- Quaternion & Matrix Math --------------------

def quat_normalize(q):
    x, y, z, w = q
    n = math.sqrt(x*x + y*y + z*z + w*w)
    if n < 1e-8:
        return (0.0, 0.0, 0.0, 1.0)
    return (x/n, y/n, z/n, w/n)


def quat_mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (
        aw*bx + ax*bw + ay*bz - az*by,
        aw*by - ax*bz + ay*bw + az*bx,
        aw*bz + ax*by - ay*bx + az*bw,
        aw*bw - ax*bx - ay*by - az*bz,
    )


def angle_to_quat(rx, ry, rz):
    """Source AngleQuaternion: Euler (roll=rx, pitch=ry, yaw=rz) in radians -> (x, y, z, w)."""
    cx, sx = math.cos(rx * 0.5), math.sin(rx * 0.5)
    cy, sy = math.cos(ry * 0.5), math.sin(ry * 0.5)
    cz, sz = math.cos(rz * 0.5), math.sin(rz * 0.5)
    qx = sx * cy * cz - cx * sy * sz
    qy = cx * sy * cz + sx * cy * sz
    qz = cx * cy * sz - sx * sy * cz
    qw = cx * cy * cz + sx * sy * sz
    return quat_normalize((qx, qy, qz, qw))


def quat_pos_to_mat3x4(q, p):
    x, y, z, w = quat_normalize(q)
    xx, yy, zz = x*x, y*y, z*z
    xy, xz, yz = x*y, x*z, y*z
    wx, wy, wz = w*x, w*y, w*z
    return (
        (1.0 - 2.0*(yy + zz), 2.0*(xy - wz),       2.0*(xz + wy),       p[0]),
        (2.0*(xy + wz),       1.0 - 2.0*(xx + zz), 2.0*(yz - wx),       p[1]),
        (2.0*(xz - wy),       2.0*(yz + wx),       1.0 - 2.0*(xx + yy), p[2]),
    )


def mat3x4_mul(a, b):
    res = []
    for r in range(3):
        ar0, ar1, ar2, ar3 = a[r]
        res.append((
            ar0*b[0][0] + ar1*b[1][0] + ar2*b[2][0],
            ar0*b[0][1] + ar1*b[1][1] + ar2*b[2][1],
            ar0*b[0][2] + ar1*b[1][2] + ar2*b[2][2],
            ar0*b[0][3] + ar1*b[1][3] + ar2*b[2][3] + ar3,
        ))
    return tuple(res)


def mat3x4_inv(m):
    """Invert orthonormal rigid 3x4 matrix."""
    r00, r01, r02, tx = m[0]
    r10, r11, r12, ty = m[1]
    r20, r21, r22, tz = m[2]
    itx = -(r00*tx + r10*ty + r20*tz)
    ity = -(r01*tx + r11*ty + r21*tz)
    itz = -(r02*tx + r12*ty + r22*tz)
    return (
        (r00, r10, r20, itx),
        (r01, r11, r21, ity),
        (r02, r12, r22, itz),
    )


def mat3x4_transform_pt(m, p):
    x, y, z = p
    return (
        m[0][0]*x + m[0][1]*y + m[0][2]*z + m[0][3],
        m[1][0]*x + m[1][1]*y + m[1][2]*z + m[1][3],
        m[2][0]*x + m[2][1]*y + m[2][2]*z + m[2][3],
    )


def mat3x4_transform_dir(m, d):
    x, y, z = d
    ox = m[0][0]*x + m[0][1]*y + m[0][2]*z
    oy = m[1][0]*x + m[1][1]*y + m[1][2]*z
    oz = m[2][0]*x + m[2][1]*y + m[2][2]*z
    ln = math.sqrt(ox*ox + oy*oy + oz*oz)
    if ln > 1e-8:
        return (ox/ln, oy/ln, oz/ln)
    return (0.0, 0.0, 1.0)


def quat_from_mat3x4(m):
    t = m[0][0] + m[1][1] + m[2][2]
    if t > 0.0:
        s = math.sqrt(t + 1.0) * 2.0
        return quat_normalize(((m[2][1]-m[1][2])/s, (m[0][2]-m[2][0])/s, (m[1][0]-m[0][1])/s, 0.25*s))
    elif m[0][0] > m[1][1] and m[0][0] > m[2][2]:
        s = math.sqrt(1.0 + m[0][0] - m[1][1] - m[2][2]) * 2.0
        return quat_normalize((0.25*s, (m[0][1]+m[1][0])/s, (m[0][2]+m[2][0])/s, (m[2][1]-m[1][2])/s))
    elif m[1][1] > m[2][2]:
        s = math.sqrt(1.0 + m[1][1] - m[0][0] - m[2][2]) * 2.0
        return quat_normalize(((m[0][1]+m[1][0])/s, 0.25*s, (m[1][2]+m[2][1])/s, (m[0][2]-m[2][0])/s))
    else:
        s = math.sqrt(1.0 + m[2][2] - m[0][0] - m[1][1]) * 2.0
        return quat_normalize(((m[0][2]+m[2][0])/s, (m[1][2]+m[2][1])/s, 0.25*s, (m[1][0]-m[0][1])/s))


# -------------------- Source Packed Types --------------------

def decode_quat48(buf, off):
    x, y, zw = struct.unpack_from("<HHH", buf, off)
    fx = (x - 32768) / 32768.0
    fy = (y - 32768) / 32768.0
    fz = ((zw & 0x7FFF) - 16384) / 16384.0
    tmp = 1.0 - (fx*fx + fy*fy + fz*fz)
    fw = math.sqrt(tmp) if tmp > 0.0 else 0.0
    if zw & 0x8000:
        fw = -fw
    return quat_normalize((fx, fy, fz, fw))


def decode_quat64(buf, off):
    val, = struct.unpack_from("<Q", buf, off)
    x = val & ((1 << 21) - 1)
    y = (val >> 21) & ((1 << 21) - 1)
    z = (val >> 42) & ((1 << 21) - 1)
    wneg = (val >> 63) & 1
    fx = (x - 1048576) / 1048576.5
    fy = (y - 1048576) / 1048576.5
    fz = (z - 1048576) / 1048576.5
    tmp = 1.0 - (fx*fx + fy*fy + fz*fz)
    fw = math.sqrt(tmp) if tmp > 0.0 else 0.0
    if wneg:
        fw = -fw
    return quat_normalize((fx, fy, fz, fw))


def decode_float16(h):
    s = (h >> 15) & 1
    e = (h >> 10) & 0x1F
    m = h & 0x3FF
    if e == 0:
        v = (m / 1024.0) * (2.0 ** -14)
    elif e == 31:
        v = 0.0
    else:
        v = (1.0 + m / 1024.0) * (2.0 ** (e - 15))
    return -v if s else v


def decode_vec48(buf, off):
    hx, hy, hz = struct.unpack_from("<HHH", buf, off)
    return (decode_float16(hx), decode_float16(hy), decode_float16(hz))


# -------------------- VTF Decoder (DXT1 / DXT5 / BGR888 / BGRA8888) --------------------

def rgb565_to_rgb888(c):
    r = ((c >> 11) & 0x1F) * 255 // 31
    g = ((c >> 5) & 0x3F) * 255 // 63
    b = (c & 0x1F) * 255 // 31
    return (r, g, b)


def decode_dxt_block_rgb(data, off, is_dxt5):
    if is_dxt5:
        off += 8  # skip alpha block
    c0, c1, bits = struct.unpack_from("<HHI", data, off)
    p0 = rgb565_to_rgb888(c0)
    p1 = rgb565_to_rgb888(c1)
    if c0 > c1 or is_dxt5:
        p2 = ((2*p0[0] + p1[0]) // 3, (2*p0[1] + p1[1]) // 3, (2*p0[2] + p1[2]) // 3)
        p3 = ((p0[0] + 2*p1[0]) // 3, (p0[1] + 2*p1[1]) // 3, (p0[2] + 2*p1[2]) // 3)
    else:
        p2 = ((p0[0] + p1[0]) // 2, (p0[1] + p1[1]) // 2, (p0[2] + p1[2]) // 2)
        p3 = (0, 0, 0)
    pal = (p0, p1, p2, p3)
    out = []
    for i in range(16):
        idx = (bits >> (2 * i)) & 3
        out.append(pal[idx])
    return out


def vtf_image_size(fmt, w, h):
    if fmt == 13 or fmt == 20:  # DXT1, DXT1_ONEBITALPHA
        return max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * 8
    if fmt == 14 or fmt == 15:  # DXT3, DXT5
        return max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * 16
    if fmt in (0, 1, 12):  # RGBA8888, ABGR8888, BGRA8888
        return w * h * 4
    if fmt in (2, 3):  # RGB888, BGR888
        return w * h * 3
    return 0


def decode_vtf(vtf):
    sig = vtf[:4]
    if sig != b"VTF\x00":
        return None
    ver_maj, ver_min, hdr_sz, w, h, flags, frames, first_frame = struct.unpack_from("<IIIHHIIH", vtf, 4)
    # Offset in VTF v7.1+:
    # 0..3 sig, 4..7 maj, 8..11 min, 12..15 hdr_sz, 16..17 w, 18..19 h, 20..23 flags,
    # 24..25 frames, 26..27 first_frame, 28..31 pad, 32..43 reflectivity, 44..47 pad,
    # 48..51 bumpmapScale, 52..55 highResImageFormat, 56 mipmapCount, 57..60 lowResFormat, 61 lowResW, 62 lowResH
    w, h = struct.unpack_from("<HH", vtf, 16)
    frames, = struct.unpack_from("<H", vtf, 24)
    hi_fmt, mip_count = struct.unpack_from("<IB", vtf, 52)
    low_fmt, low_w, low_h = struct.unpack_from("<IBB", vtf, 57)

    # Calculate offset of highest mip (VTF stores smallest mip first, largest mip last)
    hi_size = vtf_image_size(hi_fmt, w, h)
    if hi_size == 0 or len(vtf) < hi_size:
        return None
    # Pick highest mip from the end (frame 0 if frames > 1 -> step back if needed)
    data_off = len(vtf) - hi_size
    if frames > 1:
        data_off = len(vtf) - hi_size * frames

    # Wait: if w,h > 512, decoding in pure Python is fast enough for 512x512 or 1024x1024?
    # Let's check block count; 1024x1024 DXT5 is 65536 blocks (~0.2s in Python). Even faster: sample on demand!
    return {
        "w": w,
        "h": h,
        "fmt": hi_fmt,
        "data": vtf,
        "off": data_off,
    }


def sample_vtf(tex, u, v):
    if tex is None:
        return (180, 180, 180)
    w, h, fmt, data, base = tex["w"], tex["h"], tex["fmt"], tex["data"], tex["off"]
    u = u - math.floor(u)
    v = v - math.floor(v)
    px = min(w - 1, max(0, int(u * w)))
    py = min(h - 1, max(0, int(v * h)))
    if fmt in (13, 20):  # DXT1
        bw = max(1, (w + 3) // 4)
        bx, by = px // 4, py // 4
        lx, ly = px % 4, py % 4
        blk_off = base + (by * bw + bx) * 8
        return decode_dxt_block_rgb(data, blk_off, False)[ly * 4 + lx]
    elif fmt in (14, 15):  # DXT3/DXT5
        bw = max(1, (w + 3) // 4)
        bx, by = px // 4, py // 4
        lx, ly = px % 4, py % 4
        blk_off = base + (by * bw + bx) * 16
        return decode_dxt_block_rgb(data, blk_off, True)[ly * 4 + lx]
    elif fmt == 12:  # BGRA8888
        o = base + (py * w + px) * 4
        return (data[o+2], data[o+1], data[o])
    elif fmt == 0:  # RGBA8888
        o = base + (py * w + px) * 4
        return (data[o], data[o+1], data[o+2])
    elif fmt == 1:  # ABGR8888
        o = base + (py * w + px) * 4
        return (data[o+3], data[o+2], data[o+1])
    elif fmt == 2:  # RGB888
        o = base + (py * w + px) * 3
        return (data[o], data[o+1], data[o+2])
    elif fmt == 3:  # BGR888
        o = base + (py * w + px) * 3
        return (data[o+2], data[o+1], data[o])
    return (180, 180, 180)


# -------------------- MDL / VVD / VTX Parser --------------------

def parse_mdl_bones(mdl):
    numbones, boneindex = struct.unpack_from("<ii", mdl, 156)
    bones = []
    for i in range(numbones):
        boff = boneindex + i * 216
        sznameidx, parent = struct.unpack_from("<ii", mdl, boff)
        name = cstr(mdl, boff + sznameidx)
        pos = struct.unpack_from("<3f", mdl, boff + 32)
        quat = struct.unpack_from("<4f", mdl, boff + 44)
        rot = struct.unpack_from("<3f", mdl, boff + 60)
        posscale = struct.unpack_from("<3f", mdl, boff + 72)
        rotscale = struct.unpack_from("<3f", mdl, boff + 84)
        p2b_flat = struct.unpack_from("<12f", mdl, boff + 96)
        pose_to_bone = (p2b_flat[0:4], p2b_flat[4:8], p2b_flat[8:12])
        bones.append({
            "name": name,
            "parent": parent,
            "pos": pos,
            "quat": quat_normalize(quat),
            "rot": rot,
            "posscale": posscale,
            "rotscale": rotscale,
            "poseToBone": pose_to_bone,
        })
    return bones


def parse_mdl_textures(mdl, entries):
    numtex, texidx = struct.unpack_from("<ii", mdl, 204)
    numcd, cdidx = struct.unpack_from("<ii", mdl, 212)
    cdpaths = []
    for i in range(numcd):
        off, = struct.unpack_from("<i", mdl, cdidx + i * 4)
        cdpaths.append(cstr(mdl, off).replace("\\", "/").strip("/"))
    textures = []
    for i in range(numtex):
        toff = texidx + i * 64
        sznameidx, = struct.unpack_from("<i", mdl, toff)
        tname = cstr(mdl, toff + sznameidx).replace("\\", "/")
        found = None
        for cd in cdpaths:
            cand = f"materials/{cd}/{tname}.vtf".lower().replace("//", "/")
            if cand in entries:
                found = cand
                break
        if not found:
            # Try scanning VPK for matching basename
            base = os.path.basename(tname).lower() + ".vtf"
            for k in entries:
                if k.startswith("materials/models/") and k.endswith("/" + base):
                    found = k
                    break
        tex_decoded = None
        if found:
            try:
                vtf_bytes = load_vpk_file(entries, found)
                tex_decoded = decode_vtf(vtf_bytes)
                if tex_decoded:
                    print(f"  VTF loaded: {found} ({tex_decoded['w']}x{tex_decoded['h']}, fmt={tex_decoded['fmt']})")
            except Exception as e:
                print(f"  VTF decode failed for {found}: {e}")
        textures.append((tname, tex_decoded))
    return textures


def parse_vvd(vvd):
    id_, ver, checksum = struct.unpack_from("<iii", vvd, 0)
    num_lods = struct.unpack_from("<i", vvd, 12)[0]
    lod_verts = struct.unpack_from("<8i", vvd, 16)
    num_fixups, fixup_start, vert_start, tang_start = struct.unpack_from("<iiii", vvd, 48)
    raw_count = lod_verts[0]

    def read_vert(idx):
        o = vert_start + idx * 48
        w0, w1, w2 = struct.unpack_from("<3f", vvd, o)
        b0, b1, b2, nb = struct.unpack_from("<4B", vvd, o + 12)
        px, py, pz = struct.unpack_from("<3f", vvd, o + 16)
        nx, ny, nz = struct.unpack_from("<3f", vvd, o + 28)
        u, v = struct.unpack_from("<2f", vvd, o + 40)
        return {
            "pos": (px, py, pz),
            "norm": (nx, ny, nz),
            "uv": (u, v),
            "weights": (w0, w1, w2),
            "bones": (b0, b1, b2),
            "numbones": nb,
        }

    if num_fixups == 0:
        return [read_vert(i) for i in range(raw_count)]
    verts = []
    for fidx in range(num_fixups):
        lod, src_v, n_v = struct.unpack_from("<iii", vvd, fixup_start + fidx * 12)
        if lod >= 0:  # LOD 0 uses all fixups >= 0
            for k in range(n_v):
                verts.append(read_vert(src_v + k))
    return verts


def parse_mdl_bodyparts(mdl):
    numbp, bpidx = struct.unpack_from("<ii", mdl, 232)
    bps = []
    for bi in range(numbp):
        boff = bpidx + bi * 16
        sznameidx, nummodels, base, modelindex = struct.unpack_from("<iiii", mdl, boff)
        models = []
        for mi in range(nummodels):
            moff = boff + modelindex + mi * 148
            mname = mdl[moff:moff+64].split(b"\x00")[0].decode("latin1")
            mtype, bradius, nummeshes, meshindex, numverts, vertindex = struct.unpack_from("<ifiiii", mdl, moff + 64)
            meshes = []
            for msi in range(nummeshes):
                msoff = moff + meshindex + msi * 116
                mat, modeloff, mnumverts, mvert_off = struct.unpack_from("<iiii", mdl, msoff)
                meshes.append({
                    "material": mat,
                    "numverts": mnumverts,
                    "vertexoffset": mvert_off,
                })
            models.append({
                "name": mname,
                "vertexoffset": vertindex // 48,
                "meshes": meshes,
            })
        bps.append({"models": models})
    return bps


def parse_vtx_triangles(vtx, mdl_bps, vvd_verts, textures):
    # FileHeader_t (36 bytes):
    # version(i), vertCacheSize(i), maxBonesPerStrip(H), maxBonesPerTri(H),
    # maxBonesPerVert(i), checkSum(i), numLODs(i), materialReplacementListOffset(i),
    # numBodyParts(i), bodyPartOffset(i)
    num_bp, bp_off = struct.unpack_from("<ii", vtx, 28)
    indices = []
    vert_colors = [(175, 175, 175)] * len(vvd_verts)
    vert_colored = [False] * len(vvd_verts)

    for bi in range(num_bp):
        boff = bp_off + bi * 8
        num_models, model_off = struct.unpack_from("<ii", vtx, boff)
        m_bp = mdl_bps[bi]
        for mi in range(min(num_models, len(m_bp["models"]))):
            # Only use the first active model per bodypart if multiple exist (CSS t_phoenix has 1)
            moff = boff + model_off + mi * 8
            num_lods, lod_off = struct.unpack_from("<ii", vtx, moff)
            if num_lods == 0:
                continue
            mdl_model = m_bp["models"][mi]
            # LOD 0
            loff = moff + lod_off + 0 * 12
            num_meshes, mesh_off, switch_pt = struct.unpack_from("<iif", vtx, loff)
            for msi in range(min(num_meshes, len(mdl_model["meshes"]))):
                msoff = loff + mesh_off + msi * 9
                num_sgs, sg_off, flags = struct.unpack_from("<iiB", vtx, msoff)
                mdl_mesh = mdl_model["meshes"][msi]
                base_v = mdl_model["vertexoffset"] + mdl_mesh["vertexoffset"]
                mat_idx = mdl_mesh["material"]
                tex = textures[mat_idx][1] if 0 <= mat_idx < len(textures) else None

                for sgi in range(num_sgs):
                    # StripGroupHeader_t (25 bytes in MDL v44/v7):
                    # numVerts(i), vertOffset(i), numIndices(i), indexOffset(i), numStrips(i), stripOffset(i), flags(B)
                    sgoff = msoff + sg_off + sgi * 25
                    sg_nverts, sg_voff, sg_ninds, sg_ioff, sg_nstrips, sg_soff, sg_flags = struct.unpack_from("<iiiiiiB", vtx, sgoff)

                    # Read Vertex_t array (9 bytes each: boneWeightIndex[3], numBones, origMeshVertID(H), boneID[3])
                    sg_map = []
                    for vi in range(sg_nverts):
                        voff = sgoff + sg_voff + vi * 9
                        orig_vid, = struct.unpack_from("<H", vtx, voff + 4)
                        global_vid = base_v + orig_vid
                        sg_map.append(global_vid)
                        if tex is not None and 0 <= global_vid < len(vvd_verts) and not vert_colored[global_vid]:
                            u, v = vvd_verts[global_vid]["uv"]
                            vert_colors[global_vid] = sample_vtf(tex, u, v)
                            vert_colored[global_vid] = True

                    # Read index array (uint16)
                    sg_inds = struct.unpack_from(f"<{sg_ninds}H", vtx, sgoff + sg_ioff)

                    # Read Strips (27 bytes each in VTX v7):
                    # numIndices(i), indexOffset(i), numVerts(i), vertOffset(i), numBones(h), flags(B), numBoneStateChanges(i), boneStateChangeOffset(i)
                    for sti in range(sg_nstrips):
                        stoff = sgoff + sg_soff + sti * 27
                        st_ninds, st_ioff, st_nverts, st_voff, st_nbones, st_flags = struct.unpack_from("<iiiihB", vtx, stoff)
                        if st_flags & 0x01:  # STRIP_IS_TRILIST
                            for k in range(0, st_ninds - 2, 3):
                                i0 = sg_map[sg_inds[st_ioff + k]]
                                i1 = sg_map[sg_inds[st_ioff + k + 1]]
                                i2 = sg_map[sg_inds[st_ioff + k + 2]]
                                indices.extend((i0, i1, i2))
                        elif st_flags & 0x02:  # STRIP_IS_TRISTRIP
                            for k in range(st_ninds - 2):
                                a = sg_map[sg_inds[st_ioff + k]]
                                b = sg_map[sg_inds[st_ioff + k + 1]]
                                c = sg_map[sg_inds[st_ioff + k + 2]]
                                if k & 1:
                                    indices.extend((a, c, b))
                                else:
                                    indices.extend((a, b, c))
    return indices, vert_colors


def compact_mesh(vvd_verts, indices, vert_colors):
    remap = {}
    new_verts = []
    new_inds = []
    for i in range(0, len(indices), 3):
        i0, i1, i2 = indices[i], indices[i+1], indices[i+2]
        if i0 == i1 or i1 == i2 or i0 == i2:
            continue
        tri = []
        for old in (i0, i1, i2):
            if old not in remap:
                remap[old] = len(new_verts)
                v = dict(vvd_verts[old])
                v["color"] = vert_colors[old]
                new_verts.append(v)
            tri.append(remap[old])
        new_inds.extend(tri)
    return new_verts, new_inds


# -------------------- Animation Decoding (MDL v44) --------------------

def read_anim_value(mdl, val_off, frame, scale):
    """Decode RLE mstudioanimvalue_t sequence at val_off for given frame index."""
    cur = val_off
    k = frame
    while True:
        valid, total = struct.unpack_from("<BB", mdl, cur)
        if total == 0:
            return 0.0
        if k < total:
            if k < valid:
                v, = struct.unpack_from("<h", mdl, cur + 2 + k * 2)
            else:
                v, = struct.unpack_from("<h", mdl, cur + 2 + (valid - 1) * 2)
            return v * scale
        k -= total
        cur += (valid + 1) * 2


def decode_anim_frame(mdl, anim_idx, frame, bones):
    """Return dict: bone_index -> (pos, quat, is_delta, has_pos, has_rot) for a single frame."""
    numlocalanim, localanimindex = struct.unpack_from("<ii", mdl, 180)
    aoff = localanimindex + anim_idx * 100
    anim_flags, numframes = struct.unpack_from("<ii", mdl, aoff + 12)
    animblock, animindex = struct.unpack_from("<ii", mdl, aoff + 52)
    if animblock != 0 or animindex == 0:
        raise RuntimeError(f"Anim {anim_idx} uses external animblock={animblock}")
    frame = max(0, min(numframes - 1, frame))
    is_delta = bool(anim_flags & STUDIO_ANIM_DELTA)
    result = {}
    cur = aoff + animindex
    while True:
        bidx, fl, nextoff = struct.unpack_from("<BBh", mdl, cur)
        if bidx == 255:
            break
        if bidx < len(bones):
            b = bones[bidx]
            p = cur + 4
            pos = b["pos"]
            quat = b["quat"]
            has_pos = False
            has_rot = False

            if fl & STUDIO_ANIM_RAWROT2:
                quat = decode_quat64(mdl, p)
                p += 8
                has_rot = True
            elif fl & STUDIO_ANIM_RAWROT:
                quat = decode_quat48(mdl, p)
                p += 6
                has_rot = True

            if fl & STUDIO_ANIM_RAWPOS:
                pos = decode_vec48(mdl, p)
                p += 6
                has_pos = True

            if fl & STUDIO_ANIM_ANIMROT:
                offs = struct.unpack_from("<3h", mdl, p)
                rx = read_anim_value(mdl, p + offs[0], frame, b["rotscale"][0]) if offs[0] else 0.0
                ry = read_anim_value(mdl, p + offs[1], frame, b["rotscale"][1]) if offs[1] else 0.0
                rz = read_anim_value(mdl, p + offs[2], frame, b["rotscale"][2]) if offs[2] else 0.0
                if not is_delta:
                    rx += b["rot"][0]
                    ry += b["rot"][1]
                    rz += b["rot"][2]
                quat = angle_to_quat(rx, ry, rz)
                p += 6
                has_rot = True

            if fl & STUDIO_ANIM_ANIMPOS:
                offs = struct.unpack_from("<3h", mdl, p)
                px = read_anim_value(mdl, p + offs[0], frame, b["posscale"][0]) if offs[0] else 0.0
                py = read_anim_value(mdl, p + offs[1], frame, b["posscale"][1]) if offs[1] else 0.0
                pz = read_anim_value(mdl, p + offs[2], frame, b["posscale"][2]) if offs[2] else 0.0
                if not is_delta:
                    px += b["pos"][0]
                    py += b["pos"][1]
                    pz += b["pos"][2]
                pos = (px, py, pz)
                p += 6
                has_pos = True

            if has_pos or has_rot:
                result[bidx] = (pos, quat, has_pos, has_rot, is_delta)
        if nextoff == 0:
            break
        cur += nextoff
    return result, numframes


def compose_pose_frame(shared_mdl, shared_bones, target_bones, shared_to_target, base_anim, base_frame, overlay_anim=None, overlay_frame=0):
    # Start from target bind pose
    pose = [(b["pos"], b["quat"]) for b in target_bones]

    # Apply base anim
    base_data, _ = decode_anim_frame(shared_mdl, base_anim, base_frame, shared_bones)
    for sb, (pos, quat, has_pos, has_rot, is_delta) in base_data.items():
        if sb not in shared_to_target or is_delta:
            continue
        tb = shared_to_target[sb]
        cur_p, cur_q = pose[tb]
        pose[tb] = (pos if has_pos else cur_p, quat if has_rot else cur_q)

    # Apply upper-body overlay (keep bone[0] Pelvis from base)
    if overlay_anim is not None:
        ov_data, _ = decode_anim_frame(shared_mdl, overlay_anim, overlay_frame, shared_bones)
        for sb, (pos, quat, has_pos, has_rot, is_delta) in ov_data.items():
            if sb not in shared_to_target or sb == 0 or is_delta:
                continue
            tb = shared_to_target[sb]
            cur_p, cur_q = pose[tb]
            pose[tb] = (pos if has_pos else cur_p, quat if has_rot else cur_q)

    return pose


def eval_fk_and_skin(bones, local_pose):
    world = [None] * len(bones)
    skin = [None] * len(bones)
    for i, b in enumerate(bones):
        lm = quat_pos_to_mat3x4(local_pose[i][1], local_pose[i][0])
        par = b["parent"]
        wm = mat3x4_mul(world[par], lm) if par >= 0 else lm
        world[i] = wm
        skin[i] = mat3x4_mul(wm, b["poseToBone"])
    return world, skin


def skin_verts_bounds(verts, skin_mats):
    mnx = mny = mnz = 1e9
    mxx = mxy = mxz = -1e9
    for v in verts:
        w0, w1, w2 = v["weights"]
        b0, b1, b2 = v["bones"]
        ox = oy = oz = 0.0
        for w, bi in ((w0, b0), (w1, b1), (w2, b2)):
            if w > 0.0:
                tx, ty, tz = mat3x4_transform_pt(skin_mats[bi], v["pos"])
                ox += tx * w
                oy += ty * w
                oz += tz * w
        if ox < mnx: mnx = ox
        if ox > mxx: mxx = ox
        if oy < mny: mny = oy
        if oy > mxz: pass
        if oy > mxy: mxy = oy
        if oz < mnz: mnz = oz
        if oz > mxz: mxz = oz
    return (mnx, mny, mnz), (mxx, mxy, mxz)


def rotate_z_pose_and_mesh(angle_rad, target_bones, player_verts, all_poses):
    """Apply a constant rotation around Z to the root bone (parent == -1) in all poses,
    AND transform poseToBone/vertices consistently? Even simpler: rotate ONLY the root bone's
    local (pos, quat) in every pose! Since poseToBone cancels out in world*poseToBone,
    rotating root world transform rotates the ENTIRE skinned mesh, weapon, AND skeleton cleanly!"""
    rz_q = angle_to_quat(0.0, 0.0, angle_rad)
    rz_m = quat_pos_to_mat3x4(rz_q, (0.0, 0.0, 0.0))
    for pose_frames in all_poses:
        for fr in pose_frames:
            for bi, b in enumerate(target_bones):
                if b["parent"] < 0:
                    p, q = fr[bi]
                    np = mat3x4_transform_pt(rz_m, p)
                    nq = quat_normalize(quat_mul(rz_q, q))
                    fr[bi] = (np, nq)


def main():
    print("Reading VPK index...")
    entries = read_vpk_index()

    print("Loading t_phoenix...")
    p_mdl = load_vpk_file(entries, "models/player/t_phoenix.mdl")
    p_vvd = load_vpk_file(entries, "models/player/t_phoenix.vvd")
    p_vtx = load_vpk_file(entries, "models/player/t_phoenix.dx90.vtx")

    print("Loading cs_player_shared.mdl...")
    shared_mdl = load_vpk_file(entries, "models/player/cs_player_shared.mdl")

    print("Loading w_rif_ak47...")
    w_mdl = load_vpk_file(entries, "models/weapons/w_rif_ak47.mdl")
    w_vvd = load_vpk_file(entries, "models/weapons/w_rif_ak47.vvd")
    w_vtx = load_vpk_file(entries, "models/weapons/w_rif_ak47.dx90.vtx")

    # Parse skeletons
    p_bones = parse_mdl_bones(p_mdl)
    s_bones = parse_mdl_bones(shared_mdl)
    w_bones = parse_mdl_bones(w_mdl)

    p_name_to_idx = {b["name"]: i for i, b in enumerate(p_bones)}
    shared_to_target = {}
    for si, sb in enumerate(s_bones):
        if sb["name"] in p_name_to_idx:
            shared_to_target[si] = p_name_to_idx[sb["name"]]
    print(f"Mapped {len(shared_to_target)}/{len(s_bones)} shared bones to t_phoenix ({len(p_bones)} bones)")

    # Key bone indices
    def find_bone(name):
        if name not in p_name_to_idx:
            raise KeyError(f"Bone not found: {name}")
        return p_name_to_idx[name]

    key_bones = {
        "kBonePelvis":    find_bone("ValveBiped.Bip01_Pelvis"),
        "kBoneSpine":     find_bone("ValveBiped.Bip01_Spine"),
        "kBoneSpine2":    find_bone("ValveBiped.Bip01_Spine2"),
        "kBoneSpine4":    find_bone("ValveBiped.Bip01_Spine4"),
        "kBoneNeck":      find_bone("ValveBiped.Bip01_Neck1"),
        "kBoneHead":      find_bone("ValveBiped.Bip01_Head1"),
        "kBoneLUpperArm": find_bone("ValveBiped.Bip01_L_UpperArm"),
        "kBoneLForearm":  find_bone("ValveBiped.Bip01_L_Forearm"),
        "kBoneLHand":     find_bone("ValveBiped.Bip01_L_Hand"),
        "kBoneRUpperArm": find_bone("ValveBiped.Bip01_R_UpperArm"),
        "kBoneRForearm":  find_bone("ValveBiped.Bip01_R_Forearm"),
        "kBoneRHand":     find_bone("ValveBiped.Bip01_R_Hand"),
        "kBoneLThigh":    find_bone("ValveBiped.Bip01_L_Thigh"),
        "kBoneLCalf":     find_bone("ValveBiped.Bip01_L_Calf"),
        "kBoneLFoot":     find_bone("ValveBiped.Bip01_L_Foot"),
        "kBoneRThigh":    find_bone("ValveBiped.Bip01_R_Thigh"),
        "kBoneRCalf":     find_bone("ValveBiped.Bip01_R_Calf"),
        "kBoneRFoot":     find_bone("ValveBiped.Bip01_R_Foot"),
        "kBoneWeapon":    find_bone("ValveBiped.weapon_bone"),
    }

    # Parse player mesh & textures
    print("Decoding player mesh & textures...")
    p_tex = parse_mdl_textures(p_mdl, entries)
    p_vvd_verts = parse_vvd(p_vvd)
    p_bps = parse_mdl_bodyparts(p_mdl)
    p_inds_raw, p_colors = parse_vtx_triangles(p_vtx, p_bps, p_vvd_verts, p_tex)
    p_verts, p_inds = compact_mesh(p_vvd_verts, p_inds_raw, p_colors)
    print(f"Player LOD0: {len(p_verts)} verts, {len(p_inds)//3} tris")

    # Parse AK-47 mesh & textures
    print("Decoding AK-47 mesh & textures...")
    w_tex = parse_mdl_textures(w_mdl, entries)
    w_vvd_verts = parse_vvd(w_vvd)
    w_bps = parse_mdl_bodyparts(w_mdl)
    w_inds_raw, w_colors = parse_vtx_triangles(w_vtx, w_bps, w_vvd_verts, w_tex)
    w_verts, w_inds = compact_mesh(w_vvd_verts, w_inds_raw, w_colors)
    print(f"AK-47 LOD0: {len(w_verts)} verts, {len(w_inds)//3} tris")

    # Transform AK-47 vertices into ValveBiped.weapon_bone local space
    w_bone_idx = next(i for i, b in enumerate(w_bones) if b["name"] == "ValveBiped.weapon_bone")
    w_p2b = w_bones[w_bone_idx]["poseToBone"]
    print(f"AK-47 weapon_bone index={w_bone_idx}, pos={w_bones[w_bone_idx]['pos']}")
    ak_local = []
    for v in w_verts:
        lp = mat3x4_transform_pt(w_p2b, v["pos"])
        ln = mat3x4_transform_dir(w_p2b, v["norm"])
        ak_local.append((lp, ln, v["color"], v["uv"]))

    # Extract raw DXT1 mip-1 bytes for crisp runtime OpenGL textures
    def extract_dxt1_mip1(tex_list, label):
        tex = next((t for _, t in tex_list if t is not None), None)
        if tex is None:
            raise RuntimeError(f"No decoded VTF found for {label}")
        w, h, fmt, data, off0 = tex["w"], tex["h"], tex["fmt"], tex["data"], tex["off"]
        assert fmt in (13, 20), f"Expected DXT1 for {label}, got fmt={fmt}"
        mw, mh = max(4, w // 2), max(4, h // 2)
        mip1_sz = vtf_image_size(fmt, mw, mh)
        off1 = off0 - mip1_sz
        assert off1 >= 0 and off1 + mip1_sz <= len(data), f"Bad mip1 offset for {label}: {off1}..{off1+mip1_sz} / {len(data)}"
        mip1_bytes = data[off1:off1 + mip1_sz]
        words = struct.unpack(f"<{len(mip1_bytes)//4}I", mip1_bytes)
        print(f"  Embedded {label} DXT1 mip1: {mw}x{mh} ({len(mip1_bytes)} bytes, {len(words)} u32s, off={off1})")
        return mw, mh, words

    p_tex_w, p_tex_h, p_tex_words = extract_dxt1_mip1(p_tex, "t_phoenix")
    w_tex_w, w_tex_h, w_tex_words = extract_dxt1_mip1(w_tex, "w_rif_ak47")

    # Find exact animation indices by name in cs_player_shared.mdl
    numlocalanim, localanimindex = struct.unpack_from("<ii", shared_mdl, 180)
    anim_by_name = {}
    for i in range(numlocalanim):
        aoff = localanimindex + i * 100
        sznameidx, = struct.unpack_from("<i", shared_mdl, aoff + 4)
        aname = cstr(shared_mdl, aoff + sznameidx)
        anim_by_name[aname] = i

    def req_anim(name):
        if name not in anim_by_name:
            raise KeyError(f"Animation not found: {name}")
        return anim_by_name[name]

    idx_idle_lo = req_anim("@Idle_lower")
    idx_idle_up = req_anim("@Idle_Upper_M4")
    idx_run_lo  = req_anim("a_RunN")
    idx_run_up  = req_anim("@Run_Upper_M4")
    idx_cr_lo   = req_anim("@Crouch_Idle_Lower")
    idx_cr_up   = req_anim("@Crouch_Idle_Upper_M4")

    # Compose 4 poses
    # Pose 0: Idle (16 evenly spaced frames across 60-frame cycle, smooth slow breathing/sway)
    idle_frames = [
        compose_pose_frame(shared_mdl, s_bones, p_bones, shared_to_target, idx_idle_lo, (k * 60) // 16, idx_idle_up, (k * 60) // 16)
        for k in range(16)
    ]

    # Pose 1: Run (all 20 unique frames of 21-frame loop; remove horizontal pelvis travel)
    run_frames = [
        compose_pose_frame(shared_mdl, s_bones, p_bones, shared_to_target, idx_run_lo, k, idx_run_up, k)
        for k in range(20)
    ]
    avg_px = sum(fr[0][0][0] for fr in run_frames) / len(run_frames)
    avg_py = sum(fr[0][0][1] for fr in run_frames) / len(run_frames)
    for fr in run_frames:
        p, q = fr[0]
        fr[0] = (p[0] - avg_px, p[1] - avg_py, p[2]), q

    # Pose 2: Crouch (16 evenly spaced frames across 60-frame cycle)
    crouch_frames = [
        compose_pose_frame(shared_mdl, s_bones, p_bones, shared_to_target, idx_cr_lo, (k * 60) // 16, idx_cr_up, 0)
        for k in range(16)
    ]

    # Pose 3: T-Pose (bind pose)
    tpose_frames = [
        [(b["pos"], b["quat"]) for b in p_bones]
    ]

    all_poses = [idle_frames, run_frames, crouch_frames, tpose_frames]
    pose_names = ["Idle", "Run", "Crouch", "T-Pose"]
    pose_fps = [8.0, 26.0, 8.0, 0.0]

    # Orient EVERY pose so the character faces -Y (toward the preview camera):
    # CS:S animations (Idle/Run/Crouch) face +X; t_phoenix bind pose (T-Pose) faces -Y.
    for pi, (pname, frames) in enumerate(zip(pose_names, all_poses)):
        if pi == 3:
            # Align T-Pose using its foot forward vector
            tw, _ = eval_fk_and_skin(p_bones, frames[0])
            lf = tw[key_bones["kBoneLFoot"]]
            lt = tw[p_name_to_idx["ValveBiped.Bip01_L_Toe0"]]
            fwd_ang = math.atan2(lt[1][3] - lf[1][3], lt[0][3] - lf[0][3])
            rot_needed = (-math.pi * 0.5) - fwd_ang
        else:
            # Rotate CS:S +X forward axis to -Y (-90 deg)
            rot_needed = -math.pi * 0.5
        print(f"  Orienting {pname:6s} by {math.degrees(rot_needed):.1f} deg to face -Y")
        rotate_z_pose_and_mesh(rot_needed, p_bones, p_verts, [frames])

        # Center horizontally around average Pelvis (x, y) and ground feet at Z=0
        avg_x = sum(fr[0][0][0] for fr in frames) / len(frames)
        avg_y = sum(fr[0][0][1] for fr in frames) / len(frames)
        min_z = 1e9
        for fr in frames:
            _, skin = eval_fk_and_skin(p_bones, fr)
            bmin, _ = skin_verts_bounds(p_verts[::4], skin)
            if bmin[2] < min_z:
                min_z = bmin[2]
        for fr in frames:
            p, q = fr[0]
            fr[0] = ((p[0] - avg_x, p[1] - avg_y, p[2] - min_z), q)

    # Self-verification!
    print("\n=== VERIFICATION ===")
    for pi, (pname, frames) in enumerate(zip(pose_names, all_poses)):
        wm, skin = eval_fk_and_skin(p_bones, frames[0])
        bmin, bmax = skin_verts_bounds(p_verts, skin)
        dx, dy, dz = bmax[0]-bmin[0], bmax[1]-bmin[1], bmax[2]-bmin[2]
        rhand = wm[key_bones["kBoneRHand"]]
        rhp = (rhand[0][3], rhand[1][3], rhand[2][3])
        wb = wm[key_bones["kBoneWeapon"]]
        ak_pts = [mat3x4_transform_pt(wb, pt) for pt, _, _, _ in ak_local]
        ak_cx = sum(p[0] for p in ak_pts) / len(ak_pts)
        ak_cy = sum(p[1] for p in ak_pts) / len(ak_pts)
        ak_cz = sum(p[2] for p in ak_pts) / len(ak_pts)
        ak_dist = math.sqrt((ak_cx - rhp[0])**2 + (ak_cy - rhp[1])**2 + (ak_cz - rhp[2])**2)
        ak_zmin = min(p[2] for p in ak_pts)
        ak_zmax = max(p[2] for p in ak_pts)
        print(f"  {pname:6s}: X[{bmin[0]:6.1f}..{bmax[0]:6.1f}] ({dx:4.1f})  Y[{bmin[1]:6.1f}..{bmax[1]:6.1f}] ({dy:4.1f})  Z[{bmin[2]:5.1f}..{bmax[2]:5.1f}] ({dz:4.1f})  AK_center_to_RHand={ak_dist:.1f}  AK_Z[{ak_zmin:.1f}..{ak_zmax:.1f}]")

    # Sanity assertions
    _, idle_s = eval_fk_and_skin(p_bones, idle_frames[0])
    _, cr_s   = eval_fk_and_skin(p_bones, crouch_frames[0])
    _, tp_s   = eval_fk_and_skin(p_bones, tpose_frames[0])
    ib0, ib1 = skin_verts_bounds(p_verts[::4], idle_s)
    cb0, cb1 = skin_verts_bounds(p_verts[::4], cr_s)
    tb0, tb1 = skin_verts_bounds(p_verts[::4], tp_s)
    idle_h = ib1[2] - ib0[2]
    crouch_h = cb1[2] - cb0[2]
    tpose_w = tb1[0] - tb0[0]
    assert 65.0 <= idle_h <= 82.0, f"Unexpected Idle height: {idle_h}"
    assert 42.0 <= crouch_h <= 62.0 and crouch_h < idle_h - 12.0, f"Unexpected Crouch height: {crouch_h} vs Idle {idle_h}"
    assert tpose_w >= 48.0, f"Unexpected T-Pose width: {tpose_w}"

    # Write header file
    os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
    with open(OUT_PATH, "w") as out:
        out.write("#pragma once\n")
        out.write("// Auto-generated by scripts/extract_css_preview.py from CS:S VPK archives.\n")
        out.write("#include <cmath>\n#include <cstdint>\n#include <algorithm>\n\n")
        out.write("namespace PlayerAnim {\n\n")
        out.write("struct SkinnedVertex {\n")
        out.write("    float x, y, z, nx, ny, nz;\n")
        out.write("    float u, v;\n")
        out.write("    uint8_t r, g, b;\n")
        out.write("    uint8_t b0, b1, b2;\n")
        out.write("    uint8_t w0, w1, w2;\n")
        out.write("};\n\n")
        out.write("struct WeaponVertex {\n")
        out.write("    float x, y, z, nx, ny, nz;\n")
        out.write("    float u, v;\n")
        out.write("    uint8_t r, g, b;\n")
        out.write("};\n\n")
        out.write("struct BonePose {\n")
        out.write("    float px, py, pz;\n")
        out.write("    float qx, qy, qz, qw;\n")
        out.write("};\n\n")
        out.write("struct Mat3x4 { float m[3][4]; };\n\n")
        out.write("struct PoseMeta { int offset; int frame_count; float fps; };\n\n")

        out.write(f"constexpr int kBoneCount = {len(p_bones)};\n")
        out.write(f"constexpr int kPlayerVertCount = {len(p_verts)};\n")
        out.write(f"constexpr int kPlayerIndexCount = {len(p_inds)};\n")
        out.write(f"constexpr int kAk47VertCount = {len(ak_local)};\n")
        out.write(f"constexpr int kAk47IndexCount = {len(w_inds)};\n")
        out.write("constexpr int kPoseCount = 4;\n\n")
        for k, v in key_bones.items():
            out.write(f"constexpr int {k} = {v};\n")
        out.write("\n")

        out.write("inline const int8_t kBoneParents[kBoneCount] = {\n    ")
        out.write(", ".join(str(b["parent"]) for b in p_bones))
        out.write("\n};\n\n")

        out.write("inline const Mat3x4 kPoseToBone[kBoneCount] = {\n")
        for b in p_bones:
            m = b["poseToBone"]
            out.write("    { {{ " + ", ".join(f"{x:.6f}f" for x in m[0]) + " }, { " +
                      ", ".join(f"{x:.6f}f" for x in m[1]) + " }, { " +
                      ", ".join(f"{x:.6f}f" for x in m[2]) + " }} },\n")
        out.write("};\n\n")

        # Pose metadata
        offsets = []
        cur_off = 0
        for frs in all_poses:
            offsets.append(cur_off)
            cur_off += len(frs)
        out.write("inline const PoseMeta kPoseMeta[kPoseCount] = {\n")
        for i in range(4):
            out.write(f"    {{ {offsets[i]}, {len(all_poses[i])}, {pose_fps[i]:.2f}f }}, // {pose_names[i]}\n")
        out.write("};\n\n")

        # Anim frames
        out.write(f"inline const BonePose g_anim_frames[{cur_off * len(p_bones)}] = {{\n")
        for pi, frs in enumerate(all_poses):
            out.write(f"    // Pose {pi}: {pose_names[pi]}\n")
            for fr in frs:
                for p, q in fr:
                    out.write(f"    {{{p[0]:.4f}f,{p[1]:.4f}f,{p[2]:.4f}f,{q[0]:.5f}f,{q[1]:.5f}f,{q[2]:.5f}f,{q[3]:.5f}f}},\n")
        out.write("};\n\n")

        # Player verts
        out.write("inline const SkinnedVertex g_player_verts[kPlayerVertCount] = {\n")
        for v in p_verts:
            px, py, pz = v["pos"]
            nx, ny, nz = v["norm"]
            tu, tv = v["uv"]
            r, g, b = v["color"]
            w0, w1, w2 = v["weights"]
            b0, b1, b2 = v["bones"]
            sw = w0 + w1 + w2
            if sw > 0:
                iw0 = int(round(w0 * 255.0 / sw))
                iw1 = int(round(w1 * 255.0 / sw))
                iw2 = max(0, 255 - iw0 - iw1)
            else:
                iw0, iw1, iw2 = 255, 0, 0
            out.write(f"    {{{px:.3f}f,{py:.3f}f,{pz:.3f}f,{nx:.3f}f,{ny:.3f}f,{nz:.3f}f,{tu:.4f}f,{tv:.4f}f,{r},{g},{b},{b0},{b1},{b2},{iw0},{iw1},{iw2}}},\n")
        out.write("};\n\n")

        # Player indices
        out.write("inline const uint16_t g_player_indices[kPlayerIndexCount] = {\n")
        for i in range(0, len(p_inds), 18):
            out.write("    " + ",".join(str(x) for x in p_inds[i:i+18]) + ",\n")
        out.write("};\n\n")

        # AK-47 verts
        out.write("inline const WeaponVertex g_ak47_verts[kAk47VertCount] = {\n")
        for (px, py, pz), (nx, ny, nz), (r, g, b), (tu, tv) in ak_local:
            out.write(f"    {{{px:.3f}f,{py:.3f}f,{pz:.3f}f,{nx:.3f}f,{ny:.3f}f,{nz:.3f}f,{tu:.4f}f,{tv:.4f}f,{r},{g},{b}}},\n")
        out.write("};\n\n")

        # AK-47 indices
        out.write("inline const uint16_t g_ak47_indices[kAk47IndexCount] = {\n")
        for i in range(0, len(w_inds), 18):
            out.write("    " + ",".join(str(x) for x in w_inds[i:i+18]) + ",\n")
        out.write("};\n\n")

        # Embedded DXT1 textures (mip1)
        out.write(f"constexpr int kPlayerTexW = {p_tex_w};\n")
        out.write(f"constexpr int kPlayerTexH = {p_tex_h};\n")
        out.write(f"inline const uint32_t g_player_tex_dxt1[{len(p_tex_words)}] = {{\n")
        for i in range(0, len(p_tex_words), 12):
            out.write("    " + ",".join(f"0x{w:08x}u" for w in p_tex_words[i:i+12]) + ",\n")
        out.write("};\n\n")

        out.write(f"constexpr int kAk47TexW = {w_tex_w};\n")
        out.write(f"constexpr int kAk47TexH = {w_tex_h};\n")
        out.write(f"inline const uint32_t g_ak47_tex_dxt1[{len(w_tex_words)}] = {{\n")
        for i in range(0, len(w_tex_words), 12):
            out.write("    " + ",".join(f"0x{w:08x}u" for w in w_tex_words[i:i+12]) + ",\n")
        out.write("};\n\n")

        # Inline runtime helpers
        out.write(r"""inline Mat3x4 Mul3x4(const Mat3x4& a, const Mat3x4& b) {
    Mat3x4 o;
    for (int r = 0; r < 3; ++r) {
        o.m[r][0] = a.m[r][0]*b.m[0][0] + a.m[r][1]*b.m[1][0] + a.m[r][2]*b.m[2][0];
        o.m[r][1] = a.m[r][0]*b.m[0][1] + a.m[r][1]*b.m[1][1] + a.m[r][2]*b.m[2][1];
        o.m[r][2] = a.m[r][0]*b.m[0][2] + a.m[r][1]*b.m[1][2] + a.m[r][2]*b.m[2][2];
        o.m[r][3] = a.m[r][0]*b.m[0][3] + a.m[r][1]*b.m[1][3] + a.m[r][2]*b.m[2][3] + a.m[r][3];
    }
    return o;
}

inline Mat3x4 QuatPosToMat(float qx, float qy, float qz, float qw, float px, float py, float pz) {
    float n = std::sqrt(qx*qx + qy*qy + qz*qz + qw*qw);
    if (n > 1e-6f) { qx /= n; qy /= n; qz /= n; qw /= n; } else { qx = qy = qz = 0.0f; qw = 1.0f; }
    float xx = qx*qx, yy = qy*qy, zz = qz*qz;
    float xy = qx*qy, xz = qx*qz, yz = qy*qz;
    float wx = qw*qx, wy = qw*qy, wz = qw*qz;
    Mat3x4 o;
    o.m[0][0] = 1.0f - 2.0f*(yy + zz); o.m[0][1] = 2.0f*(xy - wz);       o.m[0][2] = 2.0f*(xz + wy);       o.m[0][3] = px;
    o.m[1][0] = 2.0f*(xy + wz);        o.m[1][1] = 1.0f - 2.0f*(xx + zz); o.m[1][2] = 2.0f*(yz - wx);       o.m[1][3] = py;
    o.m[2][0] = 2.0f*(xz - wy);        o.m[2][1] = 2.0f*(yz + wx);       o.m[2][2] = 1.0f - 2.0f*(xx + yy); o.m[2][3] = pz;
    return o;
}

inline void EvaluatePose(int pose, float time_sec, Mat3x4 out_world[kBoneCount], Mat3x4 out_skin[kBoneCount]) {
    if (pose < 0 || pose >= kPoseCount) pose = 0;
    const PoseMeta& pm = kPoseMeta[pose];
    int f0 = 0, f1 = 0;
    float t = 0.0f;
    if (pm.frame_count > 1 && pm.fps > 0.0f) {
        float fc = std::fmod(std::max(0.0f, time_sec) * pm.fps, (float)pm.frame_count);
        f0 = (int)std::floor(fc) % pm.frame_count;
        f1 = (f0 + 1) % pm.frame_count;
        t = fc - std::floor(fc);
    }
    const BonePose* p0 = &g_anim_frames[(pm.offset + f0) * kBoneCount];
    const BonePose* p1 = &g_anim_frames[(pm.offset + f1) * kBoneCount];
    for (int i = 0; i < kBoneCount; ++i) {
        float px = p0[i].px + (p1[i].px - p0[i].px) * t;
        float py = p0[i].py + (p1[i].py - p0[i].py) * t;
        float pz = p0[i].pz + (p1[i].pz - p0[i].pz) * t;
        float q1x = p1[i].qx, q1y = p1[i].qy, q1z = p1[i].qz, q1w = p1[i].qw;
        float dot = p0[i].qx*q1x + p0[i].qy*q1y + p0[i].qz*q1z + p0[i].qw*q1w;
        if (dot < 0.0f) { q1x = -q1x; q1y = -q1y; q1z = -q1z; q1w = -q1w; }
        float qx = p0[i].qx + (q1x - p0[i].qx) * t;
        float qy = p0[i].qy + (q1y - p0[i].qy) * t;
        float qz = p0[i].qz + (q1z - p0[i].qz) * t;
        float qw = p0[i].qw + (q1w - p0[i].qw) * t;
        Mat3x4 lm = QuatPosToMat(qx, qy, qz, qw, px, py, pz);
        int par = kBoneParents[i];
        out_world[i] = (par >= 0) ? Mul3x4(out_world[par], lm) : lm;
        out_skin[i] = Mul3x4(out_world[i], kPoseToBone[i]);
    }
}

inline void TransformPoint(const Mat3x4& m, float x, float y, float z, float& ox, float& oy, float& oz) {
    ox = m.m[0][0]*x + m.m[0][1]*y + m.m[0][2]*z + m.m[0][3];
    oy = m.m[1][0]*x + m.m[1][1]*y + m.m[1][2]*z + m.m[1][3];
    oz = m.m[2][0]*x + m.m[2][1]*y + m.m[2][2]*z + m.m[2][3];
}

inline void TransformNormal(const Mat3x4& m, float x, float y, float z, float& ox, float& oy, float& oz) {
    ox = m.m[0][0]*x + m.m[0][1]*y + m.m[0][2]*z;
    oy = m.m[1][0]*x + m.m[1][1]*y + m.m[1][2]*z;
    oz = m.m[2][0]*x + m.m[2][1]*y + m.m[2][2]*z;
    float l = std::sqrt(ox*ox + oy*oy + oz*oz);
    if (l > 1e-6f) { ox /= l; oy /= l; oz /= l; }
}

inline void SkinVertex(const SkinnedVertex& v, const Mat3x4 skin[kBoneCount],
                       float& ox, float& oy, float& oz, float& onx, float& ony, float& onz) {
    ox = oy = oz = onx = ony = onz = 0.0f;
    const float inv = 1.0f / 255.0f;
    if (v.w0) {
        float w = v.w0 * inv;
        const Mat3x4& m = skin[v.b0];
        ox += (m.m[0][0]*v.x + m.m[0][1]*v.y + m.m[0][2]*v.z + m.m[0][3]) * w;
        oy += (m.m[1][0]*v.x + m.m[1][1]*v.y + m.m[1][2]*v.z + m.m[1][3]) * w;
        oz += (m.m[2][0]*v.x + m.m[2][1]*v.y + m.m[2][2]*v.z + m.m[2][3]) * w;
        onx += (m.m[0][0]*v.nx + m.m[0][1]*v.ny + m.m[0][2]*v.nz) * w;
        ony += (m.m[1][0]*v.nx + m.m[1][1]*v.ny + m.m[1][2]*v.nz) * w;
        onz += (m.m[2][0]*v.nx + m.m[2][1]*v.ny + m.m[2][2]*v.nz) * w;
    }
    if (v.w1) {
        float w = v.w1 * inv;
        const Mat3x4& m = skin[v.b1];
        ox += (m.m[0][0]*v.x + m.m[0][1]*v.y + m.m[0][2]*v.z + m.m[0][3]) * w;
        oy += (m.m[1][0]*v.x + m.m[1][1]*v.y + m.m[1][2]*v.z + m.m[1][3]) * w;
        oz += (m.m[2][0]*v.x + m.m[2][1]*v.y + m.m[2][2]*v.z + m.m[2][3]) * w;
        onx += (m.m[0][0]*v.nx + m.m[0][1]*v.ny + m.m[0][2]*v.nz) * w;
        ony += (m.m[1][0]*v.nx + m.m[1][1]*v.ny + m.m[1][2]*v.nz) * w;
        onz += (m.m[2][0]*v.nx + m.m[2][1]*v.ny + m.m[2][2]*v.nz) * w;
    }
    if (v.w2) {
        float w = v.w2 * inv;
        const Mat3x4& m = skin[v.b2];
        ox += (m.m[0][0]*v.x + m.m[0][1]*v.y + m.m[0][2]*v.z + m.m[0][3]) * w;
        oy += (m.m[1][0]*v.x + m.m[1][1]*v.y + m.m[1][2]*v.z + m.m[1][3]) * w;
        oz += (m.m[2][0]*v.x + m.m[2][1]*v.y + m.m[2][2]*v.z + m.m[2][3]) * w;
        onx += (m.m[0][0]*v.nx + m.m[0][1]*v.ny + m.m[0][2]*v.nz) * w;
        ony += (m.m[1][0]*v.nx + m.m[1][1]*v.ny + m.m[1][2]*v.nz) * w;
        onz += (m.m[2][0]*v.nx + m.m[2][1]*v.ny + m.m[2][2]*v.nz) * w;
    }
    float nl = std::sqrt(onx*onx + ony*ony + onz*onz);
    if (nl > 1e-6f) { onx /= nl; ony /= nl; onz /= nl; } else { onx = 0.0f; ony = -1.0f; onz = 0.0f; }
}

inline void BonePos(const Mat3x4& m, float& x, float& y, float& z) {
    x = m.m[0][3]; y = m.m[1][3]; z = m.m[2][3];
}

} // namespace PlayerAnim
""")

    sz_kb = os.path.getsize(OUT_PATH) / 1024.0
    print(f"\nWrote {OUT_PATH} ({sz_kb:.1f} KB)")


if __name__ == "__main__":
    main()
