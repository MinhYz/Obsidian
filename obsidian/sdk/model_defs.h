#pragma once
#include "../core/precompiled.h"
#include "../core/vector_math.h"
#include "game_defs.h"
struct model_t;
struct studiohwdata_t;

// ===== Layout đã verify với engine.dll (CModelInfoClient::GetStudiomodel) và 2 file .mdl thật (MDL v48) =====
struct studiohdr_t
{
	int id;                 // 0x00 'IDST' = 0x54534449
	int version;            // 0x04 (CS:S v92 = 48)
	int checksum;           // 0x08
	char name[64];          // 0x0C
	int length;             // 0x4C
	Vector vecEyePos;       // 0x50
	Vector vecIllumPos;     // 0x5C
	Vector vecHullMin;      // 0x68
	Vector vecHullMax;      // 0x74
	Vector vecViewBBMin;    // 0x80
	Vector vecViewBBMax;    // 0x8C
	int flags;              // 0x98
	int numbones;           // 0x9C
	int boneindex;          // 0xA0
	int numbonecontrollers; // 0xA4
	int bonecontrollerindex;// 0xA8
	int numhitboxsets;      // 0xAC
	int hitboxsetindex;     // 0xB0
};

struct mstudiohitboxset_t
{
	int sznameindex;        // relative to this
	int numhitboxes;
	int hitboxindex;        // relative to this
};

struct mstudiobbox_t
{
	int bone;               // 0x00
	int group;              // 0x04 (1=head,2=chest,3=stomach,4/5=arms,6/7=legs)
	Vector bbmin;           // 0x08
	Vector bbmax;           // 0x14
	int szhitboxnameindex;  // 0x20
	int unused[8];          // 0x24..0x43 -> sizeof = 0x44 (verified)
};

static_assert(sizeof(mstudiobbox_t) == 0x44, "mstudiobbox_t size mismatch");
static_assert(sizeof(mstudiohitboxset_t) == 12, "mstudiohitboxset_t size mismatch");

// engine model_t: type tại +0x14 (2 = studio model), studiohdr_t* tại +0x3C
// (disasm engine.dll CModelInfoClient::GetStudiomodel, RVA 0x1C69C0)
inline const studiohdr_t* get_studiohdr_from_model(const model_t* model)
{
	if (!model || IsBadReadPtr(model, 0x44)) return nullptr;
	const int type = *(const int*)((const unsigned char*)model + 0x14);
	if (type != 2) return nullptr;
	const studiohdr_t* hdr = *(const studiohdr_t* const*)((const unsigned char*)model + 0x3C);
	if (!hdr || IsBadReadPtr(hdr, sizeof(studiohdr_t))) return nullptr;
	if (hdr->id != 0x54534449 || hdr->version < 44 || hdr->version > 52) return nullptr;
	if (hdr->numbones <= 0 || hdr->numbones > 256) return nullptr;
	if (hdr->numhitboxsets <= 0 || hdr->numhitboxsets > 8) return nullptr;
	return hdr;
}
struct StudioDecalHandle_t { int unused; };
typedef unsigned short ModelInstanceHandle_t;

enum
{
	MODEL_INSTANCE_INVALID = (ModelInstanceHandle_t)~0
};

class iclientrenderable
{
public:
	const model_t* get_model()
	{
		typedef const model_t*(__thiscall* get_model_fn)(void*);
		return vfunc< get_model_fn >(this, 9)(this);
	}

	// Call this to get the current bone transforms for the model.
	// currentTime parameter will affect interpolation
	// nMaxBones specifies how many matrices pBoneToWorldOut can hold. (Should be greater than or
	// equal to studiohdr_t::numbones. Use MAXSTUDIOBONES to be safe.)
	bool setup_bones(matrix3x4_t* bone_to_world_out, int max_bones, int bone_mask, float current_time)
	{
		typedef bool(__thiscall* setup_bones_fn)(void*, matrix3x4_t*, int, int, float);
		return vfunc< setup_bones_fn >(this, 16)(this, bone_to_world_out, max_bones, bone_mask, current_time);
	}
};

struct ModelRenderInfo_t
{
	cvector origin;
	qangle angles;
	iclientrenderable* pRenderable;
	const model_t* pModel;
	const matrix3x4_t* pModelToWorld;
	const matrix3x4_t* pLightingOffset;
	const Vector* pLightingOrigin;
	int flags;
	int entity_index;
	int skin;
	int body;
	int hitboxset;
	ModelInstanceHandle_t instance;

	ModelRenderInfo_t()
	{
		pModelToWorld = NULL;
		pLightingOffset = NULL;
		pLightingOrigin = NULL;
	}
};

struct DrawModelState_t
{
	studiohdr_t* m_pStudioHdr;
	studiohwdata_t* m_pStudioHWData;
	iclientrenderable* m_pRenderable;
	const matrix3x4_t* m_pModelToWorld;
	StudioDecalHandle_t		m_decals;
	int						m_drawFlags;
	int						m_lod;
};