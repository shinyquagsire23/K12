#include "k2stdint.h"
#include "nwplaceablesurfacemesh.h"
#include "restype.h"

#include "port/libcbase.h"
#include "port/libcstring.h"

#include "port/crtapi.h"

CSWPlaceableSurfaceMesh::CSWPlaceableSurfaceMesh()
    : CSWCollisionMesh(RESTYPE_MDL, RESTYPE_PWK)
{
}

CSWPlaceableSurfaceMesh::~CSWPlaceableSurfaceMesh()
{
}

#if KOTOR1
// Stores one entry of the face index array: the address is formed before the alignment test.
static inline void SetFaceVertex(CAlignedArray<int>& rArray, int n, const int& nVertex)
{
    char* p = reinterpret_cast<char*>(rArray.m_p) + n * sizeof(int);  // raw-offset: the aligned-pointer helper steps by sizeof(T)
    if (rArray.m_bAligned)
        *reinterpret_cast<int*>(p) = nVertex;
    else
        K1FortifiedMemcpy(p, &nVertex, sizeof(int));
}
#endif

// Loads the placeable's text .wok, the same walkmesh format the room loader reads without the
// bounding-volume tree: a node and position block, then optional endnode, orientation, verts and
// faces blocks.
//
// A header tag of "pwk_use01"/"pwk_use02"/"pwk_dp_use_01"/"pwk_dp_use_02" selects a door state,
// and while one is selected a "position" line records that state's action point into
// m_headerVec rather than moving the mesh.
//
// Reports success for an empty or short file and failure for a malformed state guard or a truncated
// verts or faces block. The verts failure path leaks its line buffer and the faces one frees it.
int CSWPlaceableSurfaceMesh::LoadMeshText(unsigned char* pData, unsigned int size)
{
    int i;
    int gotNode = 0;
    int sawTrimesh = 0;
    unsigned char* lineBuf = new unsigned char[MESH_LINE_SIZE];
    unsigned char* cursor = pData;
    unsigned int remaining = size;
    float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
    Vector vVert(0.0f, 0.0f, 0.0f);
    unsigned char state = 0;

    while (remaining != 0) {
        if (LoadMeshString(&cursor, &remaining, lineBuf, MESH_LINE_SIZE) != 1)
            break;

        unsigned char* p = lineBuf;
        while (*p == ' ' || *p == '\t')
            p++;

        if (strncmp(reinterpret_cast<char*>(p), "node", 4) == 0) {
            p += 4;
            if (strncmp(reinterpret_cast<char*>(p), " trimesh ", 9) == 0) {
                gotNode = 1;
                sawTrimesh = 1;
            } else if (strncmp(reinterpret_cast<char*>(p), " dummy ", 7) == 0) {
                gotNode = 0;
                // The mesh-tag suffix selects which door state this .wok's action points
                // belong to; an unrecognised suffix leaves `state` alone.
                unsigned char* pTag = p + 11;
                unsigned char* pSuffix = 0;
                if (_strnicmp(reinterpret_cast<char*>(pTag), "pwk_use", 7) == 0)
                    pSuffix = pTag + 7;
                else if (_strnicmp(reinterpret_cast<char*>(pTag), "pwk_dp_use_", 11) == 0)
                    pSuffix = pTag + 11;
                if (pSuffix != 0) {
                    if (strncmp(reinterpret_cast<char*>(pSuffix), "01", 2) == 0)
                        state = 1;
                    else if (strncmp(reinterpret_cast<char*>(pSuffix), "02", 2) == 0)
                        state = 2;
                }
            } else {
                gotNode = 0;
            }
            continue;
        }

        if (strncmp(reinterpret_cast<char*>(p), "position", 8) == 0) {
            p += 8;
            static_cast<void>(sscanf(reinterpret_cast<char*>(p), "%f %f %f", &posX, &posY, &posZ));
            if (state == 0 && gotNode == 1) {
                m_localOrigin = Vector(posX, posY, posZ);
                state = 0;
            } else if (state == 1 || state == 2) {
                // The two action-point handles are adjacent members, selected by state - 1.
                SetActionPoint(state - 1, Vector(posX, posY, posZ));
                state = 0;
            } else {
                delete[] lineBuf;
                return 0;
            }
            continue;
        }

        if (gotNode != 1)
            continue;

        if (strncmp(reinterpret_cast<char*>(p), "endnode", 7) == 0) {
            gotNode = 0;
            state = 0;
            continue;
        }

        if (strncmp(reinterpret_cast<char*>(p), "orientation", 11) == 0) {
            p += 11;
            Vector axis(0.0f, 0.0f, 0.0f);
            float angle;
            static_cast<void>(sscanf(reinterpret_cast<char*>(p), "%f %f %f %f", &axis.x, &axis.y, &axis.z, &angle));
            if (axis.x != 0.0f || axis.y != 0.0f || axis.z != 0.0f) {
                Quaternion rotation(axis, angle);
                (void)rotation;
            }
        } else {

            int nVertsKw = strncmp(reinterpret_cast<char*>(p), "verts", 5);
            int nCount;
            if (nVertsKw == 0 || strncmp(reinterpret_cast<char*>(p), "vertices", 8) == 0) {
                if (nVertsKw == 0)
                    p += 5;
                if (strncmp(reinterpret_cast<char*>(p), "vertices", 8) == 0)
                    p += 8;
                char ch;
                static_cast<void>(sscanf(reinterpret_cast<char*>(p), "%d %c", &nCount, &ch));
                SetVertexCount(nCount);
                for (i = 0; i < nCount; i++) {
                    if (LoadMeshString(&cursor, &remaining, lineBuf, MESH_LINE_SIZE) == 0)
                        return 0;
#if KOTOR1
                    static_cast<void>(sscanf(reinterpret_cast<char*>(lineBuf), "%f %f %f", &vVert.x, &vVert.y, &vVert.z));
                    m_paVertices.Set(i, vVert);
#else
                    static_cast<void>(sscanf(reinterpret_cast<char*>(lineBuf), "%f %f %f", &vVert.x, &vVert.y, &vVert.z));
                    m_paVertices[i] = vVert;
#endif
                }
                continue;
            } else if (strncmp(reinterpret_cast<char*>(p), "faces", 5) == 0) {
                p += 5;
                int f3, f4, f5, f6;
                char ch;
                int f0, f1, f2;
                static_cast<void>(sscanf(reinterpret_cast<char*>(p), "%d %c", &nCount, &ch));
                SetTriangleCount(nCount);
                for (i = 0; i < nCount; i++) {
                    if (LoadMeshString(&cursor, &remaining, lineBuf, MESH_LINE_SIZE) == 0) {
                        delete[] lineBuf;
                        return 0;
                    }
                    // A face is three vertex indices plus a trailing attribute record.
#if KOTOR1  // K1: the material lands in a local and every store goes through the aligned-pointer setter
                    int nMaterial;
                    static_cast<void>(sscanf(reinterpret_cast<char*>(lineBuf), "%d %d %d %d %d %d %d %d", &f0, &f1, &f2, &f3,
                           &f4, &f5, &f6, &nMaterial));
                    m_paTriMaterials.SetPlain(i, nMaterial);
                    SetFaceVertex(m_paTriVertIndices, i * 3 + 0, f0);
                    SetFaceVertex(m_paTriVertIndices, i * 3 + 1, f1);
                    SetFaceVertex(m_paTriVertIndices, i * 3 + 2, f2);
#else
                    static_cast<void>(sscanf(reinterpret_cast<char*>(lineBuf), "%d %d %d %d %d %d %d %d", &f0, &f1, &f2, &f3,
                           &f4, &f5, &f6, &m_paTriMaterials[i]));
                    m_paTriVertIndices[i * 3 + 0] = f0;
                    m_paTriVertIndices[i * 3 + 1] = f1;
                    m_paTriVertIndices[i * 3 + 2] = f2;
#endif
                }
                continue;
            }
        }

        gotNode = 1;
    }

    delete[] lineBuf;
    // A file with no trimesh node keeps the resource key alive by reading it back.
    if (sawTrimesh == 0)
        m_resRef.GetResRef();
    return 1;
}
