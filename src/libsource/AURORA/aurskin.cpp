// Skinned mesh rendering, the RenderSkinned transform/render family and the PartSkin draw helpers.

#include "k2stdint.h"
#include "port/aslpaths.h"
#include "port/aslglapi.h"
#if KOTOR1
#define K1_AURORA_LIST  // K1: List.h grows from 8
#endif
#include "aurprimitive.h"
#include "AURORA/aurmodel.h"
#include "List.h"
#include "aurmaterial.h"
#include "aurtexman.h"
#include "aurlightmanager.h"


#include "aurvertexprog.h"

float g_DesatureFactor = 0.649999976f;

extern char cBumpyShinyVP[];
extern char cBumpMapOnePassVP[];
extern char cBumpMapSpecularVP[];
extern char cBumpMapDiffuseVP[];
extern char cBumpMapVP[];
extern char cStandardVP[];
#if !KOTOR1
extern char cStandardDirtyVP[];
extern char cStandardDirtyLMVP[];
extern char cStandardDirtyEMVP[];
extern char cStandardDirtyEMLMVP[];
extern char cStandardDirtyLSVP[];
extern char cStandardDirtyLSLMVP[];
extern char cStandardDirtyLSEMVP[];
extern char cStandardDirtyLSEMLMVP[];
#endif
extern char cFogOutputVP[];
extern char cSkinBumpedOutVP[];
extern char cBumpedOutVP[];
VertexProgram* g_pBumpyShinySkinPass2;
VertexProgram* g_pBumpyShinySkinPass2_3bone;
extern unsigned int* cSkinBumpedOutVPDeclaration;

extern char cSkinMotionBlurVP[];
extern unsigned int* cSkinMotionBlurVPDeclaration;

extern unsigned char g_useDistortionOutput;
extern float DeltaT;
#include "aurcamera.h"
#include "aurscene.h"
#include "Plane.h"
#include "aurglcore.h"
extern Camera* CurrentCamera;

extern int usearbvertexprograms;
class Scene;
extern bool g_ForceSight;
bool g_ForceSight;

// Gates and per-light intensity knobs shared by the vertex-program render paths.
extern int enablebumpyshiny;
extern int enablebumpmap;
int usenewbumpyskin = 1;
int use3boneskinning;
extern int enabledecal;
extern float diffuseintensity;
extern float specularintensity;
int usebumpdiffuse = 1;
int usebumpspecular = 1;
VertexProgram* g_pBumpyShinySkinPass1;
int AurVertexProgramsAvailable();

#include "Matrix.h"

// Port GL translation tables the render tail indexes.
// Render dispatchers owned by other units; the transform tail routes through them.
void RenderFlat(VertexPrimitiveFlat* vertices);
void RenderEnvironmentMappedVP(VertexPrimitive* vertices, PartTriMesh* part);
void RenderFlatVP(VertexPrimitive* vertices, PartTriMesh* part);

// The bone walks exclusive-or this flag into the index-list counter.
extern bool gHasRevComps_Mac;

// Identity-quaternion fast-out shared with the other engine draw paths.
extern int quaternionidentityoptimization;

// Callers rotating world to local pass the conjugate, `-q`.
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

// Recursive bone-frame accumulator; its two struct arguments are passed by value last.
void GatherBones(Part* part, List<Vector>& outVectors, List<Quaternion>& outQuats,
                 Vector pos, Quaternion orient);

// Vendor capability probes.
int  AurMultiTextureAvailable();
bool AurNV1xLevelShadersAvailable();
bool AurATIValidate();
bool AurNV2xLevelShadersAvailable();
int  AurVertexProgramsNVAvailable();
int  AurBumpyShinyAvailable();
bool AurBumpMapCardValidate();
bool AuroraUseARBShaders();
VertexProgram* GetSkinVP(bool);
void RenderEnvironmentMapped(VertexPrimitiveFlat* vertices, bool flag, bool ati);

void SetupForceSightShader(Gob* gob, int a, int b, CAurTexture* c1, CAurTexture* c2,
                           CAurTexture* c3, CAurTexture* c4, bool flag);
extern char cHoloSkinVPARB[];
extern unsigned int* cBumpyShinySkinVPDeclaration;
extern unsigned int* cSkinBumpyVPDeclaration;
extern unsigned int* szNormalmapVPARBDeclaration;
extern char cNewSkinBumpyVP[];
extern char cSkinBumpyVP[];
extern char szSkinBumpyWSVPARB[];
extern char cSkinCubeMapVP[];
extern char szSkinCubeMapVPARB[];
extern unsigned int* cSkinCubeMapVPDeclaration;
extern unsigned int* cSkinSphereMapVPDeclaration;
extern char cSkin3BoneVP[];
extern unsigned int* cSkin3BoneVPDeclaration;
extern char cSkinVP[];
extern char szSkinVPARB[];
extern char szSkinBumpyVPARB[];
extern char szNewSkinBumpyVPARB[];
extern char szSkinFogVPARB[];
extern char cBumpyShinySkinVP[];
extern char cSkinSphereMapVP[];
extern unsigned int* cSkinVPDeclaration;
class CAurTexture;

void ExecuteSkinTransforms(MdlNodeSkin* node, List<Vector>& inPositions, List<Matrix>& inMatrices,
                           VertexPrimitiveSkinned* vp, bool flag);

// Skins every vertex of the node with up to four bone contributions across two bone phases, then
// dispatches the bump, environment-mapped or flat render path.
void ExecuteSkinTransforms(MdlNodeSkin* node, List<Vector>& inPositions, List<Matrix>& inMatrices,
                           VertexPrimitiveSkinned* vp, bool flag)
{
    static unsigned int sVertexCount = static_cast<short>(node->m_nVertexCount);
    static uint32_l_t sPoolPositions =
        GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(0), sVertexCount * 12, 0x42, 0,
                              &sPoolPositions);
    static uint32_l_t sPoolNormals =
        GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(0), sVertexCount * 12, 0x42, 0,
                              &sPoolNormals);

    int nCount = static_cast<short>(node->m_nVertexCount);

    if (sVertexCount < static_cast<unsigned int>(nCount)) {
        sVertexCount = nCount;
        GLRender::ResizePool(sPoolPositions, sVertexCount * 12);
        GLRender::ResizePool(sPoolNormals, sVertexCount * 12);
    }
    Vector* pPositions = static_cast<Vector*>(GLRender::LockPool(sPoolPositions, 0, 0, 1));
    Vector* pNormals = static_cast<Vector*>(GLRender::LockPool(sPoolNormals, 0, 0, 1));
    unsigned char* pVertexBase = static_cast<unsigned char*>(GLRender::LockPool(node->m_pTree->AsModel()->m_nPool, 0, 0, 0x10));

    Vector vPos;
    Vector vNorm;
    Vector vAccumPos;
    Vector vAccumNorm;
    unsigned short* pIndices;

    for (int nPool = 0; nPool < static_cast<MdlNodeTriMesh*>(vp->m_pNode)->m_lIndexPools.m_count; nPool++) {
        pIndices = static_cast<unsigned short*>(GLRender::LockPool(static_cast<MdlNodeTriMesh*>(vp->m_pNode)->m_lIndexPools.m_pData[nPool], 0, 0, 8));
        for (int nVert = 0; nVert < static_cast<MdlNodeTriMesh*>(vp->m_pNode)->m_lVertexIndicesCount.m_pData[nPool]; nVert++) {
#if KOTOR1  // K1 has no reversed-component index flip
            int nVertex = pIndices[nVert];
#else
            int nVertex = pIndices[nVert ^ static_cast<int>(gHasRevComps_Mac)];
#endif
            float* pPosition = reinterpret_cast<float*>(pVertexBase + nVertex * node->m_nVertexStride + node->m_nVertexOfs + node->m_nGeomBase);
            float* pNormal = reinterpret_cast<float*>(pVertexBase + nVertex * node->m_nVertexStride + node->m_nNormalOfs + node->m_nGeomBase);
            vPos.x = pPosition[0];
            vPos.y = pPosition[1];
            vPos.z = pPosition[2];
            vNorm.x = pNormal[0];
            vNorm.y = pNormal[1];
            vNorm.z = pNormal[2];
            vAccumPos.x = vAccumPos.y = vAccumPos.z = 0.0f;
            vAccumNorm.x = vAccumNorm.y = vAccumNorm.z = 0.0f;
            for (int nComp = 0; nComp < 4; nComp++) {
                float fWeight = reinterpret_cast<float*>(pVertexBase + node->m_nGeomBase + node->m_nBoneWeightsOfs + nVertex * node->m_nVertexStride)[nComp];
                if (fWeight != 0.0f) {
                    int nBone = node->m_aBoneNodeIndices[static_cast<unsigned int>(reinterpret_cast<float*>(pVertexBase + node->m_nGeomBase + node->m_nBoneIndicesOfs + nVertex * node->m_nVertexStride)[nComp])];
                    vAccumPos += fWeight * (inPositions[nBone] + inMatrices[nBone] * vPos);
                    vAccumNorm += fWeight * (inMatrices[nBone] * vNorm);
                }
            }
            pPositions[nVertex].x = vAccumPos.x;
            pPositions[nVertex].y = vAccumPos.y;
            pPositions[nVertex].z = vAccumPos.z;
            pNormals[nVertex].x = vAccumNorm.x;
            pNormals[nVertex].y = vAccumNorm.y;
            pNormals[nVertex].z = vAccumNorm.z;
        }
        GLRender::UnlockPool(static_cast<MdlNodeTriMesh*>(vp->m_pNode)->m_lIndexPools.m_pData[nPool]);
    }

    pIndices = static_cast<unsigned short*>(GLRender::LockPool(static_cast<MdlNodeTriMesh*>(vp->m_pNode)->m_nLeftOverPool, 0, 0, 8));
    for (unsigned int nIndex = 0; nIndex < static_cast<MdlNodeTriMesh*>(vp->m_pNode)->m_nLeftOverIndexCount; nIndex++) {
#if KOTOR1  // K1 has no reversed-component index flip
        int nVertex = pIndices[nIndex];
#else
        int nVertex = pIndices[nIndex ^ static_cast<int>(gHasRevComps_Mac)];
#endif
        float* pPosition = reinterpret_cast<float*>(pVertexBase + nVertex * node->m_nVertexStride + node->m_nVertexOfs + node->m_nGeomBase);
        float* pNormal = reinterpret_cast<float*>(pVertexBase + nVertex * node->m_nVertexStride + node->m_nNormalOfs + node->m_nGeomBase);
        vPos.x = pPosition[0];
        vPos.y = pPosition[1];
        vPos.z = pPosition[2];
        vNorm.x = pNormal[0];
        vNorm.y = pNormal[1];
        vNorm.z = pNormal[2];
        vAccumPos.x = vAccumPos.y = vAccumPos.z = 0.0f;
        vAccumNorm.x = vAccumNorm.y = vAccumNorm.z = 0.0f;
        for (int nComp = 0; nComp < 4; nComp++) {
            float fWeight = reinterpret_cast<float*>(pVertexBase + node->m_nGeomBase + node->m_nBoneWeightsOfs + nVertex * node->m_nVertexStride)[nComp];
            if (fWeight != 0.0f) {
                int nBone = node->m_aBoneNodeIndices[*reinterpret_cast<unsigned short*>(pVertexBase + node->m_nGeomBase + node->m_nBoneIndicesOfs + nVertex * node->m_nVertexStride + nComp * 2)];
                vAccumPos += fWeight * (inPositions[nBone] + inMatrices[nBone] * vPos);
                vAccumNorm += fWeight * (inMatrices[nBone] * vNorm);
            }
        }
        if (flag)
            vAccumPos += vAccumNorm * vp->m_pPart->m_pGob->m_fBumpOutDistance;
        pPositions[nVertex].x = vAccumPos.x;
        pPositions[nVertex].y = vAccumPos.y;
        pPositions[nVertex].z = vAccumPos.z;
        pNormals[nVertex].x = vAccumNorm.x;
        pNormals[nVertex].y = vAccumNorm.y;
        pNormals[nVertex].z = vAccumNorm.z;
    }
    GLRender::UnlockPool(static_cast<MdlNodeTriMesh*>(vp->m_pNode)->m_nLeftOverPool);
    GLRender::UnlockPool(sPoolPositions);
    GLRender::UnlockPool(sPoolNormals);
    GLRender::UnlockPool(node->m_pTree->AsModel()->m_nPool);

    // Render tail, with the client state, texture-coordinate strategy and skin dispatch.
    GLRender::ActivateTextureStage(0);
    if (static_cast<short>(node->m_nTexCoordSets) > 0)
        GLRender::EnableClientState(Aurora::kClientStateTexCoord);
    else
        GLRender::DisableClientState(Aurora::kClientStateTexCoord);

    switch (static_cast<short>(node->m_nTexCoordSets) - 1) {
        case 3:
            GLRender::ActivateTextureStage(3);
            GLRender::SetTexCoordBuffer(node->m_nVertexStride, node->m_nTex3Ofs + node->m_nGeomBase,
                                        node->m_pTree->AsModel()->m_nPool, static_cast<short>(node->m_nVertexCount));
            // fallthrough
        case 2:
            GLRender::ActivateTextureStage(2);
            GLRender::SetTexCoordBuffer(node->m_nVertexStride, node->m_nTex2Ofs + node->m_nGeomBase,
                                        node->m_pTree->AsModel()->m_nPool, static_cast<short>(node->m_nVertexCount));
            // fallthrough
        case 1:
            GLRender::ActivateTextureStage(1);
            GLRender::SetTexCoordBuffer(node->m_nVertexStride, node->m_nTex1Ofs + node->m_nGeomBase,
                                        node->m_pTree->AsModel()->m_nPool, static_cast<short>(node->m_nVertexCount));
            // fallthrough
        case 0:
            GLRender::ActivateTextureStage(0);
            GLRender::SetTexCoordBuffer(node->m_nVertexStride, node->m_nTex0Ofs + node->m_nGeomBase,
                                        node->m_pTree->AsModel()->m_nPool, static_cast<short>(node->m_nVertexCount));
            break;
    }
    GLRender::SetNormalBuffer(12, 0, sPoolNormals, static_cast<short>(node->m_nVertexCount));
    GLRender::SetVertexBuffer(12, 0, sPoolPositions, static_cast<short>(node->m_nVertexCount));

    PartSkin* skin = vp->m_pPart->AsPartSkin();
    if (flag) {
        // Bumped-out shell path.
        GLRender::SetActiveTexture(0);
        skin->m_pMaterial->Textures(3).m_pObject->Bind();
        if (skin->m_pMaterial->m_lstSrcBlend.m_count >= 2)
            skin->m_pMaterial->SetBlendingMode(1);
        RenderFlat(vp);
        skin->m_pMaterial->BindTexture0();
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    } else if ((skin->m_pGob != 0 && skin->m_pGob->m_texWatch.m_pObject != 0) ||
               skin->m_pMaterial->HasEnvMap()) {
#if KOTOR1  // K1 draws every skin pass through the fixed-function renderers
        RenderEnvironmentMapped(vp, false, false);
#else
        RenderEnvironmentMappedVP(vp, skin->AsPartTriMesh());
#endif
    } else if (skin->m_pMaterial->HasBumpMap() && node->HasTangentBases()) {
        if (AurNV1xLevelShadersAvailable() && !AurATIValidate()) {
            // ATI pixel-shader bump pass.
            GLRender::pfuncEnablePixelShaders(GLRender::kPSSkinBump, 0, 0, 0, 0);
#if KOTOR1
            RenderFlat(vp);
#else
            RenderFlatVP(vp, skin->AsPartTriMesh());
#endif
            GLRender::pfuncEnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        } else {
            // Fixed-function bump pass, with the blend pair swapped around the flat pass.
            GLRender::Disable(Aurora::kCapAlphaTest);
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
#if KOTOR1
            RenderFlat(vp);
#else
            RenderFlatVP(vp, skin->AsPartTriMesh());
#endif
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            GLRender::Enable(Aurora::kCapAlphaTest);
        }
    } else {
        if (!AurNV1xLevelShadersAvailable() && !AurNV2xLevelShadersAvailable() &&
            AurMultiTextureAvailable() && AurVertexProgramsNVAvailable()) {
            // NV2x vertex-program shell pass.
            GLRender::SetActiveTexture(1);
            GLRender::Enable(Aurora::kCapTexture2D);
            GLRender::BindTexture(Aurora::kCapTexture2D, 0);
            GLRender::SetActiveTexture(0);
        }
#if KOTOR1
        RenderFlat(vp);
#else
        RenderFlatVP(vp, skin->AsPartTriMesh());
#endif
    }
}

#if KOTOR1
#include <map>
#include <vector>

// K1 port-layer cache of GPU-skinned buffers, one SkinnedParts per tri-mesh node.
struct SkinnedPart {
    std::vector<float> m_vertices;
    std::vector<unsigned short> m_indices;
    unsigned char m_abReserved1[88];
    unsigned int m_nVertexBuffer;
    unsigned int m_nIndexBuffer;

    ~SkinnedPart()
    {
        if (m_nVertexBuffer)
            android_port_glDeleteBuffers(1, &m_nVertexBuffer);
        if (m_nIndexBuffer)
            android_port_glDeleteBuffers(1, &m_nIndexBuffer);
    }
};

struct SkinnedParts {
    SkinnedPart m_parts[16];
};

static std::map<MdlNodeTriMesh*, SkinnedParts*> s_skinnedParts;

void IOS_MdlNodeTriMeshDestroyed(MdlNodeTriMesh* pNode)
{
    std::map<MdlNodeTriMesh*, SkinnedParts*>::iterator it = s_skinnedParts.find(pNode);
    if (it != s_skinnedParts.end()) {
        delete it->second;
        s_skinnedParts.erase(it);
    }
}
#endif

// Gathers the part's bone frames, transforms each one, and hands the result to the shared skin
// render tail (ExecuteSkinTransforms).
void RenderSkinned(VertexPrimitiveSkinned* vertices, bool flag)
{
    Part* part = vertices->m_pPart;
    MdlNodeSkin* node = static_cast<MdlNodeSkin*>(part->m_pNode);
    static List<Quaternion> qbones;
    static List<Matrix> rbones;
    static List<Vector> tbones;

    qbones.m_count = 0;
    rbones.m_count = 0;
    tbones.m_count = 0;

    Part* pTop = part;
    Vector vPos = -pTop->m_qLocalOrientation * -pTop->m_vLocalPosition;
    Quaternion qAcc = -pTop->m_qLocalOrientation;
    while (pTop->m_pParent != 0)
    {
        pTop = static_cast<Part*>(pTop->m_pParent);
        vPos = vPos + qAcc * (-pTop->m_qLocalOrientation * -pTop->m_vLocalPosition);
        qAcc = qAcc * -pTop->m_qLocalOrientation;
    }
    GatherBones(pTop, tbones, qbones, vPos, qAcc);

    // For each bone, rotate the bone position by the gathered frame, merge it into the
    // frame list and append the resulting rotation matrix.
    for (int i = 0; i < tbones.m_count; i++)
    {
        tbones[i] = tbones[i] + qbones[i] * node->m_lTBoneRefInv[i];
        qbones[i] = qbones[i] * node->m_lQBoneRefInv[i];
        rbones.Add(qbones[i].getmatrix());
    }

    static Vector coord;
    static Vector normal;
    ExecuteSkinTransforms(static_cast<MdlNodeSkin*>(node), tbones, rbones, vertices, flag);
}

#if !KOTOR1  // K2-only (no K1 counterpart)
// The file-scope skin vertex-program singletons, built on first use.
static VertexProgram* skinvp;
static VertexProgram* holoskinvp;
static VertexProgram* bumpyshinyskinvp;
static VertexProgram* skinspheremapvp;
static VertexProgram* skincubemapvp;

// Both programs take the plain skin blob as their non-ARB fallback.
VertexProgram* GetSkinVP(bool bHolo)
{
    if (!skinvp)
        skinvp = new VertexProgram(usearbvertexprograms ? szSkinVPARB : cSkinVP,
                                   cSkinVPDeclaration);
    if (!holoskinvp)
        holoskinvp = new VertexProgram(usearbvertexprograms ? cHoloSkinVPARB : cSkinVP,
                                       cSkinVPDeclaration);
    return bHolo ? holoskinvp : skinvp;
}
#endif

#if KOTOR1
// K1 has no hologram skin program: one guarded function-local static, built once.
VertexProgram* GetSkinVP()
{
    static VertexProgram* s_pVP = new VertexProgram(usearbvertexprograms ? szSkinVPARB : cSkinVP,
                                                    cSkinVPDeclaration);
    return s_pVP;
}
#endif

// Builds the bumpy-shiny program despite the name.
VertexProgram* GetSkinBumpyVP()
{
#if KOTOR1  // K1: a guarded function-local static, built once and never freed
    static VertexProgram* s_pVP = new VertexProgram(cBumpyShinySkinVP, cBumpyShinySkinVPDeclaration);
    return s_pVP;
#else
    if (!bumpyshinyskinvp)
        bumpyshinyskinvp = new VertexProgram(cBumpyShinySkinVP, cBumpyShinySkinVPDeclaration);
    return bumpyshinyskinvp;
#endif
}

VertexProgram* GetSkinSphereMapVP()
{
#if KOTOR1  // K1: a guarded function-local static
    static VertexProgram* s_pVP = new VertexProgram(cSkinSphereMapVP, cSkinSphereMapVPDeclaration);
    return s_pVP;
#else
    if (!skinspheremapvp)
        skinspheremapvp = new VertexProgram(cSkinSphereMapVP, cSkinSphereMapVPDeclaration);
    return skinspheremapvp;
#endif
}

VertexProgram* GetSkinCubeMapVP()
{
#if KOTOR1  // K1: a guarded function-local static
    static VertexProgram* s_pVP = new VertexProgram(usearbvertexprograms ? szSkinCubeMapVPARB : cSkinCubeMapVP,
                                                    cSkinCubeMapVPDeclaration);
    return s_pVP;
#else
    if (!skincubemapvp)
        skincubemapvp = new VertexProgram(usearbvertexprograms ? szSkinCubeMapVPARB : cSkinCubeMapVP,
                                          cSkinCubeMapVPDeclaration);
    return skincubemapvp;
#endif
}

#if !KOTOR1  // K2-only (no K1 counterpart)
void AurSkin_ShutDown()
{
    if (skinvp) {
        delete skinvp;
        skinvp = 0;
    }
    if (holoskinvp) {
        delete holoskinvp;
        holoskinvp = 0;
    }
    if (bumpyshinyskinvp) {
        delete bumpyshinyskinvp;
        bumpyshinyskinvp = 0;
    }
    if (skinspheremapvp) {
        delete skinspheremapvp;
        skinspheremapvp = 0;
    }
    if (skincubemapvp) {
        delete skincubemapvp;
        skincubemapvp = 0;
    }
}
#endif

// Debug-console handlers for the bump-highlight pair.

const char* usebumpdiffuseonly(char*)
{
    usebumpdiffuse = 1;
    usebumpspecular = 0;
    return "Displaying only diffuse highlights on bumpmapped objects.";
}

const char* usebumpspecularonly(char*)
{
    usebumpdiffuse = 0;
    usebumpspecular = 1;
    return "Displaying only specular highlights on bumpmapped objects.";
}

const char* usebumpspecularanddiffuse(char*)
{
    usebumpdiffuse = 1;
    usebumpspecular = 1;
    return "Displaying both specular and diffuse highlights on bumpmapped objects.";
}
// Renders skinned through the full vendor-dispatch vertex-program path: gathers the bone frames,
// uploads them to the vertex-program constants, then walks the vendor strategy ladder to pick a
// render program.
#if KOTOR1
// K1: the same front half with the quaternion operators and a smaller tail: no hologram,
// do-not-draw, force-sight or ARB fog handling, and a fixed-function arm that picks a cube-map or
// sphere-map program by the env texture.
void RenderSkinnedVP(VertexPrimitiveSkinned* vertices)
{
    Vector vZero;
    int i;
    PartTriMesh* pSkin = vertices->m_pPart->AsPartSkin();
    MdlNodeSkin* pNode = static_cast<MdlNodeSkin*>(pSkin->m_pNode);
    if (pNode->m_nTexCoordSets == 0)
        return;
    PartTriMesh* pMesh = pSkin->AsPartTriMesh();
    MdlNodeTriMesh* pTriMesh = 0;
    if (pMesh != 0)
        pTriMesh = static_cast<MdlNodeTriMesh*>(pSkin->m_pNode);
    vertices->SetupVertexArraysStandard();
    Matrix mRotation;
    static List<Quaternion> qbones;
    static List<Vector> tbones;

    GLRender::Enable(Aurora::kCapVertexProgram);
    GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);
    GLRender::SetVertexShaderConstant(17, currentscene->m_fFogStart, currentscene->m_fFogEnd,
                                      currentscene->m_bFogEnabled ? 1.0f : 0.0f, 0.5f);

    Part* pPart = pSkin;
    char bRendered = vertices->m_pPart->m_pGob->m_bBonesDirty;
    if (bRendered) {
        while (pPart->m_pParent != 0)
            pPart = static_cast<Part*>(pPart->m_pParent);
        qbones.m_count = 0;
        tbones.m_count = 0;
        GatherBones(pPart, tbones, qbones, Vector(), Quaternion());
        Gob* pGob = vertices->m_pPart->m_pGob;
        pGob->m_bBonesDirty = 0;
    }

    pPart = pSkin;
    Vector vTranslation = -pPart->m_qLocalOrientation * -pPart->m_vLocalPosition;
    Quaternion qRotation = -pPart->m_qLocalOrientation;
    while (pPart->m_pParent != 0) {
        pPart = static_cast<Part*>(pPart->m_pParent);
        vTranslation = vTranslation + qRotation * (-pPart->m_qLocalOrientation * -pPart->m_vLocalPosition);
        qRotation = qRotation * -pPart->m_qLocalOrientation;
    }
    for (i = 0; i < pNode->m_nBoneCount; i++) {
        int nBone = static_cast<int>(pNode->m_paBoneMap[i]);
        if (nBone == -1)
            continue;
        Vector vBone = vTranslation + qRotation * tbones[i] + qRotation * (qbones[i] * pNode->m_lTBoneRefInv[i]);
        Quaternion qBone = qRotation * qbones[i] * pNode->m_lQBoneRefInv[i];
        mRotation = qBone.getmatrix();
        int nRegister = 18 + 3 * nBone;
        const Vector& vFirst = mRotation.Rows()[0];
        const Vector& vSecond = mRotation.Rows()[1];
        const Vector& vThird = mRotation.Rows()[2];
        GLRender::SetVertexShaderConstant(nRegister, vFirst.x, vSecond.x, vThird.x, vBone.x);
        GLRender::SetVertexShaderConstant(++nRegister, vFirst.y, vSecond.y, vThird.y, vBone.y);
        GLRender::SetVertexShaderConstant(nRegister + 1, vFirst.z, vSecond.z, vThird.z, vBone.z);
    }

    if (pSkin->m_pMaterial->HasBumpMap() && pSkin->m_pMaterial->HasBumpyShinyMap() && pTriMesh->HasTangentBases() &&
        AurBumpyShinyAvailable() && enablebumpyshiny) {
#ifdef K2_QOL_BUMPMAPS
        // The Mac's two passes: the reflection off the bump map, then the lit diffuse over it,
        // the reflection showing through where the diffuse's alpha is below 1.
        GLRender::Enable(Aurora::kCapBlend);
        GLRender::Disable(Aurora::kCapAlphaTest);
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
        GLRender::SetVertexShaderConstant(15, 1.0f, 0.0f, 1.0f, 0.0f);
        g_pBumpyShinySkinPass1->Enable(pSkin, false);
        GLRender::EnablePixelShaders(GLRender::kPSBumpyShinyTextures, pSkin->m_pMaterial->Textures(4).m_pObject, 0, 0,
                                          pSkin->m_pMaterial->Textures(5).m_pObject);
        GLRender::EnablePixelShaders(GLRender::kPSBumpyShiny, 0, 0, 0, 0);
        RenderFlat(vertices);
        GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 1.0f);

        VertexProgram* pPass2 = (use3boneskinning != 0 && g_pBumpyShinySkinPass2_3bone != 0)
                                    ? g_pBumpyShinySkinPass2_3bone : g_pBumpyShinySkinPass2;
        pPass2->Enable(pSkin, true);
        if (enabledecal) {
            GLRender::EnablePixelShaders(GLRender::kPSDefault, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendInvSrcAlpha);
            RenderFlat(vertices);
        }
        GLRender::Enable(Aurora::kCapAlphaTest);
#else
        g_pBumpyShinySkinPass1->Enable(pSkin, true);
        pSkin->m_pMaterial->BindTexture0();
        GLRender::EnablePixelShaders(GLRender::kPSBumpyShinyTextures, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0,
                                     pSkin->m_pMaterial->Textures(5).m_pObject);
        GLRender::EnablePixelShaders(GLRender::kPSBumpyShiny, 0, 0, 0, 0);
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
        RenderFlat(vertices);
#endif
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendInvSrcAlpha);
    } else if (pSkin->m_pMaterial->HasBumpMap() && AurBumpMapCardValidate() && pTriMesh->HasTangentBases() &&
               AurNV2xLevelShadersAvailable() && enablebumpmap && usenewbumpyskin) {
        GLRender::Disable(Aurora::kCapAlphaTest);
        static VertexProgram* skinvp =
            new VertexProgram(usearbvertexprograms ? szNewSkinBumpyVPARB : cNewSkinBumpyVP, cSkinBumpyVPDeclaration);
        Vector vDiffuse;
        Vector vSpecular;
        if (pTriMesh != 0) {
            vSpecular = pSkin->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
            vDiffuse = pTriMesh->m_vDiffuse;
        }
        List<PartLight*> lstLights(currentscene->m_pLightManager->GetBumpMapLights());
        GLRender::EnablePixelShaders(GLRender::kPSBumpmap, pSkin->m_pMaterial->Textures(4).m_pObject,
                                     currentscene->m_pNormalizationCubeMap.m_pObject,
                                     currentscene->m_pNormalizationCubeMap.m_pObject,
                                     pSkin->m_pMaterial->Textures(0).m_pObject);
        GLRender::pfuncSetPixelShaderAmbientColor(currentscene->m_ambient, 1.0f);
        Quaternion qOrientation;
        Vector vPosition;
        pSkin->GetWorld(vPosition, qOrientation);
        Vector vEye = -qOrientation * (CurrentCamera->m_vPosition - vPosition);
        GLRender::Enable(Aurora::kCapVertexProgram);
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
        currentscene->m_pLightManager->DisableBumpMapLights();
        for (i = 0; i < lstLights.m_count; i++) {
            skinvp->Enable(pSkin, true);
            Vector vLight = lstLights[i]->m_vWorldPosition;
            Vector& vColor = lstLights[i]->m_vLightColour;
            vLight = -qOrientation * (vLight - vPosition);
            Vector vLightColor = Mul(vColor, vDiffuse * diffuseintensity);
            if (usebumpdiffuse) {
                GLRender::pfuncSetBumpLightColor(vLightColor, 1.0f);
            } else {
                GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
            }
            vLightColor = Mul(lstLights[i]->m_vLightColour,
                              (vSpecular * specularintensity) * pSkin->m_pMaterial->Textures(4).m_pObject->GetBumpIntensity());
            if (usebumpspecular) {
                GLRender::pfuncSetPixelShaderAmbientColor(vLightColor, 1.0f);
            } else {
                GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
            }
            GLRender::SetVertexShaderConstant(12, vLight.x, vLight.y, vLight.z, 1.0f);
            GLRender::SetVertexShaderConstant(13, vEye.x, vEye.y, vEye.z, 1.0f);
            GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f,
                                              9.0f / (lstLights[i]->m_fLightRadius *
                                                      lstLights[i]->m_fLightRadius * 2.0f),
                                              1.0f);
            RenderFlat(vertices);
        }
        if (lstLights.m_count == 0) {
#ifdef K2_QOL_BUMPMAPS
            // The program's colour is undefined without the light block: light it, and put the
            // missing bump light out of reach.
            skinvp->Enable(pSkin, true);
            GLRender::SetVertexShaderConstant(14, 1.0e20f, 0.0f, 0.0f, 1.0f);
#else
            skinvp->Enable(pSkin, false);
#endif
            GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
            GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
            RenderFlat(vertices);
        }
        GLRender::DisableClientState(Aurora::kClientStateAttrib12);
        GLRender::DisableClientState(Aurora::kClientStateAttrib13);
        GLRender::DisableClientState(Aurora::kClientStateAttrib14);
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendOne);
        GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
        GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 1.0f);
        GLRender::Enable(Aurora::kCapAlphaTest);
        currentscene->m_pLightManager->EnableBumpMapLights();
        currentscene->DoFog();
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    } else if (pSkin->m_pMaterial->HasNormalMap() && AurBumpMapCardValidate() && AurNV2xLevelShadersAvailable() &&
               enablebumpmap && usenewbumpyskin) {
        GLRender::Disable(Aurora::kCapAlphaTest);
        static VertexProgram* skinvp = new VertexProgram(szSkinBumpyWSVPARB, szNormalmapVPARBDeclaration);
        Vector vDiffuse;
        Vector vSpecular;
        if (pTriMesh != 0) {
            vSpecular = pSkin->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
            vDiffuse = pTriMesh->m_vDiffuse;
        }
        List<PartLight*> lstLights(currentscene->m_pLightManager->GetBumpMapLights());
        GLRender::EnablePixelShaders(GLRender::kPSNormalmap, pSkin->m_pMaterial->Textures(0).m_pObject,
                                     pSkin->m_pMaterial->Textures(4).m_pObject,
                                     currentscene->m_pNormalizationCubeMap.m_pObject,
                                     currentscene->m_pNormalizationCubeMap.m_pObject);
        GLRender::pfuncSetPixelShaderAmbientColor(currentscene->m_ambient, 1.0f);
        GLRender::ActivateTextureStage(1);
        GLRender::EnableClientState(Aurora::kClientStateTexCoord);
        GLRender::ActivateTextureStage(0);
        Quaternion qOrientation;
        Vector vPosition;
        pSkin->GetWorld(vPosition, qOrientation);
        Vector vEye = -qOrientation * (CurrentCamera->m_vPosition - vPosition);
        GLRender::Enable(Aurora::kCapVertexProgram);
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
        currentscene->m_pLightManager->DisableBumpMapLights();
        for (i = 0; i < lstLights.m_count; i++) {
            skinvp->Enable(pSkin, false);
            Vector vLight = lstLights[i]->m_vWorldPosition;
            Vector& vColor = lstLights[i]->m_vLightColour;
            vLight = -qOrientation * (vLight - vPosition);
            Vector vLightColor = Mul(vColor, vDiffuse * diffuseintensity);
            if (usebumpdiffuse) {
                GLRender::pfuncSetBumpLightColor(vLightColor, 1.0f);
            } else {
                GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
            }
            vLightColor = Mul(lstLights[i]->m_vLightColour,
                              (vSpecular * specularintensity) * pSkin->m_pMaterial->Textures(4).m_pObject->GetBumpIntensity());
            if (usebumpspecular) {
                GLRender::pfuncSetPixelShaderAmbientColor(vLightColor, 1.0f);
            } else {
                GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
            }
            GLRender::SetVertexShaderConstant(12, vLight.x, vLight.y, vLight.z, 1.0f);
            GLRender::SetVertexShaderConstant(13, vEye.x, vEye.y, vEye.z, 1.0f);
            GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f,
                                              9.0f / (lstLights[i]->m_fLightRadius *
                                                      lstLights[i]->m_fLightRadius * 2.0f),
                                              1.0f);
            RenderFlat(vertices);
        }
        if (lstLights.m_count == 0) {
            skinvp->Enable(pSkin, false);
            GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
            GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
            RenderFlat(vertices);
        }
        GLRender::ActivateTextureStage(1);
        GLRender::DisableClientState(Aurora::kClientStateTexCoord);
        GLRender::ActivateTextureStage(0);
        currentscene->DoFog();
        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendOne);
        GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
        GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 1.0f);
        static VertexProgram* skinDecalPassvp =
            new VertexProgram(usearbvertexprograms ? szSkinVPARB : cSkinVP, szNormalmapVPARBDeclaration);
        skinDecalPassvp->Enable(pSkin, true);
        if (enabledecal) {
            GLRender::ActivateTextureStage(0);
            pSkin->m_pMaterial->BindTexture0();
            RenderFlat(vertices);
        }
        GLRender::Enable(Aurora::kCapAlphaTest);
        currentscene->m_pLightManager->EnableBumpMapLights();
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    } else if (pSkin->m_pMaterial->HasBumpMap() && AurBumpMapCardValidate() && pTriMesh->HasTangentBases() &&
               AurNV2xLevelShadersAvailable() && enablebumpmap) {
        static VertexProgram* skinvp =
            new VertexProgram(usearbvertexprograms ? szSkinBumpyVPARB : cSkinBumpyVP, cSkinBumpyVPDeclaration);
        Vector vDiffuse;
        Vector vSpecular;
        if (pTriMesh != 0) {
            vSpecular = pSkin->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
            vDiffuse = pTriMesh->m_vDiffuse;
        }
        List<PartLight*> lstLights(currentscene->m_pLightManager->GetBumpMapLights());
        GLRender::EnablePixelShaders(GLRender::kPSBumpmap, pSkin->m_pMaterial->Textures(4).m_pObject,
                                     currentscene->m_pNormalizationCubeMap.m_pObject,
                                     currentscene->m_pNormalizationCubeMap.m_pObject,
                                     pSkin->m_pMaterial->Textures(0).m_pObject);
        GLRender::pfuncSetPixelShaderAmbientColor(currentscene->m_ambient, 1.0f);
        Quaternion qOrientation;
        Vector vPosition;
        pSkin->GetWorld(vPosition, qOrientation);
        Vector vEye = -qOrientation * (CurrentCamera->m_vPosition - vPosition);
        GLRender::Enable(Aurora::kCapVertexProgram);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        for (i = 0; i < lstLights.m_count; i++) {
            currentscene->m_pLightManager->DisableBumpMapLights();
            skinvp->Enable(pSkin, true);
            Vector vLight = lstLights[i]->m_vWorldPosition;
            Vector& vColor = lstLights[i]->m_vLightColour;
            vLight = -qOrientation * (vLight - vPosition);
            Vector vLightColor = Mul(vColor, vDiffuse * diffuseintensity);
            if (usebumpdiffuse) {
                GLRender::pfuncSetBumpLightColor(vLightColor, 1.0f);
            } else {
                GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
            }
            vLightColor = Mul(lstLights[i]->m_vLightColour,
                              (vSpecular * specularintensity) * pSkin->m_pMaterial->Textures(4).m_pObject->GetBumpIntensity());
            if (usebumpspecular) {
                GLRender::pfuncSetPixelShaderAmbientColor(vLightColor, 1.0f);
            } else {
                GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
            }
            GLRender::SetVertexShaderConstant(12, vLight.x, vLight.y, vLight.z, 1.0f);
            GLRender::SetVertexShaderConstant(13, vEye.x, vEye.y, vEye.z, 1.0f);
            GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f,
                                              9.0f / (lstLights[i]->m_fLightRadius *
                                                      lstLights[i]->m_fLightRadius * 2.0f),
                                              1.0f);
            RenderFlat(vertices);
            currentscene->m_pLightManager->EnableBumpMapLights();
        }
        if (lstLights.m_count == 0) {
            skinvp->Enable(pSkin, true);
            GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
            GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
            RenderFlat(vertices);
        }
        GLRender::DisableClientState(Aurora::kClientStateAttrib12);
        GLRender::DisableClientState(Aurora::kClientStateAttrib13);
        GLRender::DisableClientState(Aurora::kClientStateAttrib14);
        currentscene->DoFog();
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
        GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    } else {
        if ((pSkin->m_pGob != 0 && pSkin->m_pGob->m_texWatch.m_pObject != 0) || pSkin->m_pMaterial->HasEnvMap()) {
            CAurTexture* pEnvMap;
            if (pSkin->m_pGob != 0 && pSkin->m_pGob->m_texWatch.m_pObject != 0)
                pEnvMap = pSkin->m_pGob->m_texWatch.m_pObject;
            else
                pEnvMap = pSkin->m_pMaterial->Textures(5).m_pObject;
            VertexProgram* pProgram;
            if (pEnvMap->IsCubeMap())
                pProgram = GetSkinCubeMapVP();
            else
                pProgram = GetSkinSphereMapVP();
            pProgram->Enable(pSkin, true);
            if (AurATIValidate())
                RenderEnvironmentMapped(vertices, true, true);
            else
                RenderEnvironmentMapped(vertices, true, false);
            if (AurATIValidate()) {
                GLRender::EnablePixelShaders(GLRender::kPSNone, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
                currentscene->DoFog();
            }
        } else {
            GLRender::ActivateTextureStage(0);
            pSkin->m_pMaterial->BindTexture0();
            VertexProgram* pProgram;
            if (use3boneskinning) {
                static VertexProgram* skin3bonevp = new VertexProgram(cSkin3BoneVP, cSkin3BoneVPDeclaration);
                pProgram = skin3bonevp;
                pProgram->Enable(pSkin, true);
            } else {
                pProgram = GetSkinVP();
                pProgram->Enable(pSkin, true);
            }
            GLRender::EnablePixelShaders(GLRender::kPSDefault, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
            if (pSkin->m_pMaterial->HasBumpMap() && pTriMesh->HasTangentBases() && !AurNV2xLevelShadersAvailable()) {
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
                RenderFlat(vertices);
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            } else if (pSkin->m_pMaterial->HasBumpMap() && pTriMesh->HasTangentBases() && !AurBumpMapCardValidate()) {
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
                RenderFlat(vertices);
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            } else
                RenderFlat(vertices);
            if (AurATIValidate()) {
                GLRender::EnablePixelShaders(GLRender::kPSNone, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
                currentscene->DoFog();
            }
            GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        }
    }
    GLRender::Disable(Aurora::kCapVertexProgram);
}
#else
void RenderSkinnedVP(VertexPrimitiveSkinned* vertices)
{
    Vector vZero;
    int i;
    PartTriMesh* pSkin = vertices->m_pPart->AsPartSkin();
    MdlNodeSkin* pNode = static_cast<MdlNodeSkin*>(pSkin->m_pNode);
    if (pNode->m_nTexCoordSets == 0)
        return;
    Gob* pObject = 0;
    PartTriMesh* pMesh = pSkin->AsPartTriMesh();
    MdlNodeTriMesh* pTriMesh = 0;
    if (pMesh != 0) {
        pTriMesh = static_cast<MdlNodeTriMesh*>(pSkin->m_pNode);
        pObject = pMesh->m_pGob;
    }
    bool bHologram = pSkin->m_bHologramRendering;
    if (bHologram && pTriMesh->m_bHologramDoNotDraw)
        return;
    vertices->SetupVertexArraysStandard();
    Matrix mRotation;
    static List<Quaternion> qbones;
    static List<Vector> tbones;

    if (usearbvertexprograms)
        ASLgl::glEnable(GL_VERTEX_PROGRAM_ARB);
    else
        GLRender::Enable(Aurora::kCapVertexProgram);
    GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);
    GLRender::SetVertexShaderConstant(17, currentscene->m_fFogStart, currentscene->m_fFogEnd,
                                      currentscene->m_bFogEnabled ? 1.0f : 0.0f, 0.5f);

    Part* pPart = pSkin;
    char bRendered = vertices->m_pPart->m_pGob->m_bBonesDirty;
    if (bRendered) {
        while (pPart->m_pParent != 0)
            pPart = static_cast<Part*>(pPart->m_pParent);
        qbones.m_count = 0;
        tbones.m_count = 0;
        GatherBones(pPart, tbones, qbones, Vector(), Quaternion());
        Gob* pGob = vertices->m_pPart->m_pGob;
        pGob->m_bBonesDirty = 0;
    }

    pPart = pSkin;
    Vector vTranslation = -pPart->m_qLocalOrientation * -pPart->m_vLocalPosition;
    Quaternion qRotation = -pPart->m_qLocalOrientation;
    while (pPart->m_pParent != 0) {
        pPart = static_cast<Part*>(pPart->m_pParent);
        vTranslation = vTranslation + qRotation * (-pPart->m_qLocalOrientation * -pPart->m_vLocalPosition);
        qRotation = qRotation * -pPart->m_qLocalOrientation;
    }
    for (i = 0; i < pNode->m_nBoneCount; i++) {
        int nBone = static_cast<int>(pNode->m_paBoneMap[i]);
        if (nBone == -1)
            continue;
        Vector vBone = vTranslation + qRotation * tbones[i] + qRotation * (qbones[i] * pNode->m_lTBoneRefInv[i]);
        Quaternion qBone = qRotation * qbones[i] * pNode->m_lQBoneRefInv[i];
        mRotation = qBone.getmatrix();
        int nRegister = 18 + 3 * nBone;
        const Vector& vFirst = mRotation.Rows()[0];
        const Vector& vSecond = mRotation.Rows()[1];
        const Vector& vThird = mRotation.Rows()[2];
        GLRender::SetVertexShaderConstant(nRegister, vFirst.x, vSecond.x, vThird.x, vBone.x);
        GLRender::SetVertexShaderConstant(++nRegister, vFirst.y, vSecond.y, vThird.y, vBone.y);
        GLRender::SetVertexShaderConstant(nRegister + 1, vFirst.z, vSecond.z, vThird.z, vBone.z);
    }

    if (pSkin->m_pMaterial->HasBumpMap() && pSkin->m_pMaterial->HasBumpyShinyMap() && pTriMesh->HasTangentBases() &&
        AurBumpyShinyAvailable() && enablebumpyshiny) {
        ASLgl::glPushAttrib(GL_LIGHTING_BIT | GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT);
        GLRender::Enable(Aurora::kCapBlend);
        GLRender::Disable(Aurora::kCapAlphaTest);
        if (bHologram) {
            static VertexProgram* holoBumpyShinySkinVP =
                new VertexProgram(cHoloSkinVPARB, cBumpyShinySkinVPDeclaration);
            GLRender::DisableClientState(Aurora::kClientStateNormal);
            holoBumpyShinySkinVP->Enable(pSkin, false);
            if (g_ForceSight) {
                GLRender::EnablePixelShaders(GLRender::kPSHoloDesat, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
            } else {
                GLRender::EnablePixelShaders(GLRender::kPSHolo, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendSrcAlpha);
            }
            RenderFlat(vertices);
            GLRender::EnablePixelShaders(GLRender::kPSHoloOff, 0, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            if (usearbvertexprograms) {
                ASLgl::glDisableVertexAttribArrayARB(12);
                ASLgl::glDisableVertexAttribArrayARB(13);
                ASLgl::glDisableVertexAttribArrayARB(14);
            }
            GLRender::EnableClientState(Aurora::kClientStateNormal);
            ASLgl::glPopAttrib();
        } else {
#ifdef K2_QOL_BUMPMAPS
            // The PC's two passes: the reflection off the bump map (an opaque creature's, out of
            // force sight), then the lit diffuse over it, the reflection showing through where the
            // diffuse's alpha is below 1.
            if (pObject != 0 && pObject->m_fFadeAlpha >= 1.0f && g_ForceSight == 0) {
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
                GLRender::DisableClientState(Aurora::kClientStateNormal);
                GLRender::SetVertexShaderConstant(15, 1.0f, 0.0f, 1.0f, 0.0f);
                g_pBumpyShinySkinPass1->Enable(pSkin, false);
                GLRender::EnablePixelShaders(GLRender::kPSBumpyShinyTextures, pSkin->m_pMaterial->Textures(4).m_pObject, 0, 0,
                                                  pSkin->m_pMaterial->Textures(5).m_pObject);
                GLRender::EnablePixelShaders(GLRender::kPSBumpyShiny, 0, 0, 0, 0);
                RenderFlat(vertices);
                GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
                GLRender::EnablePixelShaders(GLRender::kPSBumpyShinyOff, 0, 0, 0, 0);
                GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
                GLRender::EnableClientState(Aurora::kClientStateNormal);
            }
            ASLgl::glPopAttrib();
            GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 1.0f);
            VertexProgram* pPass2 = (use3boneskinning != 0 && g_pBumpyShinySkinPass2_3bone != 0)
                                        ? g_pBumpyShinySkinPass2_3bone : g_pBumpyShinySkinPass2;
            pPass2->Enable(pSkin, true);
            if (enabledecal) {
                GLRender::ActivateTextureStage(0);
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendInvSrcAlpha);
                if (g_ForceSight != 0) {
                    SetupForceSightShader(pObject, GLRender::kPSFGlow, GLRender::kPSDesat, 0, 0, 0, 0, false);
                } else {
                    // The PC's fixed-function texture times light, which only a program draws here.
                    GLRender::EnablePixelShaders(GLRender::kPSDefault, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
                }
                pSkin->m_pMaterial->BindTexture0();
                RenderFlat(vertices);
                if (g_ForceSight != 0) {
                    GLRender::EnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
                    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
                    RenderInterface::SetDepthMask(1);
                }
            }
            GLRender::Enable(Aurora::kCapAlphaTest);
#else
            g_pBumpyShinySkinPass1->Enable(pSkin, true);
            pSkin->m_pMaterial->BindTexture0();
            GLRender::EnablePixelShaders(GLRender::kPSBumpyShinyTextures, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0,
                                              pSkin->m_pMaterial->Textures(5).m_pObject);
            GLRender::EnablePixelShaders(GLRender::kPSBumpyShiny, 0, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
            RenderFlat(vertices);
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendInvSrcAlpha);
            GLRender::Enable(Aurora::kCapAlphaTest);
#endif
        }
    } else if (pSkin->m_pMaterial->HasBumpMap() && AurBumpMapCardValidate() && pTriMesh->HasTangentBases() &&
               AurNV2xLevelShadersAvailable() && enablebumpmap && usenewbumpyskin) {
        GLRender::Disable(Aurora::kCapAlphaTest);
        static VertexProgram* skinvp =
            new VertexProgram(usearbvertexprograms ? szNewSkinBumpyVPARB : cNewSkinBumpyVP, cSkinBumpyVPDeclaration);
        if (bHologram) {
            static VertexProgram* holoNewSkinBumpyVP = new VertexProgram(cHoloSkinVPARB, cSkinBumpyVPDeclaration);
            holoNewSkinBumpyVP->Enable(pSkin, false);
            if (g_ForceSight) {
                GLRender::EnablePixelShaders(GLRender::kPSHoloDesat, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
            } else {
                GLRender::EnablePixelShaders(GLRender::kPSHolo, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendSrcAlpha);
            }
            RenderFlat(vertices);
            GLRender::EnablePixelShaders(GLRender::kPSHoloOff, 0, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        } else {
            Vector vDiffuse;
            Vector vSpecular;
            if (pTriMesh != 0) {
                vSpecular = pSkin->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
                vDiffuse = pTriMesh->m_vDiffuse;
            }
            List<PartLight*> lstLights(currentscene->m_pLightManager->GetBumpMapLights());
            if (g_ForceSight == 0) {
                GLRender::EnablePixelShaders(GLRender::kPSBumpmap, pSkin->m_pMaterial->Textures(4).m_pObject,
                                             currentscene->m_pNormalizationCubeMap.m_pObject,
                                             currentscene->m_pNormalizationCubeMap.m_pObject,
                                             pSkin->m_pMaterial->Textures(0).m_pObject);
                GLRender::pfuncSetPixelShaderAmbientColor(currentscene->m_ambient, 1.0f);
                Quaternion qOrientation;
                Vector vPosition;
                pSkin->GetWorld(vPosition, qOrientation);
                Vector vEye = -qOrientation * (CurrentCamera->m_vPosition - vPosition);
                GLRender::Enable(Aurora::kCapVertexProgram);
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
                currentscene->m_pLightManager->DisableBumpMapLights();
                GLRender::Disable(Aurora::kCapFog);
                for (i = 0; i < lstLights.m_count; i++) {
                    skinvp->Enable(pSkin, false);
                    Vector vLight = lstLights[i]->m_vWorldPosition;
                    Vector& vColor = lstLights[i]->m_vLightColour;
                    vLight = -qOrientation * (vLight - vPosition);
                    Vector vLightColor = Mul(vColor, vDiffuse * diffuseintensity);
                    if (usebumpdiffuse) {
                        GLRender::pfuncSetBumpLightColor(vLightColor, 1.0f);
                    } else {
                        GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
                    }
                    vLightColor = Mul(lstLights[i]->m_vLightColour,
                                      (vSpecular * specularintensity) * pSkin->m_pMaterial->Textures(4).m_pObject->GetBumpIntensity());
                    if (usebumpspecular) {
                        GLRender::pfuncSetPixelShaderAmbientColor(vLightColor, 1.0f);
                    } else {
                        GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
                    }
                    GLRender::SetVertexShaderConstant(12, vLight.x, vLight.y, vLight.z, 1.0f);
                    GLRender::SetVertexShaderConstant(13, vEye.x, vEye.y, vEye.z, 1.0f);
                    GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f,
                                                      9.0f / (lstLights[i]->m_fLightRadius *
                                                              lstLights[i]->m_fLightRadius * 2.0f),
                                                      1.0f);
                    RenderFlat(vertices);
                }
                if (lstLights.m_count == 0) {
                    skinvp->Enable(pSkin, false);
                    GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
                    GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
                    RenderFlat(vertices);
                }
            }
            if (usearbvertexprograms) {
                ASLgl::glDisableVertexAttribArrayARB(12);
                ASLgl::glDisableVertexAttribArrayARB(13);
                ASLgl::glDisableVertexAttribArrayARB(14);
            } else {
                GLRender::DisableClientState(Aurora::kClientStateAttrib12);
                GLRender::DisableClientState(Aurora::kClientStateAttrib13);
                GLRender::DisableClientState(Aurora::kClientStateAttrib14);
            }
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendOne);
            GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
            GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
            GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 1.0f);
            static VertexProgram* skinDecalPassvp =
                new VertexProgram(usearbvertexprograms ? szSkinVPARB : cSkinVP, cSkinBumpyVPDeclaration);
            skinDecalPassvp->Enable(pSkin, true);
            if (enabledecal) {
                GLRender::ActivateTextureStage(0);
                pSkin->m_pMaterial->BindTexture0();
                if (g_ForceSight)
                    SetupForceSightShader(pObject, GLRender::kPSFGlow, GLRender::kPSDesat, 0, 0, 0, 0, false);
                RenderFlat(vertices);
                if (g_ForceSight) {
                    GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
                    GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
                }
            }
            GLRender::Enable(Aurora::kCapAlphaTest);
            currentscene->m_pLightManager->EnableBumpMapLights();
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            currentscene->DoFog();
            if (currentscene->m_bFogEnabled) {
                static VertexProgram* skinFogVP =
                    new VertexProgram(usearbvertexprograms ? szSkinFogVPARB : 0, cSkinBumpyVPDeclaration);
                skinFogVP->Enable(pSkin, false);
                GLRender::EnablePixelShaders(GLRender::kPSFog, 0, 0, 0, 0);
                RenderFlat(vertices);
                GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
            }
        }
    } else if (pSkin->m_pMaterial->HasNormalMap() && AurBumpMapCardValidate() && AurNV2xLevelShadersAvailable() &&
               enablebumpmap && usenewbumpyskin) {
        GLRender::Disable(Aurora::kCapAlphaTest);
        static VertexProgram* skinvp = new VertexProgram(szSkinBumpyWSVPARB, szNormalmapVPARBDeclaration);
        if (bHologram) {
            static VertexProgram* holoSkinBumpyWSVP = new VertexProgram(cHoloSkinVPARB, szNormalmapVPARBDeclaration);
            holoSkinBumpyWSVP->Enable(pSkin, false);
            if (g_ForceSight) {
                GLRender::EnablePixelShaders(GLRender::kPSHoloDesat, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
            } else {
                GLRender::EnablePixelShaders(GLRender::kPSHolo, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendSrcAlpha);
            }
            RenderFlat(vertices);
            GLRender::EnablePixelShaders(GLRender::kPSHoloOff, 0, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        } else {
            Vector vDiffuse;
            Vector vSpecular;
            if (pTriMesh != 0) {
                vSpecular = pSkin->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
                vDiffuse = pTriMesh->m_vDiffuse;
            }
            List<PartLight*> lstLights(currentscene->m_pLightManager->GetBumpMapLights());
            GLRender::EnablePixelShaders(GLRender::kPSNormalmap, pSkin->m_pMaterial->Textures(0).m_pObject,
                                         pSkin->m_pMaterial->Textures(4).m_pObject,
                                         currentscene->m_pNormalizationCubeMap.m_pObject,
                                         currentscene->m_pNormalizationCubeMap.m_pObject);
            GLRender::pfuncSetPixelShaderAmbientColor(currentscene->m_ambient, 1.0f);
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
            Quaternion qOrientation;
            Vector vPosition;
            pSkin->GetWorld(vPosition, qOrientation);
            Vector vEye = -qOrientation * (CurrentCamera->m_vPosition - vPosition);
            GLRender::Enable(Aurora::kCapVertexProgram);
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
            currentscene->m_pLightManager->DisableBumpMapLights();
            for (i = 0; i < lstLights.m_count; i++) {
                skinvp->Enable(pSkin, false);
                Vector vLight = lstLights[i]->m_vWorldPosition;
                Vector& vColor = lstLights[i]->m_vLightColour;
                vLight = -qOrientation * (vLight - vPosition);
                Vector vLightColor = Mul(vColor, vDiffuse * diffuseintensity);
                if (usebumpdiffuse) {
                    GLRender::pfuncSetBumpLightColor(vLightColor, 1.0f);
                } else {
                    GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
                }
                vLightColor = Mul(lstLights[i]->m_vLightColour,
                                  (vSpecular * specularintensity) * pSkin->m_pMaterial->Textures(4).m_pObject->GetBumpIntensity());
                if (usebumpspecular) {
                    GLRender::pfuncSetPixelShaderAmbientColor(vLightColor, 1.0f);
                } else {
                    GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
                }
                GLRender::SetVertexShaderConstant(12, vLight.x, vLight.y, vLight.z, 1.0f);
                GLRender::SetVertexShaderConstant(13, vEye.x, vEye.y, vEye.z, 1.0f);
                GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f,
                                                  9.0f / (lstLights[i]->m_fLightRadius *
                                                          lstLights[i]->m_fLightRadius * 2.0f),
                                                  1.0f);
                RenderFlat(vertices);
            }
            if (lstLights.m_count == 0) {
                skinvp->Enable(pSkin, false);
                GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
                GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
                RenderFlat(vertices);
            }
            GLRender::ActivateTextureStage(1);
            GLRender::DisableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
            currentscene->DoFog();
            GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendOne);
            GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
            GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
            GLRender::SetVertexShaderConstant(15, 1.0f, 1.0f, 1.0f, 1.0f);
            static VertexProgram* skinDecalPassvp =
                new VertexProgram(usearbvertexprograms ? szSkinVPARB : cSkinVP, szNormalmapVPARBDeclaration);
            skinDecalPassvp->Enable(pSkin, true);
            if (enabledecal) {
                GLRender::ActivateTextureStage(0);
                pSkin->m_pMaterial->BindTexture0();
                RenderFlat(vertices);
            }
            GLRender::Enable(Aurora::kCapAlphaTest);
            currentscene->m_pLightManager->EnableBumpMapLights();
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        }
    } else if (pSkin->m_pMaterial->HasBumpMap() && AurBumpMapCardValidate() && pTriMesh->HasTangentBases() &&
               AurNV2xLevelShadersAvailable() && enablebumpmap) {
        static VertexProgram* skinvp =
            new VertexProgram(usearbvertexprograms ? szSkinBumpyVPARB : cSkinBumpyVP, cSkinBumpyVPDeclaration);
        if (bHologram) {
            static VertexProgram* holoSkinBumpyVP = new VertexProgram(cHoloSkinVPARB, cSkinBumpyVPDeclaration);
            holoSkinBumpyVP->Enable(pSkin, false);
            if (g_ForceSight) {
                GLRender::EnablePixelShaders(GLRender::kPSHoloDesat, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
            } else {
                GLRender::EnablePixelShaders(GLRender::kPSHolo, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendSrcAlpha);
            }
            RenderFlat(vertices);
            GLRender::EnablePixelShaders(GLRender::kPSHoloOff, 0, 0, 0, 0);
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        } else {
            Vector vDiffuse;
            Vector vSpecular;
            if (pTriMesh != 0) {
                vSpecular = pSkin->m_pMaterial->Textures(4).m_pObject->GetSpecularColor();
                vDiffuse = pTriMesh->m_vDiffuse;
            }
            List<PartLight*> lstLights(currentscene->m_pLightManager->GetBumpMapLights());
            GLRender::EnablePixelShaders(GLRender::kPSBumpmap, pSkin->m_pMaterial->Textures(4).m_pObject,
                                         currentscene->m_pNormalizationCubeMap.m_pObject,
                                         currentscene->m_pNormalizationCubeMap.m_pObject,
                                         pSkin->m_pMaterial->Textures(0).m_pObject);
            GLRender::pfuncSetPixelShaderAmbientColor(currentscene->m_ambient, 1.0f);
            Quaternion qOrientation;
            Vector vPosition;
            pSkin->GetWorld(vPosition, qOrientation);
            Vector vEye = -qOrientation * (CurrentCamera->m_vPosition - vPosition);
            GLRender::Enable(Aurora::kCapVertexProgram);
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            for (i = 0; i < lstLights.m_count; i++) {
                currentscene->m_pLightManager->DisableBumpMapLights();
                skinvp->Enable(pSkin, true);
                Vector vLight = lstLights[i]->m_vWorldPosition;
                Vector& vColor = lstLights[i]->m_vLightColour;
                vLight = -qOrientation * (vLight - vPosition);
                Vector vLightColor = Mul(vColor, vDiffuse * diffuseintensity);
                if (usebumpdiffuse) {
                    GLRender::pfuncSetBumpLightColor(vLightColor, 1.0f);
                } else {
                    GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
                }
                vLightColor = Mul(lstLights[i]->m_vLightColour,
                                  (vSpecular * specularintensity) * pSkin->m_pMaterial->Textures(4).m_pObject->GetBumpIntensity());
                if (usebumpspecular) {
                    GLRender::pfuncSetPixelShaderAmbientColor(vLightColor, 1.0f);
                } else {
                    GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
                }
                GLRender::SetVertexShaderConstant(12, vLight.x, vLight.y, vLight.z, 1.0f);
                GLRender::SetVertexShaderConstant(13, vEye.x, vEye.y, vEye.z, 1.0f);
                GLRender::SetVertexShaderConstant(14, 1.0f, 0.0f,
                                                  9.0f / (lstLights[i]->m_fLightRadius *
                                                          lstLights[i]->m_fLightRadius * 2.0f),
                                                  1.0f);
                RenderFlat(vertices);
                currentscene->m_pLightManager->EnableBumpMapLights();
            }
            if (lstLights.m_count == 0) {
                skinvp->Enable(pSkin, true);
                GLRender::pfuncSetBumpLightColor(vZero, 1.0f);
                GLRender::pfuncSetPixelShaderAmbientColor(vZero, 1.0f);
                RenderFlat(vertices);
            }
            if (usearbvertexprograms) {
                ASLgl::glDisableVertexAttribArrayARB(12);
                ASLgl::glDisableVertexAttribArrayARB(13);
                ASLgl::glDisableVertexAttribArrayARB(14);
            } else {
                GLRender::DisableClientState(Aurora::kClientStateAttrib12);
                GLRender::DisableClientState(Aurora::kClientStateAttrib13);
                GLRender::DisableClientState(Aurora::kClientStateAttrib14);
            }
            currentscene->DoFog();
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            GLRender::EnablePixelShaders(GLRender::kPSBumpmapOff, 0, 0, 0, 0);
            GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
        }
    } else {
        VertexProgram* pProgram;
        if ((pSkin->m_pGob != 0 && pSkin->m_pGob->m_texWatch.m_pObject != 0) || pSkin->m_pMaterial->HasEnvMap()) {
            CAurTexture* pEnvMap;
            if (pSkin->m_pGob != 0 && pSkin->m_pGob->m_texWatch.m_pObject != 0)
                pEnvMap = pSkin->m_pGob->m_texWatch.m_pObject;
            else
                pEnvMap = pSkin->m_pMaterial->Textures(5).m_pObject;
            if (bHologram) {
                static VertexProgram* holoCubeMapVP = new VertexProgram(cHoloSkinVPARB, cSkinCubeMapVPDeclaration);
                static VertexProgram* holoSphereMapVP =
                    new VertexProgram(cHoloSkinVPARB, cSkinSphereMapVPDeclaration);
                if (pEnvMap->IsCubeMap())
                    holoCubeMapVP->Enable(pSkin, false);
                else
                    holoSphereMapVP->Enable(pSkin, false);
                if (g_ForceSight) {
                    GLRender::EnablePixelShaders(GLRender::kPSHoloDesat, 0, 0, 0, 0);
                    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
                } else {
                    GLRender::EnablePixelShaders(GLRender::kPSHolo, 0, 0, 0, 0);
                    GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendSrcAlpha);
                }
                RenderFlat(vertices);
                GLRender::EnablePixelShaders(GLRender::kPSHoloOff, 0, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            } else {
                pProgram = GetSkinCubeMapVP();
                if (AurATIValidate()) {
                    if (!currentscene->m_bFogEnabled) {
                        GLRender::SetFogModev(Aurora::kCapFogColor, vZero);
                        GLRender::SetFogModef(Aurora::kCapFogStart, 1000.0f);
                        GLRender::SetFogModef(Aurora::kCapFogEnd, 2000.0f);
                    }
#ifdef K2_QOL_IMPROVEMENTS
                    // The PC fragment program fogs in the shader; Android's shader dialect already fogs
                    // every draw, so turning fixed-function fog off here would leave the mesh unfogged.
                    if (currentscene->m_bFogEnabled == 0)
#endif
                    GLRender::Disable(Aurora::kCapFog);
                    float afFogColor[4];
                    afFogColor[0] = pSkin->m_pGob->m_pScene->m_vFogColor.x;
                    afFogColor[1] = pSkin->m_pGob->m_pScene->m_vFogColor.y;
                    afFogColor[2] = pSkin->m_pGob->m_pScene->m_vFogColor.z;
                    afFogColor[3] = 1.0f;
                    if (AuroraUseARBShaders())
                        ASLgl::glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 1, afFogColor);
                }
                pProgram->Enable(pSkin, true);
                if (AurATIValidate())
                    RenderEnvironmentMapped(vertices, true, true);
                else
                    RenderEnvironmentMapped(vertices, true, false);
                if (AurATIValidate()) {
                    GLRender::EnablePixelShaders(GLRender::kPSNone, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
                    currentscene->DoFog();
                }
            }
        } else {
            GLRender::ActivateTextureStage(0);
            pSkin->m_pMaterial->BindTexture0();
            if (AurATIValidate() && currentscene->m_bFogEnabled) {
#ifndef K2_QOL_IMPROVEMENTS   // see the environment-mapped arm above
                GLRender::Disable(Aurora::kCapFog);
#endif
                GLRender::EnablePixelShaders(GLRender::kPSStandardFog, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
                float afFogColor[4];
                afFogColor[0] = pSkin->m_pGob->m_pScene->m_vFogColor.x;
                afFogColor[1] = pSkin->m_pGob->m_pScene->m_vFogColor.y;
                afFogColor[2] = pSkin->m_pGob->m_pScene->m_vFogColor.z;
                afFogColor[3] = 1.0f;
                if (AuroraUseARBShaders())
                    ASLgl::glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 1, afFogColor);
            }
            if (use3boneskinning) {
                static VertexProgram* skin3bonevp = new VertexProgram(cSkin3BoneVP, cSkin3BoneVPDeclaration);
                pProgram = skin3bonevp;
                pProgram->Enable(pSkin, true);
            } else {
                pProgram = GetSkinVP(bHologram);
                pProgram->Enable(pSkin, true);
            }
            if (pSkin->m_pMaterial->HasBumpMap() && pTriMesh->HasTangentBases() && !AurNV2xLevelShadersAvailable()) {
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
                RenderFlat(vertices);
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            } else if (pSkin->m_pMaterial->HasBumpMap() && pTriMesh->HasTangentBases() && !AurBumpMapCardValidate()) {
                GLRender::EnablePixelShaders(GLRender::kPSDefault, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
                GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendZero);
                if (g_ForceSight)
                    SetupForceSightShader(pObject, GLRender::kPSFGlow, GLRender::kPSDesat, 0, 0, 0, 0, false);
                RenderFlat(vertices);
                if (g_ForceSight) {
                    GLRender::EnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
                    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
                    RenderInterface::SetDepthMask(1);
                }
                GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
            } else {
                GLRender::EnablePixelShaders(GLRender::kPSDefault, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
                if (bHologram) {
                    if (g_ForceSight) {
                        GLRender::EnablePixelShaders(GLRender::kPSHoloDesat, 0, 0, 0, 0);
                        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
                    } else {
                        GLRender::EnablePixelShaders(GLRender::kPSHolo, 0, 0, 0, 0);
                        GLRender::SetBlendFunc(Aurora::kBlendOne, Aurora::kBlendSrcAlpha);
                    }
                } else if (g_ForceSight) {
                    SetupForceSightShader(pObject, GLRender::kPSFGlow, GLRender::kPSDesat, 0, 0, 0, 0, false);
                }
                RenderFlat(vertices);
                if (bHologram) {
                    GLRender::EnablePixelShaders(GLRender::kPSHoloOff, 0, 0, 0, 0);
                    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
                } else if (g_ForceSight) {
                    GLRender::EnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
                    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
                    RenderInterface::SetDepthMask(1);
                }
            }
            if (AurATIValidate()) {
                GLRender::EnablePixelShaders(GLRender::kPSNone, pSkin->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
                currentscene->DoFog();
            }
        }
    }
    if (usearbvertexprograms) {
        ASLgl::glBindProgramARB(GL_VERTEX_PROGRAM_ARB, 0);
        ASLgl::glDisable(GL_VERTEX_PROGRAM_ARB);
    } else {
        GLRender::Disable(Aurora::kCapVertexProgram);
    }
}
#endif

// Renders through the motion-blur vertex-program path: gathers the bone frames, then uploads the
// camera-relative blur vector and the motion-blur side axis to the vertex-program constants.
void RenderSkinnedVPBlur(VertexPrimitiveSkinned* vertices)
{
    PartTriMesh* pTri = vertices->m_pPart->AsPartSkin();
    MdlNodeSkin* node = static_cast<MdlNodeSkin*>(pTri->m_pNode);
    if (node->m_nTexCoordSets != 0) {                            // zero coordinate sets skip the body and the epilogue
    pTri->AsPartTriMesh();   // result discarded

    Vector vBlur = pTri->m_pGob->m_vPosition - pTri->m_pGob->m_vPreviousPosition;
    float fMag = magnitude(vBlur);

    if (fMag > 0.0f) {
        vertices->SetupVertexArraysStandard();
        Matrix mRotation;

        static List<Quaternion> qbones;
        static List<Vector> tbones;
        qbones.m_count = 0;
        tbones.m_count = 0;

RenderInterface::SetDepthMask(0);
        GLRender::Enable(Aurora::kCapVertexProgram);

        Part* pTop = pTri;
        Vector vPos = -pTri->m_qLocalOrientation * -pTri->m_vLocalPosition;
        Quaternion qAcc = -pTri->m_qLocalOrientation;
        while (pTop->m_pParent != 0)
        {
            pTop = static_cast<Part*>(pTop->m_pParent);
            vPos = vPos + qAcc * (-pTop->m_qLocalOrientation * -pTop->m_vLocalPosition);
            qAcc = qAcc * -pTop->m_qLocalOrientation;
        }
        GatherBones(pTop, tbones, qbones, vPos, qAcc);

        // For each bone, rotate the bone position and upload the rotation rows as constants.
        for (int i = 0; i < node->m_nBoneCount; i++)
        {
            int nBone = static_cast<int>(node->m_paBoneMap[i]);   // the bone index is stored as a float
            if (nBone != -1)
            {
                tbones[i] = tbones[i] + qbones[i] * node->m_lTBoneRefInv[i];
                qbones[i] = qbones[i] * node->m_lQBoneRefInv[i];
                mRotation = qbones[i].getmatrix();
                Vector& vBoneTranslation = tbones[i];
                nBone = 18 + 3 * nBone;
                GLRender::SetVertexShaderConstant(nBone++, mRotation.m_f[0], mRotation.m_f[3], mRotation.m_f[6], vBoneTranslation.x);
                GLRender::SetVertexShaderConstant(nBone++, mRotation.m_f[1], mRotation.m_f[4], mRotation.m_f[7], vBoneTranslation.y);
                GLRender::SetVertexShaderConstant(nBone, mRotation.m_f[2], mRotation.m_f[5], mRotation.m_f[8], vBoneTranslation.z);
            }
        }

        // Motion-blur view transform.
        static VertexProgram* skinmotionblurvp =
            new VertexProgram(cSkinMotionBlurVP, cSkinMotionBlurVPDeclaration);

        Quaternion qWorld;
        Vector vWorldPos;
        pTri->GetWorld(vWorldPos, qWorld);
        Vector vCam = -qWorld * (CurrentCamera->m_vPosition - vWorldPos);
        Vector vSide = cross(vBlur, pTri->m_pGob->m_qOrientation.zdir());
        vBlur = -qWorld * vBlur;
        vSide = -qWorld * vSide;
        fMag = fMag / (2.0f * DeltaT);
        Vector vOrigin;
        vOrigin = -qWorld * (pTri->m_pGob->m_vPosition - vWorldPos);

        GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);
        GLRender::SetVertexShaderConstant(17, vOrigin.x, vOrigin.y, vOrigin.z, 0.15f);
        vBlur = normalize(vBlur);
        GLRender::SetVertexShaderConstant(12, vBlur.x, vBlur.y, vBlur.z, 1.0f);
        float fMaxBlurLength = pTri->m_pGob->m_fMaxBlurLength;
        GLRender::SetVertexShaderConstant(14, fMag, fMaxBlurLength, 0.01f, 0.85f);
        GLRender::SetVertexShaderConstant(69, vSide.x, vSide.y, vSide.z, 0.5f);
        GLRender::SetVertexShaderConstant(13, 0.0f, 0.0f, 0.0f, 0.0f);

        Vector vCameraToOrigin = vOrigin - vCam;
        Vector vProjection = vBlur * dot(vCameraToOrigin, vBlur);
        if (vProjection.x * vProjection.x + vProjection.y * vProjection.y + vProjection.z * vProjection.z >
            dot(vCameraToOrigin, vCameraToOrigin) * 0.75f * 0.75f)
        {
            if (magnitude(vCameraToOrigin + vBlur) > magnitude(vCameraToOrigin - vBlur))
            {
                GLRender::SetVertexShaderConstant(13, 1.0f, 0.0f, 0.0f, 0.0f);
                GLRender::SetFrontFace(Aurora::kCullCW);               // GL_CW
            }
        }

        GLRender::EnablePixelShaders(GLRender::kPSMotionBlur, pTri->m_pMaterial->Textures(0).m_pObject, 0, 0, 0);
        skinmotionblurvp->Enable(pTri, true);
        RenderFlat(vertices);
        GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
    }
    GLRender::SetFrontFace(Aurora::kCullCCW);                           // GL_CCW
    GLRender::Disable(Aurora::kCapVertexProgram);
    }
}

// PartSkin, the skinned part flavour, and the MdlNodeSkin draw node.

class CAurTexture;
class VertexProgram;

// GL backend shims.

// Vendor capability gates.
bool AurNV2xLevelShadersAvailable();
bool AurNonRadeon8500Validate();

// Globals shared with the other engine draw paths.
int renderskin = 1;
extern int  usevertexprograms;
extern int  doskinshadows;
extern int  useshadowmethod;
extern float epsilon;
extern int  usearbvertexprograms;
class Scene;
extern bool g_ForceSight;
extern unsigned char g_useDistortionOutput;
extern int  quaternionidentityoptimization;
VertexProgram* g_pSkinBumpedOutVP;
// The tangent-bases variant, chosen when the mesh node carries tangent bases.
VertexProgram* g_pSkinBumpedOutWithTangentVP;

// Helpers the draw family drives.
void RenderSkinned(VertexPrimitiveSkinned* p, bool bumped);
void RenderSkinnedVP(VertexPrimitiveSkinned* p);
void RenderSkinnedVPBlur(VertexPrimitiveSkinned* p);
void RenderFlat(VertexPrimitiveFlat* p);
// Clips a ray against a plane, given the plane's a/b/c components plus its d offset, a ray start
// and a cap point.
Vector planelineintersection(const Vector& v, float f, const Vector& a, const Vector& b);
void SetBumpedOutShellIos(float f);
void SetupForceSightShader(Gob* gob, int a, int b, CAurTexture* c1, CAurTexture* c2,
                           CAurTexture* c3, CAurTexture* c4, bool flag);
// Recursive bone-frame accumulator shared with the shell render.
void GatherBones(Part* part, List<Vector>& outVectors, List<Quaternion>& outQuats,
                 Vector pos, Quaternion orient);

// PostProcess's private helpers and the C runtime.
int FindPartIndexDFS(Part* part, char* pszName);
void MakeInlinePartList(Part* part, List<Part*>& out);
#include "port/libcstring.h"

// The skin node's parser-table factory.
Part* MdlNodeSkin::InternalCreateInstance(Gob* pGob)
{
    PartSkin* pPart = new PartSkin(this);
    pGob->m_cHasSkin = 1;
    return pPart;
}

// Recursive bone-frame accumulator shared with the shell render and PostProcess.
void GatherBones(Part* part, List<Vector>& outVectors, List<Quaternion>& outQuats,
                 Vector pos, Quaternion orient)
{
    Vector posOut = pos + orient * part->m_vLocalPosition;
    orient = orient * part->m_qLocalOrientation;
    outVectors.Add(posOut);
    outQuats.Add(orient);
    for (int i = 0; i < part->m_aChildren.m_count; i++)
        GatherBones(part->m_aChildren.m_pData[i], outVectors, outQuats, posOut, orient);
}

// Member instantiations only.
template void List<Vector>::Add(Vector item);
template void List<Quaternion>::Add(Quaternion item);

#include "port/crtapi.h"

void MakeInlinePartList(Part* pPart, List<Part*>& listParts)
{
    listParts.Add(pPart);
    for (int64_t i = 0; i < pPart->m_aChildren.m_count; i++)
        MakeInlinePartList(pPart->m_aChildren.m_pData[i], listParts);
}

int FindPartIndexDFS(Part* pPart, char* szName)
{
    List<Part*> listParts;
    int nRet = -1;
    if (!_stricmp("root", szName))
        return 0;

    MakeInlinePartList(pPart, listParts);

    for (int64_t i = 0; i < listParts.m_count; i++) {
            if (!_stricmp(listParts.m_pData[i]->Name(), szName)) {
                nRet = static_cast<int>(i);
                break;
            }
        }
    return nRet;
}

void MakeInlineNodeList(MdlNode* pNode, List<MdlNode*>& listNodes)
{
    listNodes.Add(pNode);
    for (int64_t i = 0; i < pNode->m_listChildren.m_count; i++)
        MakeInlineNodeList(pNode->m_listChildren.m_pData[i], listNodes);
}

int FindNodeIndexDFS(MdlNode* pNode, char* szName)
{
    int nRet = -1;
    List<MdlNode*> listNodes;
    if (!_stricmp("root", szName))
        return 0;

    MakeInlineNodeList(pNode, listNodes);

    for (int64_t i = 0; i < listNodes.m_count; i++) {
            if (!_stricmp(listNodes.m_pData[i]->TranslateNodeName(), szName)) {
                nRet = static_cast<int>(i);
                break;
            }
        }
    return nRet;
}

// Renders through the RenderSkinned family, then the bump-outlined shell pass for a bump part.
void PartSkin::Draw(bool b)
{
    if (renderskin == 0)
        return;

    if (usevertexprograms && AurNV2xLevelShadersAvailable() && currentscene &&
        AurNonRadeon8500Validate()) {
        VertexPrimitiveSkinned* p = m_pVertexPrimitive->AsVertexPrimitiveSkinned();
        if (b)
            RenderSkinnedVPBlur(p);
        else
            RenderSkinnedVP(p);
#if !KOTOR1  // K1 leaves attribute array 1 enabled
        ASLgl::glDisableVertexAttribArrayARB(1);
#endif
    } else {
        GLRender::DisableClientState(Aurora::kClientStateColor);
        VertexPrimitiveSkinned* p = m_pVertexPrimitive->AsVertexPrimitiveSkinned();
        RenderSkinned(p, false);
    }

    if (m_pGob != 0 && m_pGob->m_fBumpOutDistance != 0.0f && currentscene != 0)
        DrawBumpedOutShell();
}

void PartSkin::DrawBumpedOutShell()
{
    if (AurNV2xLevelShadersAvailable() != 0 && AurNonRadeon8500Validate() != 0) {
        DrawBumpedOutShellVP();
        return;
    }
    RenderSkinned(m_pVertexPrimitive->AsVertexPrimitiveSkinned(), true);
}

// Bump-outlined shell render through the ARB vertex-program path.
static inline void SetPixelShaderAmbientColor(Vector& vColor, float fAlpha)
{
    GLRender::pfuncSetPixelShaderAmbientColor(vColor, fAlpha);
}

void PartSkin::DrawBumpedOutShellVP()
{
    GLRender::SetActiveTexture(0);

    m_pMaterial->Textures(3).m_pObject->Bind();
    if (m_pMaterial->m_lstSrcBlend.m_count >= 2)
        m_pMaterial->SetBlendingMode(1);

    VertexPrimitiveSkinned* pv = m_pVertexPrimitive->AsVertexPrimitiveSkinned();
    PartSkin* part = pv->m_pPart->AsPartSkin();
    MdlNodeSkin* node = static_cast<MdlNodeSkin*>(part->m_pNode);
    if (node->m_nTexCoordSets != 0) {
    MdlNodeTriMesh* trinode = part->AsPartTriMesh() ? static_cast<MdlNodeTriMesh*>(part->m_pNode) : 0;

    pv->SetupVertexArraysStandard();

    static List<Quaternion> s_quats;
    static List<Vector> s_vectors;
    s_quats.m_count = 0;
    s_vectors.m_count = 0;
    Matrix mRotation;
    int i;

    GLRender::Enable(Aurora::kCapVertexProgram);

    GLRender::SetVertexShaderConstant(16, 0.0f, 2.0f, 3.0f, 1.0f);
    GLRender::SetVertexShaderConstant(17, currentscene->m_fFogStart, currentscene->m_fFogEnd,
                                      currentscene->m_bFogEnabled != 0 ? 1.0f : 0.0f, 0.5f);

    Part* pTop = part;
    Vector vPos = -pTop->m_qLocalOrientation * -pTop->m_vLocalPosition;
    Quaternion qAcc = -pTop->m_qLocalOrientation;
    while (pTop->m_pParent != 0)
    {
        pTop = static_cast<Part*>(pTop->m_pParent);
        vPos = vPos + qAcc * (-pTop->m_qLocalOrientation * -pTop->m_vLocalPosition);
        qAcc = qAcc * -pTop->m_qLocalOrientation;
    }
    GatherBones(pTop, s_vectors, s_quats, vPos, qAcc);

    // For each bone, transform the bone frame and feed the vertex-program constants.
    for (i = 0; i < node->m_nBoneCount; i++)
    {
        int nBone = static_cast<int>(node->m_paBoneMap[i]);
        if (nBone != -1)
        {
            s_vectors[i] = s_vectors[i] + s_quats[i] * node->m_lTBoneRefInv[i];
            s_quats[i] = s_quats[i] * node->m_lQBoneRefInv[i];
            mRotation = s_quats[i].getmatrix();
            Vector& vBoneTranslation = s_vectors[i];
            nBone = 18 + 3 * nBone;
            GLRender::SetVertexShaderConstant(nBone++, mRotation.m_f[0], mRotation.m_f[3], mRotation.m_f[6], vBoneTranslation.x);
            GLRender::SetVertexShaderConstant(nBone++, mRotation.m_f[1], mRotation.m_f[4], mRotation.m_f[7], vBoneTranslation.y);
            GLRender::SetVertexShaderConstant(nBone, mRotation.m_f[2], mRotation.m_f[5], mRotation.m_f[8], vBoneTranslation.z);
        }
    }

    GLRender::SetVertexShaderConstant(12, m_pGob->m_fBumpOutDistance, 0.0f, 0.0f, 1.0f);
#if !KOTOR1  // K1 binds no pixel shader for the shell
    GLRender::EnablePixelShaders(GLRender::kPSDefault,
        m_pMaterial->Textures(3).m_pObject,
        0, 0, 0);
#endif
    SetBumpedOutShellIos(m_pGob->m_fBumpOutDistance);
    {
        Vector vAmbient(1.0f, 1.0f, 1.0f);
        SetPixelShaderAmbientColor(vAmbient, m_fOpacity);
    }
    VertexProgram* pVP;
    if (part->m_pMaterial->HasBumpMap() &&
        trinode->HasTangentBases() &&
        AurNV2xLevelShadersAvailable())
        pVP = g_pSkinBumpedOutWithTangentVP;
    else
        pVP = g_pSkinBumpedOutVP;
    pVP->Enable(part, false);
#if KOTOR1  // K1: no force-sight pass, client-state teardown only, blend/depth left alone
    RenderFlat(pv);
    GLRender::DisableClientState(Aurora::kClientStateAttrib1);
    GLRender::DisableClientState(Aurora::kClientStateAttrib4);
    SetBumpedOutShellIos(0.0f);
    GLRender::Disable(Aurora::kCapVertexProgram);
    }
}
#else
    if (g_ForceSight != 0)
        SetupForceSightShader(m_pGob, GLRender::kPSFGlow, GLRender::kPSDesat, 0, 0, 0, 0, false);
    RenderFlat(pv);

    if (g_ForceSight != 0) {
        (*GLRender::pfuncEnablePixelShaders)(GLRender::kPSDesatOff, 0, 0, 0, 0);
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
        RenderInterface::SetDepthMask(1);
    }
    if (usearbvertexprograms != 0) {
        ASLgl::glDisableVertexAttribArrayARB(1);
        ASLgl::glDisableVertexAttribArrayARB(4);
    } else {
        GLRender::DisableClientState(Aurora::kClientStateAttrib1);
        GLRender::DisableClientState(Aurora::kClientStateAttrib4);
    }
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    RenderInterface::SetDepthMask(1);
    SetBumpedOutShellIos(0.0f);
    GLRender::Disable(Aurora::kCapVertexProgram);
    }
}
#endif

// NodeVertex::m_nTexCoordFlags (the strategy vertex's byte at +84): which texture-coordinate sets
// the vertex carries.
enum {
    kNodeVertexTex0 = 0x01,
    kNodeVertexTex1 = 0x02,
    kNodeVertexTex2 = 0x04,
    kNodeVertexTex3 = 0x08,
};

// Float bit patterns PostProcess writes into the vertex pool: the guard vertex past the last one
// sits at 1e6f (the pair covers x and y), a bone slot starts at -1.0f (no bone), and the guard
// row's weights are (1.0f, 0.0f).
enum : unsigned int
{
    kGuardCoordBits = 0x49742400,
    kNoBoneBits = 0xbf800000,
};
enum : uint64_ll_t
{
    kGuardCoordPairBits = 0x4974240049742400ULL,
    kWeightOneZeroBits = 0x3f800000ULL,
};

// Builds the vertex and skin data for a skinned tri-mesh: bone frames, geometry and skin weights.
void PartSkin::PostProcess(Part* part)
{
    K2_UNUSED(part);
    MdlNodeSkin* node = static_cast<MdlNodeSkin*>(m_pNode);
    int bTangent = 0;
    bool bDone = false;
    List<Part*> listParts;

    if (node->m_nVertexCount == 0) {

        {
        List<Quaternion> quatFrames; // GatherBones output: world-frame orientations
        List<Vector> vecFrames; // GatherBones output: world-frame positions
        if (node->m_lTBoneRefInv.m_count == 0) {
            Part* pTop = this;
            Vector vPos = -pTop->m_qLocalOrientation * -pTop->m_vLocalPosition;
            Quaternion qAcc = -pTop->m_qLocalOrientation;
            while (pTop->m_pParent != 0) {
                pTop = static_cast<Part*>(pTop->m_pParent);
                vPos = vPos + qAcc * (-pTop->m_qLocalOrientation * -pTop->m_vLocalPosition);
                qAcc = qAcc * -pTop->m_qLocalOrientation;
            }
            GatherBones(pTop, vecFrames, quatFrames, vPos, qAcc);

            for (int k = 0; k < vecFrames.m_count; k++) {
                node->m_lTBoneRefInv.Add(-quatFrames[k] * -vecFrames[k]);
                node->m_lQBoneRefInv.Add(-quatFrames[k]);
            }

            for (int k = 0; k < node->m_lWeights.m_count; k++) {
                if (node->m_lWeights[k].m_nBoneIdx0 == -1) {
                    node->m_lWeights[k].m_nBoneIdx0 = FindPartIndexDFS(pTop, node->m_lWeights[k].m_paszName0);
                    node->m_lWeights[k].m_nBoneIdx1 = FindPartIndexDFS(pTop, node->m_lWeights[k].m_paszName1);
                    node->m_lWeights[k].m_nBoneIdx2 = FindPartIndexDFS(pTop, node->m_lWeights[k].m_paszName2);
                    node->m_lWeights[k].m_nBoneIdx3 = FindPartIndexDFS(pTop, node->m_lWeights[k].m_paszName3);
                }
                delete[] node->m_lWeights[k].m_paszName0;
                delete[] node->m_lWeights[k].m_paszName1;
                delete[] node->m_lWeights[k].m_paszName2;
                delete[] node->m_lWeights[k].m_paszName3;
                node->m_lWeights[k].m_paszName0 = 0;
                node->m_lWeights[k].m_paszName1 = 0;
                node->m_lWeights[k].m_paszName2 = 0;
                node->m_lWeights[k].m_paszName3 = 0;
            }

            // (3) Node geometry prep.
            node->m_pfnGenVertices(node);
            node->m_nVertexCount = static_cast<unsigned short>(node->m_pPostProcess->m_vertices.m_count);
            node->BuildVertexIndices();
            node->BuildNeighborLists();

            // (4) Build the piece-vertex element-offset table from the strategy vertex's flag
            // byte; with no vertices, every element offset stays off.
            unsigned char* pVert = (static_cast<short>(node->m_nVertexCount) >= 1) ? reinterpret_cast<unsigned char*>(node->m_pPostProcess->m_vertices.m_pData[0]) : 0;
            int iStride = 24;
            node->m_nVertexOfs = 0;
            unsigned int uFlags = node->m_uVertexFlags | MDX_VERTICES | MDX_VERTEX_NORMALS;
            node->m_nNormalOfs = 12;
            node->m_uVertexFlags = uFlags;
            node->m_nVertexStride = 24;
#ifdef K2_FIX_ENGINE_BUGS
            unsigned char ef = pVert != 0 ? pVert[84] : 0;
#else
            unsigned char ef = pVert[84];
#endif
            if (ef & kNodeVertexTex0) {
                node->m_nTex0Ofs = iStride;
                uFlags |= MDX_TEX0_VERTICES;
                node->m_uVertexFlags = uFlags;
                node->m_nTexCoordSets++;
                iStride = 32;
                node->m_nVertexStride = iStride;
            }
            if (ef & kNodeVertexTex1) {
                node->m_nTex1Ofs = iStride;
                uFlags |= MDX_TEX1_VERTICES;
                node->m_uVertexFlags = uFlags;
                node->m_nTexCoordSets++;
                iStride += 8;
                node->m_nVertexStride = iStride;
            }
            if (ef & kNodeVertexTex2) {
                node->m_nTex2Ofs = iStride;
                uFlags |= MDX_TEX2_VERTICES;
                node->m_uVertexFlags = uFlags;
                node->m_nTexCoordSets++;
                iStride += 8;
                node->m_nVertexStride = iStride;
            }
            if (ef & kNodeVertexTex3) {
                node->m_nTex3Ofs = iStride;
                uFlags |= MDX_TEX3_VERTICES;
                node->m_uVertexFlags = uFlags;
                node->m_nTexCoordSets++;
                iStride += 8;
                node->m_nVertexStride = iStride;
            }
            // (4b) The transient bump-material probe: a bump map adds the bump element to the
            // stride and latches bTangent for the tail.
            Material* pMat = new Material;
            pMat->InitializeTextures(node->m_szTexture, 0, 0, 0);
            if (pMat->HasBumpMap()) {
                bTangent = 1;
                node->m_nVertexStride += 36;
                node->m_uVertexFlags |= MDX_TANGENT_SPACE;
                node->m_nTangentOfs = iStride;
                iStride += 36;
            }
            delete pMat;
            node->m_nBoneWeightsOfs = iStride;
            node->m_nVertexStride += 32;
            node->m_nBoneIndicesOfs = iStride + 16;

            // (5) Grow and lock the owning model's pool, then copy every vertex's elements.
            // Do not cache the owning model: re-derive it at each use.
            int nPoolA;
            int nAlign;
            char* pLock;
            int nBase = node->m_pTree->AsModel()->m_nPoolSize;
            nPoolA = node->m_pTree->AsModel()->m_nPool;
            nAlign = nBase & 0xf;
            GLRender::ResizePool(nPoolA, node->m_pTree->AsModel()->m_nPoolSize +
                                             (static_cast<short>(node->m_nVertexCount) + 1) * node->m_nVertexStride + nAlign);
            pLock = static_cast<char*>(GLRender::LockPool(node->m_pTree->AsModel()->m_nPool, 0, 0, 1));
            unsigned int nGeom;
            nGeom = node->m_pTree->AsModel()->m_nPoolSize + nAlign;
            node->m_nGeomBase = nGeom;
            node->m_pTree->AsModel()->m_nPoolSize += (static_cast<short>(node->m_nVertexCount) + 1) * node->m_nVertexStride + nAlign;
            node->m_paVertices = reinterpret_cast<float*>(new Vector3[static_cast<short>(node->m_nVertexCount) + 1]);

            int nLastVertex = 0;
            int i;
            {
                for (i = 0; i < static_cast<short>(node->m_nVertexCount); i++) {
                    NodeVertex* pVertex = node->m_pPostProcess->m_vertices.m_pData[i];
                    if (node->m_nTex0Ofs != -1) {
                        float* pTex = reinterpret_cast<float*>(pLock + nGeom + i * node->m_nVertexStride + node->m_nTex0Ofs);
                        pTex[0] = pVertex->m_vTex0.x;
                        pTex[1] = pVertex->m_vTex0.y;
                    }
                    if (node->m_nTex1Ofs != -1) {
                        float* pTex = reinterpret_cast<float*>(pLock + nGeom + i * node->m_nVertexStride + node->m_nTex1Ofs);
                        pTex[0] = pVertex->m_vTex1.x;
                        pTex[1] = pVertex->m_vTex1.y;
                    }
                    if (node->m_nTex2Ofs != -1) {
                        float* pTex = reinterpret_cast<float*>(pLock + nGeom + i * node->m_nVertexStride + node->m_nTex2Ofs);
                        pTex[0] = pVertex->m_vTex2.x;
                        pTex[1] = pVertex->m_vTex2.y;
                    }
                    if (node->m_nTex3Ofs != -1) {
                        float* pTex = reinterpret_cast<float*>(pLock + nGeom + i * node->m_nVertexStride + node->m_nTex3Ofs);
                        pTex[0] = pVertex->m_vTex3.x;
                        pTex[1] = pVertex->m_vTex3.y;
                    }
                    float* pPos = reinterpret_cast<float*>(pLock + nGeom + i * node->m_nVertexStride + node->m_nVertexOfs);
                    pPos[0] = pVertex->m_vPos.x;
                    pPos[1] = pVertex->m_vPos.y;
                    pPos[2] = pVertex->m_vPos.z;
#if KOTOR1
                    reinterpret_cast<Vector*>(node->m_paVertices)[i] = pVertex->m_vPos;
#else
                    __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector*>(node->m_paVertices)[i]), static_cast<const void*>(&pVertex->m_vPos), sizeof(Vector));
#endif
                    float* pNorm = reinterpret_cast<float*>(pLock + nGeom + i * node->m_nVertexStride + node->m_nNormalOfs);
                    pNorm[0] = pVertex->m_vNormal.x;
                    pNorm[1] = pVertex->m_vNormal.y;
                    pNorm[2] = pVertex->m_vNormal.z;
                }
            }
            char* pGuard = pLock + static_cast<short>(node->m_nVertexCount) * node->m_nVertexStride + node->m_nVertexOfs + nGeom;
            memset(pGuard, 0, node->m_nVertexStride);  // idiom-exempt: runtime stride (per-mesh vertex stride)
            pGuard = pLock + static_cast<int64_t>(static_cast<short>(node->m_nVertexCount)) * node->m_nVertexStride + node->m_nVertexOfs + nGeom;
            reinterpret_cast<unsigned int*>(pGuard)[0] = kGuardCoordBits;
            reinterpret_cast<unsigned int*>(pGuard)[1] = kGuardCoordBits;
            reinterpret_cast<unsigned int*>(pGuard)[2] = kGuardCoordBits;  // idiom-exempt: GL vertex pool bytes

            pTop = this;
            while (pTop->m_pParent)
                pTop = static_cast<Part*>(pTop->m_pParent);
            MakeInlinePartList(pTop, listParts);
            node->m_lBoneConstantIndices.SetSize(listParts.m_count);
            node->m_nBoneCount = listParts.m_count;
            node->m_paBoneMap = new float[listParts.m_count];
            for (i = 0; i < listParts.m_count; i++)
                node->m_paBoneMap[i] = -1.0f;

            int nBoneRemap = 0;
#ifdef K2_FIX_ENGINE_BUGS
            float fWeight = 0.0f;
            int nBone = 0;
#else
            float fWeight;
            int nBone;
#endif
            for (i = 0; i < static_cast<short>(node->m_nVertexCount); i++) {
                SkinVertexWeight* pWeight = &node->m_lWeights[i];
                nLastVertex = i;
                unsigned short nSlot = 0;
                for (int j = 0; j < 4; nSlot++, j++) {
                    const int& nDataOffset = node->m_nGeomBase;
                    reinterpret_cast<float*>(pLock + (nDataOffset + i * node->m_nVertexStride) + node->m_nBoneIndicesOfs)[nSlot] = -1.0f;
                    *reinterpret_cast<float*>(pLock + (nDataOffset + i * node->m_nVertexStride) + node->m_nBoneWeightsOfs + 4 * nSlot) = -1.0f;
                    if (j == 0)
                        fWeight = pWeight->m_fWeight0;
                    else if (j == 1)
                        fWeight = pWeight->m_fWeight1;
                    else if (j == 2)
                        fWeight = pWeight->m_fWeight2;
                    else if (j == 3)
                        fWeight = pWeight->m_fWeight3;
                    *reinterpret_cast<float*>(pLock + (nDataOffset + i * node->m_nVertexStride) + node->m_nBoneWeightsOfs + 4 * nSlot) = fWeight;
                    if (fWeight != 0.0f) {
                        if (j == 0)
                            nBone = pWeight->m_nBoneIdx0;
                        else if (j == 1)
                            nBone = pWeight->m_nBoneIdx1;
                        else if (j == 2)
                            nBone = pWeight->m_nBoneIdx2;
                        else if (j == 3)
                            nBone = pWeight->m_nBoneIdx3;
                        if (node->m_paBoneMap[nBone] < 0.0f)
                            node->m_paBoneMap[nBone] = static_cast<float>(nBoneRemap++);
                        reinterpret_cast<float*>(pLock + (nDataOffset + i * node->m_nVertexStride) + node->m_nBoneIndicesOfs)[nSlot] =
                            node->m_paBoneMap[nBone];
                        node->m_aBoneNodeIndices[static_cast<int>(reinterpret_cast<float*>(pLock +
                            (nDataOffset + i * node->m_nVertexStride) + node->m_nBoneIndicesOfs)[nSlot])] = static_cast<short>(nBone);
                    }
                }
            }

            const int& nVertexDataOffset = node->m_nGeomBase;
            *reinterpret_cast<float*>(pLock + nVertexDataOffset + node->m_nBoneIndicesOfs + (nLastVertex + 1) * node->m_nVertexStride) = 0.0f;
            *reinterpret_cast<float*>(pLock + nVertexDataOffset + node->m_nBoneIndicesOfs + (nLastVertex + 1) * node->m_nVertexStride + 4) = 0.0f;
            *reinterpret_cast<float*>(pLock + nVertexDataOffset + node->m_nBoneIndicesOfs + (nLastVertex + 1) * node->m_nVertexStride + 8) = 0.0f;
            *reinterpret_cast<float*>(pLock + nVertexDataOffset + node->m_nBoneIndicesOfs + (nLastVertex + 1) * node->m_nVertexStride + 12) = 0.0f;
            *reinterpret_cast<float*>(pLock + nVertexDataOffset + node->m_nBoneWeightsOfs + (nLastVertex + 1) * node->m_nVertexStride) = 1.0f;
            *reinterpret_cast<float*>(pLock + nVertexDataOffset + node->m_nBoneWeightsOfs + (nLastVertex + 1) * node->m_nVertexStride + 4) = 0.0f;
            *reinterpret_cast<float*>(pLock + nVertexDataOffset + node->m_nBoneWeightsOfs + (nLastVertex + 1) * node->m_nVertexStride + 8) = 0.0f;
            *reinterpret_cast<float*>(pLock + nVertexDataOffset + node->m_nBoneWeightsOfs + (nLastVertex + 1) * node->m_nVertexStride + 12) = 0.0f;

            // (8) Tear down the transient segment buffer and unlock the pool.
            node->m_lWeights.SetSize(0);
            GLRender::UnlockPool(node->m_pTree->AsModel()->m_nPool);
            bDone = true;
        }
        }
        if (!bDone)
            return;
        if (bTangent)
            node->CalculateTangentSpaceBasis();
    }
    node->m_pfnRemoveTemporaryArrays(node);
}

// Builds the skin node's vertices: gathers each face corner into a vertex, dedups against the
// scratchpad's vertex array and writes the resulting index back into the face.
void MdlNodeSkin::InternalGenVertices()
{
    int64_t j;
    int64_t i;
    List<SkinVertexWeight> lWeights;

    for (i = 0; i < static_cast<int64_t>(m_faces.m_count); i++) {
        for (j = 0; j < 3; j++) {
            int nVert = PostProcess()->m_faces.m_pData[i].m_paVertIndices[j];
            Vector* pPos = &PostProcess()->m_verts.m_pData[nVert];
            Vector* pTex0 = PostProcess()->m_tverts.m_count
                ? &PostProcess()->m_tverts.m_pData[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j]] : 0;
            Vector* pTex1 = PostProcess()->m_tverts1.m_count
                ? &PostProcess()->m_tverts1.m_pData[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j + 3]] : 0;
            Vector* pTex2 = PostProcess()->m_tverts2.m_count
                ? &PostProcess()->m_tverts2.m_pData[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j + 6]] : 0;
            Vector* pTex3 = PostProcess()->m_tverts3.m_count
                ? &PostProcess()->m_tverts3.m_pData[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j + 9]] : 0;
            int nNormal = PostProcess()->m_faces.m_pData[i].m_paNormalIndices[j];
            Vector* pNormal = &PostProcess()->m_normals.m_pData[nNormal];
            int64_t index;
            int bFound = 0;
            NodeVertex* pVertex = new NodeVertex(pPos,
                                               pTex0, pTex1, pTex2, pTex3, pNormal, 0);
            for (index = 0; index < static_cast<int64_t>(PostProcess()->m_vertices.m_count); index++) {
                if (*PostProcess()->m_vertices.m_pData[index] == *pVertex) {
                    bFound = 1;
                    break;
                }
            }
            if (bFound) {
                delete pVertex;
                m_faces.m_pData[i].m_anVertIndices[j] = static_cast<unsigned short>(index);
            } else {
                m_faces.m_pData[i].m_anVertIndices[j] =
                    static_cast<unsigned short>(PostProcess()->m_vertices.m_count);
                PostProcess()->m_vertices.Add(pVertex);
                lWeights.Add(m_lWeights.m_pData[PostProcess()->m_faces.m_pData[i].m_paVertIndices[j]]);
            }
        }
    }

    m_lWeights = lWeights;
}
