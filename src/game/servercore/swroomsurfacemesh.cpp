#include "k2stdint.h"
#include "swroomsurfacemesh.h"
#include "CExoArrayListImpl.h"
#include "restype.h"

// The ray walk's step limit through the triangle adjacency.
enum {
    RAY_WALK_STEP_LIMIT = 512,
};

// A vertex read from an ASCII walkmesh snaps to a whole unit when it lies within the 1/512 grid of
// one: the fraction bits below the shift are all zero.
enum {
    VERTEX_SNAP_SHIFT = 9,
    VERTEX_SNAP_MASK  = (1 << VERTEX_SNAP_SHIFT) - 1,
};

float checkaabbtime;
int g_bRenderClipWalkable;

#include "port/libcbase.h"
#include "port/libcstring.h"
#include "port/crtapi.h"
#ifndef SEEK_SET
#define SEEK_SET 0
#endif
#ifndef SEEK_END
#define SEEK_END 2
#endif

// Parses the per-room header of a binary walkmesh: the edge-adjacency, box-tree and border-end
// arrays are views into the resource's data blob, each loaded at most once.
int CSWRoomSurfaceMesh::LoadMeshBinary(CResBWM* pRes)
{
    if (!CSWCollisionMesh::LoadMeshBinary(pRes))
        return 0;

    CResBWMRoomHeader* pHeader = reinterpret_cast<CResBWMRoomHeader*>(pRes->m_pParsed);
    int rootAABBIndex;
    CSWRoomSurfaceExternalEdge* pEdgeAdjacency;
    int edgeCount;
    if (pHeader == 0) {
        rootAABBIndex = 0;
        pEdgeAdjacency = 0;
        edgeCount = 0;
#if KOTOR1  // K1: the pointer is stored without updating the aligned flag
        m_paTriAdjacency.m_p = 0;
#else
        m_paTriAdjacency = 0;
#endif
    } else {
        char* pData = static_cast<char*>(pRes->m_pBWMData);
#if KOTOR1
        m_paTriAdjacency.m_p = reinterpret_cast<int*>(pData + pHeader->offTriAdjacency);
#else
        m_paTriAdjacency = reinterpret_cast<int*>(pData + pHeader->offTriAdjacency);
#endif
        edgeCount = pHeader->nEdgeCount;
        rootAABBIndex = pHeader->nRootAABBIndex;
        pEdgeAdjacency = reinterpret_cast<CSWRoomSurfaceExternalEdge*>(pData + pHeader->offEdgeAdjacency);
    }
    m_rootAABBIndex = rootAABBIndex;

    if (m_aEdgeAdjacency.m_count == 0) {
        m_aEdgeAdjacency.m_count = edgeCount;
        m_aEdgeAdjacency.m_capacity = edgeCount;
        m_aEdgeAdjacency.m_pArray = pEdgeAdjacency;
        m_aEdgeAdjacency.m_bStatic = 1;
    }

    CSWRoomSurfaceMeshAABBNode* pAABBNodes;
    int aabbCount;
    int existingAABBCount;
    if (pHeader == 0) {
        aabbCount = 0;
        pAABBNodes = 0;
        existingAABBCount = m_aAABBNodes.m_count;
    } else {
        aabbCount = pHeader->nAABBNodeCount;
        pAABBNodes = reinterpret_cast<CSWRoomSurfaceMeshAABBNode*>(static_cast<char*>(pRes->m_pBWMData) + pHeader->offAABBNodes);
        existingAABBCount = m_aAABBNodes.m_count;
    }
    if (existingAABBCount == 0) {
        m_aAABBNodes.m_pArray = pAABBNodes;
        m_aAABBNodes.m_count = aabbCount;
        m_aAABBNodes.m_capacity = aabbCount;
        m_aAABBNodes.m_bStatic = 1;
    }

    void* pBorderEnds;
    int nBorderEndCount;
    if (pHeader == 0) {
        pBorderEnds = 0;
        nBorderEndCount = 0;
    } else {
        nBorderEndCount = pHeader->nBorderEndCount;
        pBorderEnds = static_cast<char*>(pRes->m_pBWMData) + pHeader->offBorderEnds;
    }
    if (m_aBorderEnds.m_count == 0) {
        m_aBorderEnds.m_pArray = static_cast<int*>(pBorderEnds);
        m_aBorderEnds.m_count = nBorderEndCount;
        m_aBorderEnds.m_capacity = nBorderEndCount;
        m_aBorderEnds.m_bStatic = 1;
    }
    return 1;
}

// Appends this room's arrays to the BWM file the base SaveBinaryMesh wrote, backpatching the
// header's count and offset fields.
int CSWRoomSurfaceMesh::SaveBinaryMesh(const CExoString& fileName)
{
    int result = CSWCollisionMesh::SaveBinaryMesh(fileName);
    if (result == 1) {
#if KOTOR1  // K1: the open goes through the port's tracing _fopen
        FILE* pFile = _fopen("E:/Work/aspyr/KOTOR_Android/GooglePlay/app/src/main/cpp/src/game/servercore/swroomsurfacemesh.cpp",
                             "SaveBinaryMesh", 251, fileName.CStr(), "rb+");
#else
        FILE* pFile = fopen(fileName.CStr(), "rb+");
#endif
        CResBWMRoomHeader header;
        memset(header.transformBlock, 0, sizeof(header.transformBlock));
        fread(&header, sizeof(header), 1, pFile);
        fseek(pFile, 0, SEEK_END);
        unsigned int aabbCount = m_aAABBNodes.m_count;
        header.nAABBNodeCount = aabbCount;
        header.offAABBNodes = static_cast<unsigned int>(ftell(pFile));
        header.nRootAABBIndex = m_rootAABBIndex;
        fwrite(m_aAABBNodes.m_pArray, sizeof(CSWRoomSurfaceMeshAABBNode), aabbCount, pFile);
        header.offTriAdjacency = static_cast<unsigned int>(ftell(pFile));
        fwrite(m_paTriAdjacency, sizeof(int), header.nTriAdjacencyCount * 3, pFile);
        unsigned int edgeCount = m_aEdgeAdjacency.m_count;
        header.nEdgeCount = edgeCount;
        header.offEdgeAdjacency = static_cast<unsigned int>(ftell(pFile));
        fwrite(m_aEdgeAdjacency.m_pArray, sizeof(CSWRoomSurfaceExternalEdge), edgeCount, pFile);
        unsigned int nBorderEndCount = m_aBorderEnds.m_count;
        header.nBorderEndCount = nBorderEndCount;
        header.offBorderEnds = static_cast<unsigned int>(ftell(pFile));
        fwrite(m_aBorderEnds.m_pArray, sizeof(int), nBorderEndCount, pFile);
        fseek(pFile, 0, SEEK_SET);
        fwrite(&header, sizeof(header), 1, pFile);
        fclose(pFile);
    }
    return result;
}

// Builds the material masks by scanning the surface-material 2DA's line-of-sight, walk and
// walk-check columns.
CSWRoomSurfaceMesh::CSWRoomSurfaceMesh()
    : CSWCollisionMesh(RESTYPE_MDL, RESTYPE_WOK), m_aEdgeAdjacency(0), m_aBorderEnds(0), m_aAABBNodes(0)
{
    m_paTriAdjacency = 0;
    m_aAABBNodes = CExoStaticArrayList<CSWRoomSurfaceMeshAABBNode>(0);
    m_walkCheckMaterialMask = 0;
    m_allMaterialsMask = 0;
    m_losMaterialMask = 0;
    m_walkableMaterialMask = 0;

    int value;
    for (int row = 0; row != 32; row++) {
        CExoString label;

        C2DA* pTable = g_pRules->m_p2DArrays->m_pSurfaceMaterial;
        {
            CExoString colLabel("Label");
            pTable->GetCExoStringEntry(row, colLabel, &label);
        }

        pTable = g_pRules->m_p2DArrays->m_pSurfaceMaterial;
        {
            CExoString colLOS("LineOfSight");
            pTable->GetINTEntry(row, colLOS, &value);
        }
        if (value == 1)
            m_losMaterialMask += 1 << row;

        pTable = g_pRules->m_p2DArrays->m_pSurfaceMaterial;
        {
            CExoString colWalk("Walk");
            pTable->GetINTEntry(row, colWalk, &value);
        }
        if (value == 1)
            m_walkableMaterialMask += 1 << row;

        pTable = g_pRules->m_p2DArrays->m_pSurfaceMaterial;
        {
            CExoString colWalkCheck("WalkCheck");
            pTable->GetINTEntry(row, colWalkCheck, &value);
        }
        if (value == 1)
            m_walkCheckMaterialMask += 1 << row;

        m_allMaterialsMask += 1 << row;
    }
}

unsigned int CSWRoomSurfaceMesh::GetWalkCheckMaterialMask()
{
    return m_walkCheckMaterialMask;
}

unsigned int CSWRoomSurfaceMesh::GetLOSMaterialMask()
{
    return m_losMaterialMask;
}

unsigned int CSWRoomSurfaceMesh::GetWalkableMaterialMask()
{
    return m_walkableMaterialMask;
}

unsigned int CSWRoomSurfaceMesh::GetAllMaterialsMask()
{
    return m_allMaterialsMask;
}

int CSWRoomSurfaceMesh::GetAdjacentRoom(int edgeIdx)
{
    return m_aEdgeAdjacency[edgeIdx].room;
}

int CSWRoomSurfaceMesh::GetAdjacentEdge(int edgeIdx)
{
    return m_aEdgeAdjacency[edgeIdx].edge;
}

void CSWRoomSurfaceMesh::GetTriangleVertices(int unused, int triangle, int* a, int* b, int* c)
{
    K2_UNUSED(unused);
    if (triangle < m_nTriangleCount) {
#if KOTOR1  // K1: each element indexed on its own 32-bit index
        unsigned int base = triangle * 3;
        *a = m_paTriVertIndices[static_cast<int>(base)];
        *b = m_paTriVertIndices[static_cast<int>(base + 1)];
        *c = m_paTriVertIndices[static_cast<int>(base + 2)];
#else
        int n = triangle * 3;
        *a = m_paTriVertIndices[n];
        *b = m_paTriVertIndices[n + 1];
        *c = m_paTriVertIndices[n + 2];
#endif
    }
}

int CSWRoomSurfaceMesh::GetEdgeVertex(int edgeIdx, Vector& out)
{
    if (edgeIdx < m_aEdgeAdjacency.m_count) {
#if KOTOR1  // K1: the index and the vertex are read through the aligned-array accessors
        int vertIdx = m_paTriVertIndices.Get(m_aEdgeAdjacency[edgeIdx].edge);
        out = m_paVertices.Get(vertIdx);
#else
        int vertIdx = m_paTriVertIndices[m_aEdgeAdjacency[edgeIdx].edge];
        out = m_paVertices[vertIdx];
#endif
        return 1;
    }
    out.x = 0.0f;
    out.y = 0.0f;
    out.z = 0.0f;
    return 0;
}

int CSWRoomSurfaceMesh::SetEdgeVertex(int edgeIdx, Vector& v)
{
    if (edgeIdx < m_aEdgeAdjacency.m_count) {
#if KOTOR1
        int vertIdx = m_paTriVertIndices.Get(m_aEdgeAdjacency[edgeIdx].edge);
#else
        int vertIdx = m_paTriVertIndices[m_aEdgeAdjacency[edgeIdx].edge];
#endif
#if KOTOR1  // K1: written through the aligned-array accessor
        m_paVertices.SetAtPlain(vertIdx, v);
#else
        m_paVertices[vertIdx] = v;
#endif
        return 1;
    }
    return 0;
}

// Answers the edge's two endpoints, this edge's own vertex and the next edge's vertex, which wraps
// to 0 past the last edge.
int CSWRoomSurfaceMesh::GetEdgeVertices(int edgeIdx, Vector& out0, Vector& out1)
{
    int nCount = m_aEdgeAdjacency.m_count;
    if (edgeIdx < nCount) {
#if KOTOR1
        out0 = m_paVertices.Get(m_paTriVertIndices.Get(m_aEdgeAdjacency[edgeIdx].edge));
        out1 = m_paVertices.Get(m_paTriVertIndices.Get(m_aEdgeAdjacency[edgeIdx + 1 == nCount ? 0 : edgeIdx + 1].edge));
#else
        out0 = m_paVertices[m_paTriVertIndices[m_aEdgeAdjacency[edgeIdx].edge]];
        out1 = m_paVertices[m_paTriVertIndices[m_aEdgeAdjacency[edgeIdx + 1 == nCount ? 0 : edgeIdx + 1].edge]];
#endif
        return 1;
    }
    out0 = Vector(0.0f, 0.0f, 0.0f);
    out1 = Vector(0.0f, 0.0f, 0.0f);
    return 0;
}

// Converts each of the triangle's three directed-edge ids (or -1) into an adjacent triangle
// index.
void CSWRoomSurfaceMesh::GetTriangleAdjacency(int unused, int triangle, int* a, int* b, int* c)
{
    K2_UNUSED(unused);
#if KOTOR1  // K1: the bound is m_nTriangleCount, and an out-of-range triangle writes nothing
#ifdef K2_FIX_ENGINE_BUGS
    // Only the walkable triangles, which come first, have adjacency rows.
    if (triangle >= m_nWalkableTriangleCount) {
        *c = -1;
        *b = -1;
        *a = -1;
        return;
    }
#endif
    if (triangle < m_nTriangleCount && m_paTriAdjacency != 0) {
        unsigned int base = triangle * 3;
        int e0 = m_paTriAdjacency[static_cast<int>(base)];
        *a = (e0 == -1) ? -1 : e0 / 3;
        int e1 = m_paTriAdjacency[static_cast<int>(base + 1)];
        *b = (e1 == -1) ? -1 : e1 / 3;
        int e2 = m_paTriAdjacency[static_cast<int>(base + 2)];
        *c = (e2 == -1) ? -1 : e2 / 3;
    }
#else
    if (triangle >= m_nWalkableTriangleCount) {
        *c = -1;
        *b = -1;
        *a = -1;
        return;
    }
    if (m_paTriAdjacency == 0)
        return;
    int n = triangle * 3;
    int e0 = m_paTriAdjacency[n];
    *a = (e0 == -1) ? -1 : e0 / 3;
    int e1 = m_paTriAdjacency[n + 1];
    *b = (e1 == -1) ? -1 : e1 / 3;
    int e2 = m_paTriAdjacency[n + 2];
    *c = (e2 == -1) ? -1 : e2 / 3;
#endif
}

// Walks the box tree recursively, baking the world offset into both box corners of every node.
void CSWRoomSurfaceMesh::TransformAABBToWorld(int nodeIndex, const Vector& offset)
{
    while (nodeIndex != -1) {
        m_aAABBNodes[nodeIndex].corner1 = m_aAABBNodes[nodeIndex].corner1 + m_localOrigin + offset;
        m_aAABBNodes[nodeIndex].corner0 = m_aAABBNodes[nodeIndex].corner0 + m_localOrigin + offset;
        TransformAABBToWorld(m_aAABBNodes[nodeIndex].child1, offset);
        nodeIndex = m_aAABBNodes[nodeIndex].child2;
    }
}

void CSWRoomSurfaceMesh::TransformToWorld(const Vector& offset)
{
    if (m_bBinaryBacked == 0) {
        CSWCollisionMesh::TransformToWorld(offset);
        if (m_aAABBNodes.m_count != 0) {
            TransformAABBToWorld(m_rootAABBIndex, offset);
        }
    }
}

// The height of the given triangle's plane over the point's x and y.
float CSWRoomSurfaceMesh::ComputeHeight(int triangle, Vector point)
{
#if KOTOR1  // K1: the normal and plane D are read through the aligned-array accessors
    return PlaneHeightAtPoint(m_paTriNormals.Get(triangle), m_paTriPlaneD.Get(triangle),
                              Vector(point.x, point.y, -9.0f));
#else
    return PlaneHeightAtPoint(m_paTriNormals[triangle], m_paTriPlaneD[triangle], Vector(point.x, point.y, -9.0f));
#endif
}

float CSWRoomSurfaceMesh::ComputeHeight(Vector point, int flags)
{
    Vector dir = {1.0f, 1.0f, 0.0f};
    int triangle = FindTriangle(point, flags, dir);
    if (triangle == -1)
        return -9.0f;
#if KOTOR1
    return PlaneHeightAtPoint(m_paTriNormals.Get(triangle), m_paTriPlaneD.Get(triangle),
                              Vector(point.x, point.y, -9.0f));
#else
    return PlaneHeightAtPoint(m_paTriNormals[triangle], m_paTriPlaneD[triangle], Vector(point.x, point.y, -9.0f));
#endif
}

// Box-tree walk, pruned against each node's box. A leaf tests its triangle's material bit
// against the hit info's mask and, on a hit, records the triangle index and material bit.
int CSWRoomSurfaceMesh::CheckAABBNode(int nodeIndex, const Vector& boxMin, Vector& boxMax, CSWRoomSurfaceMeshHitInfo& hitInfo)
{
    if (!BoxIntersect(boxMin, boxMax, m_aAABBNodes[nodeIndex].corner0, m_aAABBNodes[nodeIndex].corner1))
        return 0;

    int leafTriangleIndex = m_aAABBNodes[nodeIndex].leafTriangleIndex;
    if (leafTriangleIndex != -1) {
        unsigned int materialBit = 1 << m_paTriMaterials[leafTriangleIndex];
        unsigned int materialMask = hitInfo.m_materialMask;
        if ((materialMask & materialBit) == 0)
            return 0;

        Vector triVerts[3] = {};
        Vector outNormal = {0.0f, 0.0f, 0.0f};
#if KOTOR1  // K1: 32-bit index; the vertices are read through the aligned-array accessor
        int* pIndices = &m_paTriVertIndices[leafTriangleIndex * 3];
        triVerts[0] = m_paVertices.Get(pIndices[0]);
        triVerts[1] = m_paVertices.Get(pIndices[1]);
        triVerts[2] = m_paVertices.Get(pIndices[2]);
#else
        for (int i = 0; i < 3; i++)
            triVerts[i] = m_paVertices[m_paTriVertIndices[leafTriangleIndex * 3 + i]];
#endif
        if (!polyhit(triVerts, 3, boxMin, boxMax, &boxMax, &outNormal))
            return 0;

        hitInfo.m_triangleIndex = leafTriangleIndex;
        hitInfo.m_materialBit = materialBit;
        return 1;
    }

    int total;
    if ((hitInfo.m_sideSelectMask & m_aAABBNodes[nodeIndex].sideMask) == 0) {
        total = CheckAABBNode(m_aAABBNodes[nodeIndex].child2, boxMin, boxMax, hitInfo);
        total += CheckAABBNode(m_aAABBNodes[nodeIndex].child1, boxMin, boxMax, hitInfo);
    } else {
        total = CheckAABBNode(m_aAABBNodes[nodeIndex].child1, boxMin, boxMax, hitInfo);
        total += CheckAABBNode(m_aAABBNodes[nodeIndex].child2, boxMin, boxMax, hitInfo);
    }
    return total;
}

#if !KOTOR1  // K1: CheckAABBAll is not timed
#include "port/win32api.h"

// Engine microsecond clock; the counter frequency is read once into a function-local static.
static long long QueryFrequency()
{
    long long freq;
    QueryPerformanceFrequency(&freq);
    return freq;
}

static long long GetElapsedMicroseconds()
{
    static long long s_nFrequency = QueryFrequency();
    long long count;
    QueryPerformanceCounter(&count);
    return count * 1000000 / s_nFrequency;
}
#endif

// Traces the query box against the tree using every material. A miss re-searches with the box nudged
// along the normalized {1,1,0}; the elapsed time goes to the checkaabbtime profiling global.
int CSWRoomSurfaceMesh::CheckAABBAll(Vector boxMin, Vector boxMax, CSWRoomSurfaceMeshHitInfo& hitInfo)
{
    if (m_aAABBNodes.m_count == 0)
        return 0;

#if !KOTOR1
    long long startTime = GetElapsedMicroseconds();
#endif
    hitInfo.m_materialMask = m_allMaterialsMask;
    int count = CheckAABBNode(m_rootAABBIndex, boxMin, boxMax, hitInfo);
    if (hitInfo.m_triangleIndex == -1) {
        Vector normDir = normalize(Vector(1.0f, 1.0f, 0.0f));
        normDir *= 0.001f;
        boxMin += normDir;
        boxMax += normDir;
        count = CheckAABBNode(m_rootAABBIndex, boxMin, boxMax, hitInfo);
    }
    if (count > 0) {
        hitInfo.m_bHit = 1;
        hitInfo.m_point = boxMax;
    }
#if !KOTOR1
    checkaabbtime = static_cast<float>(GetElapsedMicroseconds() - startTime);
#endif
    return hitInfo.m_bHit;
}

// Same search as CheckAABBAll, but against the walk-check material mask and without the timer.
int CSWRoomSurfaceMesh::CheckAABBWalkable(Vector boxMin, Vector boxMax, CSWRoomSurfaceMeshHitInfo& hitInfo)
{
    if (m_aAABBNodes.m_count == 0)
        return 0;

    hitInfo.m_materialMask = m_walkCheckMaterialMask;
    int count = CheckAABBNode(m_rootAABBIndex, boxMin, boxMax, hitInfo);
    if (hitInfo.m_triangleIndex == -1) {
        Vector normDir = normalize(Vector(1.0f, 1.0f, 0.0f));
        normDir *= 0.001f;
        boxMin += normDir;
        boxMax += normDir;
        count = CheckAABBNode(m_rootAABBIndex, boxMin, boxMax, hitInfo);
    }
    if (count > 0) {
        hitInfo.m_bHit = 1;
        hitInfo.m_point = boxMax;
    }
    return hitInfo.m_bHit;
}

// The walkability ray-cast for a segment through this room, after clipping it to the boundary
// polygon: the segment walks the triangle-adjacency graph toward its end, tracking the min and max
// walk-surface z in tStart and tEnd and classifying the end point against each visited triangle's
// three edges. A crossing moves the walk to the adjacent triangle; leaving through an exterior edge
// is success.
int CSWRoomSurfaceMesh::ClippedLineSegmentWalkable(const Vector& segStart, const Vector& segEnd,
                                                   Vector& clipStart, Vector& clipEnd,
                                                   float& tStart, float& tEnd, int& outFlags)
{
    int64_t i;
    int v[3];
    int adj[3];
    float vx[3], vy[3], vz[3];
    int side[3];
    int ret = ComputeClippedLineSegment(segStart, segEnd, clipStart, clipEnd, outFlags);
    if (ret == 0)
        return 0;

    Vector triVerts[3] = {};
    Vector hitPoint = {};
    Vector normal = {};
    Vector segStartLocal = segStart;
    Vector segEndLocal = segEnd;

    int tri = FindTriangle(segStartLocal, 1,
                           {segEnd.x - segStart.x, segEnd.y - segStart.y, segEnd.z - segStart.z});
    if (tri == -1)
        return 0;

    if (tri >= 0) {
        GetTriangleVertices(0, tri, &v[0], &v[1], &v[2]);
        for (i = 0; i < 3; i++)
            GetVertex(v[i], &triVerts[i]);

        Vector segA = segStartLocal;
        segA.z = 1000.0f;
        Vector segB = segStartLocal;
        segB.z = -1000.0f;
        if (polyhit(triVerts, 3, segA, segB, &hitPoint, &normal)) {
            segStartLocal.z = hitPoint.z;
            clipStart.z = hitPoint.z;
        }
    }

    int iterCount = 0;
    while (tri >= 0 && iterCount < RAY_WALK_STEP_LIMIT) {
        iterCount++;
        GetTriangleVertices(0, tri, &v[0], &v[1], &v[2]);
        GetTriangleAdjacency(0, tri, &adj[0], &adj[1], &adj[2]);
        for (i = 0; i < 3; i++) {
            GetVertex(v[i], &vx[i], &vy[i], &vz[i]);
            GetVertex(v[i], &triVerts[i]);
        }

        if (iterCount == 1) {
            tEnd = segStartLocal.z;
            tStart = segStartLocal.z;
        } else if (segStartLocal.z >= tEnd) {
            tEnd = segStartLocal.z;
        } else if (segStartLocal.z <= tStart) {
            tStart = segStartLocal.z;
        }

        int count = 0;
        for (unsigned char i = 0; i < 3; i++) {
            int n = (i + 1) % 3;
            if (((vx[n] - vx[i]) * (segEnd.y - vy[i]) +
                 (vy[i] - vy[n]) * (segEnd.x - vx[i])) >= 0.0f) {
                side[i] = 1;
                count++;
            } else {
                side[i] = 0;
            }
        }

        if (count == 0)
            return 0;
        if (count == 3) {
            Vector segA2 = segEndLocal;
            segA2.z = 1000.0f;
            Vector segB2 = segEndLocal;
            segB2.z = -1000.0f;
            if (polyhit(triVerts, 3, segA2, segB2, &hitPoint, &normal)) {
                segEndLocal.z = hitPoint.z;
                clipEnd.z = hitPoint.z;
            }
            if (segEndLocal.z >= tEnd) {
                tEnd = segEndLocal.z;
            } else if (segEndLocal.z <= tStart) {
                tStart = segEndLocal.z;
            }
            return 1;
        }
        if (count == 2) {
            Vector isect = {};
            for (i = 2; i >= 0; i--) {
                if (side[i] == 0) {
                    if (!IntersectLineSegments2d(segStartLocal, segEndLocal, triVerts[i],
                                                 triVerts[(i == 2) ? 0 : i + 1], isect))
                        return 0;
                    tri = adj[i];
                    segStartLocal = isect;
                }
            }
        }
        if (count == 1) {
            Vector isect = {};
            int found = 0;
            for (i = 2; !found && i >= 0; i--) {
                if (side[i] == 0) {
                    if (IntersectLineSegments2d(segStartLocal, segEndLocal, triVerts[i],
                                                triVerts[(i == 2) ? 0 : i + 1], isect) == 1) {
                        tri = adj[i];
                        segStartLocal = isect;
                        found = 1;
                    }
                }
            }
            if (found == 0)
                return 0;
        }
    }

    if (iterCount >= RAY_WALK_STEP_LIMIT) {
        CExoString s;
        m_resRef.CopyToString(s);
        s.CStr();
        s.CStr();
        return 0;
    }
    if (tri == -1) {
        if (segStartLocal.z >= tEnd) {
            tEnd = segStartLocal.z;
        } else if (segStartLocal.z <= tStart) {
            tStart = segStartLocal.z;
        }
        return 1;
    }
    return 0;
}

// Clips the segment against this room's boundary polygon, writing the clipped endpoints. Both
// endpoints are flattened to 2D first, and a degenerate segment is nudged 1.0f along y before the
// cast. IsPointInPolygon fills the projection-sorted crossing list and returns its count: an odd
// count means the segment starts inside, so clipStart is unchanged and clipEnd is the first
// crossing, while an even count puts the inside span between the first two crossings.
int CSWRoomSurfaceMesh::ComputeClippedLineSegment(Vector segStart, Vector segEnd,
                                                  Vector& clipStart, Vector& clipEnd,
                                                  int& outFlags)
{
    Vector a2 = {segStart.x, segStart.y, 0.0f};
    Vector b2 = {segEnd.x, segEnd.y, 0.0f};

    if (equal(a2, b2)) {
        b2.y += 1.0f;
        int ret = IsPointInPolygon(a2, b2, outFlags) & 1;
        clipStart = segStart;
        clipEnd = segEnd;
        return ret;
    }

    int ret = IsPointInPolygon(a2, b2, outFlags);
    if (ret == 0) {
        clipStart = segStart;
        clipEnd = segEnd;
        return 0;
    }

    Vector c0 = {m_aCrossingPoints[0].x, m_aCrossingPoints[0].y, 0.0f};
    Vector c1 = {m_aCrossingPoints[1].x, m_aCrossingPoints[1].y, 0.0f};
    float d0 = (b2.x - a2.x) * (b2.x - a2.x) + (b2.y - a2.y) * (b2.y - a2.y) +
               (b2.z - a2.z) * (b2.z - a2.z);
    float d1 = (c0.x - a2.x) * (c0.x - a2.x) +
               (c0.y - a2.y) * (c0.y - a2.y) +
               (c0.z - a2.z) * (c0.z - a2.z);

    if (ret & 1) {
        clipStart = segStart;
        if (d0 < d1) {
            clipEnd = segEnd;
        } else {
            clipEnd = m_aCrossingPoints[0];
        }
        return 1;
    }

    if (d0 < d1) {
        clipStart = segStart;
        clipEnd = segEnd;
        return 0;
    }

    float d2 = (c1.x - a2.x) * (c1.x - a2.x) +
               (c1.y - a2.y) * (c1.y - a2.y) +
               (c1.z - a2.z) * (c1.z - a2.z);
    clipStart = m_aCrossingPoints[0];
    if (d0 < d2) {
        clipEnd = segEnd;
    } else {
        clipEnd = m_aCrossingPoints[1];
    }
    return 1;
}

// Locates which triangle contains the point: converts to local space, then searches a thin vertical
// box at the point's XY, retrying once after a nudge along dir. Returns the triangle index, or -1.
int CSWRoomSurfaceMesh::FindTriangle(const Vector& point, int flags, Vector dir)
{
    Vector localPoint = WorldToLocal(point);
    Vector boxMin(localPoint.x, localPoint.y, 1000.0f);
    Vector boxMax(localPoint.x, localPoint.y, -1000.0f);
    CSWRoomSurfaceMeshHitInfo hitInfo(CSWRoomSurfaceMeshHitInfo::MATERIAL_MASK_ALL);

    if (flags != 0)
        CheckAABBWalkable(boxMin, boxMax, hitInfo);
    else
        CheckAABBAll(boxMin, boxMax, hitInfo);

    if (hitInfo.m_triangleIndex != -1)
        return hitInfo.m_triangleIndex;
    Vector vOffset = normalize(dir);

    vOffset *= 0.001f;
    boxMin += vOffset;
    boxMax += vOffset;
    if (flags != 0)
        CheckAABBWalkable(boxMin, boxMax, hitInfo);
    else
        CheckAABBAll(boxMin, boxMax, hitInfo);
    return hitInfo.m_triangleIndex;
}

// Forgets a list's array without freeing it: the array lies inside a loaded resource buffer.
template <class T> inline void DetachList(CExoStaticArrayList<T>& list)
{
    list.m_pArray = 0;
    list.m_count = 0;
    list.m_capacity = 0;
    list.m_bStatic = 0;
}

// Binary-backed meshes only drop their views into the resource blob; text meshes own those
// arrays and free them here.
CSWRoomSurfaceMesh::~CSWRoomSurfaceMesh()
{
#if !KOTOR1
    int*& pAdjacency = m_paTriAdjacency;
#endif
    if (m_bBinaryBacked) {
        m_paTriAdjacency = 0;
        DetachList(m_aAABBNodes);
        DetachList(m_aEdgeAdjacency);
        DetachList(m_aBorderEnds);
    } else {
#if KOTOR1  // K1: scalar delete; the aligned flag is left as it was
        m_paTriAdjacency.Delete();
#else
        delete[] pAdjacency;
        pAdjacency = 0;
#endif

        m_aEdgeAdjacency.SetSize(0);
        m_aBorderEnds.SetSize(0);
    }
}

// Fills m_paTriAdjacency with each triangle's three directed-edge neighbours by vertex-pair matching.
// Each triangle's 7-int directed-edge ring is [v0,v1,v2,v0,v2,v1,v0], whose consecutive pairs
// enumerate its three edges and their reverses; each shared edge is discovered twice, and the
// `toggle` parity flag stores only every second match.
void CSWRoomSurfaceMesh::ComputeTriangleAdjacency()
{
    int k;
    int j;
    int pair;
    if (m_nWalkableTriangleCount == 0)
        return;
    m_paTriAdjacency = new int[3 * m_nWalkableTriangleCount];
    int(*edgeVerts)[7] = new int[m_nWalkableTriangleCount][7];
#if KOTOR1  // K1: the adjacency entries are written through the aligned-array accessor
    for (int i = 0; i < m_nWalkableTriangleCount; i++) {
        unsigned int base = i * 3;
        m_paTriAdjacency.SetAtTyped(base + 2, -1);
        m_paTriAdjacency.SetAtTyped(base + 1, -1);
        m_paTriAdjacency.SetAtTyped(base, -1);
        int v0 = m_paTriVertIndices[base];
        edgeVerts[i][6] = v0;
        edgeVerts[i][3] = v0;
        edgeVerts[i][0] = v0;
        int v1 = m_paTriVertIndices[base + 1];
        edgeVerts[i][5] = v1;
        edgeVerts[i][1] = v1;
        int v2 = m_paTriVertIndices[base + 2];
        edgeVerts[i][4] = v2;
        edgeVerts[i][2] = v2;
    }
    int toggle = 0;
    for (int i = 0; i < m_nWalkableTriangleCount; i++) {
        for (pair = 1; pair < 7; pair++) {
            for (j = i + 1; j < m_nWalkableTriangleCount; j++) {
                for (k = 1; k < 7; k++) {
                    if (edgeVerts[i][pair - 1] == edgeVerts[j][k - 1] &&
                        edgeVerts[i][pair] == edgeVerts[j][k]) {
                        if (toggle) {
                            int slotI = (pair < 4) ? (pair % 4) - 1 : 6 - pair;
                            int edgeI = i * 3 + slotI;
                            int slotJ = (k < 4) ? (k % 4) - 1 : 6 - k;
                            int edgeJ = j * 3 + slotJ;
                            m_paTriAdjacency.SetTyped(edgeI, edgeJ);
                            m_paTriAdjacency.SetTyped(edgeJ, edgeI);
                            toggle = 0;
                        } else {
                            toggle = 1;
                        }
                    }
                }
            }
        }
    }
#else
    for (int i = 0; i < m_nWalkableTriangleCount; i++) {
        m_paTriAdjacency[i * 3 + 2] = -1;
        m_paTriAdjacency[i * 3 + 1] = -1;
        m_paTriAdjacency[i * 3 + 0] = -1;
        int v0 = m_paTriVertIndices[i * 3 + 0];
        edgeVerts[i][6] = v0;
        edgeVerts[i][3] = v0;
        edgeVerts[i][0] = v0;
        int v1 = m_paTriVertIndices[i * 3 + 1];
        edgeVerts[i][5] = v1;
        edgeVerts[i][1] = v1;
        int v2 = m_paTriVertIndices[i * 3 + 2];
        edgeVerts[i][4] = v2;
        edgeVerts[i][2] = v2;
    }
    int toggle = 0;
    for (int i = 0; i < m_nWalkableTriangleCount; i++) {
        for (pair = 1; pair < 7; pair++) {
            for (j = i + 1; j < m_nWalkableTriangleCount; j++) {
                for (k = 1; k < 7; k++) {
                    if (edgeVerts[i][pair - 1] == edgeVerts[j][k - 1] &&
                        edgeVerts[i][pair] == edgeVerts[j][k]) {
                        if (toggle) {
                            int slotI = (pair < 4) ? (pair % 4) - 1 : 6 - pair;
                            int edgeI = i * 3 + slotI;
                            int slotJ = (k < 4) ? (k % 4) - 1 : 6 - k;
                            int edgeJ = j * 3 + slotJ;
                            m_paTriAdjacency[edgeI] = edgeJ;
                            m_paTriAdjacency[edgeJ] = edgeI;
                            toggle = 0;
                        } else {
                            toggle = 1;
                        }
                    }
                }
            }
        }
    }
#endif
    delete[] edgeVerts;
}

#if KOTOR1
// A walkmesh element's address stepped in bytes from the aligned-pointer array, whose misaligned case
// goes through a byte copy.
static inline Vector ReadMeshVertex(const CAlignedPtr<Vector>& arr, int n)
{
    const char* p = reinterpret_cast<const char*>(arr.m_p) + n * sizeof(Vector);  // raw-offset: element n
    if (arr.m_bAligned)
        return *reinterpret_cast<const Vector*>(p);
    Vector t;
    __builtin_memcpy(&t, p, sizeof(Vector));
    return t;
}

// The array's memory carries every element type of the walkmesh blob, so the aligned store may alias.
typedef int MeshIndex __attribute__((may_alias));

static inline void WriteMeshIndex(CAlignedPtr<int>& arr, int n, const int& nValue)
{
    char* p = reinterpret_cast<char*>(arr.m_p) + n * sizeof(int);  // raw-offset: element n
    if (arr.m_bAligned)
        *reinterpret_cast<MeshIndex*>(p) = nValue;
    else
        K1BionicMemcpy(p, &nValue, sizeof(int));
}
#endif

// The .wok text loader. A "node aabb" block carries position, orientation, verts and faces; on any
// line failure the default mesh is loaded instead. `faces` classifies each triangle by the
// surface-material 2DA's walk column, moving the walkable ones to the front of the triangle arrays
// and appending the exterior ones after them. `aabb` is a depth-first-serialized binary tree, one
// node per line, whose parents are collapsed with a side mask as their leaves close.
int CSWRoomSurfaceMesh::LoadMeshText(unsigned char* pData, unsigned int size)
{
    if (m_paTriVertIndices != 0)
        return 1;

    unsigned char* lineBuf = new unsigned char[MESH_LINE_SIZE];
    unsigned char* cursor = pData;
    unsigned int remaining = size;
    int gotAABBNode = 0;
    int sawAABBNode = 0;
    float posX = 0.0f;
    float posY = 0.0f;
    float posZ = 0.0f;
    int* faceVerts = 0;
    int* walkableMap = 0;
    int* exteriorMap = 0;
    while (remaining > 0) {
        if (LoadMeshString(&cursor, &remaining, lineBuf, MESH_LINE_SIZE) != 1)
            break;
        unsigned char* p = lineBuf;
        while (*p == ' ')
            p++;
        if (strncmp(reinterpret_cast<char*>(p), "node", 4) == 0) {
            p += 4;
            gotAABBNode = 0;
            if (strncmp(reinterpret_cast<char*>(p), " aabb", 5) == 0) {
                gotAABBNode = 1;
                sawAABBNode = 1;
            }
        }
        if (strncmp(reinterpret_cast<char*>(p), "endnode", 7) == 0) {
            gotAABBNode = 0;
            p += 7;
        }
        if (gotAABBNode != 1)
            continue;
        if (strncmp(reinterpret_cast<char*>(p), "position", 8) == 0) {
            p += 8;
            static_cast<void>(sscanf(reinterpret_cast<char*>(p), "%f %f %f", &posX, &posY, &posZ));
            m_localOrigin = Vector(posX, posY, posZ);
        }
        if (strncmp(reinterpret_cast<char*>(p), "orientation", 11) == 0) {
            Vector axis;
            float angle;
            p += 11;
            static_cast<void>(sscanf(reinterpret_cast<char*>(p), "%f %f %f %f", &axis.x, &axis.y, &axis.z, &angle));
            if (axis.x == 0.0f && axis.y == 0.0f && axis.z == 0.0f)
                m_rotation = Quaternion();
            else
                m_rotation = Quaternion(axis, angle);
        }
        if (strncmp(reinterpret_cast<char*>(p), "verts", 5) == 0) {
            p += 5;
            static_cast<void>(sscanf(reinterpret_cast<char*>(p), "%d", &m_nVertexCount));
            SetVertexCount(m_nVertexCount);
            for (int i = 0; i < m_nVertexCount; i++) {
                if (LoadMeshString(&cursor, &remaining, lineBuf, MESH_LINE_SIZE) == 0) {
                    LoadDefaultMesh();
                    delete[] lineBuf;
                    lineBuf = 0;
                    return 1;
                }
#if KOTOR1
                Vector v = ReadMeshVertex(m_paVertices, i);
                static_cast<void>(sscanf(reinterpret_cast<char*>(lineBuf), "%f %f %f", &v.x, &v.y, &v.z));
                int qx = static_cast<int>(v.x * 512.0f + 0.5f);
                if ((qx & VERTEX_SNAP_MASK) == 0)
                    v.x = static_cast<float>(qx >> VERTEX_SNAP_SHIFT);
                int qy = static_cast<int>(v.y * 512.0f + 0.5f);
                if ((qy & VERTEX_SNAP_MASK) == 0)
                    v.y = static_cast<float>(qy >> VERTEX_SNAP_SHIFT);
                m_paVertices.Set(i, v);
#else
                static_cast<void>(sscanf(reinterpret_cast<char*>(lineBuf), "%f %f %f",
                       &m_paVertices[i].x, &m_paVertices[i].y, &m_paVertices[i].z));
                int qx = static_cast<int>(m_paVertices[i].x * 512.0f + 0.5f);
                if ((qx & VERTEX_SNAP_MASK) == 0)
                    m_paVertices[i].x = static_cast<float>(qx >> VERTEX_SNAP_SHIFT);
                int qy = static_cast<int>(m_paVertices[i].y * 512.0f + 0.5f);
                if ((qy & VERTEX_SNAP_MASK) == 0)
                    m_paVertices[i].y = static_cast<float>(qy >> VERTEX_SNAP_SHIFT);
#endif
            }
        }
        if (strncmp(reinterpret_cast<char*>(p), "faces", 5) == 0) {
            p += 5;
            static_cast<void>(sscanf(reinterpret_cast<char*>(p), "%d", &m_nTriangleCount));
            SetTriangleCount(m_nTriangleCount);
            faceVerts = new int[m_nTriangleCount * 3];
            int* faceMats = new int[m_nTriangleCount];
            int unused0, unused1, unused2, unused3;
            int f;
            for (f = 0; f < m_nTriangleCount; f++) {
                if (LoadMeshString(&cursor, &remaining, lineBuf, MESH_LINE_SIZE) == 0) {
                    LoadDefaultMesh();
                    delete[] lineBuf;
                    lineBuf = 0;
                    return 1;
                }
                static_cast<void>(sscanf(reinterpret_cast<char*>(lineBuf), "%d %d %d %d %d %d %d %d",
                       &faceVerts[f * 3 + 0], &faceVerts[f * 3 + 1], &faceVerts[f * 3 + 2],
                       &unused0, &unused1, &unused2, &unused3, &faceMats[f]));
            }
            int nWalk = 0;
            int nExterior = 0;
            int* walkableRemap = new int[m_nTriangleCount];
            int* exteriorRemap = new int[m_nTriangleCount];
            walkableMap = new int[m_nTriangleCount];
            exteriorMap = new int[m_nTriangleCount];
            int walk;
            for (f = 0; f < m_nTriangleCount; f++) {
                g_pRules->m_p2DArrays->m_pSurfaceMaterial->GetINTEntry(faceMats[f], CExoString("Walk"), &walk);
                if (walk != 0) {
                    walkableMap[f] = nWalk;
                    exteriorMap[f] = -1;
                    walkableRemap[nWalk++] = f;
                } else {
                    walkableMap[f] = -1;
                    exteriorMap[f] = nExterior;
                    exteriorRemap[nExterior++] = f;
                }
            }
#if KOTOR1
            for (f = 0; f < nWalk; f++) {
                WriteMeshIndex(m_paTriVertIndices, f * 3 + 0, faceVerts[3 * walkableRemap[f] + 0]);
                WriteMeshIndex(m_paTriVertIndices, f * 3 + 1, faceVerts[3 * walkableRemap[f] + 1]);
                WriteMeshIndex(m_paTriVertIndices, f * 3 + 2, faceVerts[3 * walkableRemap[f] + 2]);
                WriteMeshIndex(m_paTriMaterials, f, faceMats[walkableRemap[f]]);
            }
            for (f = 0; f < nExterior; f++) {
                WriteMeshIndex(m_paTriVertIndices, 3 * (nWalk + f) + 0, faceVerts[3 * exteriorRemap[f] + 0]);
                WriteMeshIndex(m_paTriVertIndices, 3 * (nWalk + f) + 1, faceVerts[3 * exteriorRemap[f] + 1]);
                WriteMeshIndex(m_paTriVertIndices, 3 * (nWalk + f) + 2, faceVerts[3 * exteriorRemap[f] + 2]);
                WriteMeshIndex(m_paTriMaterials, nWalk + f, faceMats[exteriorRemap[f]]);
            }
#else
            for (f = 0; f < nWalk; f++) {
                m_paTriVertIndices[f * 3 + 0] = faceVerts[3 * walkableRemap[f] + 0];
                m_paTriVertIndices[f * 3 + 1] = faceVerts[3 * walkableRemap[f] + 1];
                m_paTriVertIndices[f * 3 + 2] = faceVerts[3 * walkableRemap[f] + 2];
                m_paTriMaterials[f] = faceMats[walkableRemap[f]];
            }
            for (f = 0; f < nExterior; f++) {
                m_paTriVertIndices[3 * (nWalk + f) + 0] = faceVerts[3 * exteriorRemap[f] + 0];
                m_paTriVertIndices[3 * (nWalk + f) + 1] = faceVerts[3 * exteriorRemap[f] + 1];
                m_paTriVertIndices[3 * (nWalk + f) + 2] = faceVerts[3 * exteriorRemap[f] + 2];
                m_paTriMaterials[nWalk + f] = faceMats[exteriorRemap[f]];
            }
#endif
            m_nWalkableTriangleCount = nWalk;
            delete[] exteriorRemap;
            delete[] walkableRemap;
            delete[] faceMats;
        }
        if (strncmp(reinterpret_cast<char*>(p), "aabb", 4) == 0) {
            p += 4;
            // The box-tree section is a depth-first-serialized binary tree of box nodes.
            CExoArrayList<CSWRoomSurfaceMeshAABBNode*> stack;
            CExoArrayList<int> stackIndices;
            CExoStaticArrayList<CSWRoomSurfaceMeshAABBNode*> allNodes(0);
            int idx;
            do {
                Vector vMin;
                Vector vMax;
                int leafTri;
                static_cast<void>(sscanf(reinterpret_cast<char*>(p), "%f %f %f %f %f %f %d",
                       &vMin.x, &vMin.y, &vMin.z, &vMax.x, &vMax.y, &vMax.z, &leafTri));
                if (leafTri != -1) {
                    if (walkableMap[leafTri] != -1)
                        leafTri = walkableMap[leafTri];
                    else
                        leafTri = exteriorMap[leafTri] + m_nWalkableTriangleCount;
                }
                float t;
                if (vMin.x > vMax.x) {
                    t = vMin.x;
                    vMin.x = vMax.x;
                    vMax.x = t;
                }
                if (vMin.y > vMax.y) {
                    t = vMin.y;
                    vMin.y = vMax.y;
                    vMax.y = t;
                }
                if (vMin.z > vMax.z) {
                    t = vMin.z;
                    vMin.z = vMax.z;
                    vMax.z = t;
                }
                CSWRoomSurfaceMeshAABBNode* node = new CSWRoomSurfaceMeshAABBNode;
                allNodes.Add(node);
                idx = allNodes.m_count - 1;
                node->leafTriangleIndex = leafTri;
                node->corner0 = vMin - Vector(0.01f, 0.01f, 0.01f);
                node->corner1 = vMax + Vector(0.01f, 0.01f, 0.01f);
                if (node->leafTriangleIndex == -1) {
                    stack.Add(node);
                    stackIndices.Add(idx);
                    if (LoadMeshString(&cursor, &remaining, lineBuf, MESH_LINE_SIZE) == 0) {
                        LoadDefaultMesh();
                        delete[] lineBuf;
                        lineBuf = 0;
                        delete[] walkableMap;
                        walkableMap = 0;
                        delete[] exteriorMap;
                        exteriorMap = 0;
                        delete[] faceVerts;
                        faceVerts = 0;
                        return 1;
                    }
                    p = lineBuf;
                } else {
                    // At a leaf, collapse every finished parent above this subtree.
                    int bClimbing;
                    do {
                        bClimbing = 0;
                        if (stack.m_count > 0) {
                            CSWRoomSurfaceMeshAABBNode* parent = stack[stack.m_count - 1];
                            int parentIdx = stackIndices[stackIndices.m_count - 1];
                            stack[stack.m_count - 1] = 0;
                            stack.DelIndex(stack.m_count - 1);
                            stackIndices.DelIndex(stackIndices.m_count - 1);
                            if (parent->child1 == -1) {
                                parent->child1 = idx;
                                stack.Add(parent);
                                stackIndices.Add(parentIdx);
                                if (LoadMeshString(&cursor, &remaining, lineBuf, MESH_LINE_SIZE) == 0) {
                                    LoadDefaultMesh();
                                    delete[] lineBuf;
                                    lineBuf = 0;
                                    delete[] walkableMap;
                                    walkableMap = 0;
                                    delete[] exteriorMap;
                                    exteriorMap = 0;
                                    delete[] faceVerts;
                                    faceVerts = 0;
                                    return 1;
                                }
                                p = lineBuf;
                            } else {
                                bClimbing = 1;
                                parent->child2 = idx;
                                Vector vDelta = (allNodes[parent->child2]->corner0 + allNodes[parent->child2]->corner1) -
                                                (allNodes[parent->child1]->corner0 + allNodes[parent->child1]->corner1);
                                if (__builtin_fabsf(vDelta.x) > __builtin_fabsf(vDelta.y) &&
                                    __builtin_fabsf(vDelta.x) > __builtin_fabsf(vDelta.z))
                                    parent->sideMask = vDelta.x > 0.0f ? CSWRoomSurfaceMeshAABBNode::SIDE_POSITIVE_X
                                                                       : CSWRoomSurfaceMeshAABBNode::SIDE_NEGATIVE_X;
                                else if (__builtin_fabsf(vDelta.y) > __builtin_fabsf(vDelta.z))
                                    parent->sideMask = vDelta.y > 0.0f ? CSWRoomSurfaceMeshAABBNode::SIDE_POSITIVE_Y
                                                                       : CSWRoomSurfaceMeshAABBNode::SIDE_NEGATIVE_Y;
                                else
                                    parent->sideMask = vDelta.z > 0.0f ? CSWRoomSurfaceMeshAABBNode::SIDE_POSITIVE_Z
                                                                       : CSWRoomSurfaceMeshAABBNode::SIDE_NEGATIVE_Z;
                                idx = parentIdx;
                            }
                        }
                    } while (bClimbing == 1);
                }
            } while (stack.m_count > 0);
            m_rootAABBIndex = idx;
            for (int n = 0; n < allNodes.m_count; n++) {
                m_aAABBNodes.Add(*allNodes[n]);
                delete allNodes[n];
                allNodes[n] = 0;
            }
        }
    }
    delete[] lineBuf;
    lineBuf = 0;
    delete[] walkableMap;
    walkableMap = 0;
    delete[] exteriorMap;
    exteriorMap = 0;
    delete[] faceVerts;
    faceVerts = 0;
    if (sawAABBNode == 0) {
        LoadDefaultMesh();
    } else {
        ComputeTriangleAdjacency();
        ComputeRoomBorder();
    }
    return 1;
}

// Builds this room's border data from scratch; binary meshes take the same data from the BWM
// resource. Every exterior directed edge becomes a record, and the records are chained into closed
// rings by vertex: each closure appends the running border-edge count to m_aBorderEnds, and the
// surviving records are copied into m_aEdgeAdjacency.
void CSWRoomSurfaceMesh::ComputeRoomBorder()
{
    int ei;
    int i;
    if (m_nWalkableTriangleCount == 0)
        return;

    CExoArrayList<CSWRoomSurfaceExternalEdge*> edgePtrs;
    CExoArrayList<CSWRoomSurfaceExternalEdge*> border;

    for (i = 0; i < m_nWalkableTriangleCount * 3; i++) {
        if (m_paTriAdjacency[i] == -1) {
            CSWRoomSurfaceExternalEdge* record = new CSWRoomSurfaceExternalEdge(i);
            edgePtrs.Add(record);
        }
    }

    int nExterior = edgePtrs.m_count;
    int* indices = new int[nExterior];
    for (i = 0; i < nExterior; i++)
        indices[i] = edgePtrs.m_pArray[i]->edge;

    int consumed = 0;
    while (consumed < nExterior) {
        int j = 0;
        while (indices[j] == -1) {
            j++;
            K2_ASSUME(j < nExterior);
        }
        border.Add(edgePtrs.m_pArray[j]);
        indices[j] = -1;
        int curEdge = edgePtrs.m_pArray[j]->edge;
        consumed++;
        int ringStartVertex = m_paTriVertIndices[curEdge];

        bool open = true;
        while (open) {
            int delta = (curEdge % 3 == 2) ? -2 : 1;
            int endVertex = m_paTriVertIndices[curEdge + delta];
            int delta2;
            for (j = 0; j < nExterior; j++) {
                if (indices[j] != -1 && endVertex == m_paTriVertIndices[edgePtrs.m_pArray[j]->edge]) {
                border.Add(edgePtrs.m_pArray[j]);
                curEdge = edgePtrs.m_pArray[j]->edge;
                indices[j] = -1;
                consumed++;
                delta2 = (curEdge % 3 == 2) ? -2 : 1;
                if (ringStartVertex == m_paTriVertIndices[curEdge + delta2]) {
                    open = false;
                    m_aBorderEnds.Add(consumed);
                }
                break;
                }
            }
#ifdef K2_FIX_ENGINE_BUGS
            // A ring with no continuation (a malformed walkmesh) ends where its chain stops.
            if (open && j == nExterior) {
                open = false;
                m_aBorderEnds.Add(consumed);
            }
#endif
        }
    }

    for (i = 0; i < border.m_count; i++) {
#if KOTOR1 || !defined(__arm__)  // K2 armv7 calls Add out of line; the other three builds inline it
        if (m_aEdgeAdjacency.m_bStatic == 0) {
            CSWRoomSurfaceExternalEdge value = *border.m_pArray[i];
            CExoArrayList<CSWRoomSurfaceExternalEdge>& edges =
                m_aEdgeAdjacency;
            // inlined CExoArrayList<CSWRoomSurfaceExternalEdge>::Add(value)
            int eidx = edges.m_count;
            if (eidx == edges.m_capacity) {
                CSWRoomSurfaceExternalEdge* pOld = edges.m_pArray;
                edges.m_capacity = (eidx != 0) ? eidx * 2 : 16;
                edges.m_pArray = new CSWRoomSurfaceExternalEdge[edges.m_capacity];
                for (ei = 0; ei < eidx; ei++) {
                    K2_ASSUME(ei < edges.m_capacity);   // the new capacity is twice the old count
                    edges.m_pArray[ei] = pOld[ei];
                }
                delete[] pOld;
                eidx = edges.m_count;
            }
            edges.m_count = eidx + 1;
            K2_ASSUME(eidx < edges.m_capacity);   // the list grows when the count reaches the capacity
            edges.m_pArray[eidx] = value;
        }
#else
        m_aEdgeAdjacency.Add(*border.m_pArray[i]);
#endif
        if (border.m_pArray[i] != 0)
            delete border.m_pArray[i];
    }

    delete[] indices;
}

// Single-pass search against the line-of-sight material mask.
int CSWRoomSurfaceMesh::CheckAABBLineOfSight(Vector boxMin, Vector boxMax, CSWRoomSurfaceMeshHitInfo& hitInfo)
{
    if (m_aAABBNodes.m_count == 0)
        return 0;

    hitInfo.m_materialMask = m_losMaterialMask;
    int count = CheckAABBNode(m_rootAABBIndex, boxMin, boxMax, hitInfo);
    if (count > 0) {
        hitInfo.m_bHit = 1;
        hitInfo.m_point = boxMax;
    }
    return hitInfo.m_bHit;
}

// Vertical search box at the point's local XY, testing every material; returns the hit
// triangle's material bit index, or 0 if nothing was hit.
unsigned int CSWRoomSurfaceMesh::GetSurfaceMaterial(Vector point)
{
    Vector localPoint = WorldToLocal(point);
    CSWRoomSurfaceMeshHitInfo hitInfo(CSWRoomSurfaceMeshHitInfo::MATERIAL_MASK_ALL);

    Vector boxMin = {localPoint.x, localPoint.y, 1000.0f};
    Vector boxMax = {localPoint.x, localPoint.y, -1000.0f};
    CheckAABBAll(boxMin, boxMax, hitInfo);

    if (hitInfo.m_triangleIndex == -1)
        return 0;
    return m_paTriMaterials[hitInfo.m_triangleIndex];
}

// As GetSurfaceMaterial, testing only walkable materials.
unsigned int CSWRoomSurfaceMesh::GetSurfaceMaterialWalkCheckOnly(Vector point)
{
    Vector localPoint = WorldToLocal(point);
    CSWRoomSurfaceMeshHitInfo hitInfo(CSWRoomSurfaceMeshHitInfo::MATERIAL_MASK_ALL);

    Vector boxMin = {localPoint.x, localPoint.y, 1000.0f};
    Vector boxMax = {localPoint.x, localPoint.y, -1000.0f};
    CheckAABBWalkable(boxMin, boxMax, hitInfo);

    if (hitInfo.m_triangleIndex == -1)
        return 0;
    return m_paTriMaterials[hitInfo.m_triangleIndex];
}

void CSWRoomSurfaceMeshHitInfo::ClearOutput()
{
    m_bHit = 0;
    m_point.x = 0.0f;
    m_point.y = 0.0f;
    m_point.z = 0.0f;
    m_materialBit = 0;
}

CSWRoomSurfaceMeshHitInfo::CSWRoomSurfaceMeshHitInfo(uint32_l_t materialMask)
{
    m_materialMask = materialMask;
    m_bHit = 0;
    m_sideSelectMask = 0;
    m_triangleIndex = -1;
    m_point.x = 0.0f;
    m_point.y = 0.0f;
    m_point.z = 0.0f;
    m_materialBit = 0;
}

void CSWRoomSurfaceMeshHitInfo::ClearAll(uint32_l_t materialMask)
{
    m_materialMask = materialMask;
    m_bHit = 0;
    m_sideSelectMask = 0;
    m_triangleIndex = -1;
    m_point.x = 0.0f;
    m_point.y = 0.0f;
    m_point.z = 0.0f;
    m_materialBit = 0;
}

// Welds this mesh's edge vertices onto the other room's wherever they coincide within tolerance;
// returns the number of welds. The min/max bounds are unused.
int CSWRoomSurfaceMesh::WeldEdgeVertices(CSWRoomSurfaceMesh* pOther, float tolerance,
                                         const Vector& min, const Vector& max)
{
    int j;
    K2_UNUSED(min); K2_UNUSED(max);
    if (m_bBinaryBacked)
        return 0;

    int weldCount = 0;
    Vector v1;
    Vector v2;
    int i;
    for (i = 0; i < m_aEdgeAdjacency.Num(); i++)
    {
        GetEdgeVertex(i, v1);
        for (j = 0; j < pOther->m_aEdgeAdjacency.Num(); j++)
        {
            pOther->GetEdgeVertex(j, v2);
            float dx = v1.x - v2.x;
            float dy = v1.y - v2.y;
            float dz = v1.z - v2.z;
            float dist2 = dx * dx + dy * dy + dz * dz;
            if (dist2 < tolerance)
            {
                pOther->SetEdgeVertex(j, v1);
                weldCount++;
            }
        }
    }
    return weldCount;
}

// Links each edge of this room to the opposing edge of the other room when both of its endpoints
// coincide with one within tolerance; returns the number of links. The per-border ring wrap comes
// from m_aBorderEnds. The min/max bounds are unused.
int CSWRoomSurfaceMesh::SetRoomAdjacency(CSWRoomSurfaceMesh* pOther, int myRoomId,
                                         int otherRoomId, const Vector& min, const Vector& max)
{
    int i;
    K2_UNUSED(min); K2_UNUSED(max);
    int nPerimeter = 0;
    if (m_bBinaryBacked)
        return 0;

    int nAdjacent = 0;
    Vector vFirst;
    Vector vSecond;
    Vector vOtherFirst;
    Vector vOtherSecond;
    Vector vPerimeterStart;

    for (i = 0; i < m_aEdgeAdjacency.Num(); i++)
    {
        GetEdgeVertices(i, vFirst, vSecond);
        if (i == 0)
            vPerimeterStart = vFirst;
        if (i == m_aBorderEnds[nPerimeter] - 1)
        {
            nPerimeter++;
            Vector vTemp = vSecond;
            vSecond = vPerimeterStart;
            vPerimeterStart = vTemp;
        }

        Vector vOtherPerimeterStart;
        int nOtherPerimeter = 0;
        int j;
        for (j = 0; j < pOther->m_aEdgeAdjacency.Num(); j++)
        {
            pOther->GetEdgeVertices(j, vOtherFirst, vOtherSecond);
            if (j == 0)
                vOtherPerimeterStart = vOtherFirst;
            if (j == pOther->m_aBorderEnds[nOtherPerimeter] - 1)
            {
                nOtherPerimeter++;
                Vector vTemp = vOtherSecond;
                vOtherSecond = vOtherPerimeterStart;
                vOtherPerimeterStart = vTemp;
            }

            float fDeltaX = vFirst.x - vOtherSecond.x;
            float fDeltaY = vFirst.y - vOtherSecond.y;
            float fDeltaZ = vFirst.z - vOtherSecond.z;
            float fOtherDeltaX = vSecond.x - vOtherFirst.x;
            float fOtherDeltaY = vSecond.y - vOtherFirst.y;
            float fOtherDeltaZ = vSecond.z - vOtherFirst.z;

            if (fDeltaX * fDeltaX + fDeltaY * fDeltaY + fDeltaZ * fDeltaZ < 0.01 &&
                fOtherDeltaX * fOtherDeltaX + fOtherDeltaY * fOtherDeltaY + fOtherDeltaZ * fOtherDeltaZ < 0.01)
            {
                m_aEdgeAdjacency[i].room = otherRoomId;
                pOther->m_aEdgeAdjacency[j].room = myRoomId;
                nAdjacent++;
            }
        }
    }

    return nAdjacent;
}

// Ray-casts from a toward b in 2D and counts the boundary-polygon crossings, which m_aBorderEnds
// splits into runs of edge indices. Each crossing goes through AddCrossing, keeping the
// projection-sorted lists; outEdge receives the first crossing's edge index. The `c0 == ca` block
// handles a ray that passes exactly through a vertex, de-duplicating vertex touches through the
// carried prevC side state.
int CSWRoomSurfaceMesh::IsPointInPolygon(const Vector& a, const Vector& b, int& outEdge)
{
#if KOTOR1
    int count = 0;
    m_aCrossingPoints.m_count = 0;
    m_aCrossingEdges.m_count = 0;
    Vector dir = normalize(Vector(b.x - a.x, b.y - a.y, 0.0f));
    Vector normal(-dir.y, dir.x, 0.0f);
    float dotA = dot(a, dir);
    float ca = dot(normal, a);
    int bSetOut = 0;
    float prevC = ca;
    int start = 0;
    for (int k = 0; k < m_aBorderEnds.m_count; k++) {
        int end = m_aBorderEnds[k];
        for (int e = start; e < end; e++) {
            Vector vp = m_paVertices.Get(m_paTriVertIndices.Get(m_aEdgeAdjacency[(e - 1 < start) ? end - 1 : e - 1].edge));
            Vector v0 = m_paVertices.Get(m_paTriVertIndices.Get(m_aEdgeAdjacency[e].edge));
            int next = (e + 1 == end) ? start : e + 1;
            Vector v1 = m_paVertices.Get(m_paTriVertIndices.Get(m_aEdgeAdjacency[next].edge));
            float proj0 = dot(v0, dir);
            float c0 = dot(normal, v0);
            float c1 = dot(normal, v1);

            if ((c0 < ca && ca < c1) || (c1 < ca && ca < c0)) {
                float t = (ca - c1) / (c0 - c1);
                Vector hit = t * v0 + (1.0f - t) * v1;
                if (dotA <= dot(hit, dir)) {
                    AddCrossing(a, dir, hit, count, e);
                    if (!bSetOut) {
                        outEdge = e;
                        bSetOut = 1;
                    }
                }
            }

            if (c0 == ca && proj0 >= dotA) {
                float cp = dot(normal, vp);
                if (cp != c0 || c0 != c1) {
                    if (prevC == ca) {
                        prevC = (cp != ca) ? cp : prevC;
                    } else {
                        int bSameSide = (prevC < ca && c1 < ca) || (prevC > ca && c1 > ca);
                        prevC = ca;
                        if (!bSameSide) {
                            continue;
                        }
                    }
                    AddCrossing(a, dir, v0, count, e);
                    if (!bSetOut) {
                        outEdge = e;
                        bSetOut = 1;
                    }
                    if (proj0 != dotA &&
                        ((cp < ca && c1 < ca) || (cp > ca && c1 > ca))) {
                        AddCrossing(a, dir, v0, count, e);
                        if (!bSetOut) {
                            outEdge = e;
                            bSetOut = 1;
                        }
                    }
                }
            }
        }
        start = end;
    }
    if (count > 1)
        outEdge = m_aCrossingEdges[0];
    return count;
#else
    int count = 0;
    m_aCrossingPoints.m_count = 0;
    m_aCrossingEdges.m_count = 0;
    Vector dir = normalize(Vector(b.x - a.x, b.y - a.y, 0.0f));
    Vector normal(-dir.y, dir.x, 0.0f);
    float dotA = dot(a, dir);
    float ca = dot(normal, a);
    int bSetOut = 0;
    float prevC = ca;
    int start = 0;
    for (int k = 0; k < m_aBorderEnds.m_count; k++) {
        int end = m_aBorderEnds[k];
        for (int e = start; e < end; e++) {
            const Vector& vp = m_paVertices[m_paTriVertIndices[m_aEdgeAdjacency[(e - 1 < start) ? end - 1 : e - 1].edge]];
            const Vector& v0 = m_paVertices[m_paTriVertIndices[m_aEdgeAdjacency[e].edge]];
            int next = (e + 1 == end) ? start : e + 1;
            const Vector& v1 = m_paVertices[m_paTriVertIndices[m_aEdgeAdjacency[next].edge]];
            float proj0 = dot(v0, dir);
            float c0 = dot(normal, v0);
            float c1 = dot(normal, v1);

            if ((c0 < ca && ca < c1) || (c1 < ca && ca < c0)) {
                float t = (ca - c1) / (c0 - c1);
                Vector hit = t * v0 + (1.0f - t) * v1;
                if (dotA <= dot(hit, dir)) {
                    AddCrossing(a, dir, hit, count, e);
                    if (!bSetOut) {
                        outEdge = e;
                        bSetOut = 1;
                    }
                }
            }

            if (c0 == ca && proj0 >= dotA) {
                float cp = dot(normal, vp);
                if (cp != c0 || c0 != c1) {
                    if (prevC == ca) {
                        prevC = (cp != ca) ? cp : prevC;
                    } else {
                        int bSameSide = (prevC < ca && c1 < ca) || (prevC > ca && c1 > ca);
                        prevC = ca;
                        if (!bSameSide)
                            continue;
                    }
                    AddCrossing(a, dir, v0, count, e);
                    if (!bSetOut) {
                        outEdge = e;
                        bSetOut = 1;
                    }
                    if (proj0 != dotA &&
                        ((cp < ca && c1 < ca) || (cp > ca && c1 > ca))) {
                        AddCrossing(a, dir, v0, count, e);
                        if (!bSetOut) {
                            outEdge = e;
                            bSetOut = 1;
                        }
                    }
                }
            }
        }
        start = end;
    }
    if (count > 1)
        outEdge = m_aCrossingEdges[0];
    return count;
#endif
}

// Inserts the point into the direction-projection-sorted m_aCrossingPoints, with its edge at the
// same index in m_aCrossingEdges. The segStart argument is unused.
void CSWRoomSurfaceMesh::AddCrossing(const Vector& segStart, const Vector& dir,
                                     const Vector& point, int& outCount, int value)
{
    K2_UNUSED(segStart);
    CExoArrayList<Vector>& points = m_aCrossingPoints;
    int nCount = m_aCrossingPoints.m_count;
    int i = 0;
    for (; i < nCount; i++)
    {
        if (dot(point, dir) < dot(points.m_pArray[i], dir))
            break;
    }

    points.Insert(point, i);

    m_aCrossingEdges.Insert(value, i);
    outCount++;
}
