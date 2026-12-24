// Aurora grass layer: the grass material registry, the per-bin triangle geometry builder, and the
// legacy CAurTriangleList stub.

#include "k2stdint.h"
#include "port/aslpaths.h"
#include "port/aslglapi.h"
#include "aurres.h"
#if KOTOR1
#define K1_AURORA_LIST
#endif
#include "aurgrass.h"
#include "alignedptr.h"
#include "List.h"
#include "Vector.h"
#include "Quaternion.h"

float CAurTriangleBin::m_fNearRadiusSquared = 225.0f;
float CAurTriangleBin::m_fFarRadiusSquared = 900.0f;

List<CAurGrassInfo> g_GrassInfo;

#include "port/libcbase.h"


class CAurTexture;
void AurTextureRelease(CAurTexture* pTexture);

bool AurGrassMaterialInUse(int nMaterial)
{
    if (g_GrassInfo.m_count <= nMaterial)
        return false;
    return g_GrassInfo.m_pData[nMaterial].m_bInUse != 0;
}

void AurGrassClearInfo()
{
    g_GrassInfo.m_count = 0;
}

void AurGrassAddInfo(int nMaterial, const CAurGrassInfo& info)
{
    while (g_GrassInfo.m_count <= nMaterial)
        g_GrassInfo.Add(CAurGrassInfo());

    CAurGrassInfo* pInfo = &g_GrassInfo.m_pData[nMaterial];

    // The colour triples are Vector copies, ambient first.
    pInfo->m_fDensity = info.m_fDensity;
    pInfo->m_fQuadSize = info.m_fQuadSize;
    pInfo->m_vAmbient = info.m_vAmbient;
    pInfo->m_vDiffuse = info.m_vDiffuse;
#if !KOTOR1  // K1 has no emissive triple
    pInfo->m_vEmissive = info.m_vEmissive;
#endif

    float fSum = 0.0f;
    for (int i = 0; i < 4; i++) {
        fSum += info.m_fProb[i];
        pInfo->m_fProb[i] = info.m_fProb[i];
    }
    if (fSum != 1.0f) {
        for (int i = 0; i < 4; i++)
            pInfo->m_fProb[i] /= fSum;
    }

    __strcpy_chk(g_GrassInfo.m_pData[nMaterial].m_sName, info.m_sName, sizeof(pInfo->m_sName));
    g_GrassInfo.m_pData[nMaterial].m_bInUse = 1;
}

CAurGrassInfo::CAurGrassInfo()
{
    m_sName[0] = 0;
    m_bInUse = 0;
#if KOTOR1
    __builtin_memset(&m_fDensity, 0, 8 * sizeof(float));
#else
    __builtin_memset(&m_fDensity, 0, 11 * sizeof(float));
#endif
    for (int i = 0; i < 4; i++)
        m_fProb[i] = 0.25f;
}

void AurGrassReadData(char* pszName)
{
    int nSize = 0;
    g_GrassInfo.SetSize(0);

    OpenResource* pRes = AurResGet(pszName, const_cast<char*>(".txi"), &nSize, true);
    if (!pRes)
        return;

    if ((nSize < 0 ? ~nSize : nSize) > 0) {
        int nMaterial = 0;
        char sName[32];
        float fDensity = 0.0f;
        float fQuadSize = 0.0f;
        Vector vDiffuse;
        Vector vAmbient;

        char* pszLine;
        while ((pszLine = AurResGetNextLine()) != 0) {
            while (*pszLine == ' ' || *pszLine == '\t')
                pszLine++;

            static_cast<void>(sscanf(pszLine, "%d %s %f %f %f%f%f %f%f%f", &nMaterial, sName,
                   &fDensity, &fQuadSize, &vDiffuse.x, &vDiffuse.y, &vDiffuse.z,
                   &vAmbient.x, &vAmbient.y, &vAmbient.z));

            while (nMaterial >= g_GrassInfo.m_count)
                g_GrassInfo.Add(CAurGrassInfo());

            g_GrassInfo.m_pData[nMaterial].m_fDensity = fDensity;
            g_GrassInfo.m_pData[nMaterial].m_fQuadSize = fQuadSize;
            g_GrassInfo.m_pData[nMaterial].m_vAmbient = vAmbient;
            g_GrassInfo.m_pData[nMaterial].m_vDiffuse = vDiffuse;
            g_GrassInfo.m_pData[nMaterial].m_bInUse = 1;
            __strcpy_chk(g_GrassInfo.m_pData[nMaterial].m_sName, sName,
                         sizeof(g_GrassInfo.m_pData[nMaterial].m_sName));
        }
    }

    AurResFree(pRes, nSize);
}

#include "aurtexman.h"
#include "aurmaterial.h"
#include "aurglcore.h"
#include "AURORA/aurmodel.h"
#include "aurvertexprog.h"
#include "aurwindmanager.h"
#include "aurscene.h"
#include <math.h>

CAurTriangleBin::CAurTriangleBin()
{
    m_nTotalTriangles = 0;
    m_nFlags = 0;
    m_pTexture = 0;
    m_pGrassVerts = 0;
    m_pGrassCursor = 0;
    m_nMaterial = -1;
    m_nX48 = 0;
    m_nVertexBytes = 0;
}

CAurTriangleBin::CAurTriangleBin(const Vector& vMin, const Vector& vMax)
{
    m_nTotalTriangles = 0;
    m_nFlags = 0;
    m_vMin = vMin;
    m_vMax = vMax;
    m_pGrassVerts = 0;
    m_pGrassCursor = 0;
    m_pTexture = 0;
    m_nMaterial = -1;
    m_nX48 = 0;
    m_nVertexBytes = 0;
}

void CAurTriangleBin::FinishGeometry()
{
    m_vCenter = (m_vMin + m_vMax) * 0.5f;
    m_fRadius = magnitude(m_vMin - m_vMax) * 0.5f;
}

void CAurTriangleBin::SetMinDistanceSquared(float d)
{
    m_minDistanceSquared = d;
}

void CAurTriangleBin::BuildGrassPolys()
{
    if (m_nFlags & kGrassPolysBuilt)
        return;
    if (m_nTotalTriangles == 0)
        return;

    if (m_nFlags & kGrassLightmapped) {
        m_nVertexStride = 40;
        CreateArrays();
        return;
    }

    m_nVertexStride = (m_nFlags & kGrassVertexColors) ? 36 : 32;
    CreateArrays();
}

void CAurTriangleBin::DestroyGrassPolys()
{
    if (!(m_nFlags & kGrassPolysBuilt))
        return;

    if (m_nFlags & kGrassArrays) {
        delete[] m_pGrassCursor;
        m_pGrassCursor = 0;
#if KOTOR1
        m_nX48 = 0;           // K1: also clears the attribute pair
        m_nVertexBytes = 0;
#endif
        delete[] m_pGrassVerts;
        m_pGrassVerts = 0;
        m_nFlags ^= kGrassArrays;
    }

    if (m_nFlags & kGrassLightmapped) {
        m_texCounts.SetSize(0);
        m_textureRefs.SetSize(0);
    }

    m_nFlags ^= kGrassPolysBuilt;
}



int GrassSortTris(const void* pA, const void* pB);

void CAurTriangleBin::SortTriangles()
{
    if (m_elements.m_count == 1) {
        m_texCounts.Add(m_elements[0].m_nGrassCount);
        m_textureRefs.Add(SafePointer<CAurTexture>(m_elements[0].m_pPartMesh->m_pMaterial->m_spr1));
        return;
    }

    List<CAurTriangleListElem> sortedElems(m_elements);
    qsort(sortedElems.m_pData, sortedElems.m_count, sizeof(CAurTriangleListElem), GrassSortTris);

    int nCount = 0;
    int i;
    for (i = 1; i < sortedElems.m_count; i++) {
        if (sortedElems[i - 1].m_pPartMesh == sortedElems[i].m_pPartMesh) {
            nCount += sortedElems[i - 1].m_nGrassCount;
        } else {
            List<int>& counts = m_texCounts;
            m_textureRefs.Add(SafePointer<CAurTexture>(m_elements[i - 1].m_pPartMesh->m_pMaterial->m_spr1));
            counts.Add(nCount + sortedElems[i - 1].m_nGrassCount);
            nCount = 0;
        }
    }

    if (sortedElems[i - 1].m_pPartMesh == sortedElems[i - 2].m_pPartMesh)
        nCount += sortedElems[i - 1].m_nGrassCount;
    else
        nCount = sortedElems[i - 1].m_nGrassCount;
    List<int>& counts = m_texCounts;
    m_textureRefs.Add(SafePointer<CAurTexture>(m_elements[i - 1].m_pPartMesh->m_pMaterial->m_spr1));
    counts.Add(nCount);
}

int GrassSortTris(const void* pA, const void* pB)
{
    CAurTriangleListElem* elemA = static_cast<CAurTriangleListElem*>(const_cast<void*>(pA));
    CAurTriangleListElem* elemB = static_cast<CAurTriangleListElem*>(const_cast<void*>(pB));

    CAurTriangleListElem a(*elemA);
    CAurTriangleListElem b(*elemB);

    if (a.m_pPartMesh < b.m_pPartMesh) return -1;
    if (a.m_pPartMesh > b.m_pPartMesh) return 1;
    return 0;
}



bool AurNV1xLevelShadersAvailable();
int  AurMultiTextureAvailable();
bool AurNonRadeon8500Validate();


int maxgrass;
int newgrass = 1;
int enablegrasswind = 1;
float grassstiffness = 1.0f;
extern float DeltaT;
int rendertexturedgrass = 1;
extern int usearbvertexprograms;
extern unsigned char g_ForceSight;
extern int countfaces;

extern char cStandardVP[];
extern char szStandardVPARB[];
extern unsigned int* cStandardVPDeclaration;

extern int quaternionidentityoptimization;
extern int enablelightmap;
extern void AurTextureSetModeStatic();
extern void AurTextureSetModeDynamic();
extern CAurTexture* AurTextureGetReference(char* sName, char* sExtension);
extern Vector VectorMin(Vector a, Vector b);
extern Vector VectorMax(Vector a, Vector b);

static inline void roundToInt(int& iResult, float fValue) { iResult = static_cast<int>(fValue); }

// Rotate v into world space by q, with the identity-quaternion fast path.
static inline __attribute__((always_inline)) Vector RotateVector(const Vector& v, const Quaternion& q)
{
    if (quaternionidentityoptimization != 0 && (q.w == 1.0f || q.w == -1.0f))
        return v;
    float x = q.x, y = q.y, z = q.z, w = q.w;
    float xx = x * x, yy = y * y, zz = z * z;
    float xy = x * y, xz = x * z, wx = x * w;
    float yz = y * z, wy = y * w;
    float wz = z * w;
    return Vector((1.0f - ((yy + zz) + (yy + zz))) * v.x + ((xy - wz) + (xy - wz)) * v.y + ((xz + wy) + (xz + wy)) * v.z, ((xy + wz) + (xy + wz)) * v.x + (1.0f - ((xx + zz) + (xx + zz))) * v.y + ((yz - wx) + (yz - wx)) * v.z, ((xz - wy) + (xz - wy)) * v.x + ((yz + wx) + (yz + wx)) * v.y + (1.0f - ((xx + yy) + (xx + yy))) * v.z);
}

// Append the grass blades for one walkmesh face and fold the triangle into the bin bounds.
void CAurTriangleBin::AddTriangle(const MaxFace& face, PartTriMesh* pMesh, MdlNodeTriMesh* pNode)
{
    static Vector v0, v1, v2;

    float* pv = pNode->m_paVertices;

    if (m_nMaterial == -1) {
        m_nMaterial = face.m_nMaterial;
        AurTextureSetModeStatic();
        m_pTexture = AurTextureGetReference(g_GrassInfo[m_nMaterial].m_sName, 0);
        AurTextureSetModeDynamic();
    }

    // Per-scalar staging: the three components are copied independently.
    float* pf0 = &pv[static_cast<short>(face.m_anVertIndices[0]) * 3];
    v0.x = pf0[0]; v0.y = pf0[1]; v0.z = pf0[2];
    float* pf1 = &pv[static_cast<short>(face.m_anVertIndices[1]) * 3];
    v1.x = pf1[0]; v1.y = pf1[1]; v1.z = pf1[2];
    float* pf2 = &pv[static_cast<short>(face.m_anVertIndices[2]) * 3];
    v2.x = pf2[0]; v2.y = pf2[1]; v2.z = pf2[2];

    Vector vTranslation;
    Quaternion qLocal(1.0f, 0.0f, 0.0f, 0.0f);
    pMesh->GetWorld(vTranslation, qLocal);

    Vector r0 = RotateVector(v0, qLocal);
    r0.x += vTranslation.x;
    r0.y += vTranslation.y;
    r0.z += vTranslation.z;
    v0 = r0;

    Vector r1 = RotateVector(v1, qLocal);
    r1.x += vTranslation.x;
    r1.y += vTranslation.y;
    r1.z += vTranslation.z;
    v1 = r1;

    Vector r2 = RotateVector(v2, qLocal);
    r2.x += vTranslation.x;
    r2.y += vTranslation.y;
    r2.z += vTranslation.z;
    v2 = r2;

    Vector e1 = v1 - v0;
    Vector e2 = v2 - v1;
    float fMag = magnitude(Vector(e1.y * e2.z - e1.z * e2.y,
                                  e1.z * e2.x - e1.x * e2.z,
                                  e1.x * e2.y - e1.y * e2.x));
    int nCount = static_cast<int>(fMag * 0.5f * g_GrassInfo[face.m_nMaterial].m_fDensity);
    if (nCount == 0)
        return;

    if (pNode->m_bHasLightmap && enablelightmap)
        m_nFlags |= kGrassLightmapped;
    else if (pMesh->m_bHasColorPool && !(m_nFlags & kGrassLightmapped))
        m_nFlags |= kGrassVertexColors;

    List<float> data;
    data.Add(v0.x);
    data.Add(v0.y);
    data.Add(v0.z);
    data.Add(v1.x);
    data.Add(v1.y);
    data.Add(v1.z);
    data.Add(v2.x);
    data.Add(v2.y);
    data.Add(v2.z);

    CAurTriangleListElem elem(data, const_cast<MaxFace*>(&face), pMesh, nCount);
    m_elements.Add(elem);

    m_nTotalTriangles += nCount;

    if (!(m_nFlags & kGrassBoundsSeeded)) {
        m_vMin = v0;
        m_vMax = v0;
        m_nFlags |= kGrassBoundsSeeded;
    } else {
        m_vMin = VectorMin(m_vMin, v0);
        m_vMax = VectorMax(m_vMax, v0);
    }
    m_vMin = VectorMin(m_vMin, v1);
    m_vMax = VectorMax(m_vMax, v1);
    m_vMin = VectorMin(m_vMin, v2);
    m_vMax = VectorMax(m_vMax, v2);
    m_vCenter = (m_vMin + m_vMax) * 0.5f;
}

#if KOTOR1
// K1: the grass row's own colour triples feed ambient/diffuse (no emission), and one
// DrawLightmappedGrass covers the whole bin.
float* Homogenize(const Vector& v, const float& w);
extern bool s_useAlphaTestShader;
void CAurTriangleBin::RenderGrassPolys(int nMaterial, const Vector& vCamera, WindManager* pWind)
{
    K2_UNUSED(vCamera);
    if (!AurNV1xLevelShadersAvailable() && !AurMultiTextureAvailable())
        return;
    if (!(m_nFlags & kGrassPolysBuilt))
        return;
    if (m_nTotalTriangles == 0)
        return;
    if (m_nMaterial != nMaterial)
        return;

    float fAlpha = 0.0f;
    float fFar = m_fFarRadiusSquared;
    if (!(maxgrass == 0))
        fFar = 10000000.0f;
    float fNear = (maxgrass == 0) ? m_fNearRadiusSquared : 1000000.0f;

    if (m_minDistanceSquared < fNear) {
        fAlpha = 1.0f;
    } else if (m_minDistanceSquared < fFar) {
        fAlpha = 1.0f - (m_minDistanceSquared - fNear) / (fFar - fNear);
        if (fAlpha == 0.0f)
            return;
    } else {
        return;
    }

    const float* paAmbient = Homogenize(g_GrassInfo.m_pData[nMaterial].m_vAmbient, 1.0f);
    ASLgl::glMaterialfv(GL_FRONT_AND_BACK, materialTranslationTable[1], paAmbient);
    const float* paDiffuse = Homogenize(g_GrassInfo.m_pData[nMaterial].m_vDiffuse, fAlpha);
    ASLgl::glMaterialfv(GL_FRONT_AND_BACK, materialTranslationTable[2], paDiffuse);
#ifdef K2_FIX_ENGINE_BUGS
    if (AurNonRadeon8500Validate() && usearbvertexprograms != 0) {
        ASLgl::glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 94,
            g_GrassInfo.m_pData[nMaterial].m_vDiffuse.x,
            g_GrassInfo.m_pData[nMaterial].m_vDiffuse.y,
            g_GrassInfo.m_pData[nMaterial].m_vDiffuse.z, fAlpha);
        ASLgl::glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 95,
            g_GrassInfo.m_pData[nMaterial].m_vAmbient.x,
            g_GrassInfo.m_pData[nMaterial].m_vAmbient.y,
            g_GrassInfo.m_pData[nMaterial].m_vAmbient.z, 1.0f);
    }
#endif

    if (newgrass != 0 && m_minDistanceSquared < m_fNearRadiusSquared) {
        m_pGrassCursor = m_pGrassVerts;
        UpdateGrassForWind(pWind);
        m_pGrassCursor = 0;
    }

    if (rendertexturedgrass != 0)
        m_pTexture.m_pObject->Bind();

    GLRender::EnableClientState(Aurora::kClientStateVertex);
    GLRender::EnableClientState(Aurora::kClientStateNormal);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);

    // The normal array starts one Vector into each vertex record.
    int nNormalStride = m_nVertexStride - 12;

    if ((m_nFlags & kGrassLightmapped) != 0 && rendertexturedgrass != 0)
    {
        if (!AurNonRadeon8500Validate()) {
            GLRender::Enable(Aurora::kCapVertexProgram);

            static VertexProgram* pLightmappedVP =
                new VertexProgram(usearbvertexprograms != 0 ? szStandardVPARB : cStandardVP,
                                  cStandardVPDeclaration);
            pLightmappedVP->Enable(0, true);

            GLRender::SetVertexShaderConstant(94, g_GrassInfo.m_pData[nMaterial].m_vDiffuse.x,
                                              g_GrassInfo.m_pData[nMaterial].m_vDiffuse.y,
                                              g_GrassInfo.m_pData[nMaterial].m_vDiffuse.z, fAlpha);
            GLRender::SetVertexShaderConstant(95, g_GrassInfo.m_pData[nMaterial].m_vAmbient.x,
                                              g_GrassInfo.m_pData[nMaterial].m_vAmbient.y,
                                              g_GrassInfo.m_pData[nMaterial].m_vAmbient.z, 1.0f);
        }

        if (AurNV1xLevelShadersAvailable())
        {
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);

            s_useAlphaTestShader = true;
            int nStart = 0;
            for (int64_t i = 0; i < m_texCounts.m_count; i++) {
                GLRender::EnablePixelShaders(GLRender::kPSLightmap, m_pTexture.m_pObject,
                                                  m_textureRefs.m_pData[i].m_pObject, 0, 0);
                GLRender::DrawLightmappedGrass(m_pGrassVerts, 12, &m_nVertexBytes, nNormalStride,
                                               nStart, m_texCounts.m_pData[i]);
                nStart += m_texCounts.m_pData[i] * 4;
            }
            s_useAlphaTestShader = false;
            GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);

            GLRender::ActivateTextureStage(1);
            GLRender::DisableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
        }
        else if (AurMultiTextureAvailable())
        {
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
            GLRender::Disable(Aurora::kCapLighting);
            ASLgl::glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            GLRender::SetActiveTexture(0);
            GLRender::Enable(Aurora::kCapTexture2D);
            m_pTexture.m_pObject->Bind();
            ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);

            int nStart = 0;
            for (int i = 0; i < m_texCounts.m_count; i++)
            {
                GLRender::SetActiveTexture(1);
                GLRender::Enable(Aurora::kCapTexture2D);
                m_textureRefs.m_pData[i].m_pObject->Bind();
                ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
                GLRender::SetActiveTexture(0);
                GLRender::DrawLightmappedGrass(&m_nX48, 12, &m_nVertexBytes, nNormalStride,
                                               nStart, m_texCounts.m_pData[i]);
                nStart += m_texCounts.m_pData[i] * 4;
            }

            GLRender::SetActiveTexture(0);
            ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            GLRender::SetActiveTexture(1);
            GLRender::Disable(Aurora::kCapTexture2D);
            GLRender::SetActiveTexture(0);
            ASLgl::glColor4f(0.0f, 0.0f, 0.0f, 1.0f);
            GLRender::Enable(Aurora::kCapLighting);
            GLRender::ActivateTextureStage(1);
            GLRender::DisableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
        }

        if (!AurNonRadeon8500Validate())
            GLRender::Disable(Aurora::kCapVertexProgram);
    }
    else
    {
#ifdef K2_FIX_ENGINE_BUGS
        s_useAlphaTestShader = true;
        GLRender::EnablePixelShaders(GLRender::kPSDefault, m_pTexture.m_pObject, 0, 0, 0);
        GLRender::DrawLightmappedGrass(m_pGrassVerts, 12, &m_nVertexBytes, nNormalStride, 0,
                                       m_nTotalTriangles);
        s_useAlphaTestShader = false;
        GLRender::EnablePixelShaders(GLRender::kPSNone, 0, 0, 0, 0);
#else
        GLRender::DrawLightmappedGrass(&m_nX48, 12, &m_nVertexBytes, nNormalStride, 0,
                                       m_nTotalTriangles);
#endif
    }
}
#else
void CAurTriangleBin::RenderGrassPolys(int nMaterial, const Vector& vCamera, WindManager* pWind)
{
    K2_UNUSED(vCamera);
    if (!AurNV1xLevelShadersAvailable() && !AurMultiTextureAvailable())
        return;
    if (!(m_nFlags & kGrassPolysBuilt))
        return;
    if (m_nTotalTriangles == 0)
        return;
    if (m_nMaterial != nMaterial)
        return;

    float fFar = m_fFarRadiusSquared;
    if (!(maxgrass == 0))
        fFar = 10000000.0f;
    float fNear = (maxgrass == 0) ? m_fNearRadiusSquared : 1000000.0f;

    float fAlpha;
    if (m_minDistanceSquared < fNear) {
        fAlpha = 1.0f;
    } else if (m_minDistanceSquared < fFar) {
        fAlpha = 1.0f - (m_minDistanceSquared - fNear) / (fFar - fNear);
        if (fAlpha == 0.0f)
            return;
    } else {
        return;
    }

    float afAmbient[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    float afDiffuse[4] = { 0.0f, 0.0f, 0.0f, fAlpha };

    GLRender::SetMaterialv(Aurora::kFacingFront, Aurora::kMaterialAmbient, afAmbient);
    GLRender::SetMaterialv(Aurora::kFacingFront, Aurora::kMaterialDiffuse, afDiffuse);

    float afEmission[4] = { g_GrassInfo.m_pData[nMaterial].m_vEmissive.x,
                            g_GrassInfo.m_pData[nMaterial].m_vEmissive.y,
                            g_GrassInfo.m_pData[nMaterial].m_vEmissive.z, fAlpha };
    GLRender::SetMaterialv(Aurora::kFacingFront, Aurora::kMaterialEmission, afEmission);

    if (newgrass != 0 && m_minDistanceSquared < m_fNearRadiusSquared) {
        m_pGrassCursor = m_pGrassVerts;
        UpdateGrassForWind(pWind);
        m_pGrassCursor = 0;
    }

    if (rendertexturedgrass != 0)
        m_pTexture.m_pObject->Bind();

    GLRender::EnableClientState(Aurora::kClientStateVertex);
    GLRender::EnableClientState(Aurora::kClientStateNormal);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);

    // The normal array starts one Vector into each vertex record.
    int nNormalStride = m_nVertexStride - 12;

    if ((m_nFlags & kGrassLightmapped) != 0 && rendertexturedgrass != 0)
    {
        GLRender::Enable(Aurora::kCapVertexProgram);

        static VertexProgram* pLightmappedVP =
            new VertexProgram(usearbvertexprograms != 0 ? szStandardVPARB : cStandardVP,
                              cStandardVPDeclaration);
        pLightmappedVP->Enable(0, true);

        GLRender::SetVertexShaderConstant(94, g_GrassInfo.m_pData[nMaterial].m_vDiffuse.x,
                                          g_GrassInfo.m_pData[nMaterial].m_vDiffuse.y,
                                          g_GrassInfo.m_pData[nMaterial].m_vDiffuse.z, fAlpha);
        GLRender::SetVertexShaderConstant(95, g_GrassInfo.m_pData[nMaterial].m_vAmbient.x,
                                          g_GrassInfo.m_pData[nMaterial].m_vAmbient.y,
                                          g_GrassInfo.m_pData[nMaterial].m_vAmbient.z, 1.0f);

        if (AurNV1xLevelShadersAvailable())
        {
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);

            bool bNoForceSight = (g_ForceSight == 0);
            int nStart = 0;
            int i = 0;
            while (i < m_texCounts.m_count)
            {
                CAurTexture* pRef = m_textureRefs.m_pData[i].m_pObject;
                if (!bNoForceSight) {
                    GLRender::EnablePixelShaders(GLRender::kPSDesatLM, m_pTexture.m_pObject, pRef, 0, 0);
                    float afSightTint[4] = { 0.0f, 0.0f, 0.0f, 0.75f };
                    ASLgl::glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 1, afSightTint);
                } else {
                    GLRender::EnablePixelShaders(GLRender::kPSLightmap, m_pTexture.m_pObject, pRef, 0, 0);
                }
                GLRender::DrawLightmappedGrass(m_pGrassVerts, 12, &m_nVertexBytes, nNormalStride,
                                               nStart, m_texCounts.m_pData[i]);
                nStart += m_texCounts.m_pData[i] * 4;
                i++;
                bNoForceSight = (g_ForceSight == 0);
            }

            GLRender::EnablePixelShaders(bNoForceSight ? GLRender::kPSNone : GLRender::kPSDesatOff, 0, 0, 0, 0);

            GLRender::ActivateTextureStage(1);
            GLRender::DisableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
        }
        else if (AurMultiTextureAvailable())
        {
            GLRender::ActivateTextureStage(1);
            GLRender::EnableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
            GLRender::Disable(Aurora::kCapLighting);
            ASLgl::glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            GLRender::SetActiveTexture(0);
            GLRender::Enable(Aurora::kCapTexture2D);
            m_pTexture.m_pObject->Bind();
            ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);

            int nStart = 0;
            for (int i = 0; i < m_texCounts.m_count; i++)
            {
                GLRender::SetActiveTexture(1);
                GLRender::Enable(Aurora::kCapTexture2D);
                m_textureRefs.m_pData[i].m_pObject->Bind();
                ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
                GLRender::SetActiveTexture(0);
                GLRender::DrawLightmappedGrass(&m_nX48, 12, &m_nVertexBytes, nNormalStride,
                                               nStart, m_texCounts.m_pData[i]);
                nStart += m_texCounts.m_pData[i] * 4;
            }

            GLRender::SetActiveTexture(0);
            ASLgl::glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            GLRender::SetActiveTexture(1);
            GLRender::Disable(Aurora::kCapTexture2D);
            GLRender::SetActiveTexture(0);
            ASLgl::glColor4f(0.0f, 0.0f, 0.0f, 1.0f);
            GLRender::Enable(Aurora::kCapLighting);
            GLRender::ActivateTextureStage(1);
            GLRender::DisableClientState(Aurora::kClientStateTexCoord);
            GLRender::ActivateTextureStage(0);
        }

        if (!AurNonRadeon8500Validate())
            GLRender::Disable(Aurora::kCapVertexProgram);
    }
    else
    {
        GLRender::EnablePixelShaders(GLRender::kPSDefault, m_pTexture.m_pObject, 0, 0, 0);
        GLRender::Enable(Aurora::kCapVertexProgram);

        static VertexProgram* pGrassVP =
            new VertexProgram(usearbvertexprograms != 0 ? szStandardVPARB : cStandardVP,
                              cStandardVPDeclaration);
        pGrassVP->Enable(0, true);

        GLRender::SetVertexShaderConstant(94, g_GrassInfo.m_pData[nMaterial].m_vDiffuse.x,
                                          g_GrassInfo.m_pData[nMaterial].m_vDiffuse.y,
                                          g_GrassInfo.m_pData[nMaterial].m_vDiffuse.z, fAlpha);
        GLRender::SetVertexShaderConstant(95, g_GrassInfo.m_pData[nMaterial].m_vAmbient.x,
                                          g_GrassInfo.m_pData[nMaterial].m_vAmbient.y,
                                          g_GrassInfo.m_pData[nMaterial].m_vAmbient.z, 1.0f);
        GLRender::SetVertexShaderConstant(93, g_GrassInfo.m_pData[nMaterial].m_vEmissive.x,
                                          g_GrassInfo.m_pData[nMaterial].m_vEmissive.y,
                                          g_GrassInfo.m_pData[nMaterial].m_vEmissive.z, 1.0f);

        if (g_ForceSight) {
            GLRender::EnablePixelShaders(GLRender::kPSDesat, m_pTexture.m_pObject, 0, 0, 0);
            float afSight[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
            ASLgl::glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 1, afSight);
        }

        GLRender::DrawLightmappedGrass(m_pGrassVerts, 12, &m_nVertexBytes, nNormalStride, 0,
                                       m_nTotalTriangles);

        if (g_ForceSight)
            GLRender::EnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
    }

#if !KOTOR1  // K1 keeps no draw counters
    countfaces += m_nTotalTriangles;
#endif
}
#endif  // KOTOR1

#include "port/crtapi.h"

#if KOTOR1
// One float of the attribute record as an assignable value: the stepped pointer with the buffer's
// alignment flag. K1 stores the record through the alignment-tested pointer.
struct GrassAttribute {
    float* m_p;
    bool   m_bAligned;

    GrassAttribute(float* p, bool bAligned) : m_p(p), m_bAligned(bAligned) {}
    GrassAttribute& operator=(const float& f)
    {
        if (m_bAligned)
            *m_p = f;
        else
            K1BionicMemcpy(reinterpret_cast<char*>(m_p), &f, sizeof(float));
        return *this;
    }
};

static inline GrassAttribute AttributeAt(const CAlignedPtr<float>& arr, int n)
{
    return GrassAttribute(reinterpret_cast<float*>(reinterpret_cast<char*>(arr.m_p) + n * sizeof(float)),  // raw-offset: element n
                          arr.m_bAligned);
}
#define PUT_GRASS_ATTRIBUTE(value) AttributeAt(pVertices, ++nAttribute) = (value)
#else
#define PUT_GRASS_ATTRIBUTE(value) pVertices[++nAttribute] = (value)
#endif

// Grass vertex-array builder. The buffer is two blocks: one displaced quad (four Vectors) per
// grass sample in blade order, then one attribute record per vertex holding the normal, the uv pair
// and a tail selected by m_nVertexStride (nothing, one colour float, or a lightmap uv pair).
void CAurTriangleBin::CreateArrays()
{
    int nVertices = m_nTotalTriangles * 4;
    char* pVerts = new char[nVertices * m_nVertexStride];
    m_pGrassVerts = pVerts;
    unsigned long nIndexOffset = 3 * sizeof(float) * nVertices;
    m_nVertexBytes = static_cast<int>(nIndexOffset);
#if KOTOR1
    CAlignedPtr<float> pVertices(reinterpret_cast<float*>(pVerts));
#else
    float* pVertices = reinterpret_cast<float*>(pVerts);
#endif
    m_pGrassCursor = pVerts;

    if (m_nFlags & kGrassLightmapped)
        SortTriangles();

    int nTriangles = m_elements.m_count;
    m_nFlags |= kGrassArrays;
    int nAttribute = nIndexOffset / sizeof(float) - 1;
    int nVertex = -1;

    for (int i = 0; i < nTriangles; ++i) {
        static Vector v0, v1, v2;
        Vector* pTri = reinterpret_cast<Vector*>(m_elements[i].m_vertexList.m_pData);
        v0.x = pTri[0].x;
        v0.y = pTri[0].y;
        v0.z = pTri[0].z;
        v1.x = pTri[1].x;
        v1.y = pTri[1].y;
        v1.z = pTri[1].z;
        v2.x = pTri[2].x;
        v2.y = pTri[2].y;
        v2.z = pTri[2].z;

        int nCount = m_elements[i].m_nGrassCount;
        if (nCount == 0)
            continue;

        int nSeed;
        roundToInt(nSeed, v0.x + v1.y + v2.z);
        srand_wincompatible(nSeed);
        float fWidth = g_GrassInfo[m_nMaterial].m_fQuadSize;
        Vector vBottomLeft(-0.5f * fWidth, 0.0f, 0.0f);
        Vector vBottomRight(0.5f * fWidth, 0.0f, 0.0f);
        Vector vTopRight(0.5f * fWidth, 0.0f, fWidth);
        Vector vTopLeft(-0.5f * fWidth, 0.0f, fWidth);
        MaxFace* pFace = m_elements[i].m_pMaxFace;
        PartTriMesh* pPartMesh = m_elements[i].m_pPartMesh;
        MdlNodeTriMesh* pTriMesh = pPartMesh->m_pNode->AsMdlNodeTriMesh();
        Vector vLight;
        int j;
        unsigned char nC0 = 0;
        unsigned char nC1 = 0;
        unsigned char nC2 = 0;
        unsigned char nC3 = 127;

        for (j = 0; j < nCount; ++j) {
            Vector vWeight;
            vWeight.x = static_cast<float>(rand_wincompatible() % 10000) / 10000.0f;
            vWeight.y = static_cast<float>(rand_wincompatible() % 10000) / 10000.0f;
            vWeight.z = static_cast<float>(rand_wincompatible() % 10000) / 10000.0f;
            float fSum = vWeight.x + vWeight.y + vWeight.z;
            if (fSum != 0.0f) {
                fSum = 1.0f / fSum;
                vWeight.x *= fSum;
                vWeight.y *= fSum;
                vWeight.z *= fSum;
            }

            if (m_nFlags & kGrassLightmapped) {
                int nVertexPool = pTriMesh->m_pTree->AsModel()->m_nPool;
                unsigned char* pVertexData = static_cast<unsigned char*>(GLRender::LockPool(nVertexPool, 0, 0, 8));
                float* pU0 = reinterpret_cast<float*>(pVertexData +
                                                      pTriMesh->m_nVertexStride * static_cast<short>(pFace->m_anVertIndices[0]) +
                                                      pTriMesh->m_nTex1Ofs + pTriMesh->m_nGeomBase);
                vLight.x = pU0[0];
                vLight.y = pU0[1];
                vLight.z = 0.0f;
                float* pU1 = reinterpret_cast<float*>(pVertexData +
                                                      pTriMesh->m_nVertexStride * static_cast<short>(pFace->m_anVertIndices[1]) +
                                                      pTriMesh->m_nTex1Ofs + pTriMesh->m_nGeomBase);
                Vector vUV1;
                vUV1.x = pU1[0];
                vUV1.y = pU1[1];
                float* pU2 = reinterpret_cast<float*>(pVertexData +
                                                      pTriMesh->m_nVertexStride * static_cast<short>(pFace->m_anVertIndices[2]) +
                                                      pTriMesh->m_nTex1Ofs + pTriMesh->m_nGeomBase);
                Vector vUV2;
                vUV2.x = pU2[0];
                vUV2.y = pU2[1];
                vLight = vLight * vWeight.x + vUV1 * vWeight.y + vUV2 * vWeight.z;
                nVertexPool = pTriMesh->m_pTree->AsModel()->m_nPool;
                GLRender::UnlockPool(nVertexPool);
            } else if (m_nFlags & kGrassVertexColors) {
                int nColorPool = pPartMesh->m_nColorPool;
                unsigned int* pPool = static_cast<unsigned int*>(GLRender::LockPool(nColorPool, 0, 0, 8));
                float fC0 = vWeight.x * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[0])] & 0xff) +
                            vWeight.y * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[1])] & 0xff) +
                            vWeight.z * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[2])] & 0xff);
                float fC1 = vWeight.x * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[0])] >> 8) & 0xff) +
                            vWeight.y * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[1])] >> 8) & 0xff) +
                            vWeight.z * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[2])] >> 8) & 0xff);
                float fC2 = vWeight.x * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[0])] >> 16) & 0xff) +
                            vWeight.y * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[1])] >> 16) & 0xff) +
                            vWeight.z * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[2])] >> 16) & 0xff);
                float fC3 = vWeight.x * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[0])] >> 24) +
                            vWeight.y * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[1])] >> 24) +
                            vWeight.z * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[2])] >> 24);
                fC0 = fC0 < 255.0f ? fC0 : 255.0f;
                fC0 = fC0 > 0.0f ? fC0 : 0.0f;
                fC1 = fC1 < 255.0f ? fC1 : 255.0f;
                fC1 = fC1 > 0.0f ? fC1 : 0.0f;
                fC2 = fC2 < 255.0f ? fC2 : 255.0f;
                fC2 = fC2 > 0.0f ? fC2 : 0.0f;
                fC3 = fC3 < 255.0f ? fC3 : 255.0f;
                fC3 = fC3 > 0.0f ? fC3 : 0.0f;
                nC0 = static_cast<unsigned char>(fC0);
                nC1 = static_cast<unsigned char>(fC1);
                nC2 = static_cast<unsigned char>(fC2);
                nC3 = static_cast<unsigned char>(fC3);
                GLRender::UnlockPool(pPartMesh->m_nColorPool);
            }

            Vector vBase = v0 * vWeight.x + v1 * vWeight.y + v2 * vWeight.z;
            Quaternion qRotation;
            qRotation = Quaternion(Vector(0.0f, 0.0f, 1.0f),
                                   static_cast<float>(rand_wincompatible() % 10000) / 10000.0f * 2.0f * 3.1415927f);

            float fStyle = static_cast<float>(rand_wincompatible() % 10000) / 10000.0f;
            int nStyle = 0;
            for (int k = 0; k < 4; k++) {
                if (fStyle < g_GrassInfo[m_nMaterial].m_fProb[k]) {
                    nStyle = k;
                    break;
                }
                fStyle -= g_GrassInfo[m_nMaterial].m_fProb[k];
            }
            float fU = (nStyle & 1) ? 0.5f : 0.0f;
            float fV = (nStyle & 2) ? 0.5f : 0.0f;
            float fScale = (static_cast<float>(rand_wincompatible() % 10000) / 10000.0f - 0.5f) * 0.4f + 1.0f;

            Vector vR0;
            vR0 = RotateVector(vBottomLeft, qRotation);
            vR0.x = vBase.x + vR0.x;
            vR0.y = vBase.y + vR0.y;
            vR0.z = vBase.z + vR0.z;
            ++nVertex;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].x = vR0.x;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].y = vR0.y;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].z = vR0.z;
            PUT_GRASS_ATTRIBUTE(pFace->Normal().x);
            PUT_GRASS_ATTRIBUTE(pFace->Normal().y);
            PUT_GRASS_ATTRIBUTE(pFace->Normal().z);
            PUT_GRASS_ATTRIBUTE(fU + 0.0f);
            PUT_GRASS_ATTRIBUTE(fV + 0.0f);
            if (m_nFlags & kGrassLightmapped) {
                PUT_GRASS_ATTRIBUTE(vLight.x);
                PUT_GRASS_ATTRIBUTE(vLight.y);
            } else if (m_nFlags & kGrassVertexColors) {
                unsigned int nColor = nC0 | (nC1 << 8) | (nC2 << 16) | (static_cast<unsigned int>(nC3) << 24);
                PUT_GRASS_ATTRIBUTE(static_cast<float>(nColor));
            }

            Vector vR1;
            vR1 = RotateVector(vBottomRight, qRotation);
            vR1.x = vBase.x + vR1.x;
            vR1.y = vBase.y + vR1.y;
            vR1.z = vBase.z + vR1.z;
            ++nVertex;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].x = vR1.x;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].y = vR1.y;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].z = vR1.z;
            PUT_GRASS_ATTRIBUTE(pFace->Normal().x);
            PUT_GRASS_ATTRIBUTE(pFace->Normal().y);
            PUT_GRASS_ATTRIBUTE(pFace->Normal().z);
            PUT_GRASS_ATTRIBUTE(fU + 0.5f);
            PUT_GRASS_ATTRIBUTE(fV + 0.0f);
            if (m_nFlags & kGrassLightmapped) {
                PUT_GRASS_ATTRIBUTE(vLight.x);
                PUT_GRASS_ATTRIBUTE(vLight.y);
            } else if (m_nFlags & kGrassVertexColors) {
                unsigned int nColor = nC0 | (nC1 << 8) | (nC2 << 16) | (static_cast<unsigned int>(nC3) << 24);
                PUT_GRASS_ATTRIBUTE(static_cast<float>(nColor));
            }

            Vector vR2;
            vR2 = RotateVector(vTopRight, qRotation);
            vR2.x = vBase.x + vR2.x * fScale;
            vR2.y = vBase.y + vR2.y * fScale;
            vR2.z = vBase.z + vR2.z * fScale;
            ++nVertex;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].x = vR2.x;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].y = vR2.y;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].z = vR2.z;
            PUT_GRASS_ATTRIBUTE(pFace->Normal().x);
            PUT_GRASS_ATTRIBUTE(pFace->Normal().y);
            PUT_GRASS_ATTRIBUTE(pFace->Normal().z);
            PUT_GRASS_ATTRIBUTE(fU + 0.5f);
            PUT_GRASS_ATTRIBUTE(fV + 0.5f);
            if (m_nFlags & kGrassLightmapped) {
                PUT_GRASS_ATTRIBUTE(vLight.x);
                PUT_GRASS_ATTRIBUTE(vLight.y);
            } else if (m_nFlags & kGrassVertexColors) {
                unsigned int nColor = nC0 | (nC1 << 8) | (nC2 << 16) | (static_cast<unsigned int>(nC3) << 24);
                PUT_GRASS_ATTRIBUTE(static_cast<float>(nColor));
            }

            Vector vR3;
            vR3 = RotateVector(vTopLeft, qRotation);
            vR3.x = vBase.x + vR3.x * fScale;
            vR3.y = vBase.y + vR3.y * fScale;
            vR3.z = vBase.z + vR3.z * fScale;
            ++nVertex;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].x = vR3.x;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].y = vR3.y;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nVertex].z = vR3.z;
            PUT_GRASS_ATTRIBUTE(pFace->Normal().x);
            PUT_GRASS_ATTRIBUTE(pFace->Normal().y);
            PUT_GRASS_ATTRIBUTE(pFace->Normal().z);
            PUT_GRASS_ATTRIBUTE(fU + 0.0f);
            PUT_GRASS_ATTRIBUTE(fV + 0.5f);
            if (m_nFlags & kGrassLightmapped) {
                PUT_GRASS_ATTRIBUTE(vLight.x);
                PUT_GRASS_ATTRIBUTE(vLight.y);
            } else if (m_nFlags & kGrassVertexColors) {
                unsigned int nColor = nC0 | (nC1 << 8) | (nC2 << 16) | (static_cast<unsigned int>(nC3) << 24);
                PUT_GRASS_ATTRIBUTE(static_cast<float>(nColor));
            }
        }
    }

    m_pGrassCursor = 0;
    m_nFlags |= kGrassPolysBuilt;
}
#undef PUT_GRASS_ATTRIBUTE

void CAurTriangleBin::UpdateGrassForWind(WindManager* pWind)
{
    if (!(m_nFlags & kGrassPolysBuilt))
        return;
    if (enablegrasswind == 0)
        return;
    if (!currentscene->IsAnimating())
        return;

    float fDelta = DeltaT;
    if (fDelta > 0.1f)
        fDelta = 0.1f;

    static Vector vSpringDist;
    static Vector vForceDirection;
    static Vector vWind;
    static Vector vPoint;
    static Vector vMiddle;

    float fWindScale = magnitude(pWind->m_vWind);
    fWindScale = (fWindScale > 5.0f) ? 5.0f / fWindScale : 1.0f;

#if KOTOR1 // K1: the spring factor is recomputed per moved blade, stiffness re-read each time
    float fQuadSize = g_GrassInfo[m_nMaterial].m_fQuadSize;
#else
    float fSpring = fDelta * g_GrassInfo[m_nMaterial].m_fQuadSize * grassstiffness;
#endif

    for (int64_t n = 0; n < m_nTotalTriangles; n++)
    {
        unsigned int nPos = static_cast<unsigned int>(n * 4);

        Vector vA = reinterpret_cast<Vector*>(m_pGrassCursor)[nPos];
        vMiddle.z = vA.z;
        Vector vB = reinterpret_cast<Vector*>(m_pGrassCursor)[nPos + 1];

        vMiddle.x = (vA.x + vB.x) * 0.5f;
        vMiddle.y = (vA.y + vB.y) * 0.5f;

        vWind = pWind->GetGlobalWindNoPoint(vMiddle, 1.0f) * fWindScale;
        vPoint = pWind->GetGlobalPointWind(vMiddle, fDelta);

        Vector vC = reinterpret_cast<Vector*>(m_pGrassCursor)[nPos + 3];

        vSpringDist.x = vA.x - vC.x;
        vSpringDist.y = vA.y - vC.y;
        vSpringDist.z = 0.0f;

        vForceDirection = vWind + vSpringDist + vPoint;

        if (!vForceDirection.IsZero())
        {
#if KOTOR1
            float fNewX = vC.x + fDelta * vForceDirection.x * fQuadSize * grassstiffness;
            float fNewY = vC.y + fDelta * vForceDirection.y * fQuadSize * grassstiffness;
#else
            float fNewX = vC.x + fSpring * vForceDirection.x;
            float fNewY = vC.y + fSpring * vForceDirection.y;
#endif

            reinterpret_cast<Vector*>(m_pGrassCursor)[nPos + 3].x = fNewX;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nPos + 3].y = fNewY;
            reinterpret_cast<Vector*>(m_pGrassCursor)[nPos + 2].x = vB.x + (fNewX - vA.x);
            reinterpret_cast<Vector*>(m_pGrassCursor)[nPos + 2].y = vB.y + (fNewY - vA.y);
        }
    }
}

void CAurTriangleBin::ReloadColor() {}

CAurTriangleBin::~CAurTriangleBin()
{
    if (m_nFlags & kGrassArrays) {
        delete[] m_pGrassCursor;
        m_pGrassCursor = 0;
        delete[] m_pGrassVerts;
        m_pGrassVerts = 0;
#if KOTOR1
        m_nX48 = 0;           // K1: also clears the attribute pair
        m_nVertexBytes = 0;
#endif
        m_nFlags ^= kGrassArrays;
    }

    CAurTexture* pOldTexture = m_pTexture.m_pObject;
    m_pTexture = 0;
    AurTextureRelease(pOldTexture);
}

void CAurTriangleBin::CreateTriangleGrass(const Vector& v0, const Vector& v1, const Vector& v2,
                                          int nCount, int nElem, RenderVertexV* pVerts,
                                          float* pAttr)
{
    int nSeed;
    roundToInt(nSeed, v0.x + v1.y + v2.z);
    srand_wincompatible(nSeed);
    float fWidth = g_GrassInfo[m_nMaterial].m_fQuadSize;
    Vector vBottomLeft(-0.5f * fWidth, 0.0f, 0.0f);
    Vector vBottomRight(0.5f * fWidth, 0.0f, 0.0f);
    Vector vTopRight(0.5f * fWidth, 0.0f, fWidth);
    Vector vTopLeft(-0.5f * fWidth, 0.0f, fWidth);
    m_pGrassCursor = reinterpret_cast<char*>(pVerts);
    MaxFace* pFace = m_elements[nElem].m_pMaxFace;
    PartTriMesh* pPartMesh = m_elements[nElem].m_pPartMesh;
    MdlNodeTriMesh* pTriMesh = pPartMesh->m_pNode->AsMdlNodeTriMesh();
    Vector vNormal = pFace->Normal();
    Vector vLight;
    unsigned char nC0 = 0;
    unsigned char nC1 = 0;
    unsigned char nC2 = 0;
    unsigned char nC3 = 127;
    float fR0 = 0.0f;
    float fR1 = 0.0f;
    float fR2 = 0.0f;

    if (m_nFlags & kGrassLightmapped) {
        int nVertexPool = pTriMesh->m_pTree->AsModel()->m_nPool;
        unsigned char* pVertexData = static_cast<unsigned char*>(GLRender::LockPool(nVertexPool, 0, 0, 8));
        float* pU0 = reinterpret_cast<float*>(pVertexData +
                                              pTriMesh->m_nVertexStride * static_cast<short>(pFace->m_anVertIndices[0]) +
                                              pTriMesh->m_nTex1Ofs + pTriMesh->m_nGeomBase);
        vLight.x = pU0[0];
        vLight.y = pU0[1];
        vLight.z = 0.0f;
        float* pU1 = reinterpret_cast<float*>(pVertexData +
                                              pTriMesh->m_nVertexStride * static_cast<short>(pFace->m_anVertIndices[1]) +
                                              pTriMesh->m_nTex1Ofs + pTriMesh->m_nGeomBase);
        Vector vUV1;
        vUV1.x = pU1[0];
        vUV1.y = pU1[1];
        float* pU2 = reinterpret_cast<float*>(pVertexData +
                                              pTriMesh->m_nVertexStride * static_cast<short>(pFace->m_anVertIndices[2]) +
                                              pTriMesh->m_nTex1Ofs + pTriMesh->m_nGeomBase);
        Vector vUV2;
        vUV2.x = pU2[0];
        vUV2.y = pU2[1];
        vLight = vLight * fR0 + vUV1 * fR1 + vUV2 * fR2;
        nVertexPool = pTriMesh->m_pTree->AsModel()->m_nPool;
        GLRender::UnlockPool(nVertexPool);
    } else if (m_nFlags & kGrassVertexColors) {
        int nColorPool = pPartMesh->m_nColorPool;
        unsigned int* pPool = static_cast<unsigned int*>(GLRender::LockPool(nColorPool, 0, 0, 8));
        float fC0 = fR0 * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[0])] & 0xff) +
                    fR1 * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[1])] & 0xff) +
                    fR2 * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[2])] & 0xff);
        float fC1 = fR0 * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[0])] >> 8) & 0xff) +
                    fR1 * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[1])] >> 8) & 0xff) +
                    fR2 * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[2])] >> 8) & 0xff);
        float fC2 = fR0 * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[0])] >> 16) & 0xff) +
                    fR1 * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[1])] >> 16) & 0xff) +
                    fR2 * static_cast<float>((pPool[static_cast<short>(pFace->m_anVertIndices[2])] >> 16) & 0xff);
        float fC3 = fR0 * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[0])] >> 24) +
                    fR1 * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[1])] >> 24) +
                    fR2 * static_cast<float>(pPool[static_cast<short>(pFace->m_anVertIndices[2])] >> 24);
        fC0 = fC0 < 255.0f ? fC0 : 255.0f;
        fC0 = fC0 > 0.0f ? fC0 : 0.0f;
        fC1 = fC1 < 255.0f ? fC1 : 255.0f;
        fC1 = fC1 > 0.0f ? fC1 : 0.0f;
        fC2 = fC2 < 255.0f ? fC2 : 255.0f;
        fC2 = fC2 > 0.0f ? fC2 : 0.0f;
        fC3 = fC3 < 255.0f ? fC3 : 255.0f;
        fC3 = fC3 > 0.0f ? fC3 : 0.0f;
        nC0 = static_cast<unsigned char>(fC0);
        nC1 = static_cast<unsigned char>(fC1);
        nC2 = static_cast<unsigned char>(fC2);
        nC3 = static_cast<unsigned char>(fC3);
        GLRender::UnlockPool(pPartMesh->m_nColorPool);
    }

    int nAttribute = 0;

    for (int j = 0; j < nCount; ++j) {
        fR0 = static_cast<float>(rand_wincompatible() % 10000) / 10000.0f;
        fR1 = static_cast<float>(rand_wincompatible() % 10000) / 10000.0f;
        fR2 = static_cast<float>(rand_wincompatible() % 10000) / 10000.0f;
        float fSum = fR0 + fR1 + fR2;
        if (fSum != 0.0f) {
            fSum = 1.0f / fSum;
            fR0 *= fSum;
            fR1 *= fSum;
            fR2 *= fSum;
        }

        Vector vBase = v0 * fR0 + v1 * fR1 + v2 * fR2;
        Quaternion qRotation;
        qRotation = Quaternion(Vector(0.0f, 0.0f, 1.0f),
                               static_cast<float>(rand_wincompatible() % 10000) / 10000.0f * 2.0f * 3.1415927f);

        float fStyle = static_cast<float>(rand_wincompatible() % 10000) / 10000.0f;
        int nStyle = 0;
        for (int k = 0; k < 4; k++) {
            if (fStyle < g_GrassInfo[m_nMaterial].m_fProb[k]) {
                nStyle = k;
                break;
            }
            fStyle -= g_GrassInfo[m_nMaterial].m_fProb[k];
        }
        float fU = (nStyle & 1) ? 0.5f : 0.0f;
        float fV = (nStyle & 2) ? 0.5f : 0.0f;
        float fScale = (static_cast<float>(rand_wincompatible() % 10000) / 10000.0f - 0.5f) * 0.4f + 1.0f;

        Vector vC0 = RotateVector(vBottomLeft, qRotation);
        vC0.x = vBase.x + vC0.x;
        vC0.y = vBase.y + vC0.y;
        vC0.z = vBase.z + vC0.z;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 0].x = vC0.x;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 0].y = vC0.y;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 0].z = vC0.z;
        pAttr[nAttribute] = vC0.x;
        pAttr[++nAttribute] = vC0.y;
        pAttr[++nAttribute] = vC0.z;
        pAttr[++nAttribute] = vNormal.x;
        pAttr[++nAttribute] = vNormal.y;
        pAttr[++nAttribute] = vNormal.z;
        pAttr[++nAttribute] = fU + 0.0f;
        pAttr[++nAttribute] = fV + 0.0f;
        if (m_nFlags & kGrassLightmapped) {
            pAttr[++nAttribute] = vLight.x;
            pAttr[++nAttribute] = vLight.y;
        } else if (m_nFlags & kGrassVertexColors) {
            unsigned int nColor = nC0 | (nC1 << 8) | (nC2 << 16) | (static_cast<unsigned int>(nC3) << 24);
            pAttr[++nAttribute] = static_cast<float>(nColor);
        }

        Vector vC1 = RotateVector(vBottomRight, qRotation);
        vC1.x = vBase.x + vC1.x;
        vC1.y = vBase.y + vC1.y;
        vC1.z = vBase.z + vC1.z;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 1].x = vC1.x;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 1].y = vC1.y;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 1].z = vC1.z;
        pAttr[++nAttribute] = vC1.x;
        pAttr[++nAttribute] = vC1.y;
        pAttr[++nAttribute] = vC1.z;
        pAttr[++nAttribute] = vNormal.x;
        pAttr[++nAttribute] = vNormal.y;
        pAttr[++nAttribute] = vNormal.z;
        pAttr[++nAttribute] = fU + 0.5f;
        pAttr[++nAttribute] = fV + 0.0f;
        if (m_nFlags & kGrassLightmapped) {
            pAttr[++nAttribute] = vLight.x;
            pAttr[++nAttribute] = vLight.y;
        } else if (m_nFlags & kGrassVertexColors) {
            unsigned int nColor = nC0 | (nC1 << 8) | (nC2 << 16) | (static_cast<unsigned int>(nC3) << 24);
            pAttr[++nAttribute] = static_cast<float>(nColor);
        }

        Vector vC2 = RotateVector(vTopRight, qRotation);
        vC2.x = vBase.x + vC2.x * fScale;
        vC2.y = vBase.y + vC2.y * fScale;
        vC2.z = vBase.z + vC2.z * fScale;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 2].x = vC2.x;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 2].y = vC2.y;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 2].z = vC2.z;
        pAttr[++nAttribute] = vC2.x;
        pAttr[++nAttribute] = vC2.y;
        pAttr[++nAttribute] = vC2.z;
        pAttr[++nAttribute] = vNormal.x;
        pAttr[++nAttribute] = vNormal.y;
        pAttr[++nAttribute] = vNormal.z;
        pAttr[++nAttribute] = fU + 0.5f;
        pAttr[++nAttribute] = fV + 0.5f;
        if (m_nFlags & kGrassLightmapped) {
            pAttr[++nAttribute] = vLight.x;
            pAttr[++nAttribute] = vLight.y;
        } else if (m_nFlags & kGrassVertexColors) {
            unsigned int nColor = nC0 | (nC1 << 8) | (nC2 << 16) | (static_cast<unsigned int>(nC3) << 24);
            pAttr[++nAttribute] = static_cast<float>(nColor);
        }

        Vector vC3 = RotateVector(vTopLeft, qRotation);
        vC3.x = vBase.x + vC3.x * fScale;
        vC3.y = vBase.y + vC3.y * fScale;
        vC3.z = vBase.z + vC3.z * fScale;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 3].x = vC3.x;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 3].y = vC3.y;
        reinterpret_cast<Vector*>(m_pGrassCursor)[j * 4u + 3].z = vC3.z;
        pAttr[++nAttribute] = vC3.x;
        pAttr[++nAttribute] = vC3.y;
        pAttr[++nAttribute] = vC3.z;
        pAttr[++nAttribute] = vNormal.x;
        pAttr[++nAttribute] = vNormal.y;
        pAttr[++nAttribute] = vNormal.z;
        pAttr[++nAttribute] = fU + 0.0f;
        pAttr[++nAttribute] = fV + 0.5f;
        if (m_nFlags & kGrassLightmapped) {
            pAttr[++nAttribute] = vLight.x;
            pAttr[++nAttribute] = vLight.y;
        } else if (m_nFlags & kGrassVertexColors) {
            unsigned int nColor = nC0 | (nC1 << 8) | (nC2 << 16) | (static_cast<unsigned int>(nC3) << 24);
            pAttr[++nAttribute] = static_cast<float>(nColor);
        }
    }
}

#include <stddef.h>

CAurTriangleListElem::CAurTriangleListElem()
    : m_pMaxFace(0), m_pPartMesh(0), m_nGrassCount(0)
{
}

CAurTriangleListElem::CAurTriangleListElem(List<float> data, MaxFace* pMaxFace, PartTriMesh* pPartMesh, int nCount)
{
    m_vertexList = data;
    m_pMaxFace = pMaxFace;
    m_pPartMesh = pPartMesh;
    m_nGrassCount = nCount;
}


CAurTriangleListElem::~CAurTriangleListElem()
{
    m_vertexList.SetSize(0);
    m_nGrassCount = 0;
    m_pMaxFace = 0;
    m_pPartMesh = 0;
}

// Explicit instantiations for the container members emitted in this unit.
template List<CAurTriangleListElem>::~List();

template void List<CAurTriangleListElem>::allocate(int);

template List<CAurTriangleListElem>::List(List<CAurTriangleListElem>&);

#if !KOTOR1  // K1 inlines it at every site and keeps no copy
template void List<SafePointer<CAurTexture>>::Add(SafePointer<CAurTexture>);
#endif

// Legacy stub class, not referenced by the game.

CAurTriangleList::CAurTriangleList() {}

CAurTriangleList::CAurTriangleList(int nNumFaces) { K2_UNUSED(nNumFaces); }

CAurTriangleList::~CAurTriangleList() {}

void CAurTriangleList::AddTriangle(const MaxFace& face, PartTriMesh* pPart, MdlNodeTriMesh* pNode,
                                   Vector& vA, Vector& vB) { K2_UNUSED(face); K2_UNUSED(pPart); K2_UNUSED(pNode); K2_UNUSED(vA); K2_UNUSED(vB); }

void CAurTriangleList::ReloadColor() {}

void CAurTriangleList::DestroyGrassPolys() {}

void CAurTriangleList::RenderGrassPolys(WindManager* pWind, float fRadius)
{
    K2_UNUSED(pWind); K2_UNUSED(fRadius);
#if !KOTOR1  // K1 keeps no draw counters
    countfaces += m_nNumFaces;
#endif
}
