
#include "k2stdint.h"
#include "port/aslpaths.h"
#include "port/aslglapi.h"
#if KOTOR1
#define K1_AURORA_LIST
#endif
#include "aurglcore.h"
#include "nullname.h"
#include "Vector.h"
#include "Quaternion.h"
#include "Plane.h"
#include "Matrix.h"
#include "math3d.h"
#include "AURORA/aurmodel.h"
#include "aurmaterial.h"
#include "aurscene.h"

int maxshadowvar;
int cullwithLOD;

int counttrans;
int countgobs;
int countfaces;
int countparts;
int countshadowfaces;
int countcullpart;
#if !KOTOR1
unsigned int g_SceneRender_CurrentTime_ms;
#endif




















void GetAllNamedTextures(Part* pPart, List<CAurTexture*>& out, char* pszName);

void PartSetFog(Part* pPart, bool bFog);
int  PartSetCanDownSample(Part* pPart, char c);

Animation* FindAnimation(Model* pModel, char* pszName);
#if KOTOR1  // K1: the model streams are SDL_RWops
struct SDL_RWops;
Model* LoadModel(SDL_RWops* pFile, SDL_RWops* pAux);
#else
Model* LoadModel(FILE* pFile, FILE* pAux);
#endif

Part* CreateInstanceTreeR(MdlNode* pNode, Gob* pGob);
void  PartInitMaterial(Gob* pGob, Part* pPart, char* pszName);
void  CreateReferenceObjects(Gob* pGob, Part* pPart);

#if KOTOR1  // K1: the model streams are SDL_RWops
struct SDL_RWops;
CAurObject* NewCAurObject(char* pszResRef, char* pszParam2, SDL_RWops* pFile, SDL_RWops* pAux);
#else
CAurObject* NewCAurObject(char* pszResRef, char* pszParam2, FILE* pFile, FILE* pAux);
#endif

// Applies pNode's pose to pPart's subtree.
void AnimateHierarchy(Part* pPart, MdlNode* pNode, float a, float b, float c, bool d);

extern int removedelref;

#define AABB_DTOR_DECLARED_ONLY noexcept(false)
#include "AABB.h"
#include "PointerMap.h"


#include "port/libcbase.h"
#include "port/libcstring.h"
#include "port/libcmath.h"

#include "port/crtapi.h"


void exportparts(Gob* pGob, Part* pPart);





int enabletransform = 1;
void Transform(const Vector& v, const Quaternion& q, int n);

extern int systemmemoryshadows;

extern int quaternionidentityoptimization;

extern int counttrans;

void SetBeaming();

int rendermaxdepth = 999999;




extern List<Gob*> gobs;






























extern List<Gob*> gobs;

#include "aurconsole.h"









extern int quaternionidentityoptimization;


unsigned int BoxIntersect(const Vector& a, const Vector& b,
                          const Vector& boxMin, const Vector& boxMax);


Vector VectorMin(Vector a, Vector b);
Vector VectorMax(Vector a, Vector b);




















Gob* FindGob(char* pszName);
#if defined(K2_NO_FORTIFY)
#define snprintff(pszBuf, nSize, ...) sprintf(pszBuf, __VA_ARGS__)
#else
static void snprintff(char* buf, uint64_t n, const char* fmt, ...);
#endif






class CAurTexture;





extern int usevertexprograms;
int doskinshadows;
int useshadowmethod;
float epsilon;
int usearbvertexprograms = 1;
extern int  quaternionidentityoptimization;

Vector planelineintersection(const Vector& v, float f, const Vector& a, const Vector& b);
void SetupForceSightShader(Gob* gob, int a, int b, CAurTexture* c1, CAurTexture* c2,
                           CAurTexture* c3, CAurTexture* c4, bool flag);
void GatherBones(Part* part, List<Vector>& outVectors, List<Quaternion>& outQuats,
                 Vector pos, Quaternion orient);

int FindPartIndexDFS(Part* part, char* pszName);
void MakeInlinePartList(Part* part, List<Part*>& out);







extern float lightsabersegmentlife;


int lightsaberrender = 1;
int renderpieces = 1;
int lightsaberwireframe;
int lightsaberlighting;
int enablelightsaberbluradd;
float lightsabersegmentinterval = 0.00100000005f;
float lightsaberfudgefactor = 0.5f;
int lightsabertotalsegments;
int lightsaberrenderfronthalf = 1;


extern int quaternionidentityoptimization;


int renderdangly = 1;





bool AurNV2xLevelShadersAvailable();
int AurTextureGetTID(CAurTexture* pTexture);

int enablebumpmap = 1;
int enablelightmap = 1;

int rendertrimesh = 1;
int cullnonrenderable = 1;
int culltransparent;
class VertexProgram;
VertexProgram* g_pBumpyShinyPass2;
VertexProgram* g_pBumpyShinyPass3;
VertexProgram* g_pBumpyShinyPass4;
VertexProgram* g_pBumpyShinyPass5;
VertexProgram* g_pBumpedOutVP;

#if KOTOR1
void SetBumpedOutShellIos(float f);
void MakeMatrix4x4(float* pMatrix, const Vector& v, const Quaternion& q);
#endif

Vector g_vZero(0.0f, 0.0f, 0.0f);
Vector g_vOne(1.0f, 1.0f, 1.0f);
Vector projectioncolor(1.0f, 1.0f, 1.0f);
float projectionalpha = 0.200000003f;
int stenciloff = 1;
extern int enabletransform;
float* Homogenize(const Vector& v, const float& w);

#if defined(K2_QOL_BUMPMAPS) && KOTOR1
bool AurBumpMapCardValidate();
extern int enablebumpyshiny;
bool AurNonRadeon8500Validate();
#elif defined(K2_QOL_BUMPMAPS)
bool AurBumpMapCardValidate();
extern int enablebumpyshiny;

bool AuroraUseARBShaders();

// The noise path's cards. The PC asks for its frame-buffer modifications (render-to-texture and NV
// combiners2 or ATI fragment shaders), which every port answered no; here the ARB shaders, as the
// frame-buffer effects ask. A phone's GLES 2 has no 3D textures.
static bool QolNoiseMapAvailable()
{
#ifdef K2P_MOBILE_HOST
    return false;
#else
    return AuroraUseARBShaders();
#endif
}
#endif

// Picks the render pass id from the part's material maps, lightmap flag and env-map watcher.
int PartTriMesh::GetRenderPath()
{
    MdlNodeTriMesh* mesh = m_pNode->AsMdlNodeTriMesh();

    bool bBump = m_pMaterial->HasBumpMap();
    bool bNormal = m_pMaterial->HasNormalMap();
#ifdef K2_QOL_BUMPMAPS
    bool bBumpyShiny = m_pMaterial->HasBumpyShinyMap();
#else
    m_pMaterial->HasBumpyShinyMap();
#endif
    bool bTangent = mesh->HasTangentBases();
    bool bEnv = m_pMaterial->HasEnvMap();

    int nLightmap = mesh->m_bHasLightmap;
    float fAlpha = m_pMaterial->m_fWaterAlpha;
    if (m_pMaterial->m_spr1.m_pObject != 0 &&
        AurTextureGetTID(m_pMaterial->m_spr1.m_pObject) == 0)
        nLightmap = 0;
    if (!bEnv)
        bEnv = m_pGob != 0 && m_pGob->m_texWatch.m_pObject != 0;

#if defined(K2_QOL_BUMPMAPS) && KOTOR1
    // The PC's bumpy-shiny path (swkotor.exe GetRenderPath), taken first and whatever the water
    // alpha: the reflection is blended at that alpha (RenderEMBM).
    if (bBumpyShiny && bBump && bTangent && enablebumpyshiny &&
        AurNV2xLevelShadersAvailable() && AurBumpMapCardValidate() && AurNonRadeon8500Validate())
        return RENDER_PATH_EMBM;
#endif

#if defined(K2_QOL_BUMPMAPS) && !KOTOR1
    // The PC's order (swkotor2.exe GetRenderPath): the bumpy-shiny path first, whatever the water
    // alpha; the noise ("dirt") path; then the one-pass bump path, for a lightmapped mesh too (the
    // PC's lightmapped bump paths need NV vertex programs, which it never chose). No flat path for
    // a water alpha below 1: only the bumpy-shiny path reads it.
    if (bBumpyShiny && bBump && bTangent && enablebumpyshiny && AurNV2xLevelShadersAvailable())
        return RENDER_PATH_EMBM;
    if (mesh->m_bDirtEnabled && QolNoiseMapAvailable())
        return RENDER_PATH_NOISE_MAPPED;
    if (bBump && bTangent && enablebumpmap && AurNV2xLevelShadersAvailable())
        return AurBumpMapCardValidate() ? RENDER_PATH_BUMPMAPPED : RENDER_PATH_BUMPMAP_FALLBACK;
    K2_UNUSED(fAlpha);
#else
    if (fAlpha < 1.0f)
        return RENDER_PATH_FLAT_VP;
#endif

#if defined(K2_QOL_BUMPMAPS) && KOTOR1
    // The Mac and PC's one-pass bump path for a mesh without a lightmap, which the APK took out.
    if (bBump && bTangent && !(nLightmap && enablelightmap) && enablebumpmap &&
        AurNV2xLevelShadersAvailable() && AurBumpMapCardValidate() && AurNonRadeon8500Validate())
        return RENDER_PATH_BUMPMAPPED;
    // The PC's lightmapped bump paths (swkotor.exe GetRenderPath), the material's renderbmlmtype
    // picking the specular one or the diffuse one. A bumpy-shiny mesh takes the PC's EMBM path
    // instead, which is not here.
    if (bBump && bTangent && nLightmap && enablelightmap && enablebumpmap &&
        !bBumpyShiny &&
        AurNV2xLevelShadersAvailable() && AurBumpMapCardValidate() && AurNonRadeon8500Validate())
        return m_pMaterial->m_nRenderBMLMType != 0 ? RENDER_PATH_LIGHTMAPPED_BUMP_SPECULAR
                                                   : RENDER_PATH_LIGHTMAPPED_BUMP_DIFFUSE;
#endif

    if (bNormal && !bTangent && enablebumpmap && AurNV2xLevelShadersAvailable())
        return RENDER_PATH_NORMAL_MAPPED;

    if (nLightmap != 0) {
        int nPath = (bEnv && enablelightmap) ? RENDER_PATH_EMLM_VP : RENDER_PATH_ENVIRONMENT_MAPPED_VP;
        if (bEnv)
            return nPath;
    } else if (bEnv) {
        return RENDER_PATH_ENVIRONMENT_MAPPED_VP;
    }
    if (nLightmap && enablelightmap)
        return RENDER_PATH_LIGHTMAPPED_VP;
    if (!bBump)
        return RENDER_PATH_FLAT_VP;
    return (bTangent && enablebumpmap) ? RENDER_PATH_BUMPMAP_FALLBACK : RENDER_PATH_FLAT_VP;
}

extern int countbinds;
extern int countgobs;
extern int countfaces;
extern int countparts;
extern int countshadowfaces;
extern int counttrans;
extern int countcullpart;
extern int countdisplaycreates;
extern int countbackshadows;
class Camera;
extern Camera* CurrentCamera;

#include "aurprimitive.h"
#include "aurvertexprog.h"
#include "aurtexman.h"
#include "aurmodelrender.h"
#include "aurcamera.h"
#include "aurlightmanager.h"
#include "aurtexcontrol.h"



struct RenderVertexC;


extern int renderaabb;
extern int countfaces;
extern int enabletransform;


struct WalkMeshColor
{
    float x, y, z;
};

static const WalkMeshColor walkMeshColors[32] = {
    {0.8f, 0.8f, 0.8f},
    {0.580392f, 0.486275f, 0.313726f},
    {0.8f, 0.8f, 0.0f},
    {0.243137f, 0.588235f, 0.12549f},
    {0.4f, 0.4f, 0.4f},
    {0.596078f, 0.34902f, 0.184314f},
    {0.0f, 0.745098f, 0.694118f},
    {0.8f, 0.0f, 0.0f},
    {0.996078f, 0.8f, 0.745098f},
    {0.509804f, 0.0f, 0.501961f},
    {0.623529f, 0.72549f, 0.72549f},
    {0.501961f, 0.996078f, 0.8f},
    {0.537255f, 0.615686f, 0.0f},
    {0.286275f, 0.113725f, 0.0f},
    {0.278431f, 0.356863f, 0.137255f},
    {0.8f, 0.388235f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0941177f, 0.8f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 0.0f},
};

// A walkmesh colour is packed 0xAABBGGRR with an opaque alpha byte.
enum : unsigned int
{
    kWalkMeshAlphaOpaque = 0xff000000,
};

// The walkmesh's front-face colours, built on first use.
static unsigned int* GetWalkMeshColors()
{
    static unsigned int* colorarray = new unsigned int[32];
    for (int i = 0; i < 32; i++) {
        colorarray[i] = static_cast<int>(walkMeshColors[i].x * 255.0f)
            | (static_cast<int>(walkMeshColors[i].y * 255.0f) << 8)
            | (static_cast<int>(walkMeshColors[i].z * 255.0f) << 16)
            | kWalkMeshAlphaOpaque;
    }
    return colorarray;
}

// The back-face tint, with each component inverted before scaling.
static unsigned int* GetInverseWalkMeshColors()
{
    static unsigned int* colorarray = new unsigned int[32];
    for (int i = 0; i < 32; i++) {
        colorarray[i] = static_cast<int>((1.0f - walkMeshColors[i].x) * 255.0f)
            | (static_cast<int>((1.0f - walkMeshColors[i].y) * 255.0f) << 8)
            | (static_cast<int>((1.0f - walkMeshColors[i].z) * 255.0f) << 16)
            | kWalkMeshAlphaOpaque;
    }
    return colorarray;
}

void RenderFlat(VertexPrimitiveFlat* vertices);
void RenderLightMapped(VertexPrimitiveFlat* vertices);
void RenderEnvironmentMapped(VertexPrimitiveFlat* vertices, bool flag, bool ati);
void RenderEMLM(VertexPrimitiveFlat* vertices);
void RenderEMBM(VertexPrimitiveFlat* vertices);
void RenderLightMappedBumpSpecular(VertexPrimitiveFlat* vertices);
void RenderLightMappedBumpDiffuse(VertexPrimitiveFlat* vertices);
void RenderBumpMapped(VertexPrimitiveFlat* vertices);
void RenderNV1xEMLM(VertexPrimitiveFlat* vertices);
void RenderLightMappedNoShaders(VertexPrimitiveFlat* vertices);
void RenderNormalMapped(VertexPrimitiveFlat* vertices);
void RenderNoiseMapped(VertexPrimitiveFlat* vertices, int nDirtTexture, int nDirtWorldspace);
void RenderHologramEffect(int nRenderPath, VertexPrimitiveFlat* vertices);
int AurBumpyShinyAvailable();
bool AurNV1xLevelShadersAvailable();

void SetupForceSightShader(Gob* gob, int a, int b, CAurTexture* c1, CAurTexture* c2,
                           CAurTexture* c3, CAurTexture* c4, bool flag);

extern unsigned int g_SceneRender_CurrentTime_ms;

#if !KOTOR1  // K2 only
static inline void SetForceSightColor(float fRed, float fGreen, float fBlue, float fAlpha)
{
    GLRender::m_ForceSightColor.r = fRed;
    GLRender::m_ForceSightColor.g = fGreen;
    GLRender::m_ForceSightColor.b = fBlue;
    GLRender::m_ForceSightColor.a = fAlpha;
}

void SetupForceSightShader(Gob* gob, int a, int b, CAurTexture* c1, CAurTexture* c2,
                           CAurTexture* c3, CAurTexture* c4, bool flag)
{
    bool bNonForceBlend = false;
    bool bIllumination = false;
    if (gob != 0)
    {
        bool bForceGlow = gob->IsForceGlowEnabled();
        bNonForceBlend = gob->IsNonForceBlending();
        gob->GetForcePoints();
        bIllumination = gob->IsIlluminationEnable();

        // Force glow is a pulsing tint scaled into the glow colour's alpha.
        if (bForceGlow)
        {
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendInvSrcAlpha);
            float fPulse = sinf(static_cast<float>(static_cast<int>(static_cast<unsigned int>(static_cast<float>(g_SceneRender_CurrentTime_ms) * 0.125f)
                                            & 0xff)) * 0.024639944f);
            fPulse = fPulse * 0.25f + 0.75f;
            float fColorA, fColorB, fColorC, fColorD;
            gob->GetForceGlowColor(fColorA, fColorB, fColorC, fColorD);
            SetForceSightColor(fColorA, fColorB, fColorC, fPulse * fColorD);
            GLRender::pfuncEnablePixelShaders(a, c1, c2, c3, c4);
            return;
        }
        // Restore the normal alpha pair.
        if (bNonForceBlend && !flag)
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    }

    // Leave the tint opaque or dim it to 3/4 (no gob: opaque, no illumination).
    if (!bNonForceBlend)
        SetForceSightColor(0.0f, 0.0f, 0.0f, 1.0f);
    else
        SetForceSightColor(0.0f, 0.0f, 0.0f, 0.75f);

    if (bIllumination)
    {
        int nMode = b + (GLRender::kPSIllumDesat - GLRender::kPSDesat);
        if (nMode > GLRender::kPSEnvMap)
            nMode = GLRender::kPSIllumDesat;
        float afColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        gob->GetIlluminationColor(afColor[0], afColor[1], afColor[2]);
        __builtin_memcpy(&GLRender::m_PerInstanceIllumination, afColor, sizeof(afColor));
        GLRender::pfuncEnablePixelShaders(nMode, c1, c2, c3, c4);
    }
    else
    {
        GLRender::pfuncEnablePixelShaders(b, c1, c2, c3, c4);
    }
}
#endif

extern char cStandardVP[];
extern char szStandardVPARB[];
extern char szStandardCubeVPARB[];
extern char szStandardLightmapCubeVPARB[];
extern unsigned int* cStandardVPDeclaration;
extern int usearbvertexprograms;
extern bool g_ForceSight;
extern unsigned char g_useDistortionOutput;

static inline __attribute__((always_inline)) Vector operator*(const Quaternion& q, const Vector& v)
{
    if (quaternionidentityoptimization != 0 && (q.w == 1.0f || q.w == -1.0f))
        return v;
    float fXX = q.x * q.x;
    float fYY = q.y * q.y;
    float fZZ = q.z * q.z;
    float fXY = q.y * q.x;
    float fXZ = q.z * q.x;
    float fWX = q.x * q.w;
    float fYZ = q.z * q.y;
    float fWY = q.y * q.w;
    float fWZ = q.z * q.w;
    return Vector((1.0f - (fZZ + fYY) * 2.0f) * v.x + ((fXY - fWZ) * 2.0f) * v.y + ((fWY + fXZ) * 2.0f) * v.z,
                  ((fWZ + fXY) * 2.0f) * v.x + (1.0f - (fZZ + fXX) * 2.0f) * v.y + ((fYZ - fWX) * 2.0f) * v.z,
                  ((fXZ - fWY) * 2.0f) * v.x + ((fYZ + fWX) * 2.0f) * v.y + (1.0f - (fYY + fXX) * 2.0f) * v.z);
}

class Scene;


extern char cStandardVP[];
extern char szStandardVPARB[];
extern unsigned int* cStandardVPDeclaration;
extern char cBumpyShinyVP[];
extern unsigned int* cBumpyShinyRegularVPDeclaration;
extern int usearbvertexprograms;
int enableold;
int enabledecal = 1;
float shinyalpha = 1.0f;
int enableonepassenvmap = 1;
int environmentmapdest;
int bumpspecular = 1;
float diffuseintensity = 1.0f;
extern int quaternionidentityoptimization;
extern char cBumpMapVP[];
extern unsigned int* cBumpMapVPDeclaration;
extern char cBumpMapDiffuseVP[];
extern unsigned int* cBumpMapDiffuseVPDeclaration;
extern char cBumpMapSpecularVP[];
extern unsigned int* cBumpMapSpecularVPDeclaration;
int bmspecularexponent = 1;

extern char cBumpMapOnePassVP[];
extern char szBumpmapVPARB[];
extern unsigned int* cBumpMapOnePassVPDeclaration;
extern char cFogOutputVP[];
extern unsigned int* cFogOutputVPDeclaration;
int enablerenderbumpmap = 1;
int bumpdiffuse = 1;
int bumpother = 1;
int bumptexture = 1;
extern int usebumpdiffuse;
extern int usebumpspecular;
int useonepasssolution = 1;

extern char szNormalmapVPARB[];
extern unsigned int* szNormalmapVPARBDeclaration;
int showrancoraxes;

extern char cMotionBlurredVP[];
extern unsigned int* cMotionBlurredVPDeclaration;
extern float DeltaT;
extern unsigned char g_useDistortionOutput;

float specularintensity = 1.0f;
extern Camera* CurrentCamera;

int AurCubeMapAvailable();
int AurOnePassEnvMapAvailable();
bool AurATIValidate();

class CAurTexture;
bool AurNV1xLevelShadersAvailable();
bool AurNV2xLevelShadersAvailable();
bool AurTextureEnvMapDisabled();
int AurMultiTextureAvailable();
int AurPixelShadersAvailable();
void SetupForceSightShader(Gob* gob, int a, int b, CAurTexture* c1, CAurTexture* c2,
                           CAurTexture* c3, CAurTexture* c4, bool flag);

int enablerender = 1;
int enablerenderlightmapped = 1;
int renderemlm = 1;
int enablerenderenv = 1;
int enableenvmap = 1;
int enablenoshaderlightmaps = 1;
int enablelighting = 1;
extern int countparts;
extern int countfaces;



#if KOTOR1
void DoEnvMapTransform(CAurTexture* pTexture, unsigned int nStage);
// K1: DoEnvMapTransform's pop half.
static inline void UndoEnvMapTransform(CAurTexture* pTexture, unsigned int nStage)
{
    if (AurCubeMapAvailable() && pTexture->IsCubeMap())
    {
        GLRender::SetActiveTexture(nStage);
        GLRender::SetMatrixMode(Aurora::kMatrixTexture);
        ASLgl::glPopMatrix();
        GLRender::SetMatrixMode(Aurora::kMatrixModelView2);
        GLRender::SetActiveTexture(0);
    }
}
#endif

#if KOTOR1
unsigned short GetTextureBasicHash(CAurTexture* pTexture);
// AurTextureCalculateHashID("CM_M26mg") (the only K1 resource name with this hash): the one
// environment map that is drawn flat, without the environment pass.
enum
{
    kTextureHashCM_M26mg = 0xdcd3,
};
#endif

void RenderFlat(VertexPrimitiveFlat* vertices)
{
    if (!enablerender)
        return;

    if (!enablelighting)
    {
        ASLgl::glDisable(GL_LIGHTING);
        ASLgl::glDisableClientState(GL_COLOR_ARRAY);
        ASLgl::glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }

#if !KOTOR1
    countparts++;
#endif

    MdlNodeTriMesh* node = static_cast<MdlNodeTriMesh*>(vertices->m_pNode);
    int nCount = node->m_lVertexIndicesCount.m_count;
    if (node->m_nTex0Ofs < 0)
        GLRender::DisableClientState(Aurora::kClientStateTexCoord);

    if (nCount != 0)
    {
        for (int i = 0; i < nCount; i++)
        {
            int nVertices = node->m_lVertexIndicesCount.m_pData[i];
            int nType = node->m_nPrimitiveType;
            if (nType == 3)
                nVertices = nVertices / 3 * 3;
            GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(nType), nVertices, 0,
                                   node->m_lIndexPools.m_pData[i]);
    #if !KOTOR1
            countfaces += nVertices / 3;
    #endif
        }
    }

    if (node->m_nPrimitiveType == 4 && node->m_nLeftOverIndexCount != 0)
        GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(3), node->m_nLeftOverIndexCount,
                               node->m_nGeomBase, node->m_nLeftOverPool);

    if (node->m_nTex0Ofs < 0)
        GLRender::EnableClientState(Aurora::kClientStateTexCoord);

    if (!enablelighting)
    {
        ASLgl::glEnable(GL_LIGHTING);
        ASLgl::glEnableClientState(GL_COLOR_ARRAY);
    }
}

void RenderLightMapped(VertexPrimitiveFlat* vertices)
{
    if (!enablerenderlightmapped)
        return;

    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    if (part->m_pMaterial->Textures(0).m_pObject->IsNull())
    {
        RenderFlat(vertices);
        return;
    }

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    GLRender::ActivateTextureStage(1);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);

#if !KOTOR1  // K1: no force-sight arm
    if (g_ForceSight)
    {
        SetupForceSightShader(part->m_pGob, GLRender::kPSFGlowLM, GLRender::kPSDesatLM, part->m_pMaterial->Textures(0).m_pObject,
                              part->m_pMaterial->Textures(1).m_pObject, 0, 0, false);
        RenderFlat(vertices);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        GLRender::pfuncEnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
    }
    else
#endif
    {
        CAurTexture* pTex0 = part->m_pMaterial->Textures(0).m_pObject;
        CAurTexture* pTex1 = part->m_pMaterial->Textures(1).m_pObject;
        GLRender::pfuncEnablePixelShaders(GLRender::kPSLightmap, pTex0, pTex1, 0, 0);
        RenderFlat(vertices);
        GLRender::pfuncEnablePixelShaders(GLRender::kPSMultiTextureOff, 0, 0, 0, 0);
    }

    GLRender::ActivateTextureStage(1);
    GLRender::DisableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);
}

void RenderLightMappedNoShaders(VertexPrimitiveFlat* vertices)
{
    if (!enablenoshaderlightmaps)
        return;

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    MdlNodeTriMesh* node = part->m_pNode->AsMdlNodeTriMesh();

    if (part->m_pMaterial->Textures(0).m_pObject->IsNull() ||
        part->m_pMaterial->Textures(1).m_pObject->IsNull() ||
        !currentscene)
    {
        RenderFlat(vertices);
        return;
    }

    if (part->m_pMaterial->HasEnvMap())
        GLRender::Disable(Aurora::kCapBlend);

    ASLgl::glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    GLRender::Disable(Aurora::kCapLighting);

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);

    GLRender::SetActiveTexture(0);
    GLRender::Enable(Aurora::kCapTexture2D);
    part->m_pMaterial->BindTexture1();
    ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_DECAL);

    GLRender::SetActiveTexture(1);
    GLRender::Enable(Aurora::kCapTexture2D);
    part->m_pMaterial->BindTexture0();
    ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    GLRender::SetActiveTexture(0);

    GLRender::ActivateTextureStage(1);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);

    GLRender::SetLightmapTexCoordToStage0(node->m_nVertexStride, node->m_uVertexFlags,
                                          node->m_pTree->AsModel()->m_nPool,
                                          static_cast<short>(node->m_nVertexCount) + 1,
                                          node, node->m_nGeomBase);
    RenderFlat(vertices);

    GLRender::SetDecalTexCoordToStage0(node->m_nVertexStride, node->m_uVertexFlags,
                                       node->m_pTree->AsModel()->m_nPool,
                                       static_cast<short>(node->m_nVertexCount) + 1,
                                       node, node->m_nGeomBase);

    GLRender::ActivateTextureStage(1);
    GLRender::DisableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);

    GLRender::SetActiveTexture(1);
    ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    GLRender::Disable(Aurora::kCapTexture2D);

    GLRender::SetActiveTexture(0);
    ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    part->m_pMaterial->BindTexture0();
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    ASLgl::glColor4f(0.0f, 0.0f, 0.0f, 1.0f);
    GLRender::Enable(Aurora::kCapLighting);

    if (part->m_pMaterial->HasEnvMap())
        GLRender::Enable(Aurora::kCapBlend);
}

void RenderFlat(VertexPrimitiveFlat* vertices);
void RenderFlatNonTextured(VertexPrimitiveFlat* vertices);
void RenderFlatDecal(VertexPrimitiveFlat* vertices);
void RenderDiffuseBumpMappedPass(VertexPrimitiveFlat* vertices);
void RenderSpecularBumpMappedPass(VertexPrimitiveFlat* vertices);

void RenderBumpedOutTriMesh(VertexPrimitiveFlat* vertices)
{
    K2_UNUSED(vertices);
}

// Object-space motion blur; a part that did not move is not blurred.
void RenderMotionBlurred(VertexPrimitiveFlat* vertices)
{
    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    Quaternion qLocalOrientation;
    Vector vLocalPosition;

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();

    Vector vMotion = part->m_pGob->m_vPosition - part->m_pGob->m_vPreviousPosition;
    float fMotion = magnitude(vMotion);

    if (fMotion > 0.0f)
    {
        int bAlpha = GLRender::IsEnabled(Aurora::kCapAlphaTest);
        GLRender::Disable(Aurora::kCapAlphaTest);

        static VertexProgram* blurvp =
            new VertexProgram(cMotionBlurredVP, cMotionBlurredVPDeclaration);

        GLRender::Enable(Aurora::kCapVertexProgram);
        RenderInterface::SetDepthMask(0);

        part->GetWorld(vLocalPosition, qLocalOrientation);

        Vector vCam;
        {
            Quaternion qInverse = -qLocalOrientation;
            vCam = qInverse * (CurrentCamera->m_vPosition - vLocalPosition);
        }

        GLRender::SetVertexShaderConstant(16, currentscene->m_fFogStart, currentscene->m_fFogEnd,
                                          currentscene->m_bFogEnabled != 0 ? 1.0f : 0.0f, 0.5f);
        GLRender::SetVertexShaderConstant(17, 0.0f, 2.0f, 0.5f, 1.0f);

// The blur axis is the cross of the object's motion with the gob's local +Z.
        Vector vBlur = cross(vMotion, part->m_pGob->m_qOrientation.zdir());

        vMotion = -qLocalOrientation * vMotion;
        vBlur = -qLocalOrientation * vBlur;

        float fSpeed = fMotion / (DeltaT + DeltaT);
        Vector vDelta;
        {
            Quaternion qInv = -qLocalOrientation;
            vDelta = qInv * (part->m_pGob->m_vPosition - vLocalPosition);
        }

        vMotion = normalize(vMotion);

        GLRender::SetVertexShaderConstant(50, vMotion.x, vMotion.y, vMotion.z, 1.0f);
        GLRender::SetVertexShaderConstant(51, fSpeed, part->m_pGob->m_fMaxBlurLength,
                                          0.01f, 0.85f);
        GLRender::SetVertexShaderConstant(52, vBlur.x, vBlur.y, vBlur.z, 0.15f);
        GLRender::SetVertexShaderConstant(53, vDelta.x, vDelta.y, vDelta.z, 0.0f);
        GLRender::SetVertexShaderConstant(13, 0.0f, 0.0f, 0.0f, 0.0f);

        Vector vDiff = vDelta - vCam;
        float fDot = dot(vDiff, vMotion);
        if (dot(vMotion * fDot, vMotion * fDot) > dot(vDiff, vDiff) * 0.75f * 0.75f)
        {
            if (magnitude(vDiff + vMotion) > magnitude(vDiff - vMotion))
            {
                GLRender::SetVertexShaderConstant(13, 1.0f, 0.0f, 0.0f, 0.0f);
                GLRender::SetFrontFace(Aurora::kCullCW);
            }
        }

        GLRender::EnablePixelShaders(GLRender::kPSMotionBlur, part->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
        blurvp->Enable(part, true);
        RenderFlat(vertices);
        GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        if (bAlpha != 0)
            GLRender::Enable(Aurora::kCapAlphaTest);
        GLRender::SetFrontFace(Aurora::kCullCCW);
    }

    GLRender::Disable(Aurora::kCapVertexProgram);
}

void RenderLightMappedBumpDiffuse(VertexPrimitiveFlat* vertices)
{
    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);

    List<PartLight*> bumpLights(
        (currentscene->m_pLightManager)
            ->GetBumpMapLights());

    if (bumpLights.m_count == 0)
    {
        RenderLightMapped(vertices);
        return;
    }

    if (AurPixelShadersAvailable() == 0)
        return;

    GLRender::Disable(Aurora::kCapFog);

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    K2_ASSUME(part != 0);   // the primitive's owning trimesh: every primitive is built with it
    MdlNodeTriMesh* node = (part != 0) ? static_cast<MdlNodeTriMesh*>(part->m_pNode) : 0;

    static VertexProgram* bumpmapvp =
        new VertexProgram(cBumpMapDiffuseVP, cBumpMapDiffuseVPDeclaration);

    GLRender::Enable(Aurora::kCapVertexProgram);

    Vector vDiffuse;
    if (node != 0)
        vDiffuse = node->m_vDiffuse;


    unsigned char bWasAlphaTest = GLRender::IsEnabled(Aurora::kCapAlphaTest);
    GLRender::Disable(Aurora::kCapAlphaTest);

    GLRender::ActivateTextureStage(1);

    GLRender::EnableClientState(Aurora::kClientStateTexCoord);
    GLRender::EnableClientState(Aurora::kClientStateAttrib12);
    GLRender::EnableClientState(Aurora::kClientStateAttrib13);
    GLRender::EnableClientState(Aurora::kClientStateAttrib14);

    GLRender::EnablePixelShaders(GLRender::kPSLightmapBumpDiffuse, part->m_pMaterial->Textures(4).m_pObject,
                                      currentscene->m_pNormalizationCubeMap.m_pObject,
                                      part->m_pMaterial->Textures(1).m_pObject,
                                      part->m_pMaterial->Textures(0).m_pObject);

    GLRender::SetVertexShaderConstant(16, currentscene->m_fFogStart, currentscene->m_fFogEnd,
                                      currentscene->m_bFogEnabled != 0 ? 1.0f : 0.0f, 0.5f);
    GLRender::SetVertexShaderConstant(17, 1.0f, -1.0f, 0.0f, 0.0f);

    Quaternion qLocalOrientation;
    Vector vLocalPosition;
    part->GetWorld(vLocalPosition, qLocalOrientation);

    float cx, cy, cz;
    {
        Quaternion qInverse = -qLocalOrientation;
        Vector r = qInverse * (CurrentCamera->m_vPosition - vLocalPosition);
        cx = r.x;
        cy = r.y;
        cz = r.z;
    }

    for (int k = 0; k < bumpLights.m_count; k++)
    {
        (currentscene->m_pLightManager)
            ->DisableBumpMapLights();
        bumpmapvp->Enable(part, true);

        Vector vLight = bumpLights.m_pData[k]->m_vWorldPosition;
        float lx, ly, lz;
        {
            Quaternion qInv = -qLocalOrientation;
            Vector r = qInv * (vLight - vLocalPosition);
            lx = r.x;
            ly = r.y;
            lz = r.z;
        }

        Vector vCam(cx, cy, cz);
        Vector vColor = Mul(bumpLights.m_pData[k]->m_vLightColour, vDiffuse * diffuseintensity);
        GLRender::pfuncSetBumpLightColor(vColor, 1.0f);

        GLRender::SetVertexShaderConstant(12, lx, ly, lz, 1.0f);
        GLRender::SetVertexShaderConstant(13, vCam.x, vCam.y, vCam.z, 1.0f);
        GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f, 9.0f / (bumpLights.m_pData[k]->m_fLightRadius * bumpLights.m_pData[k]->m_fLightRadius * 2.0f), 1.0f);

        RenderFlat(vertices);

        if (bWasAlphaTest != 0)
            GLRender::Enable(Aurora::kCapAlphaTest);

        (currentscene->m_pLightManager)
            ->EnableBumpMapLights();
    }

    GLRender::ActivateTextureStage(1);
    GLRender::DisableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);
    GLRender::DisableClientState(Aurora::kClientStateAttrib12);
    GLRender::DisableClientState(Aurora::kClientStateAttrib13);
    GLRender::DisableClientState(Aurora::kClientStateAttrib14);

    currentscene->DoFog();
    GLRender::pfuncEnablePixelShaders(GLRender::kPSMultiTextureOff, 0, 0, 0, 0);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    GLRender::Disable(Aurora::kCapVertexProgram);
    part->m_pMaterial->Textures(0).m_pObject->Bind();
}

char* setspecularexponent(char* pszArgs)
{
    int nExponent = atoi(pszArgs);
    switch (nExponent)
    {
    case 1:
    case 2:
    case 4:
    case 8:
        bmspecularexponent = nExponent;
        return const_cast<char*>("Okey dokey.");
    default:
        return const_cast<char*>("Exponent must be one of 1,2,4,8");
    }
}

void RenderLightMappedBumpSpecular(VertexPrimitiveFlat* vertices)
{
    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);

    List<PartLight*> bumpLights(
        (currentscene->m_pLightManager)
            ->GetBumpMapLights());

    if (bumpLights.m_count == 0)
    {
        RenderLightMapped(vertices);
        return;
    }

    unsigned char bWasAlphaTest = GLRender::IsEnabled(Aurora::kCapAlphaTest);
#if KOTOR1  // K1: this first save is never restored
    K2_UNUSED(bWasAlphaTest);
#endif
    GLRender::Disable(Aurora::kCapAlphaTest);

    if (AurPixelShadersAvailable() != 0)
    {
        PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
        K2_ASSUME(part != 0);   // the primitive's owning trimesh: every primitive is built with it
#if KOTOR1  // K1: disables it here and never touches it again
        GLRender::Disable(Aurora::kCapFog);
#else
        GLRender::Enable(Aurora::kCapFog);
#endif
        MdlNodeTriMesh* node = (part != 0) ? static_cast<MdlNodeTriMesh*>(part->m_pNode) : 0;

        Vector vSpec;
        Vector vDiffuse;

        static VertexProgram* bumpmapvp =
            new VertexProgram(cBumpMapSpecularVP, cBumpMapSpecularVPDeclaration);

        GLRender::Enable(Aurora::kCapVertexProgram);

        if (node != 0)
        {
            vSpec = part->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
            vDiffuse = node->m_vDiffuse;
            float fDiffuseMag = magnitude(vDiffuse);
            float fSpecMag = 0.0f;
            if (bumpspecular != 0 && part->m_pMaterial->BumpMapIsSpecular())
                fSpecMag = magnitude(vSpec);
            vDiffuse = vDiffuse * fDiffuseMag / (fDiffuseMag + fSpecMag);
        }


        unsigned char bWasAlphaTest2 = GLRender::IsEnabled(Aurora::kCapAlphaTest);
        GLRender::Disable(Aurora::kCapAlphaTest);

        GLRender::ActivateTextureStage(1);

        GLRender::EnableClientState(Aurora::kClientStateTexCoord);
        GLRender::EnableClientState(Aurora::kClientStateAttrib12);
        GLRender::EnableClientState(Aurora::kClientStateAttrib13);
        GLRender::EnableClientState(Aurora::kClientStateAttrib14);

        switch (bmspecularexponent)
        {
        case 1:
            GLRender::EnablePixelShaders(GLRender::kPSLightmapBumpSpecular1, part->m_pMaterial->Textures(4).m_pObject,
                currentscene->m_pNormalizationCubeMap.m_pObject,
                part->m_pMaterial->Textures(1).m_pObject, part->m_pMaterial->Textures(0).m_pObject);
            break;
        case 2:
            GLRender::EnablePixelShaders(GLRender::kPSLightmapBumpSpecular2, part->m_pMaterial->Textures(4).m_pObject,
                currentscene->m_pNormalizationCubeMap.m_pObject,
                part->m_pMaterial->Textures(1).m_pObject, part->m_pMaterial->Textures(0).m_pObject);
            break;
        case 4:
            GLRender::EnablePixelShaders(GLRender::kPSLightmapBumpSpecular4, part->m_pMaterial->Textures(4).m_pObject,
                currentscene->m_pNormalizationCubeMap.m_pObject,
                part->m_pMaterial->Textures(1).m_pObject, part->m_pMaterial->Textures(0).m_pObject);
            break;
        case 8:
            GLRender::EnablePixelShaders(GLRender::kPSLightmapBumpSpecular8, part->m_pMaterial->Textures(4).m_pObject,
                currentscene->m_pNormalizationCubeMap.m_pObject,
                part->m_pMaterial->Textures(1).m_pObject, part->m_pMaterial->Textures(0).m_pObject);
            break;
        }

        GLRender::SetVertexShaderConstant(16, currentscene->m_fFogStart, currentscene->m_fFogEnd,
                                          currentscene->m_bFogEnabled != 0 ? 1.0f : 0.0f, 0.5f);
        GLRender::SetVertexShaderConstant(17, 1.0f, -1.0f, 0.0f, 0.0f);

// The light and the camera are carried into the part's accumulated world frame.
        Quaternion qLocalOrientation;
        Vector vLocalPosition;
        part->GetWorld(vLocalPosition, qLocalOrientation);

        float cx, cy, cz;
        {
            Quaternion qInverse = -qLocalOrientation;
            Vector r = qInverse * (CurrentCamera->m_vPosition - vLocalPosition);
            cx = r.x;
            cy = r.y;
            cz = r.z;
        }
        for (int k = 0; k < bumpLights.m_count; k++)
        {
            bumpmapvp->Enable(part, true);

            Vector vLight = bumpLights.m_pData[k]->m_vWorldPosition;
            float lx, ly, lz;
            {
                Quaternion qInv = -qLocalOrientation;
                Vector r = qInv * (vLight - vLocalPosition);
                lx = r.x;
                ly = r.y;
                lz = r.z;
            }

            Vector vColor = Mul(bumpLights.m_pData[k]->m_vLightColour, vSpec * specularintensity * part->m_pMaterial->Textures(4).m_pObject->GetSpecularBumpIntensity());
            GLRender::pfuncSetPixelShaderAmbientColor(vColor, 1.0f);

            GLRender::SetVertexShaderConstant(12, lx, ly, lz, 1.0f);
            GLRender::SetVertexShaderConstant(13, cx, cy, cz, 1.0f);
            GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f, 9.0f / (bumpLights.m_pData[k]->m_fLightRadius * bumpLights.m_pData[k]->m_fLightRadius * 2.0f), 1.0f);

            RenderFlat(vertices);

            if (bWasAlphaTest2 != 0)
                GLRender::Enable(Aurora::kCapAlphaTest);
        }

#if !KOTOR1
        GLRender::Disable(Aurora::kCapFog);
#endif
        GLRender::DisableClientState(Aurora::kClientStateAttrib5);
        GLRender::DisableClientState(Aurora::kClientStateAttrib12);
        GLRender::DisableClientState(Aurora::kClientStateAttrib13);
        GLRender::DisableClientState(Aurora::kClientStateAttrib14);
        GLRender::ActivateTextureStage(1);
        GLRender::DisableClientState(Aurora::kClientStateTexCoord);
        GLRender::ActivateTextureStage(0);

        currentscene->DoFog();
        GLRender::pfuncEnablePixelShaders(GLRender::kPSMultiTextureOff, 0, 0, 0, 0);
        GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
        GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        GLRender::Disable(Aurora::kCapVertexProgram);
    }

#if !KOTOR1
    if (bWasAlphaTest != 0)
        GLRender::Enable(Aurora::kCapAlphaTest);
#endif
}

extern int enablelightmap;
extern char cStandardDirtyVP[];
extern char cStandardDirtyLMVP[];
extern char cStandardDirtyEMVP[];
extern char cStandardDirtyEMLMVP[];
extern char cStandardDirtyLSVP[];
extern char cStandardDirtyLSLMVP[];
extern char cStandardDirtyLSEMVP[];
extern char cStandardDirtyLSEMLMVP[];
extern char szcStandardDirtyVPARB[];
extern char szcStandardDirtyLMVPARB[];
extern char szcStandardDirtyEMVPARB[];
extern char szcStandardDirtyEMLMVPARB[];
extern char szcStandardDirtyLSVPARB[];
extern char szcStandardDirtyLSLMVPARB[];
extern char szcStandardDirtyLSEMVPARB[];
extern char szszcStandardDirtyLSEMLMVPARB[];
extern unsigned int* cStandardVP2Declaration;

// The node's dirt_texture is a 1-based index into GLRender::m_pDirtyTexture.

#if !KOTOR1  // K2 only
// Renders the dirt pass with eight pixel-shader variants, one per dirt texture and space.
#ifdef K2_QOL_BUMPMAPS
extern bool g_bQolNoiseLocal;
#endif

void RenderNoiseMapped(VertexPrimitiveFlat* vertices, int nDirtTexture, int nDirtWorldspace)
{
    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    Gob* pGob = part->m_pGob;
    Material* pMaterial = part->m_pMaterial;
#ifdef K2_QOL_BUMPMAPS
    // Which vertex program below the shim's noise program stands for: world or model space.
    g_bQolNoiseLocal = nDirtWorldspace != 1;
#endif

    int nFormula = GLRender::GetNoiseFormula(nDirtTexture);

    if ((pGob != 0 && pGob->m_texWatch.m_pObject != 0) || pMaterial->HasEnvMap())
    {
        MdlNodeTriMesh* node = part->m_pNode->AsMdlNodeTriMesh();

        if (node->m_bHasLightmap && enablelightmap != 0)
        {
// Arm A: env map + light map.
            static VertexProgram* emlmvp =
                new VertexProgram(usearbvertexprograms != 0 ? szcStandardDirtyEMLMVPARB
                                                             : cStandardDirtyEMLMVP,
                                  cStandardVP2Declaration);
            static VertexProgram* lsemlmvp =
                new VertexProgram(usearbvertexprograms != 0 ? szszcStandardDirtyLSEMLMVPARB
                                                             : cStandardDirtyLSEMLMVP,
                                  cStandardVP2Declaration);
            VertexProgram* pVP = (nDirtWorldspace == 1) ? emlmvp : lsemlmvp;

            GLRender::Enable(Aurora::kCapVertexProgram);
            pVP->Enable(part, true);
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);

            GLRender::SetVertexShaderConstant(15, 1.0f, 0.0f, 1.0f, 0.0f);
            GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);

            if (g_ForceSight != 0)
            {
                SetupForceSightShader(pGob, nFormula + GLRender::kPSDesatNoiseEMLMSubtract, nFormula + GLRender::kPSDesatNoiseEMLMSubtract,
                                      part->m_pMaterial->Textures(0).m_pObject,
                                      part->m_pMaterial->Textures(1).m_pObject,
                                      part->m_pMaterial->Textures(5).m_pObject,
                                      GLRender::m_pDirtyTexture[nDirtTexture], false);
            }
            else if (pGob != 0 && pGob->IsIlluminationEnable())
            {
                GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
                pGob->GetIlluminationColor(color.r, color.g, color.b);
                GLRender::m_PerInstanceIllumination = color;
                GLRender::EnablePixelShaders(nFormula + GLRender::kPSIllumNoiseEMLMSubtract,
                                                  part->m_pMaterial->Textures(0).m_pObject,
                                                  part->m_pMaterial->Textures(1).m_pObject,
                                                  part->m_pMaterial->Textures(5).m_pObject,
                                                  GLRender::m_pDirtyTexture[nDirtTexture]);
            }
            else
            {
                GLRender::EnablePixelShaders(nFormula + GLRender::kPSNoiseEMLMSubtract,
                                                  part->m_pMaterial->Textures(0).m_pObject,
                                                  part->m_pMaterial->Textures(1).m_pObject,
                                                  part->m_pMaterial->Textures(5).m_pObject,
                                                  GLRender::m_pDirtyTexture[nDirtTexture]);
            }
        }
        else
        {
// Arm B: env map only.
            static VertexProgram* emvp =
                new VertexProgram(usearbvertexprograms != 0 ? szcStandardDirtyEMVPARB
                                                             : cStandardDirtyEMVP,
                                  cStandardVP2Declaration);
            static VertexProgram* lsemvp =
                new VertexProgram(usearbvertexprograms != 0 ? szcStandardDirtyLSEMVPARB
                                                             : cStandardDirtyLSEMVP,
                                  cStandardVP2Declaration);
            VertexProgram* pVP = (nDirtWorldspace == 1) ? emvp : lsemvp;

            GLRender::Enable(Aurora::kCapVertexProgram);
            pVP->Enable(part, true);

            GLRender::SetVertexShaderConstant(15, 1.0f, 0.0f, 1.0f, 0.0f);
            GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);

            if (pGob != 0 && pGob->m_texWatch.m_pObject != 0)
            {
                if (g_ForceSight != 0)
                {
                    SetupForceSightShader(pGob, nFormula + GLRender::kPSDesatNoiseEMSubtract, nFormula + GLRender::kPSDesatNoiseEMSubtract,
                                          part->m_pMaterial->Textures(0).m_pObject,
                                          pGob->m_texWatch.m_pObject,
                                          GLRender::m_pDirtyTexture[nDirtTexture], 0, false);
                }
                else if (pGob->IsIlluminationEnable())
                {
                    GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
                    pGob->GetIlluminationColor(color.r, color.g, color.b);
                    GLRender::m_PerInstanceIllumination = color;
                    GLRender::EnablePixelShaders(nFormula + GLRender::kPSIllumNoiseEMSubtract,
                                                      part->m_pMaterial->Textures(0).m_pObject,
                                                      pGob->m_texWatch.m_pObject,
                                                      GLRender::m_pDirtyTexture[nDirtTexture], 0);
                }
                else
                {
                    GLRender::EnablePixelShaders(nFormula + GLRender::kPSNoiseEMSubtract,
                                                      part->m_pMaterial->Textures(0).m_pObject,
                                                      pGob->m_texWatch.m_pObject,
                                                      GLRender::m_pDirtyTexture[nDirtTexture], 0);
                }
            }
            else
            {
                if (g_ForceSight != 0)
                {
                    SetupForceSightShader(pGob, nFormula + GLRender::kPSDesatNoiseEMSubtract, nFormula + GLRender::kPSDesatNoiseEMSubtract,
                                          part->m_pMaterial->Textures(0).m_pObject,
                                          part->m_pMaterial->Textures(5).m_pObject,
                                          GLRender::m_pDirtyTexture[nDirtTexture], 0, false);
                }
                else if (pGob != 0 && pGob->IsIlluminationEnable())
                {
                    GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
                    pGob->GetIlluminationColor(color.r, color.g, color.b);
                    GLRender::m_PerInstanceIllumination = color;
                    GLRender::EnablePixelShaders(nFormula + GLRender::kPSIllumNoiseEMSubtract,
                                                      part->m_pMaterial->Textures(0).m_pObject,
                                                      part->m_pMaterial->Textures(5).m_pObject,
                                                      GLRender::m_pDirtyTexture[nDirtTexture], 0);
                }
                else
                {
                    GLRender::EnablePixelShaders(nFormula + GLRender::kPSNoiseEMSubtract,
                                                      part->m_pMaterial->Textures(0).m_pObject,
                                                      part->m_pMaterial->Textures(5).m_pObject,
                                                      GLRender::m_pDirtyTexture[nDirtTexture], 0);
                }
            }
        }
    }
    else
    {
        MdlNodeTriMesh* node = part->m_pNode->AsMdlNodeTriMesh();

        if (node->m_bHasLightmap && enablelightmap != 0)
        {
// Arm C: light map only.
            static VertexProgram* lmvp =
                new VertexProgram(usearbvertexprograms != 0 ? szcStandardDirtyLMVPARB
                                                             : cStandardDirtyLMVP,
                                  cStandardVP2Declaration);
            static VertexProgram* lslmvp =
                new VertexProgram(usearbvertexprograms != 0 ? szcStandardDirtyLSLMVPARB
                                                             : cStandardDirtyLSLMVP,
                                  cStandardVP2Declaration);
            VertexProgram* pVP = (nDirtWorldspace == 1) ? lmvp : lslmvp;

            GLRender::Enable(Aurora::kCapVertexProgram);
            pVP->Enable(part, true);
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);

            GLRender::SetVertexShaderConstant(15, 1.0f, 0.0f, 1.0f, 0.0f);
            GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);

            if (g_ForceSight != 0)
            {
                SetupForceSightShader(pGob, nFormula + GLRender::kPSDesatNoiseLMSubtract, nFormula + GLRender::kPSDesatNoiseLMSubtract,
                                      part->m_pMaterial->Textures(0).m_pObject,
                                      part->m_pMaterial->Textures(1).m_pObject,
                                      GLRender::m_pDirtyTexture[nDirtTexture], 0, false);
            }
            else if (pGob != 0 && pGob->IsIlluminationEnable())
            {
                GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
                pGob->GetIlluminationColor(color.r, color.g, color.b);
                GLRender::m_PerInstanceIllumination = color;
                GLRender::EnablePixelShaders(nFormula + GLRender::kPSIllumNoiseLMSubtract,
                                                  part->m_pMaterial->Textures(0).m_pObject,
                                                  part->m_pMaterial->Textures(1).m_pObject,
                                                  GLRender::m_pDirtyTexture[nDirtTexture], 0);
            }
            else
            {
                GLRender::EnablePixelShaders(nFormula + GLRender::kPSNoiseLMSubtract,
                                                  part->m_pMaterial->Textures(0).m_pObject,
                                                  part->m_pMaterial->Textures(1).m_pObject,
                                                  GLRender::m_pDirtyTexture[nDirtTexture], 0);
            }
        }
        else
        {
// Arm D: neither.
            static VertexProgram* plainvp =
                new VertexProgram(usearbvertexprograms != 0 ? szcStandardDirtyVPARB
                                                             : cStandardDirtyVP,
                                  cStandardVPDeclaration);
            static VertexProgram* plainlsvp =
                new VertexProgram(usearbvertexprograms != 0 ? szcStandardDirtyLSVPARB
                                                             : cStandardDirtyLSVP,
                                  cStandardVPDeclaration);
            VertexProgram* pVP = (nDirtWorldspace == 1) ? plainvp : plainlsvp;

            GLRender::Enable(Aurora::kCapVertexProgram);
            pVP->Enable(part, true);

            GLRender::SetVertexShaderConstant(15, 1.0f, 0.0f, 1.0f, 0.0f);
            GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);

            if (g_ForceSight != 0)
            {
                SetupForceSightShader(pGob, nFormula + GLRender::kPSDesatNoiseSubtract, nFormula + GLRender::kPSDesatNoiseSubtract,
                                      part->m_pMaterial->Textures(0).m_pObject,
                                      GLRender::m_pDirtyTexture[nDirtTexture], 0, 0, false);
            }
            else if (pGob != 0 && pGob->IsIlluminationEnable())
            {
                GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
                pGob->GetIlluminationColor(color.r, color.g, color.b);
                GLRender::m_PerInstanceIllumination = color;
                GLRender::EnablePixelShaders(nFormula + GLRender::kPSIllumNoiseSubtract,
                                                  part->m_pMaterial->Textures(0).m_pObject,
                                                  GLRender::m_pDirtyTexture[nDirtTexture], 0, 0);
            }
            else
            {
                GLRender::EnablePixelShaders(nFormula + GLRender::kPSNoiseSubtract,
                                                  part->m_pMaterial->Textures(0).m_pObject,
                                                  GLRender::m_pDirtyTexture[nDirtTexture], 0, 0);
            }
        }
    }

// The shared epilogue puts every unit back to how it was.
    GLRender::SetVertexShaderConstant(28, 0.5f, 0.25f, 0.125f, 0.0675f);
    RenderFlat(vertices);
    GLRender::Disable(Aurora::kCapVertexProgram);
    GLRender::ActivateTextureStage(1);
    GLRender::DisableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);
    GLRender::pfuncEnablePixelShaders(g_ForceSight == 0 ? GLRender::kPSMultiTextureOff : GLRender::kPSDesatOff, 0, 0, 0, 0);
}
#endif

// Renders environment maps through the one-pass pixel-shader path, else the two-pass texture-gen
// path.
void RenderEnvironmentMapped(VertexPrimitiveFlat* vertices, bool bParam2, bool bParam3)
{
    K2_UNUSED(bParam2);
#if KOTOR1  // K1: cube maps through the camera texture matrix; no force sight or illumination
    if (!enablerenderenv || !enablerender)
        return;

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    Gob* pGob = part->m_pGob;

    if (!enableenvmap || AurTextureEnvMapDisabled())
    {
        int nFormat = part->m_pMaterial->Textures(0).m_pObject->GetCompressionFormat();
        if (nFormat != 7 && nFormat != 8)
        {
            RenderFlat(vertices);
            return;
        }
    }

    float fAlpha = part->m_fOpacity;
    CAurTexture* pEnvMap = 0;
    if (pGob != 0)
    {
        pEnvMap = pGob->m_texWatch.m_pObject;
        if (pGob->m_nColorShifting != 0)
            fAlpha *= pGob->m_fColorShiftAmount;
    }
    if (pEnvMap == 0)
        pEnvMap = part->m_pMaterial->Textures(5).m_pObject;

    if (enableonepassenvmap && AurOnePassEnvMapAvailable())
    {
        GLRender::Disable(Aurora::kCapAlphaTest);

        if (bParam3 && AurATIValidate())
            GLRender::EnablePixelShaders(GLRender::kPSEnvMapFog, part->m_pMaterial->Textures(0).m_pObject,
                                              pEnvMap, 0, 0);
        else
            GLRender::EnablePixelShaders(GLRender::kPSEnvMapCube, part->m_pMaterial->Textures(0).m_pObject,
                                              pEnvMap, 0, 0);
        DoEnvMapTransform(pEnvMap, 1);

        Vector vWhite(1.0f, 1.0f, 1.0f);
        GLRender::pfuncSetPixelShaderAmbientColor(vWhite, fAlpha);

        RenderFlat(vertices);
        GLRender::pfuncEnablePixelShaders(GLRender::kPSMultiTextureOff, 0, 0, 0, 0);
        UndoEnvMapTransform(pEnvMap, 1);

        GLRender::SetActiveTexture(1);
        if (AurCubeMapAvailable())
            GLRender::Disable(Aurora::kCapTextureCubeMap);

        GLRender::SetActiveTexture(0);

        GLRender::Enable(Aurora::kCapAlphaTest);
        return;
    }

    GLRender::Disable(Aurora::kCapAlphaTest);

    if (environmentmapdest != 0)
    {
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
        RenderFlat(vertices);
        GLRender::SetBlendFunc(Aurora::kBlendInvDstAlpha, Aurora::kBlendOne);
        DoEnvMapTransform(pEnvMap, 0);
        pEnvMap->Bind();

        if (pEnvMap->IsCubeMap())
        {
            GLRender::Enable(Aurora::kCapTexGenS);
            GLRender::Enable(Aurora::kCapTexGenT);
            GLRender::Enable(Aurora::kCapTexGenR);
        }
        else
        {
            GLRender::SetTextureCoordGenerationState(Aurora::kTexCoordGenSphereMap);
            GLRender::Enable(Aurora::kCapTexGenS);
            GLRender::Enable(Aurora::kCapTexGenT);
        }
        UndoEnvMapTransform(pEnvMap, 0);
        RenderFlat(vertices);

        if (part->m_pGob == 0)
            part->m_pMaterial->BindTexture0();
    }
    else
    {
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        DoEnvMapTransform(pEnvMap, 0);
        pEnvMap->Bind();

        if (pEnvMap->IsCubeMap())
        {
            GLRender::Enable(Aurora::kCapTexGenS);
            GLRender::Enable(Aurora::kCapTexGenT);
            GLRender::Enable(Aurora::kCapTexGenR);
        }
        else
        {
            GLRender::SetTextureCoordGenerationState(Aurora::kTexCoordGenSphereMap);
            GLRender::Enable(Aurora::kCapTexGenS);
            GLRender::Enable(Aurora::kCapTexGenT);
        }
        RenderFlat(vertices);
        UndoEnvMapTransform(pEnvMap, 0);

        GLRender::Disable(Aurora::kCapTexGenS);
        GLRender::Disable(Aurora::kCapTexGenT);
        GLRender::Disable(Aurora::kCapTexGenR);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        part->m_pMaterial->BindTexture0();
        RenderFlat(vertices);
    }

    if (AurCubeMapAvailable())
        GLRender::BindTexture(Aurora::kCapTextureCubeMap, 0);

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    GLRender::Enable(Aurora::kCapAlphaTest);

    GLRender::SetActiveTexture(1);
    GLRender::Disable(Aurora::kCapTexGenS);
    GLRender::Disable(Aurora::kCapTexGenT);
    GLRender::Disable(Aurora::kCapTexGenR);
    if (AurCubeMapAvailable())
        GLRender::Disable(Aurora::kCapTextureCubeMap);

    GLRender::SetActiveTexture(0);
#else
    if (!enablerenderenv || !enablerender)
        return;

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    Gob* pGob = part->m_pGob;

    if (!enableenvmap || AurTextureEnvMapDisabled())
    {
        int nFormat = part->m_pMaterial->Textures(0).m_pObject->GetCompressionFormat();
        if (nFormat != 7 && nFormat != 8)
        {
            RenderFlat(vertices);
            return;
        }
    }

    float fAlpha = part->m_fOpacity;
    CAurTexture* pEnvMap = 0;
    if (pGob != 0)
    {
        pEnvMap = pGob->m_texWatch.m_pObject;
        if (pGob->m_nColorShifting != 0)
            fAlpha *= pGob->m_fColorShiftAmount;
    }
    if (pEnvMap == 0)
        pEnvMap = part->m_pMaterial->Textures(5).m_pObject;

    if (enableonepassenvmap && AurOnePassEnvMapAvailable())
    {
        GLRender::Disable(Aurora::kCapAlphaTest);

        if (bParam3 && AurATIValidate())
        {
            if (g_ForceSight != 0)
            {
                SetupForceSightShader(pGob, GLRender::kPSFGlowEM, GLRender::kPSDesatEM, part->m_pMaterial->Textures(0).m_pObject,
                                      pEnvMap, 0, 0, false);
            }
            else if (pGob != 0 && pGob->IsIlluminationEnable())
            {
                GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
                pGob->GetIlluminationColor(color.r, color.g, color.b);
                GLRender::m_PerInstanceIllumination = color;
                GLRender::EnablePixelShaders(GLRender::kPSIllumEM, part->m_pMaterial->Textures(0).m_pObject,
                                                  pEnvMap, 0, 0);
            }
            else
            {
                GLRender::EnablePixelShaders(GLRender::kPSEnvMapFog, part->m_pMaterial->Textures(0).m_pObject,
                                                  pEnvMap, 0, 0);
            }
        }
        else if (g_ForceSight != 0)
        {
            SetupForceSightShader(pGob, GLRender::kPSFGlowEM, GLRender::kPSDesatEM, part->m_pMaterial->Textures(0).m_pObject,
                                  pEnvMap, 0, 0, false);
        }
        else if (pGob != 0 && pGob->IsIlluminationEnable())
        {
            GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
            pGob->GetIlluminationColor(color.r, color.g, color.b);
            GLRender::m_PerInstanceIllumination = color;
            GLRender::EnablePixelShaders(GLRender::kPSIllumEM, part->m_pMaterial->Textures(0).m_pObject,
                                              pEnvMap, 0, 0);
        }
        else
        {
            GLRender::EnablePixelShaders(GLRender::kPSEnvMapCube, part->m_pMaterial->Textures(0).m_pObject,
                                              pEnvMap, 0, 0);
        }

        Vector vWhite(1.0f, 1.0f, 1.0f);
        if (g_ForceSight == 0)
            GLRender::pfuncSetPixelShaderAmbientColor(vWhite, fAlpha);

        RenderFlat(vertices);
        GLRender::pfuncEnablePixelShaders(g_ForceSight == 0 ? GLRender::kPSMultiTextureOff : GLRender::kPSDesatOff, 0, 0, 0, 0);

        GLRender::SetActiveTexture(1);
        if (AurCubeMapAvailable())
            GLRender::Disable(Aurora::kCapTextureCubeMap);

        GLRender::SetActiveTexture(0);

        GLRender::Enable(Aurora::kCapAlphaTest);
        return;
    }

    GLRender::Disable(Aurora::kCapAlphaTest);

    if (environmentmapdest != 0)
    {
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
        RenderFlat(vertices);
        GLRender::SetBlendFunc(Aurora::kBlendInvDstAlpha, Aurora::kBlendOne);
        pEnvMap->Bind();

        if (pEnvMap->IsCubeMap())
        {
            GLRender::SetTextureCoordGenerationState(Aurora::kTexCoordGenReflectionMap);
            GLRender::Enable(Aurora::kCapTexGenS);
            GLRender::Enable(Aurora::kCapTexGenT);
            GLRender::Enable(Aurora::kCapTexGenR);
        }
        else
        {
            GLRender::SetTextureCoordGenerationState(Aurora::kTexCoordGenSphereMap);
            GLRender::Enable(Aurora::kCapTexGenS);
            GLRender::Enable(Aurora::kCapTexGenT);
        }
        RenderFlat(vertices);

        if (part->m_pGob == 0)
            part->m_pMaterial->BindTexture0();
    }
    else
    {
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        pEnvMap->Bind();

        if (pEnvMap->IsCubeMap())
        {
            GLRender::SetTextureCoordGenerationState(Aurora::kTexCoordGenReflectionMap);
            GLRender::Enable(Aurora::kCapTexGenS);
            GLRender::Enable(Aurora::kCapTexGenT);
            GLRender::Enable(Aurora::kCapTexGenR);
        }
        else
        {
            GLRender::SetTextureCoordGenerationState(Aurora::kTexCoordGenSphereMap);
            GLRender::Enable(Aurora::kCapTexGenS);
            GLRender::Enable(Aurora::kCapTexGenT);
        }
        RenderFlat(vertices);

        GLRender::Disable(Aurora::kCapTexGenS);
        GLRender::Disable(Aurora::kCapTexGenT);
        GLRender::Disable(Aurora::kCapTexGenR);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        part->m_pMaterial->BindTexture0();
        RenderFlat(vertices);
    }

    if (AurCubeMapAvailable())
        GLRender::BindTexture(Aurora::kCapTextureCubeMap, 0);

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    GLRender::Enable(Aurora::kCapAlphaTest);

    GLRender::SetActiveTexture(1);
    GLRender::Disable(Aurora::kCapTexGenS);
    GLRender::Disable(Aurora::kCapTexGenT);
    GLRender::Disable(Aurora::kCapTexGenR);
    if (AurCubeMapAvailable())
        GLRender::Disable(Aurora::kCapTextureCubeMap);

    GLRender::SetActiveTexture(0);
#endif
}

#if KOTOR1
void DoEnvMapTransform(CAurTexture* pTexture, unsigned int nStage)
{
    if (AurCubeMapAvailable() && pTexture->IsCubeMap())
    {
        GLRender::SetActiveTexture(nStage);
        GLRender::SetMatrixMode(Aurora::kMatrixTexture);
        ASLgl::glPushMatrix();
        float aMatrix[16];
        if (CurrentCamera != 0)
            MakeMatrix4x4(aMatrix, g_vZero, CurrentCamera->m_qOrientation);
        else
            MakeMatrix4x4(aMatrix, g_vZero, Quaternion());
        ASLgl::glMultMatrixf(aMatrix);
        GLRender::SetMatrixMode(Aurora::kMatrixModelView2);
        GLRender::SetActiveTexture(0);
    }
}
#endif

// Environment map plus lightmap (NV2x-class cards).
void RenderEMLM(VertexPrimitiveFlat* vertices)
{
#if KOTOR1  // K1: env map through the stage-2 texture matrix and different shader arguments
    if (!renderemlm)
        return;
    if (!enablerenderenv)
        return;
    if (!enablerender)
        return;
    if (!AurNV2xLevelShadersAvailable())
        return;

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    Gob* pGob = part->m_pGob;

    if (!enableenvmap || AurTextureEnvMapDisabled())
    {
        int nFormat = part->m_pMaterial->Textures(0).m_pObject->GetCompressionFormat();
        if (nFormat != 7 && nFormat != 8)
        {
            RenderFlat(vertices);
            return;
        }
    }

    float fAlpha = part->m_fOpacity;
    CAurTexture* pEnvMap = 0;
    if (pGob != 0)
    {
        pEnvMap = pGob->m_texWatch.m_pObject;
        if (pGob->m_nColorShifting != 0)
            fAlpha *= pGob->m_fColorShiftAmount;
    }
    if (pEnvMap == 0)
        pEnvMap = part->m_pMaterial->Textures(5).m_pObject;

    if (pEnvMap != 0 && GetTextureBasicHash(pEnvMap) == kTextureHashCM_M26mg)
    {
        CAurTexture* pTexture = part->m_pMaterial->Textures(0).m_pObject;
        GLRender::pfuncEnablePixelShaders(GLRender::kPSDefault, pTexture, 0, 0, 0);
        RenderFlat(vertices);
        return;
    }

    GLRender::Disable(Aurora::kCapAlphaTest);
    GLRender::ActivateTextureStage(1);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);

    CAurTexture* pTexture0 = part->m_pMaterial->Textures(0).m_pObject;
    CAurTexture* pTexture1 = part->m_pMaterial->Textures(1).m_pObject;
    GLRender::pfuncEnablePixelShaders(GLRender::kPSEnvMapLightmap, pTexture0, pEnvMap, pTexture1, 0);
    DoEnvMapTransform(pEnvMap, 2);

    Vector vWhite(1.0f, 1.0f, 1.0f);
    GLRender::pfuncSetPixelShaderAmbientColor(vWhite, fAlpha);

    RenderFlat(vertices);
    UndoEnvMapTransform(pEnvMap, 2);

    GLRender::pfuncEnablePixelShaders(GLRender::kPSEnvMapLightmapOff, 0, 0, 0, 0);

    GLRender::ActivateTextureStage(1);
    GLRender::DisableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);
    GLRender::Enable(Aurora::kCapAlphaTest);

    GLRender::SetActiveTexture(1);
    GLRender::Disable(Aurora::kCapTextureCubeMap);

    GLRender::SetActiveTexture(0);
#else
    if (!renderemlm)
        return;
    if (!enablerenderenv)
        return;
    if (!enablerender)
        return;
    if (!AurNV2xLevelShadersAvailable())
        return;

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    Gob* pGob = part->m_pGob;

// Only a texture with compression format 7 or 8 can carry this pass.
    if (!enableenvmap || AurTextureEnvMapDisabled())
    {
        int nFormat = part->m_pMaterial->Textures(0).m_pObject->GetCompressionFormat();
        if (nFormat != 7 && nFormat != 8)
        {
            RenderFlat(vertices);
            return;
        }
    }

    float fAlpha = part->m_fOpacity;
    CAurTexture* pEnvMap = 0;
    if (pGob != 0)
    {
        pEnvMap = pGob->m_texWatch.m_pObject;
        if (pGob->m_nColorShifting != 0)
            fAlpha *= pGob->m_fColorShiftAmount;
    }
    if (pEnvMap == 0)
        pEnvMap = part->m_pMaterial->Textures(5).m_pObject;

    GLRender::Disable(Aurora::kCapAlphaTest);
    GLRender::ActivateTextureStage(1);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);

    CAurTexture* pTexture0 = part->m_pMaterial->Textures(0).m_pObject;
    CAurTexture* pTexture1 = part->m_pMaterial->Textures(1).m_pObject;
    if (g_ForceSight)
    {
        SetupForceSightShader(pGob, GLRender::kPSFGlowEMLM, GLRender::kPSDesatEMLM, pTexture0, pTexture1, pEnvMap, 0, false);
    }
    else
    {
        GLRender::pfuncEnablePixelShaders(GLRender::kPSEnvMapLightmap, pTexture0, pTexture1, pEnvMap, 0);
    }

    Vector vWhite(1.0f, 1.0f, 1.0f);
    if (g_ForceSight == 0)
        GLRender::pfuncSetPixelShaderAmbientColor(vWhite, fAlpha);

    RenderFlat(vertices);

    GLRender::pfuncEnablePixelShaders(g_ForceSight == 0 ? GLRender::kPSEnvMapLightmapOff : GLRender::kPSDesatOff, 0, 0, 0, 0);

    GLRender::ActivateTextureStage(1);
    GLRender::DisableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);
    GLRender::Enable(Aurora::kCapAlphaTest);

    GLRender::SetActiveTexture(1);
    GLRender::Disable(Aurora::kCapTextureCubeMap);

    GLRender::SetActiveTexture(0);
#endif
}

void RenderNV1xEMLM(VertexPrimitiveFlat* vertices)
{
    if (!AurNV1xLevelShadersAvailable())
        return;

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    if (part->m_pGob != 0)
        return;

    if (currentscene == 0 ||
        part->m_pMaterial->Textures(0).m_pObject->IsNull() ||
        part->m_pMaterial->Textures(1).m_pObject->IsNull() ||
        part->m_pMaterial->Textures(5).m_pObject->IsNull())
    {
        RenderFlat(vertices);
        return;
    }

    GLRender::Disable(Aurora::kCapAlphaTest);
    GLRender::Disable(Aurora::kCapVertexProgram);

    GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
    GLRender::ActivateTextureStage(1);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);

    CAurTexture* pTex0 = part->m_pMaterial->Textures(0).m_pObject;
    CAurTexture* pTex1 = part->m_pMaterial->Textures(1).m_pObject;
    GLRender::pfuncEnablePixelShaders(GLRender::kPSLightmap, pTex0, pTex1, 0, 0);
    RenderFlat(vertices);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSMultiTextureOff, 0, 0, 0, 0);

    GLRender::ActivateTextureStage(1);
    GLRender::DisableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);
    GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendOne);

    CAurTexture* pTexB = part->m_pMaterial->Textures(0).m_pObject;
    CAurTexture* pEnvTex = part->m_pMaterial->Textures(5).m_pObject;
    GLRender::pfuncEnablePixelShaders(GLRender::kPSEnvMapLightmapNV1x, pTexB, pEnvTex, 0, 0);
#if KOTOR1  // K1: the env map goes through the stage-1 texture matrix
    DoEnvMapTransform(part->m_pMaterial->Textures(5).m_pObject, 1);
#endif

    Vector vWhite(1.0f, 1.0f, 1.0f);
    GLRender::pfuncSetPixelShaderAmbientColor(vWhite, 1.0f);

    RenderFlat(vertices);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSMultiTextureOff, 0, 0, 0, 0);

    GLRender::Disable(Aurora::kCapTexGenS);
    GLRender::Disable(Aurora::kCapTexGenT);
    GLRender::Disable(Aurora::kCapTexGenR);
#if KOTOR1
    UndoEnvMapTransform(part->m_pMaterial->Textures(5).m_pObject, 1);
#endif
    GLRender::Enable(Aurora::kCapAlphaTest);
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
}

void RenderDiffuseBumpMappedPass(VertexPrimitiveFlat* vertices)
{
    if (!enablerender)
        return;

    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    Part* part = vertices->m_pPart;
    MdlNodeTriMesh* node = (part->AsPartTriMesh() != 0) ? static_cast<MdlNodeTriMesh*>(part->m_pNode) : 0;

    Vector vDiffuse;
    Vector vSpec;
    if (node != 0)
    {
        vSpec = part->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
        vDiffuse = node->m_vDiffuse;
        float fDiffuseMag = magnitude(vDiffuse);
        float fSpecMag = 0.0f;
        if (bumpspecular != 0 && part->m_pMaterial->BumpMapIsSpecular())
            fSpecMag = magnitude(vSpec);
        vDiffuse = vDiffuse * fDiffuseMag / (fDiffuseMag + fSpecMag);
    }

    static VertexProgram* bumpmapvp = new VertexProgram(cBumpMapVP, cBumpMapVPDeclaration);
    bumpmapvp->Enable(part, false);

    GLRender::Enable(Aurora::kCapVertexProgram);
    GLRender::SetVertexShaderConstant(17, 1.0f, -1.0f, 0.0f, 0.0f);
    GLRender::Enable(Aurora::kCapFog);
    GLRender::SetFogMode(Aurora::kFogLinear);
    GLRender::SetFogModef(Aurora::kCapFogStart, 0.0f);
    GLRender::SetFogModef(Aurora::kCapFogEnd, 1.0f);
    Vector vFog;
    GLRender::SetFogModev(Aurora::kCapFogColor, vFog);

    List<PartLight*> bumpLights(
        (currentscene->m_pLightManager)
            ->GetBumpMapLights());

    Vector& vAmbient = currentscene->m_ambient;
    GLRender::pfuncSetPixelShaderAmbientColor(vAmbient, 1.0f);

    ASLgl::glPushClientAttrib(2);
    GLRender::EnableClientState(Aurora::kClientStateAttrib5);
    GLRender::EnableClientState(Aurora::kClientStateAttrib12);
    GLRender::EnableClientState(Aurora::kClientStateAttrib13);
    GLRender::EnableClientState(Aurora::kClientStateAttrib14);
    GLRender::EnableClientState(Aurora::kClientStateAttrib15);
    GLRender::DisableClientState(Aurora::kClientStateNormal);
    GLRender::DisableClientState(Aurora::kClientStateColor);

    GLRender::EnablePixelShaders(GLRender::kPSDiffuseBumpPass, part->m_pMaterial->Textures(4).m_pObject,
                                      currentscene->m_pNormalizationCubeMap.m_pObject, 0, 0);

    for (int k = 0; k < bumpLights.m_count; k++)
    {
        Vector vLight = bumpLights.m_pData[k]->m_vWorldPosition;
        PartLight* pLight = bumpLights.m_pData[k];
        float fRadius = pLight->m_fLightRadius;

        {
            Quaternion qInv = -part->m_qLocalOrientation;
            vLight = qInv * (vLight - part->m_vLocalPosition);
        }

        vertices->UpdateLightVectors(vLight);
        vertices->UpdateFogValues(vLight, fRadius);

        Vector vScaled = vDiffuse * diffuseintensity;
        Vector vColor(vScaled.x * pLight->m_vLightColour.x, vScaled.y * pLight->m_vLightColour.y,
                      vScaled.z * pLight->m_vLightColour.z);
        GLRender::pfuncSetBumpLightColor(vColor, 1.0f);

        GLRender::SetBlendFunc(Aurora::kBlendOne, k == 0 ? Aurora::kBlendZero : Aurora::kBlendOne);
        RenderFlat(vertices);
    }

    GLRender::DisableClientState(Aurora::kClientStateAttrib5);
    GLRender::DisableClientState(Aurora::kClientStateAttrib12);
    GLRender::DisableClientState(Aurora::kClientStateAttrib13);
    GLRender::DisableClientState(Aurora::kClientStateAttrib14);
    GLRender::DisableClientState(Aurora::kClientStateAttrib15);
    GLRender::EnableClientState(Aurora::kClientStateNormal);
    GLRender::EnableClientState(Aurora::kClientStateColor);
    ASLgl::glPopClientAttrib();

    currentscene->DoFog();
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    GLRender::Disable(Aurora::kCapVertexProgram);
}

void RenderSpecularBumpMappedPass(VertexPrimitiveFlat* vertices)
{
    if (!enablerender)
        return;

    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    K2_ASSUME(part != 0);   // the primitive's owning trimesh: every primitive is built with it
    MdlNodeTriMesh* node = (part != 0) ? static_cast<MdlNodeTriMesh*>(part->m_pNode) : 0;

    Vector vSpec;
    Vector vDiffuse;
    vSpec = part->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
    if (node != 0)
    {
        vDiffuse = node->m_vDiffuse;
        float fDiffuseMag = magnitude(vDiffuse);
        float fSpecMag = magnitude(vSpec);
        vSpec = vDiffuse * fSpecMag / (fDiffuseMag + fSpecMag);
    }

    static VertexProgram* bumpmapvp = new VertexProgram(cBumpMapVP, cBumpMapVPDeclaration);
    bumpmapvp->Enable(part, false);

    GLRender::Enable(Aurora::kCapVertexProgram);
    GLRender::SetVertexShaderConstant(17, 1.0f, -1.0f, 0.0f, 0.0f);

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);

    GLRender::Enable(Aurora::kCapFog);
    GLRender::SetFogMode(Aurora::kFogLinear);
    GLRender::SetFogModef(Aurora::kCapFogStart, 0.0f);
    GLRender::SetFogModef(Aurora::kCapFogEnd, 1.0f);
    Vector vFog;
    GLRender::SetFogModev(Aurora::kCapFogColor, vFog);

    List<PartLight*> bumpLights(
        (currentscene->m_pLightManager)
            ->GetBumpMapLights());

    ASLgl::glPushClientAttrib(2);
    GLRender::EnableClientState(Aurora::kClientStateAttrib5);
    GLRender::EnableClientState(Aurora::kClientStateAttrib12);
    GLRender::EnableClientState(Aurora::kClientStateAttrib13);
    GLRender::EnableClientState(Aurora::kClientStateAttrib14);
    GLRender::EnableClientState(Aurora::kClientStateAttrib15);
    GLRender::DisableClientState(Aurora::kClientStateNormal);
    GLRender::DisableClientState(Aurora::kClientStateColor);

    GLRender::EnablePixelShaders(GLRender::kPSSpecularBumpPass, part->m_pMaterial->Textures(0).m_pObject,
                                      part->m_pMaterial->Textures(4).m_pObject, 0,
                                      currentscene->m_pNormalizationCubeMap.m_pObject);

    for (int k = 0; k < bumpLights.m_count; k++)
    {
        Vector vLight = bumpLights.m_pData[k]->m_vWorldPosition;
        Vector vCam = CurrentCamera->m_vPosition;
        float fRadius = bumpLights.m_pData[k]->m_fLightRadius;

        {
            Quaternion qInv = -part->m_qLocalOrientation;
            vLight = qInv * (vLight - part->m_vLocalPosition);
        }
        {
            Quaternion qInverse = -part->m_qLocalOrientation;
            vCam = qInverse * (vCam - part->m_vLocalPosition);
        }

        vertices->UpdateHalfAngleVectors(vLight, vCam);
        vertices->UpdateFogValues(vLight, fRadius);

        PartLight* pLight = bumpLights.m_pData[k];
        Vector vScaled = vSpec * specularintensity
                         * part->m_pMaterial->Textures(4).m_pObject->GetBumpIntensity();
        Vector vColor(vScaled.x * pLight->m_vLightColour.x, vScaled.y * pLight->m_vLightColour.y,
                      vScaled.z * pLight->m_vLightColour.z);
        GLRender::pfuncSetBumpLightColor(vColor, 1.0f);

        RenderFlat(vertices);
    }

    GLRender::DisableClientState(Aurora::kClientStateAttrib5);
    GLRender::DisableClientState(Aurora::kClientStateAttrib12);
    GLRender::DisableClientState(Aurora::kClientStateAttrib13);
    GLRender::DisableClientState(Aurora::kClientStateAttrib14);
    GLRender::DisableClientState(Aurora::kClientStateAttrib15);
    GLRender::EnableClientState(Aurora::kClientStateNormal);
    GLRender::EnableClientState(Aurora::kClientStateColor);
    ASLgl::glPopClientAttrib();

    currentscene->DoFog();
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    GLRender::Disable(Aurora::kCapVertexProgram);
}

void RenderFlatNonTextured(VertexPrimitiveFlat* vertices)
{
    if (!enablerender)
        return;

    GLRender::DisableClientState(Aurora::kClientStateTexCoord);
    GLRender::Disable(Aurora::kCapTexture2D);
    RenderFlat(vertices);
    GLRender::Enable(Aurora::kCapTexture2D);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);
}

void RenderFlatDecal(VertexPrimitiveFlat* vertices)
{
    if (!enablerender)
        return;

    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    vertices->m_pPart->m_pMaterial->BindTexture0();
    CAurTexture* pTexture = vertices->m_pPart->m_pMaterial->Textures(0).m_pObject;
    GLRender::pfuncEnablePixelShaders(GLRender::kPSDecal, pTexture, 0, 0, 0);

    GLRender::ActivateTextureStage(0);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);
    GLRender::EnableClientState(Aurora::kClientStateVertex);
    GLRender::DisableClientState(Aurora::kClientStateNormal);
    GLRender::DisableClientState(Aurora::kClientStateColor);
    RenderFlat(vertices);
    GLRender::EnableClientState(Aurora::kClientStateNormal);
    GLRender::EnableClientState(Aurora::kClientStateColor);
}

void RenderBumpyShiny(VertexPrimitiveFlat* vertices)
{
    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();

// Built before the attrib pair, because the tail below re-enables it.
    static VertexProgram* standardvp = new VertexProgram(
        usearbvertexprograms != 0 ? szStandardVPARB : cStandardVP, cStandardVPDeclaration);

    ASLgl::glPushAttrib(GL_LIGHTING_BIT | GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT);
    GLRender::Enable(Aurora::kCapBlend);

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    GLRender::Disable(Aurora::kCapAlphaTest);
    GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);

    GLRender::EnableClientState(Aurora::kClientStateAttrib12);
    GLRender::EnableClientState(Aurora::kClientStateAttrib13);
    GLRender::EnableClientState(Aurora::kClientStateAttrib14);
    GLRender::DisableClientState(Aurora::kClientStateNormal);

    static VertexProgram* bumpyshinyvp =
        new VertexProgram(cBumpyShinyVP, cBumpyShinyRegularVPDeclaration);

    GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 1.0f);

    bumpyshinyvp->Enable(part, false);
    GLRender::Enable(Aurora::kCapVertexProgram);

    CAurTexture* pTex4 = part->m_pMaterial->Textures(4).m_pObject;
    CAurTexture* pTex5 = part->m_pMaterial->Textures(5).m_pObject;
    GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpyShinyTextures, pTex4, 0, 0, pTex5);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpyShiny, 0, 0, 0, 0);
    RenderFlat(vertices);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpyShinyOff, 0, 0, 0, 0);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
    GLRender::Disable(Aurora::kCapVertexProgram);

    GLRender::DisableClientState(Aurora::kClientStateAttrib12);
    GLRender::DisableClientState(Aurora::kClientStateAttrib13);
    GLRender::DisableClientState(Aurora::kClientStateAttrib14);
    GLRender::EnableClientState(Aurora::kClientStateNormal);
    ASLgl::glPopAttrib();

    if (enabledecal != 0)
    {
        part->m_pMaterial->BindTexture0();
        GLRender::Enable(Aurora::kCapBlend);
        if (enableold == 0)
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendInvSrcAlpha);
        else
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        standardvp->Enable(part, true);
        GLRender::Enable(Aurora::kCapVertexProgram);
        GLRender::SetVertexShaderConstant(15, 0.0f, 1.0f, 0.0f, shinyalpha);
        RenderFlat(vertices);
        GLRender::BindVertexProgram(0);
        GLRender::Disable(Aurora::kCapVertexProgram);
    }

    GLRender::SetBlendFunc(Aurora::kBlendZero, Aurora::kBlendSrcColor);
    standardvp->Enable(part, true);
    GLRender::Enable(Aurora::kCapVertexProgram);

    RenderFlatNonTextured(vertices);

    GLRender::Disable(Aurora::kCapVertexProgram);
    GLRender::Enable(Aurora::kCapAlphaTest);
}

VertexProgram* g_pBumpyShinyPass1;
extern VertexProgram* g_pBumpyShinyPass2;
extern VertexProgram* g_pBumpyShinyPass3;
extern VertexProgram* g_pBumpyShinyPass4;
extern VertexProgram* g_pBumpyShinyPass5;

int enablerenderembm = 1;
extern int enablelightmap;
int enablebsenvmap = 1;
int overridestuff;
int AurTextureGetTID(CAurTexture* pTexture);
namespace ASL { bool GetPrefAsBool(const char* pszKey, bool bDefault); }

void RenderEMBM(VertexPrimitiveFlat* vertices)
{
#if KOTOR1  // K1: no EMBM pref, fog pass, attrib push, ARB attribute arrays, force sight or illumination
    if (!enablerenderembm)
        return;

    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();

    GLRender::Enable(Aurora::kCapBlend);
    GLRender::Disable(Aurora::kCapAlphaTest);

    bool bLightMapped = false;
    if (static_cast<MdlNodeTriMesh*>(vertices->m_pNode)->m_bHasLightmap && enablelightmap != 0)
    {
        CAurTexture* pLightmap = part->m_pMaterial->Textures(1).m_pObject;
        bLightMapped = true;
        if (pLightmap != 0 && AurTextureGetTID(pLightmap) == 0)
            bLightMapped = false;
    }

    GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);

    if (part->m_pMaterial->m_fWaterAlpha == 1.0f)
    {
        if (part->m_pMaterial->Textures(0).m_pObject->IsNull() || !bLightMapped)
        {
            if (enabledecal != 0)
            {
                g_pBumpyShinyPass3->Enable(part, true);
                GLRender::Enable(Aurora::kCapVertexProgram);
                GLRender::EnablePixelShaders(GLRender::kPSDefault, part->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
                RenderFlat(vertices);
            }
        }
        else if (enabledecal != 0)
        {
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);

            GLRender::EnablePixelShaders(GLRender::kPSBaseLightmap, part->m_pMaterial->Textures(0).m_pObject,
                                              part->m_pMaterial->Textures(5).m_pObject,
                                              part->m_pMaterial->Textures(1).m_pObject, 0);
            GLRender::Enable(Aurora::kCapVertexProgram);
            g_pBumpyShinyPass1->Enable(part, true);
            GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 0.0f);
            RenderFlat(vertices);

            GLRender::ActivateTextureStage(1);
            GLRender::DisableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
        }
#ifndef K2_QOL_BUMPMAPS
        return;
#endif
    }

    GLRender::Disable(Aurora::kCapAlphaTest);
    GLRender::Enable(Aurora::kCapVertexProgram);

    if (enablebsenvmap != 0)
    {
        GLRender::EnableClientState(Aurora::kClientStateAttrib12);
        GLRender::EnableClientState(Aurora::kClientStateAttrib13);
        GLRender::EnableClientState(Aurora::kClientStateAttrib14);
        GLRender::DisableClientState(Aurora::kClientStateNormal);

        if (bLightMapped)
            g_pBumpyShinyPass5->Enable(part, false);
        else
            g_pBumpyShinyPass4->Enable(part, false);
        GLRender::SetVertexShaderConstant(15, 1.0f, 0.0f, 1.0f, 0.0f);

        GLRender::EnablePixelShaders(GLRender::kPSBumpyShinyTextures, part->m_pMaterial->Textures(4).m_pObject, 0, 0,
                                          part->m_pMaterial->Textures(5).m_pObject);
        GLRender::EnablePixelShaders(GLRender::kPSBumpyShiny, 0, 0, 0, 0);

        if (part->m_pMaterial->m_fWaterAlpha < 1.0f)
        {
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            Vector vAmbient(1.0f, 1.0f, 1.0f);
            float fBlendAlpha = part->m_pMaterial->m_fWaterAlpha;
            GLRender::pfuncSetPixelShaderAmbientColor(vAmbient, fBlendAlpha);
        }
        else
        {
            GLRender::SetBlendFunc(Aurora::kBlendInvDstAlpha, Aurora::kBlendOne);
        }
        if (overridestuff != 0)
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);

        RenderFlat(vertices);
        GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
        GLRender::EnablePixelShaders(GLRender::kPSBumpyShinyOff, 0, 0, 0, 0);

        GLRender::DisableClientState(Aurora::kClientStateAttrib12);
        GLRender::DisableClientState(Aurora::kClientStateAttrib13);
        GLRender::DisableClientState(Aurora::kClientStateAttrib14);
        GLRender::EnableClientState(Aurora::kClientStateNormal);
        GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 0.0f);
    }

    GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 0.0f);
    GLRender::Disable(Aurora::kCapVertexProgram);
    GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    GLRender::Enable(Aurora::kCapAlphaTest);
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
#else
    static bool bEnableEMBM = ASL::GetPrefAsBool("EnableEMBM", true);
    if (!bEnableEMBM)
        return;

    if (!enablerenderembm)
        return;

    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
    K2_ASSUME(part != 0);   // the primitive's owning trimesh: every primitive is built with it
    MdlNodeTriMesh* node = static_cast<MdlNodeTriMesh*>(part->m_pNode);
    Gob* pGob = (part != 0) ? part->m_pGob : 0;

    GLRender::Enable(Aurora::kCapBlend);
    GLRender::Disable(Aurora::kCapAlphaTest);

    bool bLightMapped = false;
    if (static_cast<MdlNodeTriMesh*>(vertices->m_pNode)->m_bHasLightmap && enablelightmap != 0)
    {
        CAurTexture* pLightmap = part->m_pMaterial->Textures(1).m_pObject;
        bLightMapped = true;
        if (pLightmap != 0 && AurTextureGetTID(pLightmap) == 0)
            bLightMapped = false;
    }

    bool bPass2 = 0;
    if (currentscene->m_bFogEnabled != 0 &&
        node->m_pTree->AsModel()->m_cAffectedByFog != 0)
    {
        GLRender::Disable(Aurora::kCapFog);
        bPass2 = 1;
    }

    GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);

    if (part->m_pMaterial->m_fWaterAlpha == 1.0f)
    {
        if (part->m_pMaterial->Textures(0).m_pObject->IsNull() || !bLightMapped)
        {
            if (enabledecal != 0)
            {
                g_pBumpyShinyPass3->Enable(part, true);
                GLRender::Enable(Aurora::kCapVertexProgram);

                if (g_ForceSight != 0)
                {
                    SetupForceSightShader(pGob, GLRender::kPSFGlow, GLRender::kPSDesat, 0, 0, 0, 0, false);
                }
                else
                {
                    if (pGob != 0 && pGob->IsIlluminationEnable() && AurNV1xLevelShadersAvailable())
                    {
                        GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
                        pGob->GetIlluminationColor(color.r, color.g, color.b);
                        GLRender::m_PerInstanceIllumination = color;
                        GLRender::EnablePixelShaders(GLRender::kPSIllum, 0, 0, 0, 0);
                    }
                    else
                    {
#ifdef K2_QOL_BUMPMAPS
                        // The PC's fixed-function texture-times-light, which only a program draws here.
                        GLRender::EnablePixelShaders(GLRender::kPSDefault, part->m_pMaterial->Textures(0).m_pObject,
                                                          0, 0, 0);
#else
                        GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
#endif
                    }
// Only the non-force-sight path rebinds texture 0.
                    part->m_pMaterial->BindTexture0();
                }

                RenderFlat(vertices);

                if (g_ForceSight != 0)
                {
                    GLRender::EnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
                    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
                    RenderInterface::SetDepthMask(1);
                }
                else if (pGob != 0 && pGob->IsIlluminationEnable())
                {
                    GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
                }
            }
        }
        else if (enabledecal != 0)
        {
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);

            CAurTexture* pTex0 = part->m_pMaterial->Textures(0).m_pObject;
            CAurTexture* pTex1 = part->m_pMaterial->Textures(1).m_pObject;
            if (g_ForceSight != 0)
            {
                SetupForceSightShader(pGob, GLRender::kPSFGlowLM, GLRender::kPSDesatLM, pTex0, pTex1, 0, 0, false);
            }
            else
            {
                GLRender::EnablePixelShaders(GLRender::kPSLightmap, pTex0, pTex1, 0, 0);
            }

            GLRender::Enable(Aurora::kCapVertexProgram);
            g_pBumpyShinyPass1->Enable(part, true);
            GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 0.0f);
            RenderFlat(vertices);
            GLRender::EnablePixelShaders(GLRender::kPSMultiTextureOff, 0, 0, 0, 0);

            GLRender::ActivateTextureStage(1);
            GLRender::DisableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
        }
    }

    GLRender::Disable(Aurora::kCapAlphaTest);
    ASLgl::glPushAttrib(GL_LIGHTING_BIT | GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT);
    GLRender::Enable(Aurora::kCapVertexProgram);

    if (enablebsenvmap != 0)
    {
        if (usearbvertexprograms != 0)
        {
            ASLgl::glEnableVertexAttribArrayARB(12);
            ASLgl::glEnableVertexAttribArrayARB(13);
            ASLgl::glEnableVertexAttribArrayARB(14);
        }
        else
        {
            GLRender::EnableClientState(Aurora::kClientStateAttrib12);
            GLRender::EnableClientState(Aurora::kClientStateAttrib13);
            GLRender::EnableClientState(Aurora::kClientStateAttrib14);
        }
        GLRender::DisableClientState(Aurora::kClientStateNormal);

        VertexProgram* pVP = bLightMapped ? g_pBumpyShinyPass5 : g_pBumpyShinyPass4;
        pVP->Enable(part, false);
        GLRender::SetVertexShaderConstant(15, 1.0f, 0.0f, 1.0f, 0.0f);

        CAurTexture* pTex4 = part->m_pMaterial->Textures(4).m_pObject;
        CAurTexture* pTex5 = part->m_pMaterial->Textures(5).m_pObject;
        if (g_ForceSight != 0)
        {
            SetupForceSightShader(pGob, GLRender::kPSFGlowBumpyShiny, GLRender::kPSDesatBumpyShiny, pTex4, 0, 0, pTex5, true);
        }
        else
        {
            GLRender::EnablePixelShaders(GLRender::kPSBumpyShinyTextures, pTex4, 0, 0, pTex5);
            GLRender::EnablePixelShaders(GLRender::kPSBumpyShiny, 0, 0, 0, 0);
        }

        if (part->m_pMaterial->m_fWaterAlpha < 1.0f)
        {
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            if (g_ForceSight == 0)
            {
                Vector vWhite(1.0f, 1.0f, 1.0f);
                float fBlendAlpha = part->m_pMaterial->m_fWaterAlpha;
                GLRender::pfuncSetPixelShaderAmbientColor(vWhite, fBlendAlpha);
            }
        }
        else
        {
            GLRender::SetBlendFunc(Aurora::kBlendInvDstAlpha, Aurora::kBlendOne);
        }
        if (overridestuff != 0)
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);

        RenderFlat(vertices);
        GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
        GLRender::EnablePixelShaders(GLRender::kPSBumpyShinyOff, 0, 0, 0, 0);

        if (usearbvertexprograms != 0)
        {
            ASLgl::glDisableVertexAttribArrayARB(12);
            ASLgl::glDisableVertexAttribArrayARB(13);
            ASLgl::glDisableVertexAttribArrayARB(14);
        }
        else
        {
            GLRender::DisableClientState(Aurora::kClientStateAttrib12);
            GLRender::DisableClientState(Aurora::kClientStateAttrib13);
            GLRender::DisableClientState(Aurora::kClientStateAttrib14);
        }
        GLRender::EnableClientState(Aurora::kClientStateNormal);
        GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 0.0f);
    }

    if (bPass2 != 0)
    {
        GLRender::Enable(Aurora::kCapFog);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        GLRender::EnablePixelShaders(GLRender::kPSFog, part->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
        GLRender::Enable(Aurora::kCapVertexProgram);
        g_pBumpyShinyPass2->Enable(part, false);
        RenderFlat(vertices);
    }

    ASLgl::glPopAttrib();
    GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 0.0f);
    GLRender::Disable(Aurora::kCapVertexProgram);
    GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    GLRender::Enable(Aurora::kCapAlphaTest);
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
#endif
}

#ifdef K2_QOL_BUMPMAPS
void RenderFlatVP(VertexPrimitive* vertices, PartTriMesh* part);
#endif

// Renders bump maps through the one-pass pixel-shader path, else the two-pass fixed-function
// fallback.
void RenderBumpMapped(VertexPrimitiveFlat* vertices)
{
    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);

    if (enablerenderbumpmap == 0)
        return;
    if (enablerender == 0)
        return;

    List<PartLight*> bumpLights(
        (currentscene->m_pLightManager)
            ->GetBumpMapLights());

    if (bumpLights.m_count == 0)
    {
#ifdef K2_QOL_BUMPMAPS
        // The PC drew this with fixed-function lighting, which only a program does here.
        RenderFlatVP(vertices, vertices->m_pPart->AsPartTriMesh());
#else
        RenderFlat(vertices);
#endif
        return;
    }

    unsigned char bWasAlphaTest = GLRender::IsEnabled(Aurora::kCapAlphaTest);
    GLRender::Disable(Aurora::kCapAlphaTest);

    if (AurPixelShadersAvailable() != 0 && useonepasssolution != 0)
    {
// The one-pass pixel-shader arm.
        GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
        GLRender::Disable(Aurora::kCapVertexProgram);

        PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
        K2_ASSUME(part != 0);   // the primitive's owning trimesh: every primitive is built with it
        MdlNodeTriMesh* node = (part != 0) ? static_cast<MdlNodeTriMesh*>(part->m_pNode) : 0;

        static VertexProgram* bumpmapvp =
            new VertexProgram(usearbvertexprograms != 0 ? szBumpmapVPARB : cBumpMapOnePassVP,
                              cBumpMapOnePassVPDeclaration);

        Vector vSpec;
        Vector vDiffuse;

        GLRender::Enable(Aurora::kCapVertexProgram);

        if (node != 0)
        {
            vSpec = part->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
            vDiffuse = node->m_vDiffuse;
        }

        GLRender::EnableClientState(Aurora::kClientStateAttrib12);
        GLRender::EnableClientState(Aurora::kClientStateAttrib13);
        GLRender::EnableClientState(Aurora::kClientStateAttrib14);

#if !KOTOR1  // K1: no force-sight arm
        if (g_ForceSight != 0)
        {
// The force-sight passthrough puts the bump map in parameter 1, the cube map in 2 and 3, and
// material slot 0 in 4.
            bumpmapvp->Enable(part, true);
            SetupForceSightShader(vertices->m_pPart->m_pGob, GLRender::kPSFGlowBumpmap, GLRender::kPSDesatBumpmap,
                                  part->m_pMaterial->Textures(4).m_pObject,
                                  currentscene->m_pNormalizationCubeMap.m_pObject,
                                  currentscene->m_pNormalizationCubeMap.m_pObject,
                                  part->m_pMaterial->Textures(0).m_pObject, false);
            RenderFlat(vertices);
            GLRender::pfuncEnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        }
        else
        {
#endif
// Mode 6 takes the bump map, the cube map (as texture and previous unit), then material slot 0.
            GLRender::EnablePixelShaders(GLRender::kPSBumpmap, part->m_pMaterial->Textures(4).m_pObject,
                                              currentscene->m_pNormalizationCubeMap.m_pObject,
                                              currentscene->m_pNormalizationCubeMap.m_pObject,
                                              part->m_pMaterial->Textures(0).m_pObject);

            GLRender::SetVertexShaderConstant(16, currentscene->m_fFogStart, currentscene->m_fFogEnd,
                                              currentscene->m_bFogEnabled != 0 ? 1.0f : 0.0f, 0.5f);
            GLRender::SetVertexShaderConstant(17, 1.0f, -1.0f, 0.0f, 0.0f);

            Quaternion qLocalOrientation;
            Vector vLocalPosition;
            part->GetWorld(vLocalPosition, qLocalOrientation);

            float cx, cy, cz;
            {
                Quaternion qInverse = -qLocalOrientation;
                Vector r = qInverse * (CurrentCamera->m_vPosition - vLocalPosition);
                cx = r.x;
                cy = r.y;
                cz = r.z;
            }

            for (int k = 0; k < bumpLights.m_count; k++)
            {
                (currentscene->m_pLightManager)
                    ->DisableBumpMapLights();
                bumpmapvp->Enable(part, true);

                Vector vLight = bumpLights.m_pData[k]->m_vWorldPosition;
                {
                    Quaternion qInv = -qLocalOrientation;
                    vLight = qInv * (vLight - vLocalPosition);
                }

                // One colour local carries the diffuse light colour and then the specular one.
                PartLight* pLight = bumpLights.m_pData[k];
                Vector vFallback;
                Vector vColor = Mul(vDiffuse * diffuseintensity
                                     * part->m_pMaterial->Textures(4).m_pObject->GetDiffuseBumpIntensity(),
                                     pLight->m_vLightColour);
                if (usebumpdiffuse != 0)
                {
                    GLRender::pfuncSetBumpLightColor(vColor, 1.0f);
                }
                else
                {
                    vFallback = Vector(1.0f, 0.0f, 0.0f);
                    GLRender::pfuncSetBumpLightColor(vFallback, 1.0f);
                }
                pLight = bumpLights.m_pData[k];
                vColor = Mul(vSpec * specularintensity
                              * part->m_pMaterial->Textures(4).m_pObject->GetSpecularBumpIntensity(),
                              pLight->m_vLightColour);
                if (usebumpspecular != 0)
                {
                    GLRender::pfuncSetPixelShaderAmbientColor(vColor, 1.0f);
                }
                else
                {
                    vFallback = Vector(0.0f, 1.0f, 0.0f);
                    GLRender::pfuncSetPixelShaderAmbientColor(vFallback, 1.0f);
                }

                GLRender::SetVertexShaderConstant(12, vLight.x, vLight.y, vLight.z, 1.0f);
                GLRender::SetVertexShaderConstant(13, cx, cy, cz, 1.0f);
                GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f, 9.0f / (bumpLights.m_pData[k]->m_fLightRadius * bumpLights.m_pData[k]->m_fLightRadius * 2.0f), 1.0f);

                RenderFlat(vertices);

// The one-pass loop restores the alpha test per light; the multi-pass arm does it once at the end.
                if (bWasAlphaTest != 0)
                    GLRender::Enable(Aurora::kCapAlphaTest);

                (currentscene->m_pLightManager)
                    ->EnableBumpMapLights();
            }
#if !KOTOR1
        }
#endif

        GLRender::DisableClientState(Aurora::kClientStateAttrib12);
        GLRender::DisableClientState(Aurora::kClientStateAttrib13);
        GLRender::DisableClientState(Aurora::kClientStateAttrib14);

        currentscene->DoFog();
        GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
#if KOTOR1  // K1: no pixel-shader reset and no ARB-specific disable
        GLRender::Disable(Aurora::kCapVertexProgram);
#else
        GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        if (usearbvertexprograms != 0)
            ASLgl::glDisable(GL_VERTEX_PROGRAM_ARB);
        else
            GLRender::Disable(Aurora::kCapVertexProgram);
#endif
    }
    else
    {
// The multi-pass fixed-function arm.
        GLRender::Disable(Aurora::kCapFog);
        if (bumpdiffuse != 0)
            RenderDiffuseBumpMappedPass(vertices);

        static VertexProgram* standardvp =
            new VertexProgram(cStandardVP, cStandardVPDeclaration);

        if (bumpother != 0)
        {
            (currentscene->m_pLightManager)
                ->DisableBumpMapLights();
            standardvp->Enable(vertices->m_pPart, true);
            GLRender::Enable(Aurora::kCapVertexProgram);
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendOne);
            RenderFlatNonTextured(vertices);
            GLRender::Disable(Aurora::kCapVertexProgram);
            (currentscene->m_pLightManager)
                ->EnableBumpMapLights();
        }

        if (bumptexture != 0)
        {
            standardvp->Enable(vertices->m_pPart, true);
            GLRender::Enable(Aurora::kCapVertexProgram);
            GLRender::SetBlendFunc(Aurora::kBlendDstColor, Aurora::kBlendZero);
            RenderFlatDecal(vertices);
            GLRender::Disable(Aurora::kCapVertexProgram);
        }

        if (bumpspecular != 0)
            RenderSpecularBumpMappedPass(vertices);

        currentscene->DoFog();

        int nFogEnabled;
        GLRender::QueryIntegerv(Aurora::kQueryFog, &nFogEnabled);
        if (nFogEnabled != 0)
        {
            static VertexProgram* fogvp =
                new VertexProgram(cFogOutputVP, cFogOutputVPDeclaration);
            fogvp->Enable(vertices->m_pPart, false);
            GLRender::Enable(Aurora::kCapVertexProgram);

            GLRender::SetVertexShaderConstant(20, currentscene->m_fFogStart, currentscene->m_fFogEnd,
                                              static_cast<float>(currentscene->m_nFogMode), 1.0f);
            GLRender::SetVertexShaderConstant(21, currentscene->m_vFogColor.x, currentscene->m_vFogColor.y,
                                              currentscene->m_vFogColor.z, 1.0f);
            GLRender::SetVertexShaderConstant(22, 1.0f, 0.0f, 0.0f, 0.0f);

            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            RenderFlatNonTextured(vertices);
            GLRender::Disable(Aurora::kCapVertexProgram);
        }

        if (bWasAlphaTest != 0)
            GLRender::Enable(Aurora::kCapAlphaTest);

        GLRender::EnablePixelShaders(GLRender::kPSNone, vertices->m_pPart->m_pMaterial->Textures(0).m_pObject,
                                          0, 0, 0);
    }
}

// Normal maps; pixel-shader cards only, with no multi-pass fallback.
void RenderNormalMapped(VertexPrimitiveFlat* vertices)
{
    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);

    if (enablerenderbumpmap == 0)
        return;
    if (enablerender == 0)
        return;

    List<PartLight*> bumpLights(
        (currentscene->m_pLightManager)
            ->GetBumpMapLights());

    if (bumpLights.m_count == 0)
    {
        RenderFlat(vertices);
        return;
    }

    unsigned char bWasAlphaTest = GLRender::IsEnabled(Aurora::kCapAlphaTest);
    GLRender::Disable(Aurora::kCapAlphaTest);

    if (AurPixelShadersAvailable() != 0 && useonepasssolution != 0)
    {
        GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
        GLRender::Disable(Aurora::kCapVertexProgram);

// The arm works through the tri-mesh identity; m_pNode is read off that.
        PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();
        K2_ASSUME(part != 0);   // the primitive's owning trimesh: every primitive is built with it
        MdlNodeTriMesh* node = 0;
        if (part != 0)
            node = static_cast<MdlNodeTriMesh*>(part->m_pNode);

        static VertexProgram* normalmapvp =
            new VertexProgram(szNormalmapVPARB, szNormalmapVPARBDeclaration);

        Vector vSpec;
        Vector vDiffuse;
        GLRender::Enable(Aurora::kCapVertexProgram);

        if (node != 0)
        {
            vSpec = part->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
            vDiffuse = node->m_vDiffuse;
        }

        GLRender::EnablePixelShaders(GLRender::kPSNormalmap, part->m_pMaterial->Textures(0).m_pObject,
                                          part->m_pMaterial->Textures(4).m_pObject,
                                          currentscene->m_pNormalizationCubeMap.m_pObject,
                                          currentscene->m_pNormalizationCubeMap.m_pObject);

        GLRender::SetVertexShaderConstant(16, currentscene->m_fFogStart, currentscene->m_fFogEnd,
                                          currentscene->m_bFogEnabled != 0 ? 1.0f : 0.0f, 0.5f);
        GLRender::SetVertexShaderConstant(17, 1.0f, -1.0f, 0.0f, 0.0f);

        Quaternion qLocalOrientation;
        Vector vLocalPosition;
        part->GetWorld(vLocalPosition, qLocalOrientation);

        float cx, cy, cz;
        {
            Quaternion qInverse = -qLocalOrientation;
            Vector r = qInverse * (CurrentCamera->m_vPosition - vLocalPosition);
            cx = r.x;
            cy = r.y;
            cz = r.z;
        }

// Two constant fallbacks, hoisted out of the loop.
        Vector vFallbackDiffuse(1.0f, 0.0f, 0.0f);
        Vector vFallbackSpecular(0.0f, 1.0f, 0.0f);

        for (int k = 0; k < bumpLights.m_count; k++)
        {
            (currentscene->m_pLightManager)
                ->DisableBumpMapLights();
            normalmapvp->Enable(part, true);

            Vector vLight = bumpLights.m_pData[k]->m_vWorldPosition;
            {
                Quaternion qInv = -qLocalOrientation;
                vLight = qInv * (vLight - vLocalPosition);
            }

            // One colour local carries the diffuse light colour and then the specular one.
            PartLight* pLight = bumpLights.m_pData[k];
            Vector vColor = Mul(vDiffuse * diffuseintensity
                                 * part->m_pMaterial->Textures(4).m_pObject->GetDiffuseBumpIntensity(),
                                 pLight->m_vLightColour);
            if (usebumpdiffuse != 0)
                GLRender::pfuncSetBumpLightColor(vColor, 1.0f);
            else
                GLRender::pfuncSetBumpLightColor(vFallbackDiffuse, 1.0f);

            pLight = bumpLights.m_pData[k];
            vColor = Mul(vSpec * specularintensity
                          * part->m_pMaterial->Textures(4).m_pObject->GetSpecularBumpIntensity(),
                          pLight->m_vLightColour);
            if (usebumpspecular != 0)
                GLRender::pfuncSetPixelShaderAmbientColor(vColor, 1.0f);
            else
                GLRender::pfuncSetPixelShaderAmbientColor(vFallbackSpecular, 1.0f);

            GLRender::SetVertexShaderConstant(12, vLight.x, vLight.y, vLight.z, 1.0f);
            GLRender::SetVertexShaderConstant(13, cx, cy, cz, 1.0f);
            GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f, 9.0f / (bumpLights.m_pData[k]->m_fLightRadius * bumpLights.m_pData[k]->m_fLightRadius * 2.0f), 1.0f);

// The texture-coord client array is bound on unit 1, per light.
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);

            RenderFlat(vertices);

            GLRender::ActivateTextureStage(1);
            GLRender::DisableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);

            if (bWasAlphaTest != 0)
                GLRender::Enable(Aurora::kCapAlphaTest);

            (currentscene->m_pLightManager)
                ->EnableBumpMapLights();
        }

        currentscene->DoFog();
        GLRender::pfuncEnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
        GLRender::Disable(Aurora::kCapVertexProgram);

        if (showrancoraxes != 0)
        {
            ASLgl::glDisable(GL_LIGHTING);
            ASLgl::glDisable(GL_TEXTURE_2D);
            ASLgl::glDisable(GL_DEPTH_TEST);
            ASLgl::glLineWidth(5.0f);
            ASLgl::glBegin(1);
            ASLgl::glColor3f(1.0f, 0.0f, 0.0f);
            ASLgl::glVertex3f(0.0f, 0.0f, 0.0f);
            ASLgl::glVertex3f(5.0f, 0.0f, 0.0f);
            ASLgl::glColor3f(0.0f, 1.0f, 0.0f);
            ASLgl::glVertex3f(0.0f, 0.0f, 0.0f);
            ASLgl::glVertex3f(0.0f, 5.0f, 0.0f);
            ASLgl::glColor3f(0.0f, 0.0f, 1.0f);
            ASLgl::glVertex3f(0.0f, 0.0f, 0.0f);
            ASLgl::glVertex3f(0.0f, 0.0f, 5.0f);
            ASLgl::glEnd();
            ASLgl::glEnable(GL_DEPTH_TEST);
            ASLgl::glEnable(GL_LIGHTING);
            ASLgl::glEnable(GL_TEXTURE_2D);
        }
    }
}

enum AuroraRenderPaths : int {
    AURORA_RENDERPATH_EMBM = 0,
    AURORA_RENDERPATH_EMBM_LIGHT,
    AURORA_RENDERPATH_BUMP_SPEC,
    AURORA_RENDERPATH_BUMP_DIFFUSE,
    AURORA_RENDERPATH_BUMP_ONEPASS,
    AURORA_RENDERPATH_ENV,
    AURORA_RENDERPATH_LIGHT,
    AURORA_RENDERPATH_FLAT
};
int dophong;
int phongrender = 1;
extern char cPhongVP[];
extern unsigned int* cPhongEMBMVPDeclaration;
extern unsigned int* cPhongEMBMLightVPDeclaration;
extern unsigned int* cPhongBumpSpecVPDeclaration;
extern unsigned int* cPhongBumpDiffuseVPDeclaration;
extern unsigned int* cPhongBumpOnePassVPDeclaration;
extern unsigned int* cPhongEnvVPDeclaration;
extern unsigned int* cPhongLightVPDeclaration;
extern unsigned int* cPhongFlatVPDeclaration;

// Renders the Phong pass, picking one of eight vertex programs from the render path.
void RenderPhong(VertexPrimitiveFlat* vertices, AuroraRenderPaths nRenderPath)
{
    if (dophong == 0)
        return;

    if (currentscene == 0)
    {
        RenderFlat(vertices);
        return;
    }

    static VertexProgram* phongEMBMVP = new VertexProgram(cPhongVP, cPhongEMBMVPDeclaration);
    static VertexProgram* phongEMBMLightVP = new VertexProgram(cPhongVP, cPhongEMBMLightVPDeclaration);
    static VertexProgram* phongBumpSpecVP = new VertexProgram(cPhongVP, cPhongBumpSpecVPDeclaration);
    static VertexProgram* phongBumpDiffuseVP = new VertexProgram(cPhongVP, cPhongBumpDiffuseVPDeclaration);
    static VertexProgram* phongBumpOnePassVP = new VertexProgram(cPhongVP, cPhongBumpOnePassVPDeclaration);
    static VertexProgram* phongEnvVP = new VertexProgram(cPhongVP, cPhongEnvVPDeclaration);
    static VertexProgram* phongLightVP = new VertexProgram(cPhongVP, cPhongLightVPDeclaration);
    static VertexProgram* phongFlatVP = new VertexProgram(cPhongVP, cPhongFlatVPDeclaration);
    static VertexProgram** const apPhongVP[8] = {
        &phongEMBMVP, &phongEMBMLightVP, &phongBumpSpecVP, &phongBumpDiffuseVP,
        &phongBumpOnePassVP, &phongEnvVP, &phongLightVP, &phongFlatVP
    };

    if (vertices->m_pPart->m_pGob != 0)
    {
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        return;
    }

    if (static_cast<unsigned int>(nRenderPath) > 7)
        return;

    (*apPhongVP[nRenderPath])->Enable(vertices->m_pPart, false);

    List<PartLight*> phongLights(
        (currentscene->m_pLightManager)
            ->GetPhongLights());

    GLRender::Enable(Aurora::kCapBlend);
    GLRender::Disable(Aurora::kCapAlphaTest);
    GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendOne);

    Quaternion qOrient;
    Vector vWorld;
    vertices->m_pPart->GetWorld(vWorld, qOrient);

    GLRender::Enable(Aurora::kCapVertexProgram);
    GLRender::EnablePixelShaders(GLRender::kPSPhong, 0,
        currentscene->m_pNormalizationCubeMap.m_pObject,
        currentscene->m_pNormalizationCubeMap.m_pObject,
        vertices->m_pPart->m_pMaterial->Textures(0).m_pObject);

    for (int k = 0; k < phongLights.m_count; k++)
    {
        Vector vLocal = phongLights.m_pData[k]->m_vWorldPosition;
        vLocal = -qOrient * (vLocal - vWorld);
        float lx = vLocal.x, ly = vLocal.y, lz = vLocal.z;

        vertices->m_pPart->m_pNode->AsMdlNodeTriMesh();

        GLRender::SetVertexShaderConstant(12, lx, ly, lz, 1.0f);
        GLRender::SetVertexShaderConstant(13, 0.0f, 1.0f, 2.0f, -1.0f);
        GLRender::SetVertexShaderConstant(14, 1.0f, phongLights.m_pData[k]->m_fLightRadius, 4.5f, 0.0f);
        GLRender::SetVertexShaderConstant(15, 0.125f, 0.5f, 0.0f, 1.0f);

        if (phongrender != 0)
            RenderFlat(vertices);
    }

    GLRender::Disable(Aurora::kCapVertexProgram);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    GLRender::Enable(Aurora::kCapAlphaTest);
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
}

// The shadow pass draws nothing for a skinned mesh yet; kept so its dispatcher stays complete.
void RenderShadowSkinnedVariant(VertexPrimitiveSkinned* vertices)
{
    K2_UNUSED(vertices);
}

void RenderShadowTriMesh(VertexPrimitiveFlat* vertices)
{
    K2_UNUSED(vertices);
}

#if !KOTOR1  // K2 only
extern char cHoloVPARB[];

// Renders the hologram pass, picking a vertex program from the render path, then drawing flat.
void RenderHologramEffect(int nRenderPath, VertexPrimitiveFlat* vertices)
{
    PartTriMesh* part = vertices->m_pPart->AsPartTriMesh();

    GLRender::Enable(Aurora::kCapVertexProgram);

    VertexProgram* pVP = 0;
    switch (nRenderPath)
    {
    case PartTriMesh::RENDER_PATH_EMBM:
        {
            static VertexProgram* vp =
                new VertexProgram(cHoloVPARB, cBumpyShinyRegularVPDeclaration);
            pVP = vp;
        }
        break;
    case PartTriMesh::RENDER_PATH_LIGHTMAPPED_BUMP_SPECULAR:
        {
            static VertexProgram* vp =
                new VertexProgram(cHoloVPARB, cBumpMapSpecularVPDeclaration);
            pVP = vp;
        }
        break;
    case PartTriMesh::RENDER_PATH_LIGHTMAPPED_BUMP_DIFFUSE:
        {
            static VertexProgram* vp =
                new VertexProgram(cHoloVPARB, cBumpMapDiffuseVPDeclaration);
            pVP = vp;
        }
        break;
    case PartTriMesh::RENDER_PATH_NORMAL_MAPPED:
        {
            static VertexProgram* vp =
                new VertexProgram(cHoloVPARB, szNormalmapVPARBDeclaration);
            pVP = vp;
        }
        break;
    case PartTriMesh::RENDER_PATH_BUMPMAPPED: case PartTriMesh::RENDER_PATH_BUMPMAP_FALLBACK:
        {
            static VertexProgram* vp =
                new VertexProgram(cHoloVPARB, cBumpMapOnePassVPDeclaration);
            pVP = vp;
        }
        break;
    case PartTriMesh::RENDER_PATH_FLAT: case PartTriMesh::RENDER_PATH_FLAT_VP: case PartTriMesh::RENDER_PATH_ENVIRONMENT_MAPPED: case PartTriMesh::RENDER_PATH_ENVIRONMENT_MAPPED_VP:
        {
            static VertexProgram* vp =
                new VertexProgram(cHoloVPARB, cStandardVPDeclaration);
            pVP = vp;
        }
        break;
    default:
        break;
    }

    if (pVP != 0)
    {
        pVP->Enable(part, false);

        if (g_ForceSight != 0)
        {
            GLRender::pfuncEnablePixelShaders(GLRender::kPSHoloDesat, 0, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
        }
        else
        {
            GLRender::pfuncEnablePixelShaders(GLRender::kPSHolo, 0, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendSrcAlpha);
        }
        RenderFlat(vertices);
        GLRender::pfuncEnablePixelShaders(GLRender::kPSHoloOff, 0, 0, 0, 0);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    }

    GLRender::Disable(Aurora::kCapVertexProgram);
}
#endif


void RenderFlatVP(VertexPrimitive* vertices, PartTriMesh* part)
{
#if KOTOR1  // K1: no texture-2D cap, decal offset, force sight or illumination
    static VertexProgram* standardvp =
        new VertexProgram(usearbvertexprograms != 0 ? szStandardVPARB : cStandardVP,
                          cStandardVPDeclaration);

    standardvp->Enable(part, true);
    CAurTexture* pTexture0 = part->m_pMaterial->Textures(0).m_pObject;
    GLRender::pfuncEnablePixelShaders(GLRender::kPSDefault, pTexture0, 0, 0, 0);
    RenderFlat(vertices->AsVertexPrimitiveFlat());
#else
    GLRender::Enable(Aurora::kCapVertexProgram);

    static VertexProgram* standardvp =
        new VertexProgram(usearbvertexprograms != 0 ? szStandardVPARB : cStandardVP,
                          cStandardVPDeclaration);

    standardvp->Enable(part, true);

    bool bOffset = false;
    if (part != 0 && part->m_nNodeID == 219)
    {
        CAurTexture* pTexture = part->m_pMaterial->Textures(0).m_pObject;
        if (pTexture == 0)
            __builtin_trap();
        if (pTexture->GetName() != 0 && strstr(pTexture->GetName(), "MG_Ondr3") != 0)
        {
            ASLgl::glPolygonOffset(14.0f, 14.0f);
            ASLgl::glEnable(GL_POLYGON_OFFSET_FILL);
            bOffset = true;
        }
    }

    K2_ASSUME(part != 0);   // the calling trimesh itself (PartTriMesh::Render, PartSkin::Render)
    CAurTexture* pTexture0 = part->m_pMaterial->Textures(0).m_pObject;
    GLRender::pfuncEnablePixelShaders(GLRender::kPSDefault, pTexture0, 0, 0, 0);

    Gob* pGob = vertices->m_pPart->m_pGob;
    if (g_ForceSight)
    {
        SetupForceSightShader(pGob, GLRender::kPSFGlow, GLRender::kPSDesat, 0, 0, 0, 0, false);
        RenderFlat(vertices->AsVertexPrimitiveFlat());
        GLRender::pfuncEnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        RenderInterface::SetDepthMask(1);
    }
    else if (pGob == 0)
    {
        RenderFlat(vertices->AsVertexPrimitiveFlat());
    }
    else
    {
        if (pGob->IsIlluminationEnable() && AurNV1xLevelShadersAvailable())
        {
            GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
            pGob->GetIlluminationColor(color.r, color.g, color.b);
            GLRender::m_PerInstanceIllumination = color;
            GLRender::pfuncEnablePixelShaders(GLRender::kPSIllum, 0, 0, 0, 0);
        }

        RenderFlat(vertices->AsVertexPrimitiveFlat());

        if (pGob->IsIlluminationEnable())
            GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    }

    GLRender::Disable(Aurora::kCapVertexProgram);

    if (bOffset)
    {
        ASLgl::glDisable(GL_POLYGON_OFFSET_FILL);
        ASLgl::glPolygonOffset(0.0f, 0.0f);
    }
#endif
}

#if KOTOR1
extern int enablerenderlightmapped;
int AurMultiTextureAvailable();
#endif
void RenderLightmappedVP(VertexPrimitive* vertices, PartTriMesh* part)
{
#if KOTOR1  // K1: gated on enablerenderlightmapped; the two-stage draw is inline
    if (!enablerenderlightmapped)
        return;

    GLRender::Enable(Aurora::kCapVertexProgram);

    static VertexProgram* standardvp =
        new VertexProgram(usearbvertexprograms != 0 ? szStandardVPARB : cStandardVP,
                          cStandardVPDeclaration);

    standardvp->Enable(part, true);

    VertexPrimitiveFlat* pFlat = vertices->AsVertexPrimitiveFlat();
    PartTriMesh* pMesh = pFlat->m_pPart->AsPartTriMesh();
    GLRender::ActivateTextureStage(1);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);

    CAurTexture* pTex0 = pMesh->m_pMaterial->Textures(0).m_pObject;
    CAurTexture* pTex1 = pMesh->m_pMaterial->Textures(1).m_pObject;
    GLRender::pfuncEnablePixelShaders(GLRender::kPSLightmap, pTex0, pTex1, 0, 0);
    RenderFlat(pFlat);
    GLRender::pfuncEnablePixelShaders(GLRender::kPSMultiTextureOff, 0, 0, 0, 0);

    GLRender::ActivateTextureStage(1);
    GLRender::DisableClientState(Aurora::kClientStateTexCoord);
    GLRender::ActivateTextureStage(0);
    GLRender::Disable(Aurora::kCapVertexProgram);
#else
    GLRender::Enable(Aurora::kCapVertexProgram);

    static VertexProgram* standardvp =
        new VertexProgram(usearbvertexprograms != 0 ? szStandardVPARB : cStandardVP,
                          cStandardVPDeclaration);

    standardvp->Enable(part, true);
    RenderLightMapped(vertices->AsVertexPrimitiveFlat());
    GLRender::Disable(Aurora::kCapVertexProgram);
#endif
}

void RenderEnvironmentMappedVP(VertexPrimitive* vertices, PartTriMesh* part)
{
    GLRender::Enable(Aurora::kCapVertexProgram);

    static VertexProgram* standardcubevp =
        new VertexProgram(usearbvertexprograms != 0 ? szStandardCubeVPARB : cStandardVP,
                          cStandardVPDeclaration);

    standardcubevp->Enable(part, true);

    GLRender::SetVertexShaderConstant(15, 0.0f, 0.0f, 1.0f, 0.0f);
    GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);

    RenderEnvironmentMapped(vertices->AsVertexPrimitiveFlat(), false, false);
    GLRender::Disable(Aurora::kCapVertexProgram);
}

void RenderEMLMVP(VertexPrimitive* vertices, PartTriMesh* part)
{
    GLRender::Enable(Aurora::kCapVertexProgram);

    static VertexProgram* standardlightmapcubevp =
        new VertexProgram(usearbvertexprograms != 0 ? szStandardLightmapCubeVPARB : cStandardVP,
                          cStandardVPDeclaration);

    standardlightmapcubevp->Enable(part, true);

    GLRender::SetVertexShaderConstant(15, 0.0f, 0.0f, 1.0f, 0.0f);
    GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);

    RenderEMLM(vertices->AsVertexPrimitiveFlat());
    GLRender::Disable(Aurora::kCapVertexProgram);
}

void RenderBumpmapFallback(VertexPrimitive* vertices)
{
#if !KOTOR1  // K1: no force-sight arm
    if (g_ForceSight) {
        SetupForceSightShader(vertices->m_pPart->AsPartTriMesh()->m_pGob, GLRender::kPSFGlow, GLRender::kPSDesat,
                              0, 0, 0, 0, false);

        RenderFlat(vertices->AsVertexPrimitiveFlat());
        GLRender::pfuncEnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);

        RenderInterface::SetDepthMask(1);
    } else
#endif
    {
        GLRender::Disable(Aurora::kCapAlphaTest);
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);

        RenderFlat(vertices->AsVertexPrimitiveFlat());

        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        GLRender::Enable(Aurora::kCapAlphaTest);
    }
}

// The opacity, the two cull switches and an empty mesh.
inline bool IsPartRenderable(PartTriMesh* pPart)
{
    MdlNodeTriMesh* pNode = static_cast<MdlNodeTriMesh*>(pPart->m_pNode);
    if (pPart->m_fOpacity <= 0.001f)
        return false;
    if (cullnonrenderable != 0 && pNode->m_bRender == 0)
        return false;
    if (culltransparent != 0 && pNode->m_nTransparencyHint != 0)
        return false;
    return pNode->m_nVertexCount != 0;
}

void PartTriMesh::Draw(bool)
{
    int64_t i;
#if KOTOR1  // K1: path cached, no hologram, force sight, illumination or noise
    if (rendertrimesh == 0 && AsPartDanglyMesh() == 0 && m_pGob != 0)
        return;

    if (!IsPartRenderable(this))
        return;

    MdlNodeTriMesh* pMesh = m_pNode->AsMdlNodeTriMesh();

    m_pMaterial->HasBumpMap();
    m_pMaterial->HasBumpyShinyMap();
    pMesh->HasTangentBases();

    TransformModelviewMatrix();
    TransformTextureMatrix();
    m_pVertexPrimitive->SetupVertexArraysStandard();

    if (m_nRenderPath == -1)
        m_nRenderPath = GetRenderPath();

    switch (m_nRenderPath)
    {
    case RENDER_PATH_FLAT:
        RenderFlat(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    case RENDER_PATH_FLAT_VP:
        RenderFlatVP(m_pVertexPrimitive, this);
        break;
    case RENDER_PATH_EMBM:
        RenderEMBM(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    case RENDER_PATH_LIGHTMAPPED_BUMP_SPECULAR:
        RenderLightMappedBumpSpecular(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    case RENDER_PATH_LIGHTMAPPED_BUMP_DIFFUSE:
        RenderLightMappedBumpDiffuse(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    case RENDER_PATH_BUMPMAPPED:
        RenderBumpMapped(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    case RENDER_PATH_BUMPMAP_FALLBACK:
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
        RenderFlatVP(m_pVertexPrimitive, this);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        break;
    case RENDER_PATH_EMLM:
        RenderEMLM(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    case RENDER_PATH_EMLM_VP:
        RenderEMLMVP(m_pVertexPrimitive, this);
        break;
    case RENDER_PATH_NV1X_EMLM:
        RenderNV1xEMLM(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    case RENDER_PATH_ENVIRONMENT_MAPPED:
        RenderEnvironmentMapped(m_pVertexPrimitive->AsVertexPrimitiveFlat(), false, false);
        break;
    case RENDER_PATH_ENVIRONMENT_MAPPED_VP:
        RenderEnvironmentMappedVP(m_pVertexPrimitive, this);
        break;
    case RENDER_PATH_LIGHTMAPPED:
        RenderLightMapped(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    case RENDER_PATH_LIGHTMAPPED_VP:
        RenderLightmappedVP(m_pVertexPrimitive, this);
        break;
    case RENDER_PATH_LIGHTMAPPED_NO_SHADERS:
        RenderLightMappedNoShaders(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    case RENDER_PATH_NORMAL_MAPPED:
        RenderNormalMapped(m_pVertexPrimitive->AsVertexPrimitiveFlat());
        break;
    }

    if (AurBumpyShinyAvailable() != 0 && m_pGob != 0 && m_pGob->m_fBumpOutDistance != 0.0f
        && currentscene != 0)
    {
        VertexPrimitiveFlat* pFlat = m_pVertexPrimitive->AsVertexPrimitiveFlat();
        MdlNodeTriMesh* pDrawMesh = static_cast<MdlNodeTriMesh*>(pFlat->m_pNode);

        GLRender::Enable(Aurora::kCapVertexProgram);
        GLRender::SetVertexShaderConstant(12, m_pGob->m_fBumpOutDistance, 0.0f, 0.0f, 1.0f);
        SetBumpedOutShellIos(m_pGob->m_fBumpOutDistance);
        g_pBumpedOutVP->Enable(this, false);
        m_pMaterial->m_spr3.m_pObject->Bind();
        if (m_pMaterial->m_lstSrcBlend.m_count >= 2)
            m_pMaterial->SetBlendingMode(1);

        if (pDrawMesh->m_lVertexIndicesCount.m_count >= 1) {
            for (i = 0; i < pDrawMesh->m_lVertexIndicesCount.m_count; i++)
                GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(pDrawMesh->m_nPrimitiveType),
                                       pDrawMesh->m_lVertexIndicesCount.m_pData[i], 0,
                                       pDrawMesh->m_lIndexPools.m_pData[i]);
        }
        if (pDrawMesh->m_nPrimitiveType == 4 && pDrawMesh->m_nLeftOverIndexCount != 0)
            GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(3),
                                   pDrawMesh->m_nLeftOverIndexCount,
                                   pDrawMesh->m_nGeomBase,
                                   pDrawMesh->m_nLeftOverPool);
        SetBumpedOutShellIos(0.0f);
        GLRender::Disable(Aurora::kCapVertexProgram);
    }

    RestoreTextureMatrix();
    RestoreModelviewMatrix();
#else
    if (rendertrimesh == 0 && AsPartDanglyMesh() == 0 && m_pGob != 0)
        return;

    if (!IsPartRenderable(this))
        return;

    MdlNodeTriMesh* pMesh = m_pNode->AsMdlNodeTriMesh();

    m_pMaterial->HasBumpMap();
    m_pMaterial->HasBumpyShinyMap();
    pMesh->HasTangentBases();

    TransformModelviewMatrix();
    TransformTextureMatrix();
    m_pVertexPrimitive->SetupVertexArraysStandard();

    int nPath = GetRenderPath();

    if (m_bHologramRendering && AurNV2xLevelShadersAvailable())
    {
        if (!pMesh->m_bHologramDoNotDraw)
            RenderHologramEffect(nPath, m_pVertexPrimitive->AsVertexPrimitiveFlat());
    }
    else
    {
        switch (nPath)
        {
        case RENDER_PATH_FLAT:
            if (g_ForceSight) {
                SetupForceSightShader(m_pGob, GLRender::kPSFGlow, GLRender::kPSDesat, 0, 0, 0, 0, false);
                RenderFlat(m_pVertexPrimitive->AsVertexPrimitiveFlat());
                GLRender::pfuncEnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
                RenderInterface::SetDepthMask(1);
            } else {
                if (m_pGob != 0 && m_pGob->IsIlluminationEnable()
                    && AurNV1xLevelShadersAvailable()) {
                    GLRender::PerInstanceColor color = { 0.0f, 0.0f, 0.0f, 1.0f };
                    m_pGob->GetIlluminationColor(color.r, color.g, color.b);
                    GLRender::m_PerInstanceIllumination = color;
                    GLRender::pfuncEnablePixelShaders(GLRender::kPSIllum, 0, 0, 0, 0);
                }
                RenderFlat(m_pVertexPrimitive->AsVertexPrimitiveFlat());
                if (m_pGob != 0 && m_pGob->IsIlluminationEnable())
                    GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
            }
            break;
        case RENDER_PATH_FLAT_VP:
            RenderFlatVP(m_pVertexPrimitive, this);
            break;
        case RENDER_PATH_EMBM:
            RenderEMBM(m_pVertexPrimitive->AsVertexPrimitiveFlat());
            break;
        case RENDER_PATH_LIGHTMAPPED_BUMP_SPECULAR:
            RenderLightMappedBumpSpecular(m_pVertexPrimitive->AsVertexPrimitiveFlat());
            break;
        case RENDER_PATH_LIGHTMAPPED_BUMP_DIFFUSE:
            RenderLightMappedBumpDiffuse(m_pVertexPrimitive->AsVertexPrimitiveFlat());
            break;
        case RENDER_PATH_BUMPMAPPED:
            RenderBumpMapped(m_pVertexPrimitive->AsVertexPrimitiveFlat());
            break;
        case RENDER_PATH_BUMPMAP_FALLBACK:
            RenderBumpmapFallback(m_pVertexPrimitive);
            break;
        case RENDER_PATH_EMLM:
            RenderEMLM(m_pVertexPrimitive->AsVertexPrimitiveFlat());
            break;
        case RENDER_PATH_EMLM_VP:
            RenderEMLMVP(m_pVertexPrimitive, this);
            break;
        case RENDER_PATH_NV1X_EMLM:
            RenderNV1xEMLM(m_pVertexPrimitive->AsVertexPrimitiveFlat());
            break;
        case RENDER_PATH_ENVIRONMENT_MAPPED:
            RenderEnvironmentMapped(m_pVertexPrimitive->AsVertexPrimitiveFlat(), false, false);
            break;
        case RENDER_PATH_ENVIRONMENT_MAPPED_VP:
            RenderEnvironmentMappedVP(m_pVertexPrimitive, this);
            break;
        case RENDER_PATH_LIGHTMAPPED:
            RenderLightMapped(m_pVertexPrimitive->AsVertexPrimitiveFlat());
            break;
        case RENDER_PATH_LIGHTMAPPED_VP:
            RenderLightmappedVP(m_pVertexPrimitive, this);
            break;
        case RENDER_PATH_LIGHTMAPPED_NO_SHADERS:
            RenderLightMappedNoShaders(m_pVertexPrimitive->AsVertexPrimitiveFlat());
            break;
        case RENDER_PATH_NORMAL_MAPPED:
            RenderNormalMapped(m_pVertexPrimitive->AsVertexPrimitiveFlat());
            break;
        case RENDER_PATH_NOISE_MAPPED:
            RenderNoiseMapped(m_pVertexPrimitive->AsVertexPrimitiveFlat(),
                              static_cast<short>(pMesh->m_nDirtTexture) - 1,
                              static_cast<short>(pMesh->m_nDirtWorldspace));
            break;
        }
    }

    if (AurBumpyShinyAvailable() != 0 && m_pGob != 0 && m_pGob->m_fBumpOutDistance != 0.0f
        && currentscene != 0)
    {
        countparts++;

        VertexPrimitiveFlat* pFlat = m_pVertexPrimitive->AsVertexPrimitiveFlat();
        MdlNodeTriMesh* pDrawMesh = static_cast<MdlNodeTriMesh*>(pFlat->m_pNode);

        GLRender::Enable(Aurora::kCapVertexProgram);
        GLRender::SetVertexShaderConstant(12, m_pGob->m_fBumpOutDistance, 0.0f, 0.0f, 1.0f);
        g_pBumpedOutVP->Enable(this, false);
        m_pMaterial->m_spr3.m_pObject->Bind();
        if (m_pMaterial->m_lstSrcBlend.m_count >= 2)
            m_pMaterial->SetBlendingMode(1);
        if (g_ForceSight)
            SetupForceSightShader(m_pGob, GLRender::kPSFGlow, GLRender::kPSDesat, 0, 0, 0, 0, false);

        for (i = 0; i < pDrawMesh->m_lVertexIndicesCount.m_count; i++) {
            int nCount = pDrawMesh->m_lVertexIndicesCount.m_pData[i];
            GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(pDrawMesh->m_nPrimitiveType),
                                   nCount, 0,
                                   pDrawMesh->m_lIndexPools.m_pData[i]);
            countfaces += nCount / 3;
        }
        if (pDrawMesh->m_nPrimitiveType == 4 && pDrawMesh->m_nLeftOverIndexCount != 0)
            GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(3),
                                   pDrawMesh->m_nLeftOverIndexCount,
                                   pDrawMesh->m_nGeomBase,
                                   pDrawMesh->m_nLeftOverPool);

        if (g_ForceSight) {
            GLRender::pfuncEnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            RenderInterface::SetDepthMask(1);
        }
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        RenderInterface::SetDepthMask(1);
        GLRender::Disable(Aurora::kCapVertexProgram);
    }

    RestoreTextureMatrix();
    RestoreModelviewMatrix();
    ASLgl::glTexCoordPointer(2, GL_FLOAT, 0, 0);
#endif
}


float shadowdepth = 0.100000001f;
float beamdepth = 20.0f;
int shadowvertcount;
int shadowstripcount;
extern int quaternionidentityoptimization;
Vector VectorMin(Vector a, Vector b);
Vector VectorMax(Vector a, Vector b);

struct CAurShadowData {
    CAurShadowData()
    {
        m_nCount = 0;
        m_bFlag = true;
        m_nPool = -1;
    }

    int          m_nCount;
    bool         m_bFlag;
    List<Vector> m_lVertices;
    int          m_nPool;
};

void PartProjection::Init()
{
    m_vBBoxMin = Vector(1000000.0f, 1000000.0f, 1000000.0f);
    m_vBBoxMax = Vector(-1000000.0f, -1000000.0f, -1000000.0f);

    float fOffset = 0.0f;
    TileData* pTile = m_pTriMesh->m_pTileData;
    if (pTile != 0)
        fOffset = pTile->m_vPosition.z;

    // A PartBeam's shadow is the full beam depth; everything else takes the plane depth.
    float fDepth = AsPartBeam() != 0 ? beamdepth : shadowdepth - fOffset;

    // The light's world position and the plane's foot, in the caster's local frame.
    Vector vLight = -m_pTriMesh->m_qLocalOrientation * (m_pLight->m_vWorldPosition - m_pTriMesh->m_vLocalPosition);
    Vector vFoot = -m_pTriMesh->m_qLocalOrientation * (Vector(0.0f, 0.0f, -fDepth) - m_pTriMesh->m_vLocalPosition);
    Vector vNormal = -m_pTriMesh->m_qLocalOrientation * Vector(0.0f, 0.0f, -1.0f);
    Plane plane(vNormal.x, vNormal.y, vNormal.z,
                -(vFoot.x * vNormal.x + vFoot.y * vNormal.y + vFoot.z * vNormal.z));

    ASLgl::glPushMatrix();
    Transform(m_pTriMesh->m_vLocalPosition, m_pTriMesh->m_qLocalOrientation, 0);

    CAurShadowData data;
    unsigned int nPoolSize;
    m_pTriMesh->Project(vLight, m_pLight->m_fLightRadius, plane, &data);

    ASLgl::glPopMatrix();

    shadowvertcount += data.m_lVertices.m_count * 2;
    shadowstripcount += data.m_lVertices.m_count / 3;

    if (data.m_nPool == -1) {
        m_nIndexPool = -1;
        return;
    }

    const int nIndices = data.m_nCount * 3 * 2;
    GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(1), nIndices * sizeof(unsigned short), 2, 0,
                          reinterpret_cast<uint32_l_t*>(&m_nIndexPool));
    Vector* pDst = static_cast<Vector*>(GLRender::LockPool(m_nIndexPool, 0, 0, 1));
    void* pSrc = GLRender::LockPool(data.m_nPool, 0, 0, 8);
    memcpy(pDst, pSrc, nIndices * sizeof(unsigned short));  // idiom-exempt: the pool size requested above
    GLRender::UnlockPool(m_nIndexPool);
    GLRender::UnlockPool(data.m_nPool);

    if (!(data.m_lVertices.m_count > 0))
        return;

    GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(0), data.m_lVertices.m_count * 12,
                          0x42, 0, reinterpret_cast<uint32_l_t*>(&m_nVertexPool));
    nPoolSize = GLRender::GetPoolSize(m_nIndexPool);
    m_nQuadCount = nPoolSize / 12;
    m_nVertexCount = data.m_lVertices.m_count;
    if (nPoolSize <= 11)
        m_nQuadCount = -1;

    Vector* pPool = static_cast<Vector*>(GLRender::LockPool(m_nVertexPool, 0, 0, 1));
    int i;
    for (i = 0; i < data.m_lVertices.m_count; i++) {
        Vector v = m_pTriMesh->m_qLocalOrientation * (data.m_lVertices[i]) +
                   m_pTriMesh->m_vLocalPosition;
        m_vBBoxMin = VectorMin(m_vBBoxMin, v);
        m_vBBoxMax = VectorMax(m_vBBoxMax, v);
        pPool[i] = v;
    }
    GLRender::UnlockPool(m_nVertexPool);
}

inline void PartProjection::SetupVertexArrays()
{
    if (m_nVertexCount != 0)
        GLRender::SetVertexBuffer(12, m_nVertexPool, 0, m_nVertexCount);
}

static float ShadowPlaneCornerDist(float x, float y, float z, const Plane& plane)
{
    return plane.d + (plane.normal.x * x + plane.normal.y * y + plane.normal.z * z);
}

// Draws the shadow volume in two stencil passes, one per face winding.
void PartShadow::Draw(bool)
{
    int i;
    if (m_nQuadCount == -1)
        return;

    if (m_nQuadCount == 0)
    {
        Init();
        if (m_nQuadCount == 0)
            return;
    }

    bool bVisible = false;
    if (CurrentCamera != 0)
    {
        Plane plane = CurrentCamera->m_aViewVolumes[1];
        for (i = 0; i < 8; i++) {
            if (ShadowPlaneCornerDist((i & 1) ? m_vBBoxMin.x : m_vBBoxMax.x, (i & 2) ? m_vBBoxMin.y : m_vBBoxMax.y,
                                      (i & 4) ? m_vBBoxMin.z : m_vBBoxMax.z, plane) > 0.0f) {
                bVisible = true;
                break;
            }
        }
    }

    SetupVertexArrays();

    if (m_nIndexPool == -1)
        return;

    if (bVisible)
    {
        GLRender::SetStencilOp(Aurora::kStencilKeep, Aurora::kStencilKeep, Aurora::kStencilIncr);
        GLRender::SetFrontFace(Aurora::kCullCCW);
        GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(4), m_nQuadCount * 6, 0, m_nIndexPool);

        GLRender::SetStencilOp(Aurora::kStencilKeep, Aurora::kStencilKeep, Aurora::kStencilDecr);
        GLRender::SetFrontFace(Aurora::kCullCW);
        GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(4), m_nQuadCount * 6, 0, m_nIndexPool);

        GLRender::SetFrontFace(Aurora::kCullCCW);
        countbackshadows++;
    }
    else
    {
        GLRender::SetFrontFace(Aurora::kCullCW);
        GLRender::SetStencilOp(Aurora::kStencilKeep, Aurora::kStencilIncr, Aurora::kStencilKeep);
        GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(4), m_nQuadCount * 6, 0, m_nIndexPool);

        GLRender::SetFrontFace(Aurora::kCullCCW);
        GLRender::SetStencilOp(Aurora::kStencilKeep, Aurora::kStencilDecr, Aurora::kStencilKeep);
        GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(4), m_nQuadCount * 6, 0, m_nIndexPool);
    }

#if !KOTOR1  // K1: no draw counters
    countfaces += m_nQuadCount * 8;
#endif
}

void PartBeam::Draw(bool)
{
    if (m_nQuadCount == 0)
        Init();

    SetupVertexArrays();

    if (m_nQuadCount != 0)
        GLRender::DrawElements(static_cast<Aurora::AuroraPrimitiveTypes>(4), m_nQuadCount * 6, 0, m_nIndexPool);

#if !KOTOR1
    countfaces += m_nQuadCount * 4;
#endif
}

void SetBeaming()
{
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
    ASLgl::glColorMask(1, 1, 1, 1);
    GLRender::Disable(Aurora::kCapLighting);
    ASLgl::glColor4fv(Homogenize(projectioncolor, projectionalpha));
    if (stenciloff)
        ASLgl::glStencilMask(0);
}

// Applies the part's world transform unless the backend owns the modelview itself.
void Transform(const Vector& v, const Quaternion& q, int n)
{
    if (enabletransform)
        GLRender::Transform(v, q, n);
}

int enableplaceholders;
void Part::Draw(bool)
{
    if (enableplaceholders)
    {
        Vector vColor = { 1.0f, 0.0f, 0.0f };
        GLRender::DrawSphereBound(0.1f, m_vLocalPosition, vColor, 1.0f, true);
    }
}

void PartTriMesh::TransformTextureMatrix()
{
    GLRender::TransformTextureMatrix(m_fTextureAngle);
}

void PartTriMesh::RestoreTextureMatrix()
{
    GLRender::RestoreTextureMatrix(m_fTextureAngle);
}

void PartTriMesh::TransformModelviewMatrix()
{
    if (m_pGob != 0)
        return;
    ASLgl::glPushMatrix();
    const Vector& v = m_vLocalPosition;
    const Quaternion& q = m_qLocalOrientation;
    Transform(v, q, 0);
}

int PartTriMesh::WithinRange(Vector v, float f)
{
    return magnitude(m_vLocalPosition - v) < f + 2.0f;
}

void PartTriMesh::RestoreModelviewMatrix()
{
    if (m_pGob == 0)
        ASLgl::glPopMatrix();
}

void PartTriMesh::RotateTexture(float f)
{
    m_fTextureAngle = f;
}

void countreset()
{
    countbinds = 0;
    countgobs = 0;
    countfaces = 0;
    countparts = 0;
    countshadowfaces = 0;
    counttrans = 0;
    countcullpart = 0;
    countdisplaycreates = 0;
}

void DrawFrame(const Vector& vOrigin, const Vector& vX, const Vector& vZ)
{
    GLRender::DrawAxisAlignedFrame(vOrigin, vX, vZ);
}

void PartAnimMesh::Draw(bool)
{
    if (m_pGob == 0) {
        ASLgl::glPushMatrix();
        const Vector& v = m_vLocalPosition;
        const Quaternion& q = m_qLocalOrientation;
        Transform(v, q, 0);
    }
    m_pVertexPrimitive->SetupVertexArraysStandard();
    RenderFlat(m_pVertexPrimitive->AsVertexPrimitiveFlat());
    if (m_pGob == 0)
        ASLgl::glPopMatrix();
}

// Draws the walkmesh triangles with the face colours, filled and then wireframe.
void PartAABB::Draw(bool)
{
    if (!renderaabb)
        return;

    static RenderVertexC* walkMeshColorToken = reinterpret_cast<RenderVertexC*>(GetWalkMeshColors());
    static RenderVertexC* inverseWalkMeshColorToken = reinterpret_cast<RenderVertexC*>(GetInverseWalkMeshColors());

    MdlNodeAABB* node = reinterpret_cast<MdlNodeAABB*>(m_pNode);
    GLRender::Disable(Aurora::kCapTexture2D);
    GLRender::Disable(Aurora::kCapLighting);
    ASLgl::glColor4f(0.0f, 0.0f, 0.0f, 0.0f);
    if (!node)
        return;

    if (m_pGob == 0) {
        ASLgl::glPushMatrix();
        Transform(m_vLocalPosition, m_qLocalOrientation, 0);
    }

#if !KOTOR1
    countfaces += node->Faces().m_count;
#endif

    GLRender::DrawTriangles(node->Faces(), node->Vertices(), walkMeshColorToken);
    GLRender::SetFrontFace(Aurora::kCullCW);
    GLRender::DrawTriangles(node->Faces(), node->Vertices(), inverseWalkMeshColorToken);
    GLRender::SetFrontFace(Aurora::kCullCCW);
    GLRender::SetPolygonRenderMode(Aurora::kFacingFront, Aurora::kFillLine);
    GLRender::DrawTriangles(node->Faces(), node->Vertices(), inverseWalkMeshColorToken);
    GLRender::SetFrontFace(Aurora::kCullCW);
    GLRender::DrawTriangles(node->Faces(), node->Vertices(), walkMeshColorToken);
    GLRender::SetFrontFace(Aurora::kCullCCW);
    GLRender::SetPolygonRenderMode(Aurora::kFacingFront, Aurora::kFillSolid);

    if (m_pGob == 0)
        ASLgl::glPopMatrix();

    GLRender::Enable(Aurora::kCapTexture2D);
    GLRender::Enable(Aurora::kCapLighting);
}

void PartLightsaber::Draw(bool)
{
    if (lightsaberrender == 0)
        return;

    MdlNodeLightsaber* node = m_pNode->AsMdlNodeLightsaber();

    Vector vVertex;
    Vector vWorldPos;
    Quaternion qWorld;
    GetWorld(vWorldPos, qWorld);

    GLRender::Disable(Aurora::kCapCullFace);
    if (enablelightsaberbluradd != 0) {
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendOne);
        RenderInterface::SetDepthMask(0);
        ASLgl::glStencilMask(0);
    }
    if (lightsaberlighting == 0)
        GLRender::Disable(Aurora::kCapLighting);
    ASLgl::glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    GLRender::SetPolygonRenderMode(Aurora::kFacingFrontAndBack,
                                   lightsaberwireframe != 0 ? Aurora::kFillLine : Aurora::kFillSolid);

    Vector2* aTexCoords = node->m_aTexCoords;
    Vector3* aNormals = node->m_aNormals;
    Vector3* paPositions = node->m_paPositions;
    int i;

    if (renderpieces != 0 && m_nSegmentCount < 2) {
        // The static path draws two piece-cap quad strips, front cap then back cap.
        int nHalf = MdlNodeLightsaber::NUM_PIECE_VERTS / 2;
        GLRender::BeginImmediatePrimitive(Aurora::kPrimQuadStrip);
        for (i = 0; i < nHalf; i++) {
            ASLgl::glTexCoord2f(aTexCoords[i].u, aTexCoords[i].v);
            ASLgl::glNormal3f(aNormals[i].x, aNormals[i].y, aNormals[i].z);
            ASLgl::glVertex4f(paPositions[i].x, paPositions[i].y, paPositions[i].z, 1.0f);
            ASLgl::glTexCoord2f(aTexCoords[i + nHalf].u, aTexCoords[i + nHalf].v);
            ASLgl::glNormal3f(aNormals[i + nHalf].x, aNormals[i + nHalf].y, aNormals[i + nHalf].z);
            ASLgl::glVertex4f(paPositions[i + nHalf].x, paPositions[i + nHalf].y, paPositions[i + nHalf].z, 1.0f);
            if (i == nHalf - 1)
                ASLgl::glVertex4f(paPositions[i + nHalf].x, paPositions[i + nHalf].y, paPositions[i + nHalf].z, 1.0f);
        }
        for (i = MdlNodeLightsaber::NUM_PIECE_VERTS + MdlNodeLightsaber::NUM_FRONT_SEGMENTS * static_cast<short>(MdlNodeLightsaber::NUM_SEGMENT_VERTS); i < MdlNodeLightsaber::NUM_PIECE_VERTS + MdlNodeLightsaber::NUM_FRONT_SEGMENTS * static_cast<short>(MdlNodeLightsaber::NUM_SEGMENT_VERTS) + nHalf; i++) {
            ASLgl::glTexCoord2f(aTexCoords[i + nHalf].u, aTexCoords[i + nHalf].v);
            ASLgl::glNormal3f(aNormals[i + nHalf].x, aNormals[i + nHalf].y, aNormals[i + nHalf].z);
            ASLgl::glVertex4f(paPositions[i + nHalf].x, paPositions[i + nHalf].y, paPositions[i + nHalf].z, 1.0f);
            if (i == 0)
                ASLgl::glVertex4f(paPositions[i + nHalf].x, paPositions[i + nHalf].y, paPositions[i + nHalf].z, 1.0f);
            ASLgl::glTexCoord2f(aTexCoords[i].u, aTexCoords[i].v);
            ASLgl::glNormal3f(aNormals[i].x, aNormals[i].y, aNormals[i].z);
            ASLgl::glVertex4f(paPositions[i].x, paPositions[i].y, paPositions[i].z, 1.0f);
        }
        ASLgl::glEnd();
        GLRender::SetPolygonRenderMode(Aurora::kFacingFrontAndBack, Aurora::kFillSolid);
        GLRender::Enable(Aurora::kCapCullFace);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        GLRender::Enable(Aurora::kCapLighting);
    } else {
        lightsabertotalsegments = 0;
        float fTime = 0.0f;
        Vector avTrail[4];
        int nHalf = MdlNodeLightsaber::NUM_PIECE_VERTS / 2;
        Vector vBlade = Vector(paPositions[nHalf].x - paPositions[0].x, paPositions[nHalf].y - paPositions[0].y, paPositions[nHalf].z - paPositions[0].z);
        avTrail[0] = vBlade;
        avTrail[1] = avTrail[2] = avTrail[3] = avTrail[0];

        float fLength = magnitude(avTrail[0]);
        float fTrailLength;
        short nCurrent = m_nOrientIndex - 1;
        if (nCurrent < 0)
            nCurrent += MdlNodeLightsaber::NUM_BACK_SEGMENTS;
        short nPrevious = m_nOrientIndex - 2;
        if (nPrevious < 0)
            nPrevious += MdlNodeLightsaber::NUM_BACK_SEGMENTS;
        Vector vPrevious;
        Quaternion qPrevious;
        int nSegment;
        Vector vCurrent = m_avSegmentPos[nCurrent];
        Quaternion qCurrent = m_aqSegmentOrient[nCurrent];
        // The vertex block holds the front cap, the front ribbon, the back cap, then the back ribbon.
        int nEnd = MdlNodeLightsaber::NUM_PIECE_VERTS + MdlNodeLightsaber::NUM_FRONT_SEGMENTS * static_cast<short>(MdlNodeLightsaber::NUM_SEGMENT_VERTS);
        GLRender::BeginImmediatePrimitive(Aurora::kPrimQuadStrip);
        for (nSegment = 1; nSegment < m_nSegmentCount; nSegment++) {
            float fFraction = lightsabersegmentinterval / (m_afSegmentLife[nPrevious] - m_afSegmentLife[nCurrent]);
            while (fFraction < 1.0f) {
                fTime += lightsabersegmentinterval;
                if (fTime > lightsabersegmentlife)
                    break;
                vPrevious = vCurrent;
                qPrevious = qCurrent;
#if KOTOR1  // GAME SPLIT (audit later): the same blend; K1 armv7 needs two steps, K2 armv7 calls Interpolate
                vCurrent = m_avSegmentPos[nCurrent] * (1.0f - fFraction);
                vCurrent += m_avSegmentPos[nPrevious] * fFraction;
#else
                vCurrent = Interpolate(m_avSegmentPos[nCurrent], m_avSegmentPos[nPrevious], fFraction);
#endif
                qCurrent = slerp(m_aqSegmentOrient[nCurrent], m_aqSegmentOrient[nPrevious], fFraction);
                lightsabertotalsegments++;
                for (i = 0; i < static_cast<short>(MdlNodeLightsaber::NUM_SEGMENT_VERTS); i++) {
                    ASLgl::glTexCoord2f(aTexCoords[nEnd + i].u, aTexCoords[nEnd + i].v);
                    vVertex = Vector(paPositions[nEnd + i].x, paPositions[nEnd + i].y, paPositions[nEnd + i].z);
                    vVertex = -qWorld * (vCurrent + qCurrent * vVertex - vWorldPos);
                    ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                    if (i == 0)
                        ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                    avTrail[i] = vVertex;
                    ASLgl::glTexCoord2f(aTexCoords[nEnd + i].u, aTexCoords[nEnd + i].v);
                    vVertex = Vector(paPositions[nEnd + i].x, paPositions[nEnd + i].y, paPositions[nEnd + i].z);
                    vVertex = -qWorld * (vPrevious + qPrevious * vVertex - vWorldPos);
                    ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                    if (i == static_cast<short>(MdlNodeLightsaber::NUM_SEGMENT_VERTS) - 1)
                        ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                    avTrail[i] = avTrail[i] - vVertex;
                }
                fFraction += lightsabersegmentinterval / (m_afSegmentLife[nPrevious] - m_afSegmentLife[nCurrent]);
            }
            nCurrent = nPrevious;
            if (--nPrevious < 0)
                nPrevious += MdlNodeLightsaber::NUM_BACK_SEGMENTS;
        }
        for (i = 0; i < static_cast<short>(MdlNodeLightsaber::NUM_SEGMENT_VERTS); i++) {
            fTrailLength = magnitude(avTrail[i]);
            if (fTrailLength != 0.0f) {
                if (fTrailLength < lightsaberfudgefactor * fLength)
                    avTrail[i] = vBlade;
                else
                    avTrail[i] = avTrail[i] / fTrailLength * fLength;
            }
        }
        for (i = 0; i < MdlNodeLightsaber::NUM_PIECE_VERTS / 2; i++) {
            ASLgl::glTexCoord2f(aTexCoords[nEnd + nHalf + i].u, aTexCoords[nEnd + nHalf + i].v);
            vVertex = Vector(paPositions[nEnd + i].x, paPositions[nEnd + i].y, paPositions[nEnd + i].z);
            vVertex = avTrail[i] + -qWorld * (vCurrent + qCurrent * vVertex - vWorldPos);
            ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
            if (i == 0)
                ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
            ASLgl::glTexCoord2f(aTexCoords[nEnd + i].u, aTexCoords[nEnd + i].v);
            vVertex = Vector(paPositions[nEnd + i].x, paPositions[nEnd + i].y, paPositions[nEnd + i].z);
            vVertex = -qWorld * (vCurrent + qCurrent * vVertex - vWorldPos);
            ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
            if (i == nHalf - 1)
                ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
        }

        if (lightsaberrenderfronthalf != 0) {
            fTime = 0.0f;
            nCurrent = m_nOrientIndex - 1;
            if (nCurrent < 0)
                nCurrent += MdlNodeLightsaber::NUM_BACK_SEGMENTS;
            nPrevious = m_nOrientIndex - 2;
            if (nPrevious < 0)
                nPrevious += MdlNodeLightsaber::NUM_BACK_SEGMENTS;
            Vector vOlder;
            Vector vNewer;
            Quaternion qOlder;
            Quaternion qNewer;
            Quaternion qNext;
            vNewer = m_avSegmentPos[nCurrent];
            qNewer = m_aqSegmentOrient[nCurrent];
            vOlder = m_avSegmentPos[nPrevious];
            qOlder = m_aqSegmentOrient[nPrevious];
            vCurrent = vNewer;
            qCurrent = qNewer;
            for (nSegment = 1; nSegment < m_nSegmentCount; nSegment++) {
                // Extrapolate the ribbon ahead of the newest segment: the position advances linearly and the
                // orientation turns by the arc that took the previous blade axis onto the newest one.
                Vector vNext = Interpolate(vOlder, vNewer, 2.0f);
                Vector vOlderStart;
                Vector vOlderBlade;
                Vector vNewerStart;
                Vector vNewerBlade;
                vOlderStart = Vector(paPositions[0].x, paPositions[0].y, paPositions[0].z);
                vOlderStart = -qWorld * (vOlder + qOlder * vOlderStart - vWorldPos);
                vOlderBlade = Vector(paPositions[3].x, paPositions[3].y, paPositions[3].z);
                vOlderBlade = -qWorld * (vOlder + qOlder * vOlderBlade - vWorldPos);
                vOlderBlade = vOlderBlade - vOlderStart;
                vNewerStart = Vector(paPositions[0].x, paPositions[0].y, paPositions[0].z);
                vNewerStart = -qWorld * (vNewer + qNewer * vNewerStart - vWorldPos);
                vNewerBlade = Vector(paPositions[3].x, paPositions[3].y, paPositions[3].z);
                vNewerBlade = -qWorld * (vNewer + qNewer * vNewerBlade - vWorldPos);
                vNewerBlade = vNewerBlade - vNewerStart;
                qNext = RotationArc(vOlderBlade, vNewerBlade);
                qNext = qNewer * qNext;
                float fFraction = lightsabersegmentinterval / (m_afSegmentLife[nPrevious] - m_afSegmentLife[nCurrent]);
                while (fFraction < 1.0f) {
                    fTime += lightsabersegmentinterval;
                    if (fTime > lightsabersegmentlife)
                        break;
                    vPrevious = vCurrent;
                    qPrevious = qCurrent;
                    vCurrent = Interpolate(vNewer, vNext, fFraction);
                    qCurrent = slerp(qNewer, qNext, fFraction);
                    lightsabertotalsegments++;
                    for (i = 0; i < static_cast<short>(MdlNodeLightsaber::NUM_SEGMENT_VERTS); i++) {
                        ASLgl::glTexCoord2f(aTexCoords[i].u, aTexCoords[i].v);
                        vVertex = Vector(paPositions[i].x, paPositions[i].y, paPositions[i].z);
                        vVertex = -qWorld * (vPrevious + qPrevious * vVertex - vWorldPos);
                        ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                        if (i == 0)
                            ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                        avTrail[i] = vVertex;
                        ASLgl::glTexCoord2f(aTexCoords[i].u, aTexCoords[i].v);
                        vVertex = Vector(paPositions[i].x, paPositions[i].y, paPositions[i].z);
                        vVertex = -qWorld * (vCurrent + qCurrent * vVertex - vWorldPos);
                        ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                        if (i == static_cast<short>(MdlNodeLightsaber::NUM_SEGMENT_VERTS) - 1)
                            ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                        avTrail[i] = avTrail[i] - vVertex;
                    }
                    fFraction += lightsabersegmentinterval / (m_afSegmentLife[nPrevious] - m_afSegmentLife[nCurrent]);
                }
                vOlder = vNewer;
                qOlder = qNewer;
                vNewer = vNext;
                qNewer = qNext;
                nCurrent = nPrevious;
                if (--nPrevious < 0)
                    nPrevious += MdlNodeLightsaber::NUM_BACK_SEGMENTS;
            }
            for (i = 0; i < MdlNodeLightsaber::NUM_PIECE_VERTS / 2; i++) {
                fTrailLength = magnitude(avTrail[i]);
                if (fTrailLength != 0.0f) {
                    if (fTrailLength < lightsaberfudgefactor * fLength)
                        avTrail[i] = -vBlade;
                    else
                        avTrail[i] = avTrail[i] / fTrailLength * -fLength;
                }
                ASLgl::glTexCoord2f(aTexCoords[i].u, aTexCoords[i].v);
                vVertex = Vector(paPositions[i].x, paPositions[i].y, paPositions[i].z);
                vVertex = -qWorld * (vCurrent + qCurrent * vVertex - vWorldPos);
                ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                if (i == 0)
                    ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                ASLgl::glTexCoord2f(aTexCoords[nHalf + i].u, aTexCoords[nHalf + i].v);
                vVertex = Vector(paPositions[i].x, paPositions[i].y, paPositions[i].z);
                vVertex = avTrail[i] + -qWorld * (vCurrent + qCurrent * vVertex - vWorldPos);
                ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
                if (i == nHalf - 1)
                    ASLgl::glVertex4f(vVertex.x, vVertex.y, vVertex.z, 1.0f);
            }
        }
        ASLgl::glEnd();
        GLRender::SetPolygonRenderMode(Aurora::kFacingFrontAndBack, Aurora::kFillSolid);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        GLRender::Enable(Aurora::kCapLighting);
        GLRender::Enable(Aurora::kCapCullFace);
    }

    RenderInterface::SetDepthMask(1);
    ASLgl::glStencilMask(0xff);
}

// The cloth mesh is drawn through the plain tri-mesh path.
void PartDanglyMesh::Draw(bool)
{
    if (renderdangly == 0)
        return;
    m_pNode->AsMdlNodeDanglyMesh();
    PartTriMesh::Draw(false);
}

const char* setenvironmentmap(char* pszParams)
{
    char szGobName[64];
    char szTexture[64];
    szTexture[0] = 0;
    szGobName[0] = 0;

    static_cast<void>(sscanf(pszParams, "%s %s", szGobName, szTexture));

    static char szBuf[256];

    Gob* pGob = FindGob(szGobName);
    if (pGob == 0)
    {
        snprintff(szBuf, 256, "couldn't find object %s", szGobName);
        return szBuf;
    }

    if (_stricmp(NULL_NAME, szTexture) == 0 || _stricmp("0", szTexture) == 0)
    {
        pGob->m_texWatch = static_cast<CAurTexture*>(0);
        snprintff(szBuf, 256, "Setting object %s environmentmap to 0", szGobName);
        return szBuf;
    }

    if (pGob->SetEnvironmentMap(szTexture) == 0)
        return "Bad texture!  Environment map not changed.";

    CAurTexture* pTexture = pGob->m_texWatch;
    snprintff(szBuf, 256, "bitmap %s  %s  texid=%d", pszParams,
              pTexture == 0 ? "not found" : "found", static_cast<int>(reinterpret_cast<intptr_t>(pTexture)));
    return szBuf;
}

#if !defined(K2_NO_FORTIFY)
static void snprintff(char* buf, uint64_t n, const char* fmt, ...)
{
    K2_UNUSED(n);
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    __vsprintf_chk(buf, 0, 256, fmt, ap);
    __builtin_va_end(ap);
}
#endif

const char* turnoffshadows(char* pszParams)
{
    char szName[64];
    szName[0] = 0;

    if (sscanf(pszParams, "%s", szName) != 1)
        return "Usage: turnoffshadowing <gobname>";

    Gob* pGob = FindGob(szName);

    static char szBuf[256];

    if (pGob == 0)
    {
        snprintff(szBuf, 256, "couldn't find object %s", szName);
        return szBuf;
    }

    pGob->TurnOffShadows();
    return "Success, shadowing turned off for specified gob.";
}

const char* turnonshadows(char* pszParams)
{
    char szName[64];
    szName[0] = 0;

    if (sscanf(pszParams, "%s", szName) != 1)
        return "Usage: turnonshadowing <gobname>";

    Gob* pGob = FindGob(szName);

    static char szBuf[256];

    if (pGob == 0)
    {
        snprintff(szBuf, 256, "couldn't find object %s", szName);
        return szBuf;
    }

    pGob->TurnOnShadows();
    return "Success, shadowing turned on for specified gob.";
}

static Vector currentmat(1.0f, 1.0f, 1.0f);

void Part::Mat() {}

void PartLight::Draw(bool)
{
}

void PartLight::Mat()
{
    ASLgl::glColor4f(m_vLightColour.x, m_vLightColour.y, m_vLightColour.z, 1.0f);
    currentmat = m_vLightColour;
}

int ignoremat;
int alwaysmat;
int enablebumpyshiny = 1;
extern int usevertexprograms;
int AurVertexProgramsAvailable();

// Word-aligned: its clear stores the first and middle 16 bytes aligned.
struct alignas(4) CAurMaterialContainer
{
    unsigned char m_abData[41];

    CAurMaterialContainer();
};

CAurMaterialContainer::CAurMaterialContainer() : m_abData() {}

#if KOTOR1
bool IosAntiAliasOn();
#endif
// A static part needs the material pass unless it is a plain white, opaque, unlit, undecaled
// mesh; a tiled part always does, and reports it through bTiled.
inline bool StaticPartNeedsMat(PartTriMesh* part, MdlNodeTriMesh* pNode, bool& bTileMode, bool& bTiled)
{
    if (!part->m_bHasColorPool)
    {
        if (part->m_pTileData != 0)
            bTileMode = (part->m_pTileData->m_nMode != 0);
        if (bTileMode)
        {
            bTiled = true;
            return true;
        }
    }
    if (pNode->m_vDiffuse != g_vOne || part->m_fOpacity != 1.0f || part->m_vSelfIllumColor != g_vZero ||
        part->m_pMaterial->m_bDecal)
        return true;
    return false;
}

// The gob's colour shift, fade and illumination applied to a dynamic part's material.
inline void DynamicPartCalculateMaterial(Gob* pGob, Vector& vDiffuse, Vector& vEnv, float& fAlpha)
{
    if (pGob->m_nColorShifting != 0)
    {
        fAlpha = fAlpha * pGob->m_fColorShiftAmount;
#if KOTOR1
        vDiffuse.x = pGob->m_vColorShift.x * vDiffuse.x;
        vDiffuse.y = pGob->m_vColorShift.y * vDiffuse.y;
        vDiffuse.z = pGob->m_vColorShift.z * vDiffuse.z;
#else
        vDiffuse = Vector(vDiffuse.x * pGob->m_vColorShift.x,
                          vDiffuse.y * pGob->m_vColorShift.y,
                          vDiffuse.z * pGob->m_vColorShift.z);
#endif
    }
    if ((pGob->m_pModel->m_nFlags & 8) != 0)
        fAlpha = fAlpha * pGob->m_fFadeAlpha;
    if (pGob->m_nIllumination != 0)
#if KOTOR1
    {
        vEnv.x = pGob->m_vIllumination.x + vEnv.x;
        vEnv.y = pGob->m_vIllumination.y + vEnv.y;
        vEnv.z = pGob->m_vIllumination.z + vEnv.z;
    }
#else
        vEnv = vEnv + pGob->m_vIllumination;
#endif
}

void PartTriMesh::Mat()
{
    MdlNodeTriMesh* pNode = static_cast<MdlNodeTriMesh*>(m_pNode);
#if !KOTOR1  // K1: compares against the current colour cache, no previous-colour copies
    static Vector s_vPrevDiffuse(-1.0f, -1.0f, -1.0f);
    static Vector s_vPrevAmbient(-1.0f, -1.0f, -1.0f);
    static Vector s_vPrevEnv(-1.0f, -1.0f, -1.0f);
#endif
    static float  s_fPrevAlpha = -1.0f;
    static bool   s_bPrevTextured = true;

    bool bTiled = false;
    bool bTileMode = false;
    float fAlpha = m_fOpacity;

    if (currentscene != 0 && currentscene->m_bFogEnabled != 0)
    {
        if (m_bFog)
            GLRender::Enable(Aurora::kCapFog);
#if KOTOR1 && defined(K2_MOBILE_OPT)  // K1's mobile port: drops fog only under anti-aliasing or the one fog colour
        // That colour's channels (112, 143, 142) / 255, as float bits (Scene::DoFog's table).
        enum
        {
            kFogByte112 = 0x3ee0e0e1,
            kFogByte142 = 0x3f0e8e8f,
            kFogByte143 = 0x3f0f8f90,
        };
        if ((IosAntiAliasOn() && !m_bFog) ||
            (FloatBits(currentscene->m_vFogColor.x) == kFogByte112 && FloatBits(currentscene->m_vFogColor.y) == kFogByte143 &&
             FloatBits(currentscene->m_vFogColor.z) == kFogByte142 &&
             !m_bFog))
#else
        if (!m_bFog)
#endif
            GLRender::Disable(Aurora::kCapFog);
    }

    bool bTextured;
    if (m_pGob != 0)
    {
        if (m_pGob->m_bHasSingleTexture == 0)
        {
            m_pMaterial->BindTexture0();
            m_pMaterial->SetBlendingMode(0);
        }
        bTextured = true;
    }
    else
    {
        bTextured = StaticPartNeedsMat(this, pNode, bTileMode, bTiled);
    }

    if (ignoremat != 0)
        return;

    static Vector s_vCurDiffuse(0.0f, 0.0f, 0.0f);
    static Vector s_vCurAmbient(0.0f, 0.0f, 0.0f);
    static Vector s_vCurEnv(0.0f, 0.0f, 0.0f);
#if KOTOR1
    static bool s_bValid;
#endif

    if (!bTextured)
    {
        if (s_bPrevTextured == 0 && alwaysmat == 0)
            return;

#if KOTOR1
        if (!equal(s_vCurDiffuse, g_vOne))
        {
            s_vCurDiffuse = g_vOne;
            s_bValid = false;
        }
        if (!equal(s_vCurAmbient, g_vOne))
        {
            s_vCurAmbient = g_vOne;
            s_bValid = false;
        }
        if (!equal(s_vCurEnv, g_vZero))
        {
            s_vCurEnv = g_vZero;
            s_bValid = false;
        }
#else
        s_vCurDiffuse = Vector(1.0f, 1.0f, 1.0f);
        s_vCurAmbient = Vector(1.0f, 1.0f, 1.0f);
        s_vCurEnv = Vector(0.0f, 0.0f, 0.0f);
#endif
    }
    else
    {
#if KOTOR1  // K1: each colour is compared against the cache as it is formed
// The colour shift scales the cached diffuse before the node's colour is compared in.
        static Vector s_vNewDiffuse(0.0f, 0.0f, 0.0f);
        static Vector s_vNewEnv(0.0f, 0.0f, 0.0f);
        s_vNewDiffuse = pNode->m_vDiffuse;
        if (!equal(s_vCurAmbient, pNode->m_vAmbient))
        {
            s_bValid = false;
            s_vCurAmbient = pNode->m_vAmbient;
        }
        s_vNewEnv = (m_pMaterial->m_bDecal == 0) ? m_vSelfIllumColor : g_vOne;

        if (m_pGob != 0)
            DynamicPartCalculateMaterial(m_pGob, s_vCurDiffuse, s_vNewEnv, fAlpha);

        if (!equal(s_vCurDiffuse, s_vNewDiffuse))
        {
            s_bValid = false;
            s_vCurDiffuse = s_vNewDiffuse;
        }
        if (!equal(s_vCurEnv, s_vNewEnv))
        {
            s_bValid = false;
            s_vCurEnv = s_vNewEnv;
        }
#else
        s_vCurDiffuse = pNode->m_vDiffuse;
        s_vCurAmbient = pNode->m_vAmbient;
        s_vCurEnv = (m_pMaterial->m_bDecal == 0) ? m_vSelfIllumColor : g_vOne;

        if (m_pGob != 0)
            DynamicPartCalculateMaterial(m_pGob, s_vCurDiffuse, s_vCurEnv, fAlpha);
#endif

    }

#if KOTOR1
    if ((!bTextured && s_bPrevTextured == 0) || (s_bValid == true && s_fPrevAlpha == fAlpha && m_bMaterialHasChanged == 0))
#else
    if ((!bTextured && s_bPrevTextured == 0) || (equal(s_vPrevDiffuse, s_vCurDiffuse) && equal(s_vPrevAmbient, s_vCurAmbient) &&
         equal(s_vPrevEnv, s_vCurEnv) && s_fPrevAlpha == fAlpha && m_bMaterialHasChanged == 0))
#endif
    {
        if (alwaysmat == 0)
            return;
    }

    if ((usevertexprograms != 0 || enablebumpyshiny != 0) && AurVertexProgramsAvailable() != 0)
    {
#if KOTOR1
        GLRender::SetVertexShaderConstant(93,
            (currentscene != 0 && m_pGob != 0) ? s_vCurEnv.x + currentscene->m_ambient.x * s_vCurAmbient.x : s_vCurEnv.x,
            (currentscene != 0 && m_pGob != 0) ? s_vCurEnv.y + currentscene->m_ambient.y * s_vCurAmbient.y : s_vCurEnv.y,
            (currentscene != 0 && m_pGob != 0) ? s_vCurEnv.z + currentscene->m_ambient.z * s_vCurAmbient.z : s_vCurEnv.z, 1.0f);
#else
        Vector vEnv = s_vCurEnv;
        if (currentscene != 0 && m_pGob != 0)
            vEnv = vEnv + Vector(currentscene->m_ambient.x * s_vCurAmbient.x,
                                 currentscene->m_ambient.y * s_vCurAmbient.y,
                                 currentscene->m_ambient.z * s_vCurAmbient.z);

        GLRender::SetVertexShaderConstant(93, vEnv.x, vEnv.y, vEnv.z, 1.0f);
#endif
        GLRender::SetVertexShaderConstant(94, s_vCurDiffuse.x, s_vCurDiffuse.y, s_vCurDiffuse.z, fAlpha);
        GLRender::SetVertexShaderConstant(95, s_vCurAmbient.x, s_vCurAmbient.y, s_vCurAmbient.z, 1.0f);
    }

#if KOTOR1
    s_bPrevTextured = bTextured;
    s_bValid = true;
    s_fPrevAlpha = fAlpha;
    m_bMaterialHasChanged = false;
#else
    s_bPrevTextured = bTextured;
    s_vPrevDiffuse = s_vCurDiffuse;
    s_vPrevAmbient = s_vCurAmbient;
    s_vPrevEnv = s_vCurEnv;
    s_fPrevAlpha = fAlpha;
    m_bMaterialHasChanged = false;
#endif
}

void Gob::PartDraw(Part* pPart, bool b)
{
    int i;
    if (!pPart->m_bDrawEnabled)
        return;

    Vector vSavedMat = currentmat;
    ASLgl::glPushMatrix();
    const Vector& v = pPart->m_vLocalPosition;
    const Quaternion& q = pPart->m_qLocalOrientation;
    Transform(v, q, 0);
    ASLgl::glScalef(pPart->m_fScale, pPart->m_fScale, pPart->m_fScale);

    if (pPart->AsPartTriMesh() == 0 || pPart->m_pNode == 0 ||
        static_cast<MdlNodeTriMesh*>(pPart->m_pNode)->m_bRender)
    {
        pPart->Mat();
        pPart->Draw(b);
    }

    if (rendermaxdepth != 0)
    {
        rendermaxdepth--;
        for (i = 0; i < pPart->m_aChildren.m_count; i++)
            PartDraw(pPart->m_aChildren.m_pData[i], b);
        rendermaxdepth++;
    }

    ASLgl::glPopMatrix();
    currentmat = vSavedMat;
}

void Part::Project(Vector const&, float, Plane const&, CAurShadowData*) {}

extern Vector planelineintersection(const Vector& vNormal, float fDist, const Vector& vLineStart,
                                    const Vector& vLineEnd);

// Pushes a shadow-volume point back onto the projection plane.
void ClipProjection(Vector& v, const Vector& vOrigin, const Plane& plane)
{
    const Vector& vNormal = plane.normal;
    if (dot(v, vNormal) + plane.d > 0.0f)
        v = planelineintersection(vNormal, plane.d, vOrigin, v);
}

struct ShadowInfo
{
    float m_fDist;
    short m_anNeighbors[3];
    unsigned short m_anVertIndices[3];
};
static ShadowInfo g_aShadowFaces[2048];

// Pulls the shadow volume's near cap and far sink back onto the receiver plane's front side.
// False when the sink is behind a plane that faces away from the origin: nothing to cast.
inline bool ClipProjectionCaps(Vector& vCap, Vector& vSink, const Plane& plane)
{
    const Vector& vNormal = plane.normal;
    if (dot(vSink, vNormal) + plane.d > 0.0f)
    {
        if (plane.d > 0.0f)
            return false;
        vSink = planelineintersection(vNormal, plane.d, vCap, vSink);
    }
    if (dot(vCap, vNormal) + plane.d > 0.0f)
        vCap = planelineintersection(vNormal, plane.d, vCap, vSink);
    return true;
}

// Each face's signed distance to the light, with its neighbour and vertex indices.
inline void ProcessFaces(const Vector& light, ShadowInfo* pInfo, MdlNodeTriMesh* node)
{
    for (int i = 0; i < node->m_faces.m_count; i++)
    {
        MaxFace& face = node->m_faces.m_pData[i];
        pInfo[i].m_fDist = dot(face.Normal(), light) + face.m_fPlaneDist;
        // The neighbour and vertex index triples are adjacent in both records.
        memcpy(pInfo[i].m_anNeighbors, face.m_anNeighbors, 6 * sizeof(short));
    }
}

extern int systemmemoryshadows;
extern int useshadowmethod;
extern int usevertexprograms;
extern float epsilon;
void PartTriMesh::Project(const Vector& light, float fDist, const Plane& plane, CAurShadowData* data)
{
    int k;
    int i;
    if (m_pNode->AsMdlNodeLightsaber() != 0)
        return;

    MdlNodeTriMesh* node = static_cast<MdlNodeTriMesh*>(m_pVertexPrimitive->m_pNode);

    static Vector vp2v0;
    static Vector vp2v1;
    static Vector invVp;
    static Vector cap;
    static Vector sink;

    if (node->m_bShadow == 0 && node->m_bBeaming == 0)
        return;

    if (useshadowmethod != 3 || usevertexprograms == 0 || systemmemoryshadows == 0)
    {
        bool beaming = node->m_bBeaming;
        if (data != 0)
            data->m_nCount = 0;

        invVp = normalize(-light);
        cap = invVp * epsilon;
        sink = invVp * fDist + light;

        if (beaming == 0 && !ClipProjectionCaps(cap, sink, plane))
            return;

        if (systemmemoryshadows == 0)
        {
            __builtin___memset_chk(GLRender::m_UsedVertices, 0,
                                   static_cast<short>(node->m_nVertexCount) * sizeof(unsigned short),
                                   __builtin_object_size(GLRender::m_UsedVertices, 0));

            ProcessFaces(light, g_aShadowFaces, node);

            unsigned short* pOut = PartTriMesh::m_VertexIndices;
            for (i = 0; i < node->m_faces.m_count; i++)
            {
                ShadowInfo& rec = g_aShadowFaces[i];
                float fFaceDist = rec.m_fDist;
                if (fFaceDist < 0.0f)
                    continue;
                for (k = 0; static_cast<unsigned char>(k) < 3; k++)
                {
                    short nNeighbor = rec.m_anNeighbors[static_cast<unsigned char>(k)];
                    if (nNeighbor != -1 && fFaceDist * g_aShadowFaces[nNeighbor].m_fDist > 0.0f)
                        continue;
                    short v0 = rec.m_anVertIndices[static_cast<unsigned char>(k)];
                    short v1 = rec.m_anVertIndices[(static_cast<unsigned char>(k) + 1) % 3];
                    GLRender::m_UsedVertices[v0] = 1;
                    pOut[0] = v0;
                    pOut[1] = v1;
                    pOut += 2;
                    GLRender::m_UsedVertices[v1] = 1;
                }
            }

            int nEdges = static_cast<int>((pOut - PartTriMesh::m_VertexIndices) / 2);
            if (nEdges >= 1)
            {
                RenderVertexV* pVerts;
                if (AsPartDanglyMesh() != 0)
                    pVerts = reinterpret_cast<RenderVertexV*>(AsPartDanglyMesh()->m_paVertices);
                else
                    pVerts = reinterpret_cast<RenderVertexV*>(node->m_paVertices);
                int nStart = GLRender::BuildShadowArray(light, fDist, plane, cap, sink,
                                                        static_cast<short>(node->m_nVertexCount), pVerts);
                GLRender::RenderShadowArray(nStart, nEdges, beaming);
            }
            if (data != 0)
                data->m_nCount = nEdges;
            return;
        }
    }

    MdlNodeTriMesh* pNode = static_cast<MdlNodeTriMesh*>(m_pNode->AsMdlNodeTriMesh());
    GLRender::SetInterleavedBuffer(pNode->m_nVertexStride, pNode->m_uVertexFlags,
                                   pNode->m_pTree->AsModel()->m_nPool,
                                   static_cast<short>(pNode->m_nVertexCount) + 1, pNode, pNode->m_nGeomBase);
    GLRender::SetFrontFace(Aurora::kCullCW);
    GLRender::SetStencilOp(Aurora::kStencilKeep, Aurora::kStencilIncr, Aurora::kStencilKeep);
    m_pVertexPrimitive->AsVertexPrimitiveFlat();
    GLRender::SetFrontFace(Aurora::kCullCCW);
    GLRender::SetStencilOp(Aurora::kStencilKeep, Aurora::kStencilDecr, Aurora::kStencilKeep);
    m_pVertexPrimitive->AsVertexPrimitiveFlat();
}

void PartSkin::Project(const Vector& light, float fDist, const Plane& plane, CAurShadowData* data)
{
    if (doskinshadows == 0)
        return;

    MdlNodeTriMesh* node = static_cast<MdlNodeTriMesh*>(m_pVertexPrimitive->m_pNode);
    bool beaming = node->m_bBeaming;
    if (data != 0)
        data->m_nCount = 0;

    static Vector vp2v0;
    static Vector vp2v1;
    static Vector invVp;
    static Vector cap;
    static Vector sink;

    invVp = normalize(-light);
    cap = invVp * epsilon;
    sink = light + invVp * fDist;

    if (beaming == 0 && !ClipProjectionCaps(cap, sink, plane))
        return;

    if (useshadowmethod == 0 || usevertexprograms == 0 || AurVertexProgramsAvailable() == 0)
        return;

    GLRender::EnableClientState(Aurora::kClientStateAttrib1);
    GLRender::EnableClientState(Aurora::kClientStateAttrib4);

    PartSkin* part = m_pVertexPrimitive->m_pPart->AsPartSkin();
    MdlNodeSkin* pNode = static_cast<MdlNodeSkin*>(part->m_pNode);
    part->AsPartTriMesh();
    m_pVertexPrimitive->SetupVertexArraysStandard();
    Matrix mRotation;
    static List<Quaternion> qbones;
    static List<Vector>     tbones;
    qbones.m_count = 0;
    tbones.m_count = 0;
    GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);

    Part* pPart = part;
    Vector vTranslation = -part->m_qLocalOrientation * -part->m_vLocalPosition;
    Quaternion qRotation = -part->m_qLocalOrientation;
    while (pPart->m_pParent != 0) {
        pPart = static_cast<Part*>(pPart->m_pParent);
        vTranslation = vTranslation + qRotation * (-pPart->m_qLocalOrientation * -pPart->m_vLocalPosition);
        qRotation = qRotation * -pPart->m_qLocalOrientation;
    }
    GatherBones(pPart, tbones, qbones, vTranslation, qRotation);
    for (int i = 0; i < pNode->m_nBoneCount; i++) {
        int nBone = static_cast<int>(pNode->m_paBoneMap[i]);
        if (nBone != -1) {
            tbones[i] = tbones[i] + qbones[i] * pNode->m_lTBoneRefInv[i];
            qbones[i] = qbones[i] * pNode->m_lQBoneRefInv[i];
            mRotation = qbones[i].getmatrix();
            Vector& vBoneTranslation = tbones[i];
            nBone = 18 + 3 * nBone;
            GLRender::SetVertexShaderConstant(nBone++, mRotation.m_vX.x, mRotation.m_vY.x, mRotation.m_vZ.x, vBoneTranslation.x);
            GLRender::SetVertexShaderConstant(nBone++, mRotation.m_vX.y, mRotation.m_vY.y, mRotation.m_vZ.y, vBoneTranslation.y);
            GLRender::SetVertexShaderConstant(nBone, mRotation.m_vX.z, mRotation.m_vY.z, mRotation.m_vZ.z, vBoneTranslation.z);
        }
    }

    GLRender::SetFrontFace(Aurora::kCullCW);
    GLRender::SetStencilOp(Aurora::kStencilKeep, Aurora::kStencilIncr, Aurora::kStencilKeep);
    m_pVertexPrimitive->AsVertexPrimitiveSkinned();
    GLRender::SetFrontFace(Aurora::kCullCCW);
    GLRender::SetStencilOp(Aurora::kStencilKeep, Aurora::kStencilDecr, Aurora::kStencilKeep);
    m_pVertexPrimitive->AsVertexPrimitiveSkinned();
}

// Recursively projects the part subtree's shadow volume into the light's frame.
void Gob::PartVolumeProject(Part* pPart, Vector v, float f, Plane p)
{
    int i;
    if (!pPart->m_bDrawEnabled)
        return;

    ASLgl::glPushMatrix();

    if (m_pPart == pPart)
    {
        const Vector& vGob = m_vPosition;
        const Quaternion& qGob = m_qOrientation;
        Transform(vGob, qGob, 1);
        if (!systemmemoryshadows)
        {
            {
                Quaternion qInv = -qGob;
                v = qInv * (v - vGob);
            }
            p.Transform(vGob, qGob);
        }
        if (m_fObjectScale != 1.0f)
            ASLgl::glScalef(m_fObjectScale, m_fObjectScale, m_fObjectScale);
    }

    Plane planeLocal = {};
    if (!systemmemoryshadows)
    {
        {
            Quaternion qInv = -pPart->m_qLocalOrientation;
            v = qInv * (v - pPart->m_vLocalPosition);
        }
        planeLocal = Plane(p.normal.x, p.normal.y, p.normal.z, p.d);
        planeLocal.Transform(pPart->m_vLocalPosition, pPart->m_qLocalOrientation);
    }

    Transform(pPart->m_vLocalPosition, pPart->m_qLocalOrientation, 0);
#if !KOTOR1
    counttrans++;
#endif
    if (pPart->m_fScale != 1.0f)
        ASLgl::glScalef(pPart->m_fScale, pPart->m_fScale, pPart->m_fScale);

    if (systemmemoryshadows || v.x != 0.0f || v.y != 0.0f || v.z != 0.0f)
    {
        if (pPart->AsPartTriMesh() != 0 && static_cast<MdlNodeTriMesh*>(pPart->m_pNode)->m_bBeaming)
            SetBeaming();
        pPart->Project(v, f, planeLocal, 0);
    }

    for (i = 0; i < pPart->m_aChildren.m_count; i++)
        PartVolumeProject(pPart->m_aChildren.m_pData[i], v, f, planeLocal);

    ASLgl::glPopMatrix();
}

void Gob::RenderBlur()
{
    ASLgl::glPushMatrix();
    const Vector& v = m_vPosition;
    const Quaternion& q = m_qOrientation;
    Transform(v, q, 1);
    if (m_fObjectScale != 1.0f)
        ASLgl::glScalef(m_fObjectScale, m_fObjectScale, m_fObjectScale);
    ProxyPartDraw(m_pPart, true);
    m_vPreviousPosition = v;
    m_qPreviousOrientation = q;
    ASLgl::glPopMatrix();
}

inline void Gob::ProxyPartDraw(Part* pPart, bool b)
{
    K2_UNUSED(pPart);
    if (m_pTileData != 0 && m_pTileData->m_fFade < 1.0f)
    {
        GLRender::Enable(Aurora::kCapFog);

        Vector vFogColor = m_pScene->m_vFogColor * (m_pTileData->m_fFade * m_pTileData->m_fFade);
        GLRender::SetFogModev(Aurora::kCapFogColor, vFogColor);
        GLRender::SetFogModef(Aurora::kCapFogDensity, m_pScene->m_fFogDensity * 2.0f);
        GLRender::SetFogModef(Aurora::kCapFogStart,
                      m_pTileData->m_fFade * m_pScene->m_fFogStart);
        GLRender::SetFogModef(Aurora::kCapFogEnd,
                      m_pTileData->m_fFade * m_pScene->m_fFogEnd + 0.1f);

        PartDraw(m_pPart, b);

        if (!m_pScene->m_bFogEnabled)
            GLRender::Disable(Aurora::kCapFog);
        float fDensity = m_pScene->m_fFogDensity;
        GLRender::SetFogModef(Aurora::kCapFogDensity, fDensity);
        GLRender::SetFogModef(Aurora::kCapFogStart, m_pScene->m_fFogStart);
        GLRender::SetFogModef(Aurora::kCapFogEnd, m_pScene->m_fFogEnd);
        GLRender::SetFogModev(Aurora::kCapFogColor, m_pScene->m_vFogColor);
    }
    else
    {
        PartDraw(m_pPart, b);
    }
}

Gob* FindGob(char* pszName);

char* setpersonalradius(char* pszArgs)
{
    char szGobName[64];
    float fRadius = 0.0f;
    static_cast<void>(sscanf(pszArgs, "%s %f", szGobName, &fRadius));
    Gob* pGob = FindGob(szGobName);
    if (pGob == 0)
        return const_cast<char*>("no object by that name");
    pGob->m_fPersonalRadius = fRadius;
    return const_cast<char*>("done");
}

char* setcreatureradius(char* pszArgs)
{
    char szGobName[64];
    float fRadius = 0.0f;
    static_cast<void>(sscanf(pszArgs, "%s %f", szGobName, &fRadius));
    Gob* pGob = FindGob(szGobName);
    if (pGob == 0)
        return const_cast<char*>("no object by that name");
    pGob->m_fCreatureRadius = fRadius;
    return const_cast<char*>("done");
}

static float aDefaultPathPoints[12] = {0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f,
                                       1.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f};

char* setpath(char* pszArgs)
{
    char szGobName[64];
    static_cast<void>(sscanf(pszArgs, "%s", szGobName));
    Gob* pGob = FindGob(szGobName);
    if (pGob == 0)
        return const_cast<char*>("no object by that name");
    pGob->m_pathInfo.m_nPathFloats = 12;
    pGob->m_pathInfo.m_pPathFloats = aDefaultPathPoints;
    return const_cast<char*>("done");
}

static void SetAlphaRecursive(Part* pPart, float fAlpha)
{
    if (pPart->AsPartTriMesh() != 0)
        pPart->AsPartTriMesh()->m_fOpacity = fAlpha;
    for (int i = 0; i < pPart->m_aChildren.m_count; i++)
        SetAlphaRecursive(pPart->m_aChildren.m_pData[i], fAlpha);
}

char* setalpha(char* pszArgs)
{
    char szGobName[64];
    float fAlpha = 1.0f;
    static_cast<void>(sscanf(pszArgs, "%s %f", szGobName, &fAlpha));
    Gob* pGob = FindGob(szGobName);
    if (pGob == 0)
        return const_cast<char*>("no object by that name");
    SetAlphaRecursive(pGob->m_pPart, fAlpha);
    return const_cast<char*>("done");
}

void setalpha(CAurObject* pObject, float fAlpha)
{
    SetAlphaRecursive(static_cast<Gob*>(pObject)->m_pPart, fAlpha);
}

char* setseparatespecular(char* pszArgs)
{
    int nMode = atoi(pszArgs);
    int nResult = GLRender::SetSpecularMode(nMode);
    return nResult != 0 ? const_cast<char*>("Success")
                        : const_cast<char*>("Failed, card does not support separate specular color");
}

int enablegobrender = 1;
int enablerendercharacter = 1;
extern int    enableplaceholders;
int g_bFadeDoors;
int rendergobspheres;
int rendergobbbox;
extern int    countgobs;
extern float  DeltaT;
extern float  fadeToZeroTime;
float mindooralpha = 0.25f;
extern List<Gob*> blurbucket;
#if KOTOR1
extern int g_RenderSkip;
#endif

void Gob::RenderBoundingBox()
{
    GLRender::Disable(Aurora::kCapCullFace);
    ASLgl::glPushMatrix();
    const Vector& v = m_vPosition;
    const Quaternion& q = m_qOrientation;
#if KOTOR1
    if (enabletransform)
        GLRender::Transform(v, q, 1);
#else
    Transform(v, q, 1);
#endif
    if (m_fObjectScale != 1.0f)
        ASLgl::glScalef(m_fObjectScale, m_fObjectScale, m_fObjectScale);
    Vector vMax = m_vBoundingBoxMax;
    if (m_vBoundingBoxMax.z <= 0.1f)
        vMax.z = 0.1f;
    GLRender::DrawAxisAlignedFrame(m_vBoundingBoxMin, vMax, m_vGobBBox);
    ASLgl::glPopMatrix();
    GLRender::Enable(Aurora::kCapCullFace);
}

void Gob::Render(bool b)
{
    if (enablegobrender == 0)
        return;

    if (m_pPart == 0 ||
        (enablerendercharacter == 0 && m_pModel != 0 && (m_pModel->m_nFlags & 4) != 0) ||
        (m_bHasGeometry == 0 && enableplaceholders == 0))
    {
        m_vPreviousPosition = m_vPosition;
        m_qPreviousOrientation = m_qOrientation;
        return;
    }

    if (g_bFadeDoors != 0 && (m_pModel->m_nFlags & 8) != 0 && currentscene != 0)
    {
        Vector vCamera = CurrentCamera->m_vPosition;
        Vector vFocus = currentscene->m_vSceneFocus;
        CHitInfo hitInfo(0, CHitInfo::kMaterialAllButTrigger, 0);
        hitInfo.m_bSkipFaded = 0;
        float fFade = HitCheck(vCamera, vFocus, &vFocus, &hitInfo) != 0
                          ? -(DeltaT / fadeToZeroTime)
                          : DeltaT / fadeToZeroTime;
        m_fFadeAlpha = m_fFadeAlpha + fFade;
        float fOne = 1.0f;
        const float* pfAlpha = m_fFadeAlpha < fOne ? &m_fFadeAlpha : &fOne;
        float fAlpha = mindooralpha < *pfAlpha ? *pfAlpha : mindooralpha;
        m_fFadeAlpha = fAlpha;
    }

    DoEvent(const_cast<char*>("GetPersonalRadius"), &m_fPersonalRadius);
    DoEvent(const_cast<char*>("GetCreatureRadius"), &m_fCreatureRadius);
    DoEvent(const_cast<char*>("GetPath"), &m_pathInfo);
#if !KOTOR1  // K1: no gob counter; a render-skip frame draws nothing
    countgobs++;
#endif
    m_bBonesDirty = 1;

#if KOTOR1
    if (!g_RenderSkip)
    {
#endif
    ASLgl::glPushMatrix();
    const Vector& v = m_vPosition;
    const Quaternion& q = m_qOrientation;
    Transform(v, q, 1);
    if (m_fObjectScale != 1.0f)
        ASLgl::glScalef(m_fObjectScale, m_fObjectScale, m_fObjectScale);
    if (m_bHasSingleTexture)
    {
        m_pSingleMaterial->BindTexture0();
        m_pSingleMaterial->SetBlendingMode(0);
    }
    ProxyPartDraw(m_pPart, false);
    if (m_bMotionBlurred)
        blurbucket.Add(this);
    else
    {
        m_vPreviousPosition = v;
        m_qPreviousOrientation = q;
    }
    if (rendergobspheres == 1)
    {
        GLRender::DrawSphereBound(m_fMinSphereRadius, m_vMinSphereCenter,
                                  Vector(1.0f, 1.0f, 0.0f), 1.0f, true);
    }
    if (rendergobbbox != 0 || m_nRenderGobBBox != 0)
        GLRender::DrawAxisAlignedFrame(m_vBoundingBoxMin, m_vBoundingBoxMax, m_vGobBBox);
    ASLgl::glPopMatrix();
#if KOTOR1
    }
#endif
    if (b)
        DoEvent(const_cast<char*>("propagaterender"), 0);
}
