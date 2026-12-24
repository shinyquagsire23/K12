
#include <string.h>
#include "k2stdint.h"
#include "aurres.h"
#include "aurpostprocess.h"
#include "nullname.h"
#include "AURORA/aurmodel.h"
#include "aurglcore.h"
#include "aurtexman.h"
#include "aurprimitive.h"
#include "auremitter.h"
#include "Matrix.h"
#include "aurmaterial.h"
#include "aurparse.h"
#if KOTOR1
#include "alignedptr.h"
#endif

// NodeVertex::m_nTexCoordFlags: which texture-coordinate sets the vertex carries.
enum {
    kNodeVertexTex0 = 0x01,
    kNodeVertexTex1 = 0x02,
    kNodeVertexTex2 = 0x04,
    kNodeVertexTex3 = 0x08,
};

int minstripsize = 5;

extern int countnode;
extern int countmodelnodes;

#define MAXTREE_OUT_OF_LINE

int animationfootprint;

int GetMaxID(MdlNode* pNode, int nID);
void SynchronizeNodes(MdlNode* pDst, MdlNode* pSrc, int& rnMaxID);
void UpdateAnimFootprint(MdlNode* pNode, int nDelta);

CAurTexture* AurTextureGetReference(char* sName, char* sExtension);

extern int quaternionidentityoptimization;

// Rotates a vector by a quaternion, shared with the other engine TUs.
static inline __attribute__((always_inline)) Vector RotateVector(const Vector& v, const Quaternion& q)
{
    if (quaternionidentityoptimization && (q.w == 1.0f || q.w == -1.0f))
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

#if !KOTOR1
// Inverse rotation: brings a world-frame vector back into the mesh's local frame.
static inline __attribute__((always_inline)) Vector RotateByTranspose(const Vector& v, const Quaternion& q)
{
    return RotateVector(v, Quaternion(-q.w, q.x, q.y, q.z));
}
#endif

#include "port/libcbase.h"
#include "port/libcstring.h"

#include "port/crtapi.h"

int GetMaxID(MdlNode* pNode, int nMax)
{
    if (pNode->m_nNodeID > nMax)
        nMax = pNode->m_nNodeID;

    for (int64_t i = 0; i < pNode->m_listChildren.m_count; i++)
        nMax = GetMaxID(pNode->m_listChildren.m_pData[i], nMax);

    return nMax;
}

// Re-numbers this subtree to match pOther: a child whose name matches takes the matching
// child's id, everything else takes the next id off the shared counter.
void SynchronizeNodes(MdlNode* pNode, MdlNode* pOther, int& nIndex)
{
    pNode->m_nNodeID = pOther->m_nNodeID;

    for (int64_t i = 0; i < pNode->m_listChildren.m_count; i++) {
        MdlNode* pChild = pNode->m_listChildren.m_pData[i];

        for (int64_t j = 0; j < pOther->m_listChildren.m_count; j++) {
            MdlNode* pOtherChild = pOther->m_listChildren.m_pData[j];
            if (!_stricmp(pChild->TranslateNodeName(), pOtherChild->TranslateNodeName())) {
                SynchronizeNodes(pChild, pOtherChild, nIndex);
                goto next;
            }
        }

        pChild->m_nNodeID = static_cast<short>(nIndex);
        nIndex++;
    next:;
    }
}

// qsort comparator: nodes that are not tri-meshes sort last, then the zero transparency
// hint, then by signed hint.
int SiblingOrderCmp(void const* pA, void const* pB)
{
    MdlNodeTriMesh* p1 = (*static_cast<MdlNode* const*>(pA))->AsMdlNodeTriMesh();
    MdlNodeTriMesh* p2 = (*static_cast<MdlNode* const*>(pB))->AsMdlNodeTriMesh();

    int nResult = (p1 != 0 || p2 != 0) ? -1 : 0;
    if (p1 != 0)
        nResult = 1;
    if (p1 != 0 && p2 != 0) {
        int n1 = p1->m_nTransparencyHint;
        int n2 = p2->m_nTransparencyHint;
        if (n1 == n2)
            nResult = 0;
        else if (n1 == 0)
            nResult = 1;
        else if (n2 == 0)
            nResult = -1;
        else
            nResult = n1 <= n2 ? -1 : 1;
    }
    return nResult;
}

// Sorts the child list when any tri-mesh child asks for a sibling order, then recurses.
void MdlNode::ReorderChildren()
{
    int64_t i;
    int bSort = 0;
    for (i = 0; i < m_listChildren.m_count; i++) {
        if (m_listChildren.m_pData[i]->AsMdlNodeTriMesh() == 0)
            continue;
        if (m_listChildren.m_pData[i]->AsMdlNodeTriMesh()->m_nTransparencyHint > 0) {
            bSort = 1;
            break;
        }
    }
    if (bSort)
        qsort(m_listChildren.m_pData, m_listChildren.m_count, sizeof(MdlNode*),
              SiblingOrderCmp);

    for (i = 0; i < m_listChildren.m_count; i++)
        m_listChildren.m_pData[i]->ReorderChildren();
}

extern int animationfootprint;

// Bills (nDelta = +1) or recredits (nDelta = -1) animationfootprint for every byte the subtree
// owns: two container counts at their element strides, the node's own size, and a pointer per
// child.
void UpdateAnimFootprint(MdlNode* pNode, int nDelta)
{
    animationfootprint += nDelta * pNode->m_listFloats.m_count * 4;
    animationfootprint += nDelta * pNode->m_listControllers.m_count * 16;

    if (pNode->AsMdlNodeAABB())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeAABB));
    else if (pNode->AsMdlNodeAnimMesh())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeAnimMesh));
    else if (pNode->AsMdlNodeCamera())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeCamera));
    else if (pNode->AsMdlNodeDanglyMesh())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeDanglyMesh));
    else if (pNode->AsMdlNodeEmitter())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeEmitter));
    else if (pNode->AsMdlNodeLight())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeLight));
    else if (pNode->AsMdlNodeLightsaber())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeLightsaber));
    else if (pNode->AsMdlNodeReference())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeReference));
    else if (pNode->AsMdlNodeSkin())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeSkin));
    else if (pNode->AsMdlNodeTriMesh())
        animationfootprint += nDelta * static_cast<int>(sizeof(MdlNodeTriMesh));

    animationfootprint += nDelta * pNode->m_listChildren.m_count * static_cast<int>(sizeof(MdlNode*));

    for (int64_t i = 0; i < pNode->m_listChildren.m_count; i++)
        UpdateAnimFootprint(pNode->m_listChildren.m_pData[i], nDelta);
}

// Fills result with every renderable tri-mesh in this subtree and returns the number of
// renderable skin nodes found.
int MdlNode::CreateSkinNodeList(List<MdlNodeTriMesh*>& result)
{
    int nCount = 0;

    for (int64_t i = 0; i < m_listChildren.m_count; i++) {
        if (m_listChildren.m_pData[i]->AsMdlNodeLightsaber())
            continue;

        if (m_listChildren.m_pData[i]->AsMdlNodeTriMesh() != 0
            && m_listChildren.m_pData[i]->AsMdlNodeTriMesh()->m_bRender) {
            result.Add(m_listChildren.m_pData[i]->AsMdlNodeTriMesh());

            if (m_listChildren.m_pData[i]->AsMdlNodeSkin())
                nCount++;
        }

        nCount += m_listChildren.m_pData[i]->CreateSkinNodeList(result);
    }

    return nCount;
}

// Re-numbers this tree's nodes against pOther and re-bills the animation footprint.
__attribute__((no_stack_protector))
void MaxTree::SynchronizeTree(MaxTree* pOther)
{
    if (pOther == 0)
        return;
    MdlNode* pOtherNode = pOther->m_pMdlNode;
    int nMaxID = GetMaxID(pOtherNode, -1) + 1;
    SynchronizeNodes(m_pMdlNode, pOtherNode, nMaxID);
    if (AsAnimation() != 0) {
        animationfootprint += static_cast<int>(sizeof(Animation) + sizeof(Animation*));
        animationfootprint += AsAnimation()->m_events.m_count * 36;
        UpdateAnimFootprint(m_pMdlNode, 1);
    }
}

void MdlNode::InternalPostProcess() {}

void MdlNodeSkin::InternalPostProcess()
{
    if (static_cast<short>(m_nVertexCount) > 0)
        return;

    ProcessVerts();
    MaxFace_PostProcess::texindices1.m_count = 0;
    MaxFace_PostProcess::texindices2.m_count = 0;
    MaxFace_PostProcess::texindices3.m_count = 0;
}

// Builds one animated vertex per face corner, gathering the corner's per-frame stream data,
// and dedups it against the scratchpad's vertex array.
void MdlNodeAnimMesh::InternalGenVertices()
{
    int i;
    int j;
    int k;
    int index;
    NodeVertexAnim* pVertex;
    m_nVertexFrameCount = m_lAnimVerts.m_count / PostProcess()->m_verts.m_count;
    m_nTexCoordFrameCount = m_lAnimTVerts.m_count / PostProcess()->m_tverts.m_count;

    for (i = 0; i < m_faces.m_count; i++) {
        for (j = 0; j < 3; j++) {
            List<Vector> l0, l1, l2;
            int nIdx0 = PostProcess()->m_faces.m_pData[i].m_paVertIndices[j];
            int nIdx1 = PostProcess()->m_tverts.m_count ? PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j] : 0;
            int nIdx2 = PostProcess()->m_faces.m_pData[i].m_paNormalIndices[j];

            for (k = 0; k < m_nVertexFrameCount; k++) {
                l0.Add(m_lAnimVerts.m_pData[k * PostProcess()->m_verts.m_count + nIdx0]);
                l2.Add(m_lAnimNormals.m_pData[k * PostProcess()->m_normals.m_count + nIdx2]);
            }
            for (k = 0; k < m_nTexCoordFrameCount; k++)
                l1.Add(m_lAnimTVerts[k * PostProcess()->m_tverts.m_count + nIdx1]);

            Vector* pVert = &PostProcess()->m_verts.m_pData[nIdx0];
            Vector* pTex0 = PostProcess()->m_tverts.m_count ? &PostProcess()->m_tverts.m_pData[nIdx1] : 0;
            Vector* pTex1 = PostProcess()->m_tverts1.m_count
                            ? &PostProcess()->m_tverts1[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j + 3]] : 0;
            Vector* pTex2 = PostProcess()->m_tverts2.m_count
                            ? &PostProcess()->m_tverts2[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j + 6]] : 0;
            Vector* pTex3 = PostProcess()->m_tverts3.m_count
                            ? &PostProcess()->m_tverts3[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j + 9]] : 0;
            Vector* pNormal = &PostProcess()->m_normals.m_pData[nIdx2];
            Vector* pColor = 0;
            if (PostProcess()->m_colors.m_count > 0)
                pColor = &PostProcess()->m_colors.m_pData[PostProcess()->m_faces.m_pData[i].m_paVertIndices[j]];

            pVertex = new NodeVertexAnim(pVert, pTex0, pTex1, pTex2, pTex3, pNormal, pColor,
                                         l0, l1, l2);

            for (index = 0; index < PostProcess()->m_vertices.m_count; index++) {
                NodeVertex* pOld = PostProcess()->m_vertices.m_pData[index];
                if (*pOld->AsNodeVertexAnim() == *pVertex) {
                    delete pVertex;
                    pVertex = 0;
                    m_faces.m_pData[i].m_anVertIndices[j] = static_cast<unsigned short>(index);
                    break;
                }
            }
            if (pVertex != 0) {
                m_faces.m_pData[i].m_anVertIndices[j] = static_cast<unsigned short>(PostProcess()->m_vertices.m_count);
                PostProcess()->m_vertices.Add(pVertex);
            }
        }
    }
}

void MdlNodeAnimMesh::InternalPostProcess() {}

// Builds the blade's four vertex arrays: a cap piece at each end and a ribbon of segments
// between them.
void MdlNodeLightsaber::InternalPostProcess()
{
    if (static_cast<short>(m_nVertexCount) > 0)
        return;

    ProcessVerts();
    (*m_pfnGenVertices)(this);

    // aurmodel.cpp defines the four shape constants (20, 20, 8, 4).
    K2_ASSUME(NUM_FRONT_SEGMENTS == 20 && NUM_BACK_SEGMENTS == 20 && NUM_PIECE_VERTS == 8 && NUM_SEGMENT_VERTS == 4);
    short nTotal = (NUM_FRONT_SEGMENTS + NUM_BACK_SEGMENTS) * NUM_SEGMENT_VERTS
                 + NUM_PIECE_VERTS * 2;
    m_nVertexCount = nTotal;

    m_paPositions = new Vector3[nTotal];
    m_aNormals = new Vector3[nTotal];
    m_paVertices = reinterpret_cast<float*>(new Vector3[nTotal + 1]);
    m_nTexCoordSets++;
    m_aTexCoords = new Vector2[nTotal];

    // Each cap's gather sets all four before its ribbon reads them (its ordinals run 0..7).
    int nV0 K2_UNSET, nV1 K2_UNSET, nV2 K2_UNSET, nV3 K2_UNSET;
    int nOut = 0;

    // Front cap: slot i takes the record whose front-corner ordinal is i.
    for (int i = 0; i < NUM_PIECE_VERTS; i++, nOut++) {
        int n = 0;
        while (static_cast<int>(PostProcess()->m_colors.m_pData[n].x * 255.0f + 0.5f) != i)
            n++;

        if (i == 0)
            nV0 = nOut;
        else if (i == 1)
            nV1 = nOut;
        else if (i == 2)
            nV2 = nOut;
        else if (i == 3)
            nV3 = nOut;

        reinterpret_cast<float*>(&m_aTexCoords[nOut])[0] = reinterpret_cast<float*>(&PostProcess()->m_tverts.m_pData[n])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut])[1] = reinterpret_cast<float*>(&PostProcess()->m_tverts.m_pData[n])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut])[0] = reinterpret_cast<float*>(&PostProcess()->m_normals.m_pData[n])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut])[1] = reinterpret_cast<float*>(&PostProcess()->m_normals.m_pData[n])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut])[2] = reinterpret_cast<float*>(&PostProcess()->m_normals.m_pData[n])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut])[0] = reinterpret_cast<float*>(&PostProcess()->m_verts.m_pData[n])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut])[1] = reinterpret_cast<float*>(&PostProcess()->m_verts.m_pData[n])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut])[2] = reinterpret_cast<float*>(&PostProcess()->m_verts.m_pData[n])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut] = m_paPositions[nOut];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut]), static_cast<const void*>(&m_paPositions[nOut]), sizeof(Vector3));
#endif
    }

    // Front ribbon: the four corner slots, repeated per segment.
    for (int s = 0; s < NUM_FRONT_SEGMENTS; s++) {
        reinterpret_cast<float*>(&m_aTexCoords[nOut])[0] = reinterpret_cast<float*>(&m_aTexCoords[nV0])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut])[1] = reinterpret_cast<float*>(&m_aTexCoords[nV0])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut])[0] = reinterpret_cast<float*>(&m_aNormals[nV0])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut])[1] = reinterpret_cast<float*>(&m_aNormals[nV0])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut])[2] = reinterpret_cast<float*>(&m_aNormals[nV0])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut])[0] = reinterpret_cast<float*>(&m_paPositions[nV0])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut])[1] = reinterpret_cast<float*>(&m_paPositions[nV0])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut])[2] = reinterpret_cast<float*>(&m_paPositions[nV0])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut] = m_paPositions[nOut];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut]), static_cast<const void*>(&m_paPositions[nOut]), sizeof(Vector3));
#endif

        reinterpret_cast<float*>(&m_aTexCoords[nOut + 1])[0] = reinterpret_cast<float*>(&m_aTexCoords[nV1])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut + 1])[1] = reinterpret_cast<float*>(&m_aTexCoords[nV1])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 1])[0] = reinterpret_cast<float*>(&m_aNormals[nV1])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut + 1])[1] = reinterpret_cast<float*>(&m_aNormals[nV1])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 1])[2] = reinterpret_cast<float*>(&m_aNormals[nV1])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut + 1])[0] = reinterpret_cast<float*>(&m_paPositions[nV1])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut + 1])[1] = reinterpret_cast<float*>(&m_paPositions[nV1])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut + 1])[2] = reinterpret_cast<float*>(&m_paPositions[nV1])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut + 1] = m_paPositions[nOut + 1];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut + 1]), static_cast<const void*>(&m_paPositions[nOut + 1]), sizeof(Vector3));
#endif

        reinterpret_cast<float*>(&m_aTexCoords[nOut + 2])[0] = reinterpret_cast<float*>(&m_aTexCoords[nV2])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut + 2])[1] = reinterpret_cast<float*>(&m_aTexCoords[nV2])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 2])[0] = reinterpret_cast<float*>(&m_aNormals[nV2])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut + 2])[1] = reinterpret_cast<float*>(&m_aNormals[nV2])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 2])[2] = reinterpret_cast<float*>(&m_aNormals[nV2])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut + 2])[0] = reinterpret_cast<float*>(&m_paPositions[nV2])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut + 2])[1] = reinterpret_cast<float*>(&m_paPositions[nV2])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut + 2])[2] = reinterpret_cast<float*>(&m_paPositions[nV2])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut + 2] = m_paPositions[nOut + 2];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut + 2]), static_cast<const void*>(&m_paPositions[nOut + 2]), sizeof(Vector3));
#endif

        reinterpret_cast<float*>(&m_aTexCoords[nOut + 3])[0] = reinterpret_cast<float*>(&m_aTexCoords[nV3])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut + 3])[1] = reinterpret_cast<float*>(&m_aTexCoords[nV3])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 3])[0] = reinterpret_cast<float*>(&m_aNormals[nV3])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut + 3])[1] = reinterpret_cast<float*>(&m_aNormals[nV3])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 3])[2] = reinterpret_cast<float*>(&m_aNormals[nV3])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut + 3])[0] = reinterpret_cast<float*>(&m_paPositions[nV3])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut + 3])[1] = reinterpret_cast<float*>(&m_paPositions[nV3])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut + 3])[2] = reinterpret_cast<float*>(&m_paPositions[nV3])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut + 3] = m_paPositions[nOut + 3];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut + 3]), static_cast<const void*>(&m_paPositions[nOut + 3]), sizeof(Vector3));
#endif

        nOut += 4;
    }

    // Back cap: the same gather, keyed on the colors record's third float.
    for (int i = 0; i < NUM_PIECE_VERTS; i++, nOut++) {
        int n = 0;
        while (static_cast<int>(PostProcess()->m_colors.m_pData[n].z * 255.0f + 0.5f) != i)
            n++;

        if (i == 0)
            nV0 = nOut;
        else if (i == 1)
            nV1 = nOut;
        else if (i == 2)
            nV2 = nOut;
        else if (i == 3)
            nV3 = nOut;

        reinterpret_cast<float*>(&m_aTexCoords[nOut])[0] = reinterpret_cast<float*>(&PostProcess()->m_tverts.m_pData[n])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut])[1] = reinterpret_cast<float*>(&PostProcess()->m_tverts.m_pData[n])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut])[0] = reinterpret_cast<float*>(&PostProcess()->m_normals.m_pData[n])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut])[1] = reinterpret_cast<float*>(&PostProcess()->m_normals.m_pData[n])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut])[2] = reinterpret_cast<float*>(&PostProcess()->m_normals.m_pData[n])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut])[0] = reinterpret_cast<float*>(&PostProcess()->m_verts.m_pData[n])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut])[1] = reinterpret_cast<float*>(&PostProcess()->m_verts.m_pData[n])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut])[2] = reinterpret_cast<float*>(&PostProcess()->m_verts.m_pData[n])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut] = m_paPositions[nOut];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut]), static_cast<const void*>(&m_paPositions[nOut]), sizeof(Vector3));
#endif
    }

    for (int s = 0; s < NUM_BACK_SEGMENTS; s++) {
        reinterpret_cast<float*>(&m_aTexCoords[nOut])[0] = reinterpret_cast<float*>(&m_aTexCoords[nV0])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut])[1] = reinterpret_cast<float*>(&m_aTexCoords[nV0])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut])[0] = reinterpret_cast<float*>(&m_aNormals[nV0])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut])[1] = reinterpret_cast<float*>(&m_aNormals[nV0])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut])[2] = reinterpret_cast<float*>(&m_aNormals[nV0])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut])[0] = reinterpret_cast<float*>(&m_paPositions[nV0])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut])[1] = reinterpret_cast<float*>(&m_paPositions[nV0])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut])[2] = reinterpret_cast<float*>(&m_paPositions[nV0])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut] = m_paPositions[nOut];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut]), static_cast<const void*>(&m_paPositions[nOut]), sizeof(Vector3));
#endif

        reinterpret_cast<float*>(&m_aTexCoords[nOut + 1])[0] = reinterpret_cast<float*>(&m_aTexCoords[nV1])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut + 1])[1] = reinterpret_cast<float*>(&m_aTexCoords[nV1])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 1])[0] = reinterpret_cast<float*>(&m_aNormals[nV1])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut + 1])[1] = reinterpret_cast<float*>(&m_aNormals[nV1])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 1])[2] = reinterpret_cast<float*>(&m_aNormals[nV1])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut + 1])[0] = reinterpret_cast<float*>(&m_paPositions[nV1])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut + 1])[1] = reinterpret_cast<float*>(&m_paPositions[nV1])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut + 1])[2] = reinterpret_cast<float*>(&m_paPositions[nV1])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut + 1] = m_paPositions[nOut + 1];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut + 1]), static_cast<const void*>(&m_paPositions[nOut + 1]), sizeof(Vector3));
#endif

        reinterpret_cast<float*>(&m_aTexCoords[nOut + 2])[0] = reinterpret_cast<float*>(&m_aTexCoords[nV2])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut + 2])[1] = reinterpret_cast<float*>(&m_aTexCoords[nV2])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 2])[0] = reinterpret_cast<float*>(&m_aNormals[nV2])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut + 2])[1] = reinterpret_cast<float*>(&m_aNormals[nV2])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 2])[2] = reinterpret_cast<float*>(&m_aNormals[nV2])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut + 2])[0] = reinterpret_cast<float*>(&m_paPositions[nV2])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut + 2])[1] = reinterpret_cast<float*>(&m_paPositions[nV2])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut + 2])[2] = reinterpret_cast<float*>(&m_paPositions[nV2])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut + 2] = m_paPositions[nOut + 2];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut + 2]), static_cast<const void*>(&m_paPositions[nOut + 2]), sizeof(Vector3));
#endif

        reinterpret_cast<float*>(&m_aTexCoords[nOut + 3])[0] = reinterpret_cast<float*>(&m_aTexCoords[nV3])[0];
        reinterpret_cast<float*>(&m_aTexCoords[nOut + 3])[1] = reinterpret_cast<float*>(&m_aTexCoords[nV3])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 3])[0] = reinterpret_cast<float*>(&m_aNormals[nV3])[0];
        reinterpret_cast<float*>(&m_aNormals[nOut + 3])[1] = reinterpret_cast<float*>(&m_aNormals[nV3])[1];
        reinterpret_cast<float*>(&m_aNormals[nOut + 3])[2] = reinterpret_cast<float*>(&m_aNormals[nV3])[2];
        reinterpret_cast<float*>(&m_paPositions[nOut + 3])[0] = reinterpret_cast<float*>(&m_paPositions[nV3])[0];
        reinterpret_cast<float*>(&m_paPositions[nOut + 3])[1] = reinterpret_cast<float*>(&m_paPositions[nV3])[1];
        reinterpret_cast<float*>(&m_paPositions[nOut + 3])[2] = reinterpret_cast<float*>(&m_paPositions[nV3])[2];
#if KOTOR1
        reinterpret_cast<Vector3*>(m_paVertices)[nOut + 3] = m_paPositions[nOut + 3];
#else
        __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector3*>(m_paVertices)[nOut + 3]), static_cast<const void*>(&m_paPositions[nOut + 3]), sizeof(Vector3));
#endif

        nOut += 4;
    }

    m_nVertexStride = 0;
}

// Resolves the flare texture names against the texture manager.
void MdlNodeLight::InternalPostProcess()
{
    m_lFlareTextures.SetSize(m_lFlareNames.m_count);
    int i = m_lFlareNames.m_count;
    while (i-- != 0)
        m_lFlareTextures.m_pData[i] = AurTextureGetReference(m_lFlareNames.m_pData[i], 0);
}

// Raises the owning model's flare distance to at least 40.0f.
void MdlNodeEmitter::InternalPostProcess()
{
    Model* pModel = m_pTree->AsModel();
    if (pModel && pModel->m_fRadius < 40.0f)
        pModel->m_fRadius = 40.0f;
}

// Frees this kind's vectors, then the base's temporary arrays.
void MdlNodeAnimMesh::InternalRemoveTemporaryArrays()
{
    for (int64_t i = 0; i < m_pPostProcess->m_vertices.m_count; i++) {
        NodeVertexAnim* pAnim = static_cast<NodeVertexAnim*>(m_pPostProcess->m_vertices.m_pData[i]);
        if (pAnim != 0) {
            pAnim->~NodeVertexAnim();
            operator delete(pAnim);
        }
    }
    m_pPostProcess->m_vertices.SetSize(0);
    m_lAnimVerts.SetSize(0);
    m_lAnimTVerts.SetSize(0);
    m_lAnimNormals.SetSize(0);
    MdlNodeTriMesh::InternalRemoveTemporaryArrays();
}

void MdlNodeSkin::InternalRemoveTemporaryArrays()
{
    MdlNodeTriMesh::InternalRemoveTemporaryArrays();
}

// libc is opaque in this build, so the epsilon test is spelled as a conditional negate.
#define SEAM_ABS(f) ((f) < 0.0f ? -(f) : (f))

// A pooled vertex; the seam pass only ever addresses its normal.
struct RenderVertexN;

static inline unsigned char* LockVertexPool(unsigned int nPool, unsigned int nFlags)
{
    return static_cast<unsigned char*>(GLRender::LockPool(nPool, 0, 0, nFlags));
}

void MdlNode::ProcessSkinSeams()
{
    if (m_pTree->m_cType & 0x80)
        return;

    List<MdlNodeTriMesh*> lstNodes;
    if (CreateSkinNodeList(lstNodes) == 0)
        return;

    unsigned char* pBuffer = 0;
    unsigned int nPool;
    Vector* pPosition;
    RenderVertexN* pNormal;
    List<RenderVertexN*> lstNormals;
    List<Vector> lstPositions;
    List<Quaternion> lstOrientations;
    List<int> lstNormalNodes;
    Vector vPosition;
    Vector vOtherPosition;
    Vector vLocalNormal;
    Vector vNormal;
    Vector vDifference;

    int nNode;
    int nVertex;
    int nOther;
    int nOtherVertex;
    MdlNode* pNode;
    for (nNode = 0; nNode < lstNodes.m_count; nNode++) {
        pNode = lstNodes[nNode];
        Vector vTranslation;
        Quaternion qOrientation;
        while (pNode != 0) {
            vTranslation = RotateVector(vTranslation, pNode->m_qOrientation);
            vTranslation = vTranslation + pNode->m_vPosition;
            qOrientation = pNode->m_qOrientation * qOrientation;
            pNode = pNode->m_pParent;
        }
        lstPositions.Add(vTranslation);
        lstOrientations.Add(qOrientation);
    }

    if (lstNodes.m_count >= 1) {
        nPool = lstNodes[0]->m_pTree->AsModel()->m_nPool;
        pBuffer = LockVertexPool(nPool, 16);
    }

    for (nNode = 0; nNode < lstNodes.m_count - 1; nNode++) {
        for (nVertex = 0; nVertex < static_cast<short>(lstNodes[nNode]->m_nVertexCount); nVertex++) {
            pPosition = reinterpret_cast<Vector*>(pBuffer +
                nVertex * lstNodes[nNode]->m_nVertexStride +
                lstNodes[nNode]->m_nVertexOfs + lstNodes[nNode]->m_nGeomBase);
            vPosition.x = pPosition->x;
            vPosition.y = pPosition->y;
            vPosition.z = pPosition->z;
            vPosition = RotateVector(vPosition, lstOrientations[nNode]) + lstPositions[nNode];
            lstNormals.SetSize(0);
            lstNormalNodes.SetSize(0);
            pNormal = reinterpret_cast<RenderVertexN*>(pBuffer +
                nVertex * lstNodes[nNode]->m_nVertexStride +
                lstNodes[nNode]->m_nNormalOfs + lstNodes[nNode]->m_nGeomBase);
            lstNormals.Add(pNormal);
            lstNormalNodes.Add(nNode);
            vLocalNormal.x = reinterpret_cast<Vector*>(pNormal)->x;
            vLocalNormal.y = reinterpret_cast<Vector*>(pNormal)->y;
            vLocalNormal.z = reinterpret_cast<Vector*>(pNormal)->z;
            vNormal = RotateVector(vLocalNormal, lstOrientations[nNode]);

            for (nOther = 0; nOther < lstNodes.m_count; nOther++) {
                if (nNode != nOther) {
                    for (nOtherVertex = 0;
                         nOtherVertex < static_cast<short>(lstNodes[nOther]->m_nVertexCount) + 1;
                         nOtherVertex++) {
                        Vector* pOtherPosition = reinterpret_cast<Vector*>(pBuffer +
                            nOtherVertex * lstNodes[nOther]->m_nVertexStride +
                            lstNodes[nOther]->m_nVertexOfs +
                            lstNodes[nOther]->m_nGeomBase);
                        vOtherPosition.x = pOtherPosition->x;
                        vOtherPosition.y = pOtherPosition->y;
                        vOtherPosition.z = pOtherPosition->z;
                        vOtherPosition = RotateVector(vOtherPosition, lstOrientations[nOther]) + lstPositions[nOther];
                        vDifference = vOtherPosition - vPosition;
                        if (SEAM_ABS(vDifference.x) < 0.001f &&
                            SEAM_ABS(vDifference.y) < 0.001f &&
                            SEAM_ABS(vDifference.z) < 0.001f) {
                            pNormal = reinterpret_cast<RenderVertexN*>(pBuffer +
                                nOtherVertex * lstNodes[nOther]->m_nVertexStride +
                                lstNodes[nOther]->m_nNormalOfs +
                                lstNodes[nOther]->m_nGeomBase);
                            lstNormals.Add(pNormal);
                            lstNormalNodes.Add(nOther);
                            vLocalNormal.x = reinterpret_cast<Vector*>(pNormal)->x;
                            vLocalNormal.y = reinterpret_cast<Vector*>(pNormal)->y;
                            vLocalNormal.z = reinterpret_cast<Vector*>(pNormal)->z;
                            vNormal += RotateVector(vLocalNormal, lstOrientations[nOther]);
                        }
                    }
                }
            }

            if (lstNormals.m_count != 1) {
                int nNormal;
                vNormal = vNormal / static_cast<float>(lstNormals.m_count);
                vNormal.Normalize();
                for (nNormal = 0; nNormal < lstNormals.m_count; nNormal++) {
                    vLocalNormal = RotateVector(vNormal, -lstOrientations[lstNormalNodes[nNormal]]);
                    Vector* pOut = reinterpret_cast<Vector*>(lstNormals[nNormal]);
                    pOut->x = vLocalNormal.x;
                    pOut->y = vLocalNormal.y;
                    pOut->z = vLocalNormal.z;
                }
            }
        }
    }

    if (lstNodes.m_count >= 1) {
        nPool = lstNodes[0]->m_pTree->AsModel()->m_nPool;
        GLRender::UnlockPool(nPool);
    }
}

// Explicit instantiation used by ProcessSkinSeams.
template void List<Vector>::Add(Vector item);


// Scene.cpp's node lookup, needed to resolve `animroot <name>` against the node hierarchy.
MdlNode* findnode(MdlNode* pNode, char* pszName);

int pruneanimations = 1;

int countanimnodes;
int countprunedanimnodes;

// Walks the whole subtree and, on the way out, deletes every leaf that is neither the animation's own
// root node nor still holding children or controllers. countprunedanimnodes counts the ones actually
// freed.
void Animation::Prune(MdlNode* pNode)
{
    countanimnodes++;

    int64_t i = pNode->m_listChildren.m_count;
    while (i--)
        Prune(pNode->m_listChildren.m_pData[i]);

    if (m_pMdlNode == pNode)
        return;
    if (pNode->m_listChildren.m_count)
        return;
    if (pNode->m_listControllers.m_count)
        return;

    pNode->m_pParent->m_listChildren.Remove(pNode);
    delete pNode;

    countprunedanimnodes++;
}

// Leaves the node hierarchy holding only the chain from the tree's root down to the node the .mdl's
// `animroot` field named: it finds that node by name, then walks up the parent links and, at every
// ancestor, erases and deletes every child except the one it arrived from. Every ancestor's
// controller list is dropped along the way; the animroot node's own is not.
//
// The animroot string's first byte doubles as the `sscanf("%s")` failure flag, and a node tree is
// only pruned for a real name.
void Animation::PostProcess()
{
    char* pszAnimRoot = m_szAnimRoot;
    if (!pszAnimRoot[0])
        return;
    if (_stricmp(pszAnimRoot, NULL_NAME) == 0)
        return;

    MdlNode* pNode = findnode(m_pMdlNode, pszAnimRoot);
    if (!pNode)
        return;

    MdlNode* pChild = pNode;
    MdlNode* pParent = pChild->m_pParent;
    while (pParent) {
        pParent->m_listControllers.SetSize(0);

        int i = pParent->m_listChildren.m_count;
        while (i--) {
            MdlNode* pTemp = pParent->m_listChildren.m_pData[i];
            if (pTemp == pChild)
                continue;
            pParent->m_listChildren.DelIndex(i);
            delete pTemp;
        }

        pChild = pParent;
        pParent = pChild->m_pParent;
    }

    if (pruneanimations)
        Prune(m_pMdlNode);

    if (m_fLength < 0.0f)
        m_fLength = 0.0f;
}

int enabletristrips;
extern int minstripsize;

int countcrappyfaces1;
int countcrappyfaces2;
int countcrappyfaces3;


void AurStripify(List<int>& faceIndices, List<List<int> >& stripList);


// Recomputes each face's normal and plane distance, then records, per corner, the first other
// face sharing that edge. K2 also counts the faces whose three edges are all unshared.
void MdlNodeTriMesh::BuildNeighborLists()
{
    int k;
    for (int i = 0; i < m_faces.m_count; i++) {
        m_faces[i].Normal() = NormalOf(m_pPostProcess->m_verts[m_pPostProcess->m_faces[i].m_paVertIndices[0]],
                                         m_pPostProcess->m_verts[m_pPostProcess->m_faces[i].m_paVertIndices[1]],
                                         m_pPostProcess->m_verts[m_pPostProcess->m_faces[i].m_paVertIndices[2]]);
        m_faces[i].m_fPlaneDist = -dot(m_faces[i].Normal(), m_pPostProcess->m_verts[m_pPostProcess->m_faces[i].m_paVertIndices[0]]);
        for (k = 0; k < 3; k++) {
            int nV0 = m_pPostProcess->m_faces[i].m_paVertIndices[k];
            int nV1 = m_pPostProcess->m_faces[i].m_paVertIndices[(k + 1) % 3];
            m_faces[i].m_anNeighbors[k] = -1;
            for (int j = 0; j < m_faces.m_count; j++) {
                if (i != j) {
                    for (int m = 0; m < 3; m++) {
                        m_faces[i].m_anNeighbors[k] = -1;
                        if (m_pPostProcess->m_faces[j].m_paVertIndices[m] == nV0 &&
                            (m_pPostProcess->m_faces[j].m_paVertIndices[(m + 1) % 3] == nV1 ||
                             m_pPostProcess->m_faces[j].m_paVertIndices[(m + 2) % 3] == nV1)) {
                            m_faces[i].m_anNeighbors[k] = static_cast<short>(j);
                            break;
                        }
                    }
                }
                if (m_faces[i].m_anNeighbors[k] >= 0)
                    break;
            }
        }
#if !KOTOR1  // K1 has no "P_HK47" unshared-edge counters
        if (_stricmp(m_pTree->m_szName, "P_HK47") == 0) {
            int nUnshared = 0;
            for (int k = 0; k < 3; k++) {
                if (m_faces[i].m_anNeighbors[k] == -1)
                    nUnshared++;
            }
            if (nUnshared == 1)
                countcrappyfaces1++;
            else if (nUnshared == 2)
                countcrappyfaces2++;
            else if (nUnshared == 3)
                countcrappyfaces3++;
        }
#endif
    }
}

// Collapses the scratchpad's face corners into a deduplicated vertex array, re-points each
// face's corner indices at it, then drops faces that reference one vertex twice.
void MdlNodeTriMesh::InternalGenVertices()
{
    int j;
    for (int i = 0; i < PostProcess()->m_faces.m_count; i++) {
        for (j = 0; j < 3; j++) {
            int nVert = PostProcess()->m_faces[i].m_paVertIndices[j];
            Vector* pPos = &PostProcess()->m_verts[nVert];
            Vector* pv0 = PostProcess()->m_tverts.m_count ? &PostProcess()->m_tverts[PostProcess()->m_faces[i].m_paTVertIndices[j]] : 0;
            Vector* pv1 = PostProcess()->m_tverts1.m_count ? &PostProcess()->m_tverts1[PostProcess()->m_faces[i].m_paTVertIndices[j + 3]] : 0;
            Vector* pv2 = PostProcess()->m_tverts2.m_count ? &PostProcess()->m_tverts2[PostProcess()->m_faces[i].m_paTVertIndices[j + 6]] : 0;
            Vector* pv3 = PostProcess()->m_tverts3.m_count ? &PostProcess()->m_tverts3[PostProcess()->m_faces[i].m_paTVertIndices[j + 9]] : 0;
            Vector* pNormal = &PostProcess()->m_normals[PostProcess()->m_faces[i].m_paNormalIndices[j]];
            Vector* pColor = PostProcess()->m_colors.m_count >= 1 ? &PostProcess()->m_colors[nVert] : 0;
            NodeVertex* pVertex = new NodeVertex(pPos, pv0, pv1, pv2, pv3, pNormal, pColor);
            bool bFound = false;
            for (int index = 0; index < static_cast<int>(PostProcess()->m_vertices.m_count); index++) {
                if (*PostProcess()->m_vertices[index] == *pVertex) {
                    delete pVertex;
                    m_faces.m_pData[i].m_anVertIndices[j] = static_cast<unsigned short>(index);
                    bFound = true;
                    break;
                }
            }
            if (!bFound) {
                m_faces.m_pData[i].m_anVertIndices[j] = static_cast<unsigned short>(PostProcess()->m_vertices.m_count);
                PostProcess()->m_vertices.Add(pVertex);
            }
        }
    }
    if (AsMdlNodeAABB() != 0)
        return;
    int i;
    for (i = static_cast<int>(m_faces.m_count); i--;) {
        MaxFace& face = m_faces.m_pData[i];
        if (face.m_anVertIndices[0] == face.m_anVertIndices[1] ||
            face.m_anVertIndices[0] == face.m_anVertIndices[2] ||
            face.m_anVertIndices[1] == face.m_anVertIndices[2]) {
            m_faces.DelIndex(static_cast<int>(i));
#ifdef K2_FIX_ENGINE_BUGS
            // The later passes read the scratchpad's faces by the same index.
            PostProcess()->m_faces.DelIndex(static_cast<int>(i));
#endif
        }
    }
}

// Batch vertex transform, and the first step of every derived kind's post-process: fills the
// shared texcoord index caches, averages each corner's smoothing group into the normal
// list, and updates the bounds, centroid and radius.
template <class T> static inline const T& min(const T& a, const T& b) { return b < a ? b : a; }
template <class T> static inline const T& max(const T& a, const T& b) { return a < b ? b : a; }
static inline int FindFaceCorner(MaxFace_PostProcess* pFace, int nPosition)
{
    int nCorner;
    for (nCorner = 3; nCorner--;) {
        if (pFace->m_paVertIndices[nCorner] == nPosition)
            break;
    }
    return nCorner;
}

void MdlNodeTriMesh::ProcessVerts()
{
    if (MaxFace_PostProcess::texindices1.m_count == 0 && m_bHasLightmap) {
        for (int nFace = 0; nFace < m_pPostProcess->m_faces.m_count; nFace++) {
            MaxFace_PostProcess::texindices1.Add(Vector(
                static_cast<float>(m_pPostProcess->m_faces[nFace].m_paTVertIndices[0]),
                static_cast<float>(m_pPostProcess->m_faces[nFace].m_paTVertIndices[1]),
                static_cast<float>(m_pPostProcess->m_faces[nFace].m_paTVertIndices[2])));
        }
    }

    for (int nFace = 0; nFace < m_pPostProcess->m_faces.m_count; nFace++) {
        int nSmoothingGroup = m_pPostProcess->m_faces[nFace].m_nSmoothGroup;
        for (int nCorner = 0; nCorner < 3; nCorner++) {
            if (MaxFace_PostProcess::texindices1.m_count != 0) {
                m_pPostProcess->m_faces[nFace].m_paTVertIndices[3] = static_cast<int>(MaxFace_PostProcess::texindices1[nFace].x);
                m_pPostProcess->m_faces[nFace].m_paTVertIndices[4] = static_cast<int>(MaxFace_PostProcess::texindices1[nFace].y);
                m_pPostProcess->m_faces[nFace].m_paTVertIndices[5] = static_cast<int>(MaxFace_PostProcess::texindices1[nFace].z);
            }
            if (MaxFace_PostProcess::texindices2.m_count != 0) {
                m_pPostProcess->m_faces[nFace].m_paTVertIndices[6] = static_cast<int>(MaxFace_PostProcess::texindices2[nFace].x);
                m_pPostProcess->m_faces[nFace].m_paTVertIndices[7] = static_cast<int>(MaxFace_PostProcess::texindices2[nFace].y);
                m_pPostProcess->m_faces[nFace].m_paTVertIndices[8] = static_cast<int>(MaxFace_PostProcess::texindices2[nFace].z);
            }
            if (MaxFace_PostProcess::texindices3.m_count != 0) {
                m_pPostProcess->m_faces[nFace].m_paTVertIndices[9] = static_cast<int>(MaxFace_PostProcess::texindices3[nFace].x);
                m_pPostProcess->m_faces[nFace].m_paTVertIndices[10] = static_cast<int>(MaxFace_PostProcess::texindices3[nFace].y);
                m_pPostProcess->m_faces[nFace].m_paTVertIndices[11] = static_cast<int>(MaxFace_PostProcess::texindices3[nFace].z);
            }
            m_pPostProcess->m_faces[nFace].m_paNormalIndices[nCorner] = -1;
            int nPosition = m_pPostProcess->m_faces[nFace].m_paVertIndices[nCorner];
            Vector vNormal;
            for (int nOtherFace = 0; nOtherFace < m_pPostProcess->m_faces.m_count; nOtherFace++) {
                int nOtherCorner = FindFaceCorner(&m_pPostProcess->m_faces[nOtherFace], nPosition);
                if (nOtherCorner >= 0 &&
                    (nOtherFace == nFace || (nSmoothingGroup & m_pPostProcess->m_faces[nOtherFace].m_nSmoothGroup) != 0)) {
                    Vector vFirst = m_pPostProcess->m_verts[m_pPostProcess->m_faces[nOtherFace].m_paVertIndices[0]];
                    Vector vSecond = m_pPostProcess->m_verts[m_pPostProcess->m_faces[nOtherFace].m_paVertIndices[1]];
                    Vector vThird = m_pPostProcess->m_verts[m_pPostProcess->m_faces[nOtherFace].m_paVertIndices[2]];
                    vNormal = vNormal + cross(vSecond - vFirst, vThird - vSecond);
                    if (nFace > nOtherFace && m_pPostProcess->m_faces[nOtherFace].m_nSmoothGroup == nSmoothingGroup) {
                        m_pPostProcess->m_faces[nFace].m_paNormalIndices[nCorner] =
                            m_pPostProcess->m_faces[nOtherFace].m_paNormalIndices[nOtherCorner];
                        break;
                    }
                }
            }
            if (magnitude(vNormal) != 0.0f)
                vNormal.Normalize();
            if (m_pPostProcess->m_faces[nFace].m_paNormalIndices[nCorner] == -1) {
                m_pPostProcess->m_faces[nFace].m_paNormalIndices[nCorner] = m_pPostProcess->m_normals.m_count;
                m_pPostProcess->m_normals.Add(vNormal);
            }
        }
    }

    Vector vCenter;
    int nVertex;
    for (nVertex = 0; nVertex < m_pPostProcess->m_verts.m_count; nVertex++) {
        Vector& vPosition = m_pPostProcess->m_verts[nVertex];
        m_vMin.x = min(m_vMin.x, vPosition.x);
        m_vMin.y = min(m_vMin.y, vPosition.y);
        m_vMin.z = min(m_vMin.z, vPosition.z);
        m_vMax.x = max(m_vMax.x, vPosition.x);
        m_vMax.y = max(m_vMax.y, vPosition.y);
        m_vMax.z = max(m_vMax.z, vPosition.z);
        vCenter += vPosition;
    }
    m_vCentroid = vCenter / static_cast<float>(m_pPostProcess->m_verts.m_count);
    for (nVertex = 0; nVertex < m_pPostProcess->m_verts.m_count; nVertex++) {
        Vector& vPosition = m_pPostProcess->m_verts[nVertex];
        float fRadius = magnitude(vPosition - m_vCentroid);
        if (fRadius > m_fRadius)
            m_fRadius = fRadius;
    }
}
// Builds the index buffers. With enabletristrips the faces are stripified and each strip becomes
// its own buffer, while the strips shorter than minstripsize are expanded back into triangles;
// otherwise the faces go into one buffer directly. Each buffer is then locked and uploaded
// as 16-bit indices.
void MdlNodeTriMesh::BuildVertexIndices()
{
    int i;
    if (enabletristrips) {
        List<int> faceIndices;
        List<List<int> > stripList;
        int j;
        for (i = 0; i < m_faces.m_count; i++) {
            for (j = 0; j < 3; j++)
                faceIndices.Add(static_cast<short>(m_faces.m_pData[i].m_anVertIndices[j]));
        }
        AurStripify(faceIndices, stripList);
        for (i = 0; i < stripList.m_count - 1; i++) {
            if (!(stripList.m_pData[i].m_count >= minstripsize)) {
                for (int j = 0; j < 3; j++)
                    m_lLeftOverFaces.Add(stripList.m_pData[i].m_pData[j]);
                for (int j = 3; j < stripList.m_pData[i].m_count; j++) {
                    if (j & 1) {
                        for (int k = j; k >= j - 2; k--)
                            m_lLeftOverFaces.Add(stripList.m_pData[i].m_pData[k]);
                    } else {
                        for (int k = j - 2; k <= j; k++)
                            m_lLeftOverFaces.Add(stripList.m_pData[i].m_pData[k]);
                    }
                }
            } else {
                unsigned int* paStrip;
                m_lVertexIndicesCount.Add(stripList.m_pData[i].m_count);
                paStrip = new unsigned int[stripList.m_pData[i].m_count];
                for (int j = 0; j < stripList.m_pData[i].m_count; j++)
                    paStrip[j] = stripList.m_pData[i].m_pData[j];
                m_lVertexIndices.Add(paStrip);
            }
        }
        for (int j = 0; j < stripList.m_pData[stripList.m_count - 1].m_count; j++)
            m_lLeftOverFaces.Add(stripList.m_pData[stripList.m_count - 1].m_pData[j]);
        m_nPrimitiveType = 4;
    } else {
        int nIndices = m_faces.m_count * 3;
        unsigned int* paStrip = new unsigned int[nIndices];
        for (i = 0; i < m_faces.m_count; i++) {
            for (int j = 0; j < 3; j++)
                paStrip[i * 3 + j] = static_cast<short>(m_faces.m_pData[i].m_anVertIndices[j]);
        }
        m_lVertexIndices.Add(paStrip);
        m_lVertexIndicesCount.Add(nIndices);
        m_nPrimitiveType = 3;
    }
    uint32_l_t nPool;
    if (enabletristrips) {
        for (i = 0; i < m_lVertexIndices.m_count; i++) {
            GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(1),
                                  m_lVertexIndicesCount.m_pData[i] * 2, 2, 0, &nPool);
            m_lIndexPools.Add(nPool);
            unsigned short* pPool = static_cast<unsigned short*>(GLRender::LockPool(nPool, 0, 0, 1));
            for (int j = 0; j < m_lVertexIndicesCount.m_pData[i]; j++)
                pPool[j] = static_cast<unsigned short>(m_lVertexIndices.m_pData[i][j]);
            GLRender::UnlockPool(nPool);
            delete[] m_lVertexIndices.m_pData[i];
        }
        GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(1), m_lLeftOverFaces.m_count * 2, 2, 0,
                              &m_nLeftOverPool);
        unsigned short* pPool = static_cast<unsigned short*>(GLRender::LockPool(m_nLeftOverPool, 0, 0, 1));
        int j;
        for (j = 0; j < m_lLeftOverFaces.m_count; j++)
            pPool[j] = static_cast<unsigned short>(m_lLeftOverFaces.m_pData[j]);
        GLRender::UnlockPool(m_nLeftOverPool);
        m_nLeftOverIndexCount = m_lLeftOverFaces.m_count;
        m_lVertexIndices.SetSize(0);
        m_lLeftOverFaces.SetSize(0);
    } else {
        for (i = 0; i < m_lVertexIndices.m_count; i++) {
            GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(1),
                                  m_lVertexIndicesCount.m_pData[i] * 2, 2, 0, &nPool);
            m_lIndexPools.Add(nPool);
            unsigned short* pPool = static_cast<unsigned short*>(GLRender::LockPool(nPool, 0, 0, 1));
            int j;
            for (j = 0; j < m_lVertexIndicesCount.m_pData[i]; j++)
                pPool[j] = static_cast<unsigned short>(m_lVertexIndices.m_pData[i][j]);
            GLRender::UnlockPool(nPool);
            GLRender::UnlockPool(nPool);
            delete[] m_lVertexIndices.m_pData[i];
        }
        m_lVertexIndices.SetSize(0);
        m_nLeftOverPool = 0xffffffff;
        m_nLeftOverIndexCount = 0;
    }
}

// Builds a tangent frame per face, averages the frames of each corner's smoothing group, and
// writes the three basis vectors into the mesh's vertex buffer.
void MdlNodeTriMesh::CalculateTangentSpaceBasis()
{
    uint32_l_t nPool = m_pTree->AsModel()->m_nPool;
    unsigned char* pPool = static_cast<unsigned char*>(GLRender::LockPool(nPool, 0, 0, 1));
    Vector vS;
    Vector vT;
    Matrix matBasis;
    Vector vTangent;
    Vector vBinormal;
    Matrix* paMatrices = new Matrix[m_faces.m_count];
    List<MaxFace>& lFaces = m_faces;

    int nFace;
    for (nFace = 0; nFace < m_faces.m_count; nFace++) {
        Vector vPosition0 = m_pPostProcess->m_vertices[static_cast<short>(lFaces[nFace].m_anVertIndices[0])]->m_vPos;
        Vector vPosition1 = m_pPostProcess->m_vertices[static_cast<short>(lFaces[nFace].m_anVertIndices[1])]->m_vPos;
        Vector vPosition2 = m_pPostProcess->m_vertices[static_cast<short>(lFaces[nFace].m_anVertIndices[2])]->m_vPos;
        Vector vTexCoord0 = m_pPostProcess->m_vertices[static_cast<short>(lFaces[nFace].m_anVertIndices[0])]->m_vTex0;
        Vector vTexCoord1 = m_pPostProcess->m_vertices[static_cast<short>(lFaces[nFace].m_anVertIndices[1])]->m_vTex0;
        Vector vTexCoord2 = m_pPostProcess->m_vertices[static_cast<short>(lFaces[nFace].m_anVertIndices[2])]->m_vTex0;
        Vector vEdge1 = vPosition1 - vPosition0;
        Vector vEdge2 = vPosition2 - vPosition0;
        float fS1 = vTexCoord1.x - vTexCoord0.x;
        float fS2 = vTexCoord2.x - vTexCoord0.x;
        float fT1 = vTexCoord1.y - vTexCoord0.y;
        float fT2 = vTexCoord2.y - vTexCoord0.y;

        vT = fS1 * vEdge2 - fS2 * vEdge1;
        vS = fT1 * vEdge2 - fT2 * vEdge1;
        vTangent = normalize(vT);
        vBinormal = normalize(vS);
        Vector vNormal;
        vNormal = cross(vTangent, vBinormal);
        Vector vFaceNormal = m_pPostProcess->m_normals[m_pPostProcess->m_faces[nFace].m_paNormalIndices[0]];
        if (dot(vFaceNormal, vNormal) < 0.0f) {
            vBinormal = Vector(-vBinormal.x, -vBinormal.y, -vBinormal.z);
            vNormal = Vector(-vNormal.x, -vNormal.y, -vNormal.z);
        }
        matBasis.Rows()[0] = vTangent;
        matBasis.Rows()[1] = vBinormal;
        matBasis.Rows()[2] = vNormal;
        paMatrices[nFace] = matBasis;
    }

    for (nFace = 0; nFace < m_faces.m_count; nFace++) {
        int nCorner;
        for (nCorner = 0; nCorner < 3; nCorner++) {
            Vector vPosition = m_pPostProcess->m_vertices[
                static_cast<short>(lFaces[nFace].m_anVertIndices[nCorner])]->m_vPos;
            List<int> lstFaces;
            lstFaces.Add(nFace);
            int nSmoothingGroups = m_pPostProcess->m_faces[nFace].m_nSmoothGroup;
            for (int nOtherFace = 0; nOtherFace < m_faces.m_count; nOtherFace++) {
                if (nOtherFace != nFace) {
                    for (int nOtherCorner = 0; nOtherCorner < 3; nOtherCorner++) {
                        Vector vOtherPosition = m_pPostProcess->m_vertices[
                            static_cast<short>(lFaces[nOtherFace].m_anVertIndices[nOtherCorner])]->m_vPos;
                        if (equal(vPosition, vOtherPosition) &&
                            (nSmoothingGroups & m_pPostProcess->m_faces[nOtherFace].m_nSmoothGroup))
                            lstFaces.Add(nOtherFace);
                    }
                }
            }

            Matrix matAverage(Vector(0.0f, 0.0f, 0.0f),
                              Vector(0.0f, 0.0f, 0.0f),
                              Vector(0.0f, 0.0f, 0.0f));
            int nIndex;
            for (nIndex = 0; nIndex < lstFaces.m_count; nIndex++) {
                matAverage.Rows()[0] += paMatrices[lstFaces[nIndex]].Rows()[0];
                matAverage.Rows()[1] += paMatrices[lstFaces[nIndex]].Rows()[1];
                matAverage.Rows()[2] += paMatrices[lstFaces[nIndex]].Rows()[2];
            }
            matAverage.Rows()[0].Normalize();
            matAverage.Rows()[1].Normalize();
            matAverage.Rows()[2].Normalize();
            matAverage = Transpose(matAverage);

            int nVertex = static_cast<short>(m_faces[nFace].m_anVertIndices[nCorner]);
#if KOTOR1
            CAlignedPtr<float>(reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase)).Set(matAverage.m_f[0]);
            CAlignedPtr<float>(reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 4)).Set(matAverage.m_f[3]);
            CAlignedPtr<float>(reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 8)).Set(matAverage.m_f[6]);
            CAlignedPtr<float>(reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 12)).Set(matAverage.m_f[1]);
            CAlignedPtr<float>(reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 16)).Set(matAverage.m_f[4]);
            CAlignedPtr<float>(reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 20)).Set(matAverage.m_f[7]);
            CAlignedPtr<float>(reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 24)).Set(matAverage.m_f[2]);
            CAlignedPtr<float>(reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 28)).Set(matAverage.m_f[5]);
            CAlignedPtr<float>(reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 32)).Set(matAverage.m_f[8]);
#else
            *reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase) = matAverage.m_f[0];
            *reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 4) = matAverage.m_f[3];
            *reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 8) = matAverage.m_f[6];
            *reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 12) = matAverage.m_f[1];
            *reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 16) = matAverage.m_f[4];
            *reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 20) = matAverage.m_f[7];
            *reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 24) = matAverage.m_f[2];
            *reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 28) = matAverage.m_f[5];
            *reinterpret_cast<float*>(pPool + nVertex * m_nVertexStride + m_nTangentOfs + m_nGeomBase + 32) = matAverage.m_f[8];
#endif
        }
    }

    delete[] paMatrices;
    nPool = m_pTree->AsModel()->m_nPool;
    GLRender::UnlockPool(nPool);
}

// Builds the interleaved vertex buffer this kind draws from: sanitises the name buffers, lays out
// the per-vertex element table, then fills the pooled rows and updates the surface area.
void MdlNodeTriMesh::InternalPostProcess()
{
    int64_t i;
    if (static_cast<short>(m_nVertexCount) > 0)
        return;

    if (m_szTexture[0] == 0)
        strcpy(m_szTexture, NULL_NAME);
    if (strlen(m_szLightmap) > 16)
        m_szLightmap[16] = 0;

    ProcessVerts();

    if (m_faces.m_count > 0) {
        (*m_pfnGenVertices)(this);
        m_nVertexCount = static_cast<unsigned short>(PostProcess()->m_vertices.m_count);
        BuildNeighborLists();
        BuildVertexIndices();

        NodeVertex* pFirst = static_cast<short>(m_nVertexCount) >= 1
            ? PostProcess()->m_vertices.m_pData[0] : 0;
#ifdef K2_FIX_ENGINE_BUGS
        if (pFirst == 0)
            return;
#endif

        m_uVertexFlags |= MDX_VERTICES | MDX_VERTEX_NORMALS;
        m_nVertexOfs = 0;
        m_nNormalOfs = 12;
        int nVertexSize = 24;
        int nOfs = m_nNormalOfs + 12;
        if (pFirst->m_nTexCoordFlags & kNodeVertexTex0) {
            m_uVertexFlags |= MDX_TEX0_VERTICES;
            m_nTexCoordSets++;
            nOfs += 8;
            m_nTex0Ofs = nVertexSize;
            nVertexSize += 8;
        }
        if (pFirst->m_nTexCoordFlags & kNodeVertexTex1) {
            m_uVertexFlags |= MDX_TEX1_VERTICES;
            nOfs += 8;
            m_nTexCoordSets++;
            m_nTex1Ofs = nVertexSize;
            nVertexSize += 8;
        }
        if (pFirst->m_nTexCoordFlags & kNodeVertexTex2) {
            m_uVertexFlags |= MDX_TEX2_VERTICES;
            nOfs += 8;
            m_nTexCoordSets++;
            m_nTex2Ofs = nVertexSize;
            nVertexSize += 8;
        }
        if (pFirst->m_nTexCoordFlags & kNodeVertexTex3) {
            m_uVertexFlags |= MDX_TEX3_VERTICES;
            nOfs += 8;
            m_nTexCoordSets++;
            m_nTex3Ofs = nVertexSize;
            nVertexSize += 8;
        }

        Material* pMat = new Material();
        pMat->InitializeTextures(m_szTexture, 0, 0, 0);
        int bTangent = 0;
        if (pMat->HasBumpMap()) {
            if (!pMat->HasNormalMap()) {
                nOfs += 36;
                m_nTangentOfs = nVertexSize;
                m_uVertexFlags |= MDX_TANGENT_SPACE;
                bTangent = 1;
            }
        }
        m_nVertexStride = nOfs;

        unsigned int nLow4 = m_pTree->AsModel()->m_nPoolSize & 0xf;
        GLRender::ResizePool(m_pTree->AsModel()->m_nPool,
                             m_pTree->AsModel()->m_nPoolSize + nOfs * (static_cast<short>(m_nVertexCount) + 1) + nLow4);
        unsigned int nGeomBase = m_pTree->AsModel()->m_nPoolSize + nLow4;
        m_nGeomBase = nGeomBase;
        m_pTree->AsModel()->m_nPoolSize += (static_cast<short>(m_nVertexCount) + 1) * nOfs + nLow4;

        char* pPool = static_cast<char*>(GLRender::LockPool(m_pTree->AsModel()->m_nPool, 0, 0, 1));
        m_paVertices = reinterpret_cast<float*>(new Vector3[static_cast<short>(m_nVertexCount) + 1]);

        for (i = 0; i < static_cast<short>(m_nVertexCount); i++) {
            NodeVertex* pVertex = PostProcess()->m_vertices.m_pData[i];
            if (pFirst->m_nTexCoordFlags & kNodeVertexTex0) {
                *reinterpret_cast<float*>(pPool + i * nOfs + m_nTex0Ofs + nGeomBase) = pVertex->m_vTex0.x;
                *reinterpret_cast<float*>(pPool + i * nOfs + m_nTex0Ofs + nGeomBase + 4) = pVertex->m_vTex0.y;
            }
            if (pFirst->m_nTexCoordFlags & kNodeVertexTex1) {
                *reinterpret_cast<float*>(pPool + i * nOfs + m_nTex1Ofs + nGeomBase) = pVertex->m_vTex1.x;
                *reinterpret_cast<float*>(pPool + i * nOfs + m_nTex1Ofs + nGeomBase + 4) = pVertex->m_vTex1.y;
            }
            if (pFirst->m_nTexCoordFlags & kNodeVertexTex2) {
                *reinterpret_cast<float*>(pPool + i * nOfs + m_nTex2Ofs + nGeomBase) = pVertex->m_vTex2.x;
                *reinterpret_cast<float*>(pPool + i * nOfs + m_nTex2Ofs + nGeomBase + 4) = pVertex->m_vTex2.y;
            }
            if (pFirst->m_nTexCoordFlags & kNodeVertexTex3) {
                *reinterpret_cast<float*>(pPool + i * nOfs + m_nTex3Ofs + nGeomBase) = pVertex->m_vTex3.x;
                *reinterpret_cast<float*>(pPool + i * nOfs + m_nTex3Ofs + nGeomBase + 4) = pVertex->m_vTex3.y;
            }
            *reinterpret_cast<float*>(pPool + i * nOfs + m_nNormalOfs + nGeomBase) = pVertex->m_vNormal.x;
            *reinterpret_cast<float*>(pPool + i * nOfs + m_nNormalOfs + nGeomBase + 4) = pVertex->m_vNormal.y;
            *reinterpret_cast<float*>(pPool + i * nOfs + m_nNormalOfs + nGeomBase + 8) = pVertex->m_vNormal.z;
            *reinterpret_cast<float*>(pPool + i * nOfs + m_nVertexOfs + nGeomBase) = pVertex->m_vPos.x;
            *reinterpret_cast<float*>(pPool + i * nOfs + m_nVertexOfs + nGeomBase + 4) = pVertex->m_vPos.y;
            *reinterpret_cast<float*>(pPool + i * nOfs + m_nVertexOfs + nGeomBase + 8) = pVertex->m_vPos.z;
#if KOTOR1
            reinterpret_cast<Vector*>(m_paVertices)[i] = pVertex->m_vPos;
#else
            __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector*>(m_paVertices)[i]), static_cast<const void*>(&pVertex->m_vPos), sizeof(Vector));
#endif
        }

        memset(pPool + static_cast<short>(m_nVertexCount) * nOfs + m_nVertexOfs + nGeomBase,
               0, nOfs);
        Vector* pCap = reinterpret_cast<Vector*>(pPool + static_cast<short>(m_nVertexCount) * nOfs
                                 + m_nVertexOfs + nGeomBase);
        pCap->x = 1.0e7f;
        pCap->y = 1.0e7f;
        pCap->z = 1.0e7f;

        GLRender::UnlockPool(m_pTree->AsModel()->m_nPool);

        pMat->~Material();
        operator delete(pMat);
        if (bTangent)
            CalculateTangentSpaceBasis();
    }

    ComputeLocalSurfaceArea(m_faces, m_fSurfaceArea);
    (*m_pfnRemoveTemporaryArrays)(this);
}

// Accumulates the local surface area of the given face list.
void MdlNodeTriMesh::ComputeLocalSurfaceArea(List<MaxFace>& faces, float& fArea)
{
    int64_t i;
    fArea = 0.0f;
    unsigned char* pLock = static_cast<unsigned char*>(GLRender::LockPool(m_pTree->AsModel()->m_nPool, 0, 0, 8));
    unsigned int nGeom = m_nGeomBase;
    for (i = 0; i < faces.m_count; i++) {
        MaxFace& face = faces.m_pData[i];
        Vector vA = *reinterpret_cast<Vector*>(pLock + nGeom + static_cast<short>(face.m_anVertIndices[0]) * m_nVertexStride);
        Vector vB = *reinterpret_cast<Vector*>(pLock + nGeom + static_cast<short>(face.m_anVertIndices[1]) * m_nVertexStride);
        Vector vC = *reinterpret_cast<Vector*>(pLock + nGeom + static_cast<short>(face.m_anVertIndices[2]) * m_nVertexStride);
        Vector dV2 = vB - vA;   // edge P0 -> P1
        Vector dV1 = vC - vA;   // edge P0 -> P2
        Vector v = cross(dV1, dV2);
        fArea += magnitude(v) * 0.5f;
    }
    GLRender::UnlockPool(m_pTree->AsModel()->m_nPool);
}

// Frees the scratchpad's vertex array and the shared texcoord index lists, then the scratchpad
// itself.
void MdlNodeTriMesh::InternalRemoveTemporaryArrays()
{
    int64_t i;
    if (m_pPostProcess != 0) {
        for (i = 0; i < m_pPostProcess->m_vertices.m_count; i++) {
            if (m_pPostProcess->m_vertices.m_pData[i] != 0)
                delete m_pPostProcess->m_vertices.m_pData[i];
        }
        m_pPostProcess->m_vertices.SetSize(0);
    }
    MaxFace_PostProcess::texindices1.m_count = 0;
    MaxFace_PostProcess::texindices2.m_count = 0;
    MaxFace_PostProcess::texindices3.m_count = 0;
    if (m_pPostProcess != 0) {
        MdlNodeTriMesh_PostProcess* p = m_pPostProcess;
        p->~MdlNodeTriMesh_PostProcess();
        operator delete(p);
    }
    m_pPostProcess = 0;
}


// Builds the pendant mesh's vertex buffer, keeping a pre-animation copy of the positions.
void MdlNodeDanglyMesh::InternalPostProcess()
{
    int i;
    if (static_cast<short>(m_nVertexCount) > 0)
        return;

    ProcessVerts();

    if (m_faces.m_count > 0) {
        (*m_pfnGenVertices)(this);
        m_nVertexCount = static_cast<unsigned short>(PostProcess()->m_vertices.m_count);
        BuildNeighborLists();
        BuildVertexIndices();

        NodeVertex* pFirst = static_cast<short>(m_nVertexCount) >= 1
            ? PostProcess()->m_vertices.m_pData[0] : 0;
#ifdef K2_FIX_ENGINE_BUGS
        if (pFirst == 0)
            return;
#endif

        m_nVertexStride = 0;
        m_nVertexOfs = 0;
        m_pVertexSource = new Vector3[static_cast<short>(m_nVertexCount)];
        m_nNormalOfs = 12;
        int nOfs = 24;
        m_nVertexStride = nOfs;
        m_uVertexFlags |= MDX_VERTICES | MDX_VERTEX_NORMALS;

        if (pFirst->m_nTexCoordFlags & kNodeVertexTex0) {
            m_nTexCoordSets++;
            m_nTex0Ofs = nOfs;
            m_nVertexStride = nOfs += 8;
            m_uVertexFlags |= MDX_TEX0_VERTICES;
        }
        if (pFirst->m_nTexCoordFlags & kNodeVertexTex1) {
            m_nTexCoordSets++;
            m_nTex1Ofs = nOfs;
            m_nVertexStride = nOfs += 8;
            m_uVertexFlags |= MDX_TEX1_VERTICES;
        }
        if (pFirst->m_nTexCoordFlags & kNodeVertexTex2) {
            m_nTexCoordSets++;
            m_nTex2Ofs = nOfs;
            m_nVertexStride = nOfs += 8;
            m_uVertexFlags |= MDX_TEX2_VERTICES;
        }
        if (pFirst->m_nTexCoordFlags & kNodeVertexTex3) {
            m_nTexCoordSets++;
            m_nTex3Ofs = nOfs;
            m_nVertexStride = nOfs += 8;
            m_uVertexFlags |= MDX_TEX3_VERTICES;
        }

        int nLow4 = m_pTree->AsModel()->m_nPoolSize & 0xf;
        int nStride = m_nVertexStride;
        GLRender::ResizePool(m_pTree->AsModel()->m_nPool,
                             m_pTree->AsModel()->m_nPoolSize
                                 + nStride * (static_cast<short>(m_nVertexCount) + 1) + nLow4);
        unsigned int nGeom = static_cast<unsigned int>(m_pTree->AsModel()->m_nPoolSize + nLow4);
        m_nGeomBase = static_cast<int>(nGeom);
        m_pTree->AsModel()->m_nPoolSize += (static_cast<short>(m_nVertexCount) + 1) * nStride + nLow4;

        char* pPool = static_cast<char*>(GLRender::LockPool(m_pTree->AsModel()->m_nPool, 0, 0, 1));
        m_paVertices = reinterpret_cast<float*>(new Vector3[static_cast<short>(m_nVertexCount) + 1]);

        for (i = 0; i < static_cast<short>(m_nVertexCount); i++) {
            NodeVertex* pVertex = PostProcess()->m_vertices.m_pData[i];
            if (pFirst->m_nTexCoordFlags & kNodeVertexTex0) {
                *reinterpret_cast<float*>(pPool + i * nStride + m_nTex0Ofs + nGeom) = pVertex->m_vTex0.x;
                *reinterpret_cast<float*>(pPool + i * nStride + m_nTex0Ofs + nGeom + 4) = pVertex->m_vTex0.y;
            }
            if (pFirst->m_nTexCoordFlags & kNodeVertexTex1) {
                *reinterpret_cast<float*>(pPool + i * nStride + m_nTex1Ofs + nGeom) = pVertex->m_vTex1.x;
                *reinterpret_cast<float*>(pPool + i * nStride + m_nTex1Ofs + nGeom + 4) = pVertex->m_vTex1.y;
            }
            if (pFirst->m_nTexCoordFlags & kNodeVertexTex2) {
                *reinterpret_cast<float*>(pPool + i * nStride + m_nTex2Ofs + nGeom) = pVertex->m_vTex2.x;
                *reinterpret_cast<float*>(pPool + i * nStride + m_nTex2Ofs + nGeom + 4) = pVertex->m_vTex2.y;
            }
            if (pFirst->m_nTexCoordFlags & kNodeVertexTex3) {
                *reinterpret_cast<float*>(pPool + i * nStride + m_nTex3Ofs + nGeom) = pVertex->m_vTex3.x;
                *reinterpret_cast<float*>(pPool + i * nStride + m_nTex3Ofs + nGeom + 4) = pVertex->m_vTex3.y;
            }
            *reinterpret_cast<float*>(pPool + i * nStride + nGeom + m_nNormalOfs) = pVertex->m_vNormal.x;
            *reinterpret_cast<float*>(pPool + i * nStride + nGeom + m_nNormalOfs + 4) = pVertex->m_vNormal.y;
            *reinterpret_cast<float*>(pPool + i * nStride + nGeom + m_nNormalOfs + 8) = pVertex->m_vNormal.z;
            *reinterpret_cast<float*>(pPool + i * nStride + m_nVertexOfs + nGeom) = pVertex->m_vPos.x;
            *reinterpret_cast<float*>(pPool + i * nStride + m_nVertexOfs + nGeom + 4) = pVertex->m_vPos.y;
            *reinterpret_cast<float*>(pPool + i * nStride + m_nVertexOfs + nGeom + 8) = pVertex->m_vPos.z;
#if KOTOR1
            reinterpret_cast<Vector*>(m_paVertices)[i] = pVertex->m_vPos;
#else
            __builtin_memcpy(static_cast<void*>(&reinterpret_cast<Vector*>(m_paVertices)[i]), static_cast<const void*>(&pVertex->m_vPos), sizeof(Vector));
#endif
            reinterpret_cast<float*>(m_pVertexSource)[i * 3] = pVertex->m_vPos.x;
            reinterpret_cast<float*>(m_pVertexSource)[i * 3 + 1] = pVertex->m_vPos.y;
            reinterpret_cast<float*>(m_pVertexSource)[i * 3 + 2] = pVertex->m_vPos.z;
        }

        memset(pPool + static_cast<short>(m_nVertexCount) * nStride + m_nVertexOfs + nGeom, 0, nStride);
        Vector* pCap = reinterpret_cast<Vector*>(pPool + static_cast<short>(m_nVertexCount) * nStride
                                 + m_nVertexOfs + nGeom);
        pCap->x = 1.0e7f;
        pCap->y = 1.0e7f;
        pCap->z = 1.0e7f;

        GLRender::UnlockPool(m_pTree->AsModel()->m_nPool);
    }
    (*m_pfnRemoveTemporaryArrays)(this);
}

// Builds one dangly vertex per face corner, dedups it against the scratchpad's vertex array, and
// rebuilds the per-vertex constraint list in the same vertex order.
void MdlNodeDanglyMesh::InternalGenVertices()
{
    NodeVertex* pOld;
    int64_t j;
    int64_t i;
    List<float> lConstraints;

    for (i = 0; i < static_cast<int64_t>(m_faces.m_count); i++) {
        for (j = 0; j < 3; j++) {
            int nIdx0 = PostProcess()->m_faces.m_pData[i].m_paVertIndices[j];
            Vector* pPos = &PostProcess()->m_verts.m_pData[nIdx0];
            Vector* pTex0 = PostProcess()->m_tverts.m_count
                            ? &PostProcess()->m_tverts.m_pData[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j]] : 0;
            Vector* pTex1 = PostProcess()->m_tverts1.m_count
                            ? &PostProcess()->m_tverts1.m_pData[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j + 3]] : 0;
            Vector* pTex2 = PostProcess()->m_tverts2.m_count
                            ? &PostProcess()->m_tverts2.m_pData[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j + 6]] : 0;
            Vector* pTex3 = PostProcess()->m_tverts3.m_count
                            ? &PostProcess()->m_tverts3.m_pData[PostProcess()->m_faces.m_pData[i].m_paTVertIndices[j + 9]] : 0;
            Vector* pNormal = &PostProcess()->m_normals[PostProcess()->m_faces.m_pData[i].m_paNormalIndices[j]];

            int64_t index;
            NodeVertexDangly* pVertex = new NodeVertexDangly(
                pPos,
                pTex0, pTex1, pTex2, pTex3, pNormal,
                0,
                m_lConstraints.m_pData[nIdx0]);

            for (index = 0; index < static_cast<int64_t>(PostProcess()->m_vertices.m_count); index++) {
                pOld = PostProcess()->m_vertices.m_pData[index];
                if (*pOld->AsNodeVertexDangly() == *pVertex) {
                    delete pVertex;
                    pVertex = 0;
                    m_faces.m_pData[i].m_anVertIndices[j] = static_cast<unsigned short>(index);
                    break;
                }
            }
            if (pVertex != 0) {
                m_faces.m_pData[i].m_anVertIndices[j] = static_cast<unsigned short>(PostProcess()->m_vertices.m_count);
                PostProcess()->m_vertices.Add(pVertex);
                lConstraints.Add(m_lConstraints.m_pData[nIdx0]);
            }
        }
    }

    m_lConstraints.SetSize(0);
    m_lConstraints = lConstraints;
}

// Frees the scratchpad's vertex array, then the base's temporary arrays.
void MdlNodeDanglyMesh::InternalRemoveTemporaryArrays()
{
    for (int64_t i = 0; i < m_pPostProcess->m_vertices.m_count; i++) {
        NodeVertex* pEntry = m_pPostProcess->m_vertices.m_pData[i];
        if (pEntry != 0)
            delete pEntry;
    }
    m_pPostProcess->m_vertices.SetSize(0);
    MdlNodeTriMesh::InternalRemoveTemporaryArrays();
}
