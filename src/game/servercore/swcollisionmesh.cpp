#include "k2stdint.h"
#include <string.h>
#include "SWCollisionMesh.h"

#include "exostring.h"
#include "resmdl.h"
#include "nwplaceablesurfacemesh.h"
#include "nwdoorsurfacemesh.h"
#include "lyt.h"
#include "nwsarea.h"
#include "swsroom.h"
#include "swroomsurfacemesh.h"

int bDumpData;

#include "port/libcbase.h"
#include "port/libcstring.h"
#include "port/crtapi.h"
#include "exostringinline.h"
#ifndef SEEK_SET
#define SEEK_SET 0
#endif

extern CExoResMan* g_pExoResMan;
extern int quaternionidentityoptimization;
#if KOTOR1
Quaternion operator-(const Quaternion& q);
#endif

extern Vector zaxis;

unsigned int CSWCollisionMesh::GetAllMaterialsMask()
{
    return CSWRoomSurfaceMeshHitInfo::MATERIAL_MASK_ALL;
}

unsigned int CSWCollisionMesh::GetWalkableMaterialMask()
{
    return CSWRoomSurfaceMeshHitInfo::MATERIAL_MASK_ALL;
}

unsigned int CSWCollisionMesh::GetWalkCheckMaterialMask()
{
    return CSWRoomSurfaceMeshHitInfo::MATERIAL_MASK_ALL;
}

unsigned int CSWCollisionMesh::GetLOSMaterialMask()
{
    return CSWRoomSurfaceMeshHitInfo::MATERIAL_MASK_ALL;
}

int CSWCollisionMesh::LoadDefaultMesh()
{
    return 1;
}

int CSWCollisionMesh::LoadMeshText(unsigned char* pData, unsigned int size)
{
    K2_UNUSED(pData); K2_UNUSED(size);
    m_bBinaryBacked = 0;
    return 1;
}

// Publishes the base portions of a binary walkmesh resource: marks the mesh binary-backed and copies
// the header fields out, with every array pointer computed into the mesh's own data block. Without a
// parsed header, everything is zeroed instead.
int CSWCollisionMesh::LoadMeshBinary(CResBWM* pRes)
{
    m_bBinaryBacked = 1;

#if KOTOR1  // K1 reads each vector through one local
    Vector vValue;
    m_bTransformBaked = pRes->m_pParsed == 0 ? 0 : static_cast<CResBWMHeader*>(pRes->m_pParsed)->meshType;
    if (pRes->m_pParsed == 0)
        vValue = Vector(0.0f, 0.0f, 0.0f);
    else
        vValue = pRes->m_pParsed->vecA;
    m_headerVec[0] = vValue;
    if (pRes->m_pParsed == 0)
        vValue = Vector(0.0f, 0.0f, 0.0f);
    else
        vValue = pRes->m_pParsed->vecB;
    m_headerVec[1] = vValue;
    m_nVertexCount = pRes->m_pParsed == 0 ? 0 : static_cast<CResBWMHeader*>(pRes->m_pParsed)->nVertexCount;
    if (pRes->m_pParsed == 0)
        vValue = Vector(0.0f, 0.0f, 0.0f);
    else
        vValue = pRes->m_pParsed->localOrigin;
    m_localOrigin = vValue;
    m_paVertices.m_p = pRes->m_pParsed ? reinterpret_cast<Vector*>(static_cast<char*>(pRes->m_pBWMData) + pRes->m_pParsed->offVertices) : 0;
    m_nTriangleCount = pRes->m_pParsed ? pRes->m_pParsed->nTriangleCount : 0;
    m_nWalkableTriangleCount = pRes->m_pParsed ? pRes->m_pParsed->nAdjacencyCount : 0;
    m_paTriVertIndices.m_p = pRes->m_pParsed ? reinterpret_cast<int*>(static_cast<char*>(pRes->m_pBWMData) + pRes->m_pParsed->offTriVertIndices) : 0;
    m_paTriMaterials.m_p = pRes->m_pParsed ? reinterpret_cast<int*>(static_cast<char*>(pRes->m_pBWMData) + pRes->m_pParsed->offTriMaterials) : 0;
    m_paTriNormals.m_p = pRes->m_pParsed ? reinterpret_cast<Vector*>(static_cast<char*>(pRes->m_pBWMData) + pRes->m_pParsed->offTriNormals) : 0;
    m_paTriPlaneD.m_p = pRes->m_pParsed ? reinterpret_cast<float*>(static_cast<char*>(pRes->m_pBWMData) + pRes->m_pParsed->offTriPlaneD) : 0;
#else
    m_bTransformBaked = pRes->m_pParsed == 0 ? 0 : static_cast<CResBWMHeader*>(pRes->m_pParsed)->meshType;
    m_headerVec[0] = pRes->m_pParsed == 0 ? Vector{0.0f, 0.0f, 0.0f} : static_cast<CResBWMHeader*>(pRes->m_pParsed)->vecA;
    m_headerVec[1] = pRes->m_pParsed ? static_cast<CResBWMHeader*>(pRes->m_pParsed)->vecB : Vector{0.0f, 0.0f, 0.0f};
    m_nVertexCount = pRes->m_pParsed == 0 ? 0 : static_cast<CResBWMHeader*>(pRes->m_pParsed)->nVertexCount;
    m_localOrigin = pRes->m_pParsed == 0 ? Vector{0.0f, 0.0f, 0.0f} : static_cast<CResBWMHeader*>(pRes->m_pParsed)->localOrigin;
    m_paVertices = pRes->m_pParsed ? reinterpret_cast<Vector*>(static_cast<char*>(pRes->m_pBWMData) + static_cast<CResBWMHeader*>(pRes->m_pParsed)->offVertices) : 0;
    m_nTriangleCount = pRes->m_pParsed ? static_cast<CResBWMHeader*>(pRes->m_pParsed)->nTriangleCount : 0;
    m_nWalkableTriangleCount = pRes->m_pParsed ? static_cast<CResBWMHeader*>(pRes->m_pParsed)->nAdjacencyCount : 0;
    m_paTriVertIndices = pRes->m_pParsed ? reinterpret_cast<int*>(static_cast<char*>(pRes->m_pBWMData) + static_cast<CResBWMHeader*>(pRes->m_pParsed)->offTriVertIndices) : 0;
    m_paTriMaterials = pRes->m_pParsed ? reinterpret_cast<int*>(static_cast<char*>(pRes->m_pBWMData) + static_cast<CResBWMHeader*>(pRes->m_pParsed)->offTriMaterials) : 0;
    m_paTriNormals = pRes->m_pParsed ? reinterpret_cast<Vector*>(static_cast<char*>(pRes->m_pBWMData) + static_cast<CResBWMHeader*>(pRes->m_pParsed)->offTriNormals) : 0;
    m_paTriPlaneD = pRes->m_pParsed ? reinterpret_cast<float*>(static_cast<char*>(pRes->m_pBWMData) + static_cast<CResBWMHeader*>(pRes->m_pParsed)->offTriPlaneD) : 0;
#endif
    return 1;
}

// Top-level mesh loader. The binary walkmesh resource is tried first (created as a binary walkmesh when
// missing), with the text walkmesh as the fallback (created as a model when missing). An existing
// binary resource is a hard failure when bForceText is set; otherwise it goes through the binary loader
// and the resource is kept. The text path releases its resource afterwards. Returns 1 when no resource
// exists, so the mesh keeps its default, or when a demand fails.
int CSWCollisionMesh::LoadMesh(int bForceText)
{
    CResRef resRef;
    GetResourceForBinaryWalkMesh(resRef);
    if (g_pExoResMan->Exists(resRef, m_resTypeBinary, static_cast<unsigned int*>(0))) {
        CRes* pRes = g_pExoResMan->GetResObject(resRef, m_resTypeBinary);
        if (pRes == 0) {
            pRes = new CResBWM();
            g_pExoResMan->SetResObject(resRef, m_resTypeBinary, pRes);
        }
        if (pRes->Demand()) {
            if (static_cast<CResBWM*>(pRes)->IsBinary()) {
                if (bForceText != 0) {
                    pRes->Release();
                    pRes->Dump(1);
                    return 0;
                }
                m_bBinaryBacked = 1;
                int result = LoadMeshBinary(static_cast<CResBWM*>(pRes));
                m_pResource = pRes;
                return result;
            }
            m_bBinaryBacked = 0;
            unsigned char* pData = static_cast<unsigned char*>(static_cast<CResBWM*>(pRes)->GetBWMDataPtr());
            int size = static_cast<CResBWM*>(pRes)->GetBWMSize();
            int result = LoadMeshText(pData, size);
            pRes->Release();
            pRes->Dump(1);
            return result;
        }
        return 1;
    }

    GetResourceForTextWalkMesh(resRef);
    if (g_pExoResMan->Exists(resRef, m_resTypeText, static_cast<unsigned int*>(0))) {
        CRes* pRes = g_pExoResMan->GetResObject(resRef, m_resTypeText);
        if (pRes == 0) {
            pRes = new CResMDL();
            g_pExoResMan->SetResObject(resRef, m_resTypeText, pRes);
        }
        if (pRes->Demand()) {
            m_bBinaryBacked = 0;
            unsigned char* pData = static_cast<unsigned char*>(static_cast<CResMDL*>(pRes)->GetMDLDataPtr());
            int size = static_cast<CResMDL*>(pRes)->GetMDLSize();
            int result = LoadMeshText(pData, size);
            pRes->Release();
            pRes->Dump(1);
            return result;
        }
    }
    return 1;
}

// Converts one placeable's text walkmesh to binary: builds the target path, ensuring a trailing
// separator on the directory name, loads the text mesh into a fresh placeable surface mesh with the
// text path forced, and re-saves it binary. Returns whether the save succeeded, or -1 when the text
// load fails; the mesh leaks on that path.
int CSWCollisionMesh::ConvertPlaceable(const CResRef& resRef, const CExoString& fileName)
{
    CExoString sOutName;
    CExoString sResRef;
    CExoString sPath;
    CSWPlaceableSurfaceMesh* pMesh;
    int result;
    resRef.CopyToString(sResRef);
    sPath = fileName;
    if (sPath.Right(1) != "\\")
        sPath = sPath + CExoString("\\");
    pMesh = new CSWPlaceableSurfaceMesh();
    pMesh->SetMesh(resRef);
    if (pMesh->LoadMesh(1) < 1)
        return -1;
    sOutName.Format(const_cast<char*>("%s%s.PWK"), sPath.CStr(), sResRef.CStr());
    result = (pMesh->SaveBinaryMesh(sOutName) != 0);
    delete pMesh;
    return result;
}

// Converts every door type in the configured range to a binary walkmesh: per type, a fresh door
// surface mesh gets the type and resref, loads the text mesh with the text path forced, has its
// normals computed and is saved under the given directory. Returns 0 as soon as a save fails,
// otherwise the last load's status, initially 1.
int CSWCollisionMesh::ConvertDoor(const CResRef& resRef, const CExoString& fileName)
{
    CExoString sOutName;
    CExoString sResRef;
    CExoString sPath;
    resRef.CopyToString(sResRef);
    sPath = fileName;
    if (sPath.Right(1) != "\\")
        sPath = sPath + CExoString("\\");
    int result = 1;
    int doorTypeMin = CSWDoorSurfaceMesh::DOOR_STATE_CLOSED;
    int doorTypeMax = CSWDoorSurfaceMesh::DOOR_STATE_OPEN2;
    for (int doorType = doorTypeMin; doorType <= doorTypeMax; doorType++) {
        CSWDoorSurfaceMesh* pMesh = new CSWDoorSurfaceMesh();
        pMesh->SetDoorType(doorType);
        pMesh->SetMesh(resRef);
        int status = pMesh->LoadMesh(1);
        if (status < 1)
            result = status;
        pMesh->ComputeMeshNormals();
        sOutName.Format(const_cast<char*>("%s%s%d.DWK"), sPath.CStr(), sResRef.CStr(), doorType);
        status = pMesh->SaveBinaryMesh(sOutName);
        delete pMesh;
        if (status == 0) {
            result = 0;
            break;
        }
    }
    return result;
}

// Converts every room of an area to a binary walkmesh: parses the area's layout, loads the room array,
// then re-saves each room's walkmesh under the given directory. Returns 0 when the layout will not
// load or any save fails, cleaning up the room array and layout on the way.
int CSWCollisionMesh::ConvertRooms(const CResRef& resRef, const CExoString& fileName)
{
    int i;
    CExoString s1;
    CExoString sPath;
    char areaName[17];
    int roomCount;
    CSWSRoom* pRooms;
    resRef.CopyToString(areaName);
    sPath = fileName;
    if (sPath.Right(1) != "\\")
        sPath = sPath + CExoString("\\");
    CLYT* pLyt = new CLYT();
    if (pLyt->LoadLayout(resRef) == 0) {
        pLyt->UnloadLayout();
        delete pLyt;
        return 0;
    }
    roomCount = pLyt->GetRoomCount();
    pRooms = CSWSArea::LoadRooms(pLyt);
    for (i = 0; i < roomCount; i++) {
        CExoString sOutName;
        CExoString sRoomName;
        pLyt->GetRoomName(i).CopyToString(sRoomName);
        sOutName.Format(const_cast<char*>("%s%s.WOK"), sPath.CStr(), sRoomName.CStr());
        if (pRooms[i].m_pSurfaceMesh->SaveBinaryMesh(sOutName) == 0) {
            delete[] pRooms;
            pLyt->UnloadLayout();
            delete pLyt;
            pLyt = 0;
            return 0;
        }
    }
    delete[] pRooms;
    pLyt->UnloadLayout();
    delete pLyt;
    pLyt = 0;
    return 1;
}

// Writes the mesh as a binary walkmesh. Refuses when the mesh is already binary-backed or the file
// already exists, writes the header with the base arrays appended behind it, then seeks home and
// rewrites the header with the array offsets patched in.
int CSWCollisionMesh::SaveBinaryMesh(const CExoString& fileName)
{
    if (m_bBinaryBacked)
        return -1;

#if KOTOR1
    FILE* pFile = _fopen("E:/Work/aspyr/KOTOR_Android/GooglePlay/app/src/main/cpp/src/game/servercore/swcollisionmesh.cpp",
                         "SaveBinaryMesh", 589, fileName.CStr(), "r");
#else
    FILE* pFile = fopen(fileName.CStr(), "r");
#endif
    if (pFile != 0) {
        CExoString s;
        s.Format(const_cast<char*>("ERROR: opening a Binary walkmesh file for writeing that already exists (File: %s)"),
                 fileName.CStr());
        fclose(pFile);
        return -1;
    }

#if KOTOR1
    pFile = _fopen("E:/Work/aspyr/KOTOR_Android/GooglePlay/app/src/main/cpp/src/game/servercore/swcollisionmesh.cpp",
                   "SaveBinaryMesh", 599, fileName.CStr(), "wb+");
#else
    pFile = fopen(fileName.CStr(), "wb+");
#endif
    if (pFile == 0)
        return 0;

    CResBWMHeader header = {};
    __strncpy_chk2(header.magic, "BWM V1.0", 8, sizeof(header.magic), sizeof("BWM V1.0"));
    header.meshType = m_bTransformBaked;
    header.vecA = m_headerVec[0];
    header.vecB = m_headerVec[1];
    header.localOrigin = m_localOrigin;
    header.nVertexCount = m_nVertexCount;
    header.nTriangleCount = m_nTriangleCount;
    header.nAdjacencyCount = m_nWalkableTriangleCount;
    fwrite(&header, sizeof(header), 1, pFile);
    header.offVertices = ftell(pFile);
    fwrite(m_paVertices, sizeof(Vector), m_nVertexCount, pFile);
    header.offTriVertIndices = ftell(pFile);
    fwrite(m_paTriVertIndices, sizeof(int), m_nTriangleCount * 3, pFile);
    header.offTriMaterials = ftell(pFile);
    fwrite(m_paTriMaterials, sizeof(int), m_nTriangleCount, pFile);
    header.offTriNormals = ftell(pFile);
    fwrite(m_paTriNormals, sizeof(Vector), m_nTriangleCount, pFile);
    header.offTriPlaneD = ftell(pFile);
    fwrite(m_paTriPlaneD, sizeof(float), m_nTriangleCount, pFile);
    fseek(pFile, 0, SEEK_SET);
    fwrite(&header, sizeof(header), 1, pFile);
    fclose(pFile);
    return 1;
}

// Reads one text line into out, stopping at maxLen - 1, a newline, or the end of the data. Returns 0
// when the line does not fit.
int CSWCollisionMesh::LoadMeshString(unsigned char** ppData, unsigned int* pRemaining,
                                     unsigned char* out, unsigned int maxLen)
{
    if (*pRemaining == 0)
        return 0;
#if KOTOR1
    unsigned int j = static_cast<unsigned int>(-1);
    do {
        j++;
        out[j] = *(*ppData)++;
        --*pRemaining;
    } while (j < maxLen - 1 && out[j] != '\n' && out[j] != '\r' && *pRemaining != 0);
#ifdef K2_FIX_ENGINE_BUGS
    if (out[j] == '\r' && *pRemaining != 0 && **ppData == '\n') {
        ++*ppData;
        --*pRemaining;
    }
#else
    if (out[j] == '\r' && **ppData == '\n')
        ++*ppData;
#endif
#else
    unsigned int i = 0;
    unsigned int j;
    do {
        j = i;
        out[j] = *(*ppData)++;
        --*pRemaining;
        if (j == maxLen - 1) break;
        if (*pRemaining == 0) break;
        i = j + 1;
    } while (out[j] != '\n');
#endif
    if (j >= maxLen)
        return 0;
    out[j] = 0;
    return 1;
}

#if KOTOR1
// One vertex of the aligned-pointer array, the misaligned case read first through a byte copy.
static inline Vector ReadMeshVertex(const CAlignedPtr<Vector>& arr, int n)
{
    const Vector* p = arr.m_p + n;
    if (!arr.m_bAligned) {
        Vector t;
        __builtin_memcpy(&t, reinterpret_cast<const char*>(p), sizeof(Vector));
        return t;
    }
    return *p;
}
#endif

// Computes the mesh's four local-space footprint corners, with z pinned to the minimum, then
// transforms each one to world space. Returns 0 when the vertex array is null, in which case the
// outputs are untouched; an empty mesh still writes and transforms the zeroed corners and returns 0.
int CSWCollisionMesh::GetMeshOutline(Vector& a, Vector& b, Vector& c, Vector& d)
{
    if (m_paVertices == 0)
        return 0;
    int bSet = 0;
    Vector vMin;
    Vector vMax;
    for (int i = 0; i < m_nVertexCount; i++) {
        Vector v;
#if KOTOR1
        v = ReadMeshVertex(m_paVertices, i);
#else
        v = m_paVertices[i];
#endif
        if (bSet == 0) {
            vMin.x = v.x;
            vMin.y = v.y;
            vMin.z = v.z;
            vMax = v;
            bSet = 1;
        } else {
            if (v.x > vMax.x) vMax.x = v.x;
            if (v.x < vMin.x) vMin.x = v.x;
            if (v.y > vMax.y) vMax.y = v.y;
            if (v.y < vMin.y) vMin.y = v.y;
            if (v.z > vMax.z) vMax.z = v.z;
            if (v.z < vMin.z) vMin.z = v.z;
        }
    }
    a = vMin;
    a.y = vMax.y;
    a.z = vMin.z;
    b = vMin;
    b.z = vMin.z;
    c = vMax;
    c.y = vMin.y;
    c.z = vMin.z;
    d = vMax;
    d.z = vMin.z;
    a = LocalToWorld(a);
    b = LocalToWorld(b);
    c = LocalToWorld(c);
    d = LocalToWorld(d);
    return bSet;
}

// Computes the world-space bounding box of the mesh; returns 0 when the mesh has no vertices.
int CSWCollisionMesh::GetMeshBoundingBox(Vector& outMin, Vector& outMax)
{
    if (m_paVertices == 0)
        return 0;
    int bSet = 0;
    Vector v;
    for (int i = 0; i < m_nVertexCount; i++) {
#if KOTOR1
        v = LocalToWorld(m_paVertices.Get(i));
#else
        v = LocalToWorld(m_paVertices[i]);
#endif
        if (bSet == 0) {
            outMax = v;
            outMin = v;
            bSet = 1;
        } else {
            if (v.x > outMax.x) outMax.x = v.x;
            if (v.x < outMin.x) outMin.x = v.x;
            if (v.y > outMax.y) outMax.y = v.y;
            if (v.y < outMin.y) outMin.y = v.y;
            if (v.z > outMax.z) outMax.z = v.z;
            if (v.z < outMin.z) outMin.z = v.z;
        }
    }
    return bSet;
}

// Walks the mesh for the polygons the line from a to b crosses, skipping the walkable ones: returns 1
// when the line is clear, or 0 after filling pInfo with the hit.
int CSWCollisionMesh::NoNonWalkPolys(const Vector& a, const Vector& b, float c, float d, float e,
                                     CWalkHitInfo* pInfo)
{
    Vector vLocalStart = WorldToLocal(a);
    Vector vLocalEnd = WorldToLocal(b);
    float fBottom;
    float fTop;
    Vector vMin, vMax;
    if (m_bTransformBaked)
        fBottom = c;
    else
        fBottom = c - m_translation.z - m_localOrigin.z;
    if (m_bTransformBaked)
        fTop = d;
    else
        fTop = d - m_translation.z - m_localOrigin.z;
    if (vLocalEnd.x == vLocalStart.x && vLocalEnd.y == vLocalStart.y)
        return 1;

    Vector avCorridor[4];
    Vector vIntersection;
    Vector vMove(vLocalEnd.x - vLocalStart.x, vLocalEnd.y - vLocalStart.y, 0.0f);
    float fLength = magnitude(vMove);
    Vector vDirection;
    vDirection = normalize(vMove);
    Vector vSide(vDirection.y, -vDirection.x, 0.0f);
    Vector vReach = vDirection * e;
    Vector vOffset(-vReach.y, vReach.x, 0.0f);
    avCorridor[0] = vLocalStart + vOffset;
    Vector vReachEnd = vLocalEnd + vReach;
    avCorridor[1] = vReachEnd + vOffset;
    avCorridor[2] = vLocalEnd + vReach - vOffset;
    avCorridor[3] = vLocalStart - vOffset;
    float fWidth = e + e;
    int nCorner;
    if (vLocalEnd.x >= vLocalStart.x)
        nCorner = (vLocalEnd.y < vLocalStart.y) ? 0 : 1;
    else
        nCorner = (vLocalEnd.y < vLocalStart.y) ? 3 : 2;
    vMin.x = avCorridor[(nCorner + 3) % 4].x - 0.01f;
    vMin.y = avCorridor[(nCorner + 2) % 4].y - 0.01f;
    vMax.x = avCorridor[(nCorner + 1) % 4].x + 0.01f;
    vMax.y = avCorridor[nCorner % 4].y + 0.01f;
    avCorridor[1] = avCorridor[1] + normalize(avCorridor[0] - avCorridor[1]) * e;
    avCorridor[2] = avCorridor[2] + normalize(avCorridor[3] - avCorridor[2]) * e;

    Vector avTriangle[3];
    int abTestEdge[3];
    int abOutside[3];
    int bVertexHit = 0;
    int bHit = 0;
    Vector vClosestHit;
    Vector vFirst;
    Vector vSecond;
    int nHitFace K2_UNSET;
    int nHitEdge K2_UNSET;
    float fClosest = 3.402823466e+38f;  // FLT_MAX
    int nMaterialMask = GetWalkCheckMaterialMask();
    for (int nFace = m_nWalkableTriangleCount; nFace < m_nTriangleCount; ++nFace)
    {
        int i;
        int nIndex = nFace * 3;
        for (i = 0; i < 3; ++i)
        {
#if KOTOR1  // K1 reads the mesh through the aligned-array accessors
            int nVertex = m_paTriVertIndices.Get(nIndex + i);
#else
            int nVertex = m_paTriVertIndices[nIndex + i];
#endif
            if (nVertex >= 0)
#if KOTOR1
                avTriangle[i] = m_paVertices.Get(nVertex);
#else
                avTriangle[i] = m_paVertices[nVertex];
#endif
        }
        if (!(fBottom <= fTop) ||
            !((1 << m_paTriMaterials[nFace]) & nMaterialMask) ||
            !(avTriangle[0].z <= fTop || avTriangle[1].z <= fTop || avTriangle[2].z <= fTop) ||
            !(avTriangle[0].z >= fBottom || avTriangle[1].z >= fBottom || avTriangle[2].z >= fBottom) ||
            !(avTriangle[0].x <= vMax.x || avTriangle[1].x <= vMax.x || avTriangle[2].x <= vMax.x) ||
            !(avTriangle[0].y <= vMax.y || avTriangle[1].y <= vMax.y || avTriangle[2].y <= vMax.y) ||
            !(avTriangle[0].x >= vMin.x || avTriangle[1].x >= vMin.x || avTriangle[2].x >= vMin.x) ||
            !(avTriangle[0].y >= vMin.y || avTriangle[1].y >= vMin.y || avTriangle[2].y >= vMin.y))
            continue;

        abTestEdge[0] = 1;
        abTestEdge[1] = 1;
        abTestEdge[2] = 1;
        for (i = 0; i < 3; ++i)
        {
            vFirst = avTriangle[i];
            Vector vDelta = vFirst - avCorridor[0];
            float fAlong = dot(vDelta, vDirection);
            if (fAlong <= fLength && fAlong >= 0.0f)
            {
                float fAcross = dot(vDelta, vSide);
                if (fAcross <= fWidth && fAcross >= 0.0f)
                {
                    abOutside[i] = 0;
                    if (vFirst.z >= fBottom && vFirst.z <= fTop)
                    {
                        if (pInfo == 0)
                            return 0;
                        Vector vToFirst = vFirst - vLocalStart;
                        float fDistance = dot(vToFirst, vDirection);
                        if (fDistance < fClosest)
                        {
                            fClosest = fDistance;
                            bHit = 1;
                            bVertexHit = 1;
                            vClosestHit = vFirst;
                            nHitFace = nFace;
                            nHitEdge = i;
                        }
                    }
                }
                else
                {
                    abOutside[i] = 1;
                }
            }
            else
            {
                Vector vEndDelta = vFirst - vLocalEnd;
                if (dot(vEndDelta, vEndDelta) <= e * e)
                {
                    abOutside[i] = 0;
                    if (vFirst.z >= fBottom && vFirst.z <= fTop)
                    {
                        if (pInfo == 0)
                            return 0;
                        Vector vToFirst = vFirst - vLocalStart;
                        float fDistance = dot(vToFirst, vDirection);
                        if (fDistance < fClosest)
                        {
                            fClosest = fDistance;
                            bHit = 1;
                            bVertexHit = 1;
                            vClosestHit = vFirst;
                            nHitFace = nFace;
                            nHitEdge = i;
                        }
                    }
                }
                else
                {
                    abOutside[i] = 1;
                }
            }
        }
        // An edge with both ends inside the corridor cannot cross its outline.
        if (!abOutside[0] && !abOutside[1])
            abTestEdge[0] = 0;
        if (!abOutside[1] && !abOutside[2])
            abTestEdge[1] = 0;
        if (!abOutside[2] && !abOutside[0])
            abTestEdge[2] = 0;

        for (i = 0; i < 3; ++i)
        {
            vFirst = avTriangle[i];
            vSecond = avTriangle[(i + 1) % 3];
            if (abTestEdge[i] == 1)
            {
                for (int j = 0; j < 4; ++j)
                {
                    if (j == 1)
                        continue;
                    if (IntersectLineSegments2d(vFirst, vSecond, avCorridor[j], avCorridor[(j + 1) % 4],
                                                vIntersection) == 1)
                    {
                        if (pInfo == 0)
                            return 0;
                        Vector vToIntersection(vIntersection.x - vLocalStart.x, vIntersection.y - vLocalStart.y,
                                               vIntersection.z - vLocalStart.z);
                        float fDistance = dot(vToIntersection, vDirection);
                        if (fDistance < fClosest)
                        {
                            bHit = 1;
                            bVertexHit = 0;
                            vClosestHit = vIntersection;
                            nHitFace = nFace;
                            nHitEdge = i;
                            fClosest = fDistance;
                        }
                    }
                }
                Vector vIntersection1;
                Vector vIntersection2;
                Vector vCircleFirst = vFirst;
                vCircleFirst.z = 0.0f;
                Vector vCircleSecond = vSecond;
                vCircleSecond.z = 0.0f;
                Vector vCircleCenter = vLocalEnd;
                vCircleCenter.z = 0.0f;
                int nIntersections = IntersectCircle2d(vCircleCenter, e + 0.001f, vCircleFirst, vCircleSecond,
                                                       vIntersection1, vIntersection2, pInfo != 0);
                if (pInfo != 0)
                {
                    switch (nIntersections)
                    {
                        case 2:
                        {
                            Vector vToIntersection(vIntersection2.x - vLocalStart.x,
                                                   vIntersection2.y - vLocalStart.y,
                                                   vIntersection2.z - vLocalStart.z);
                            float fDistance = dot(vToIntersection, vDirection);
                            if (fDistance >= 0.0f && fDistance < fClosest)
                            {
                                fClosest = fDistance;
                                vClosestHit = vIntersection2;
                                nHitFace = nFace;
                                bHit = 1;
                                bVertexHit = 0;
                                nHitEdge = i % 3;
                            }
                        }
                        // fall through
                        case 1:
                        {
                            Vector vToIntersection(vIntersection1.x - vLocalStart.x,
                                                   vIntersection1.y - vLocalStart.y,
                                                   vIntersection1.z - vLocalStart.z);
                            float fDistance = dot(vToIntersection, vDirection);
                            if (fDistance >= 0.0f && fDistance < fClosest)
                            {
                                fClosest = fDistance;
                                bHit = 1;
                                bVertexHit = 0;
                                vClosestHit = vIntersection1;
                                nHitFace = nFace;
                                nHitEdge = i % 3;
                            }
                        }
                    }
                }
                else if (nIntersections > 0)
                    return 0;
            }
        }
        // Whether the start point is inside the projected triangle.
        Vector vPerpendicular;
        Vector vEdge = avTriangle[1] - avTriangle[0];
        vPerpendicular = cross(zaxis, avTriangle[0] - vLocalStart);
        if (!(dot(vEdge, vPerpendicular) >= 0.0f))
            continue;
        vEdge = avTriangle[2] - avTriangle[1];
        vPerpendicular = cross(zaxis, avTriangle[1] - vLocalStart);
        if (!(dot(vEdge, vPerpendicular) >= 0.0f))
            continue;
        vEdge = avTriangle[0] - avTriangle[2];
        vPerpendicular = cross(zaxis, avTriangle[2] - vLocalStart);
        if (!(dot(vEdge, vPerpendicular) >= 0.0f))
            continue;
        if (pInfo != 0)
        {
            pInfo->m_hitType = 2;
            pInfo->m_hitSubType = 3;
        }
        return 0;
    }
    if (pInfo == 0 || bHit != 1)
        return 1;
    int nIndex = nHitFace * 3;
    int k = 0;
    while (k < 3)
    {
#if KOTOR1  // K1 reads the mesh through the aligned-array accessors
        int nVertex = m_paTriVertIndices.Get(nIndex + k);
#else
        int nVertex = m_paTriVertIndices[nIndex + k];
#endif
        if (nVertex >= 0)
#if KOTOR1
            avTriangle[k] = m_paVertices.Get(nVertex);
#else
            avTriangle[k] = m_paVertices[nVertex];
#endif
        ++k;
    }
    vFirst = avTriangle[nHitEdge];
    vSecond = avTriangle[(nHitEdge + 1) % 3];
    Vector vThird = avTriangle[(nHitEdge + 2) % 3];
    int bVertical = (vFirst.x == vSecond.x && vFirst.y == vSecond.y && vFirst.z != vSecond.z) || bVertexHit;
    if (bVertical)
    {
        Vector vToHit = vClosestHit - vLocalStart;
        float fDistance = dot(vToHit, vDirection) + 0.001f;
        Vector vNormal = normalize(normalize(cross(zaxis, vFirst - vSecond)) + normalize(cross(zaxis, vThird - vFirst)));
        Vector vCorrection = vDirection * (fDistance - e);
#if KOTOR1  // K1 reads the mesh through the aligned-array accessors
        Vector vFaceNormal = m_paTriNormals.Get(nHitFace);
#else
        Vector vFaceNormal = m_paTriNormals[nHitFace];
#endif
        if (dot(zaxis, vFaceNormal) <= 0.0f && dot(vNormal, vFaceNormal) < 0.0f)
            vNormal = -vNormal;
        Vector vPosition = LocalToWorld(vCorrection + vLocalStart);
        Vector vWorldNormal = NormalLocalToWorld(vNormal);
        Vector vHit = LocalToWorld(vClosestHit);
        pInfo->SetHitInfo(1, vPosition, vWorldNormal, vHit, vHit, 2, vFaceNormal);
        return 0;
    }
    else
    {
        Vector vRayStart(vLocalStart.x, vLocalStart.y, 0.0f);
        Vector vRayEnd(vLocalEnd.x, vLocalEnd.y, 0.0f);
        Vector vEdgeDirection = normalize(Vector(vFirst.x, vFirst.y, 0.0f) - Vector(vSecond.x, vSecond.y, 0.0f));
        Vector vNormal(-vEdgeDirection.y, vEdgeDirection.x, 0.0f);
        float fEndAcross = dot(vNormal, vLocalEnd);
        float fEndAlong = dot(vEdgeDirection, vLocalEnd);
        float fStartAcross = vNormal.x * vLocalStart.x + vNormal.y * vLocalStart.y + vNormal.z * vLocalStart.z;
        float fStartAlong = dot(vEdgeDirection, vLocalStart);
        float fShear = (fEndAlong - fStartAlong) / (fEndAcross - fStartAcross) * e;
        float fRadiusSquared = e * e;
        float fAdjustment = __builtin_sqrtf(fShear * fShear + fRadiusSquared) + 0.03f;
        Vector vEdgeStart(vFirst.x, vFirst.y, 0.0f);
        Vector vEdgeEnd(vSecond.x, vSecond.y, 0.0f);
        Vector vCross = cross(vRayEnd - vRayStart, vEdgeEnd - vEdgeStart);
        if (vCross.x == 0.0f && vCross.y == 0.0f && vCross.z == 0.0f)
        {
            vClosestHit = vLocalStart;
            Vector vPosition = LocalToWorld(vLocalStart);
#if KOTOR1  // K1 reads the mesh through the aligned-array accessors
            Vector vWorldNormal = NormalLocalToWorld(m_paTriNormals.Get(nHitFace));
#else
            Vector vWorldNormal = NormalLocalToWorld(m_paTriNormals[nHitFace]);
#endif
#if KOTOR1  // K1 reads the mesh through the aligned-array accessors
            pInfo->SetHitInfo(1, vPosition, vWorldNormal, vPosition, vPosition, 2, m_paTriNormals.Get(nHitFace));
#else
            pInfo->SetHitInfo(1, vPosition, vWorldNormal, vPosition, vPosition, 2, m_paTriNormals[nHitFace]);
#endif
            return 0;
        }
        DistanceBetweenLines(vRayStart, vRayEnd - vRayStart, vEdgeStart, vEdgeEnd - vEdgeStart, &vClosestHit, 0);
        Vector vAdjusted = vClosestHit + normalize(vLocalStart - vLocalEnd) * fAdjustment;
        vAdjusted.z = vLocalStart.z;
        Vector vTotalMove = vLocalEnd - vLocalStart;
        Vector vAdjustedDistance = vAdjusted - vLocalStart;
        float fMoveSquared = dot(vTotalMove, vTotalMove);
        float fAdjustedSquared = dot(vAdjustedDistance, vAdjustedDistance);
        if (fAdjustedSquared > fMoveSquared)
        {
            vEdgeDirection = -vEdgeDirection;
            Vector vPerpendicular(-vEdgeDirection.y, vEdgeDirection.x, 0.0f);
            float fEndAcross = dot(vPerpendicular, vLocalEnd);
            float fEndAlong = dot(vEdgeDirection, vLocalEnd);
            float fStartAcross = dot(vPerpendicular, vLocalStart);
            float fStartAlong = dot(vEdgeDirection, vLocalStart);
            fShear = (fEndAlong - fStartAlong) / (fEndAcross - fStartAcross) * e + 0.03f;
            float fAdjustment = __builtin_sqrtf(fShear * fShear + fRadiusSquared);
            vAdjusted = vClosestHit + normalize(vLocalStart - vLocalEnd) * fAdjustment;
            vAdjustedDistance = vAdjusted - vLocalStart;  // sic: never read
        }
        float fDeltaZ = vLocalStart.z - vLocalEnd.z;
        vAdjusted.z = fDeltaZ * fAdjustedSquared / fMoveSquared + vLocalStart.z;
        vAdjustedDistance = vAdjusted - vLocalStart;  // sic: never read
        if (vFirst.x == vSecond.x && vFirst.y == vSecond.y)
        {
            Vector vPosition = LocalToWorld(vAdjusted);
#if KOTOR1
            Vector vWorldNormal = NormalLocalToWorld(m_paTriNormals.Get(nHitFace));
#else
            Vector vWorldNormal = NormalLocalToWorld(m_paTriNormals[nHitFace]);
#endif
            Vector vVertex1 = LocalToWorld(vFirst);
            Vector vVertex2 = LocalToWorld(vSecond);
#if KOTOR1
            pInfo->SetHitInfo(1, vPosition, vWorldNormal, vVertex1, vVertex2, 2, m_paTriNormals.Get(nHitFace));
#else
            pInfo->SetHitInfo(1, vPosition, vWorldNormal, vVertex1, vVertex2, 2, m_paTriNormals[nHitFace]);
#endif
        }
        else
        {
            pInfo->SetHitInfo(1, LocalToWorld(vAdjusted), NormalLocalToWorld(vNormal), LocalToWorld(vFirst),
#if KOTOR1  // K1 reads the mesh through the aligned-array accessors
                              LocalToWorld(vSecond), 1, m_paTriNormals.Get(nHitFace));
#else
                              LocalToWorld(vSecond), 1, m_paTriNormals[nHitFace]);
#endif
        }
        return 0;
    }
}

void CSWCollisionMesh::GetResourceForBinaryWalkMesh(CResRef& out)
{
    out = m_resRef;
}

void CSWCollisionMesh::GetResourceForTextWalkMesh(CResRef& out)
{
    out = m_resRef;
}

float CSWCollisionMesh::ZWorldToZLocal(float worldZ)
{
    if (m_bTransformBaked)
        return worldZ;
    return worldZ - m_translation.z - m_localOrigin.z;
}

float CSWCollisionMesh::ZLocalToZWorld(float localZ)
{
    if (m_bTransformBaked)
        return localZ;
    float sum = localZ + m_localOrigin.z;
    return m_translation.z + sum;
}

// Initialises the mesh's identity transform, its resource types and its empty array state.
CSWCollisionMesh::CSWCollisionMesh(unsigned short resTypeText, unsigned short resTypeBinary)
    : m_resRef()
{
    m_resTypeBinary = resTypeBinary;
    m_resTypeText = resTypeText;
    m_bBinaryBacked = 0;

    m_bTransformBaked = 0;

    m_pResource = 0;

    m_nVertexCount = 0;
    m_paVertices = 0;
    m_nTriangleCount = 0;
    m_nWalkableTriangleCount = 0;
    m_paTriVertIndices = 0;
    m_paTriMaterials = 0;
    m_paTriNormals = 0;
    m_paTriPlaneD = 0;
}

CSWCollisionMesh::~CSWCollisionMesh()
{
    if (m_bBinaryBacked != 0) {
        m_paVertices = 0;
        m_paTriVertIndices = 0;
        m_paTriMaterials = 0;
#if KOTOR1
        m_paTriPlaneD = 0;
        m_paTriNormals = 0;
#else
        m_paTriNormals = 0;
        m_paTriPlaneD = 0;
#endif
        m_pResource->Release();
        if (!g_pExoResMan->ReleaseResObject(m_pResource) && m_pResource) {
            delete m_pResource;
        }
        m_pResource = 0;
    } else {
#if KOTOR1
        m_paVertices.Delete();
        m_paTriVertIndices.Delete();
        m_paTriMaterials.Delete();
        m_paTriNormals.Delete();
        m_paTriPlaneD.Delete();
#else
        delete[] m_paVertices;
        m_paVertices = 0;
        delete[] m_paTriVertIndices;
        m_paTriVertIndices = 0;
        delete[] m_paTriMaterials;
        m_paTriMaterials = 0;
        // An engine bug, reproduced. It is allocated with array new in SetTriangleCount but freed
        // with a plain delete here.
        delete m_paTriNormals;
        m_paTriNormals = 0;
        delete m_paTriPlaneD;
        m_paTriPlaneD = 0;
#endif
    }
}

// Allocates the vertex array; Vector's own default constructor zeroes the new storage.
void CSWCollisionMesh::SetVertexCount(int n)
{
    m_nVertexCount = n;
    m_paVertices = new Vector[n];
}

// Allocates the per-triangle arrays, one normal per triangle.
void CSWCollisionMesh::SetTriangleCount(int n)
{
    m_nTriangleCount = n;
    if (m_bBinaryBacked == 0) {
        m_paTriVertIndices = new int[n * 3];
        m_paTriMaterials = new int[n];
        m_paTriPlaneD = new float[n];
        m_paTriNormals = new Vector[n];
    }
}

void CSWCollisionMesh::GetTriangleVertices(int triangle, int* a, int* b, int* c)
{
    if (triangle < m_nTriangleCount) {
#if KOTOR1
        unsigned int base = triangle * 3;
        *a = m_paTriVertIndices[static_cast<int>(base)];
        *b = m_paTriVertIndices[static_cast<int>(base + 1)];
        *c = m_paTriVertIndices[static_cast<int>(base + 2)];
#else
        *a = m_paTriVertIndices[triangle * 3];
        *b = m_paTriVertIndices[triangle * 3 + 1];
        *c = m_paTriVertIndices[triangle * 3 + 2];
#endif
    }
}

// Version of GetVertex taking a Vector out-parameter.
void CSWCollisionMesh::GetVertex(int idx, Vector* out)
{
    if (m_paVertices && idx < m_nVertexCount) {
#if KOTOR1
        *out = LocalToWorld(m_paVertices.Get(idx));
#else
        *out = LocalToWorld(m_paVertices[idx]);
#endif
    }
}

void CSWCollisionMesh::GetVertex(int idx, float* x, float* y, float* z)
{
    if (m_paVertices && idx < m_nVertexCount) {
#if KOTOR1
        Vector v = LocalToWorld(m_paVertices.Get(idx));
#else
        Vector v = LocalToWorld(m_paVertices[idx]);
#endif
        *x = v.x;
        *y = v.y;
        *z = v.z;
    }
}

// Rotates (v + m_localOrigin) by the mesh's quaternion, then adds m_translation. When the transform is
// baked, or already applied to the vertices, v passes through unchanged.
Vector CSWCollisionMesh::LocalToWorld(const Vector& v)
{
    if (m_bTransformBaked)
        return v;

    Vector p = { v.x + m_localOrigin.x, v.y + m_localOrigin.y, v.z + m_localOrigin.z };
    if (quaternionidentityoptimization == 0 || (m_rotation.w != 1.0f && m_rotation.w != -1.0f)) {
        float w = m_rotation.w, x = m_rotation.x, y = m_rotation.y, z = m_rotation.z;
        float xx = x * x, yy = y * y, zz = z * z;
        float xy = x * y, xz = x * z, wx = w * x;
        float yz = y * z, wy = w * y, wz = w * z;
        Vector r;
        r.x = p.x * (1.0f - ((yy + zz) + (yy + zz))) + p.y * ((xy - wz) + (xy - wz)) + p.z * ((xz + wy) + (xz + wy));
        r.y = p.x * ((xy + wz) + (xy + wz)) + p.y * (1.0f - ((xx + zz) + (xx + zz))) + p.z * ((yz - wx) + (yz - wx));
        r.z = p.x * ((xz - wy) + (xz - wy)) + p.y * ((yz + wx) + (yz + wx)) + p.z * (1.0f - ((xx + yy) + (xx + yy)));
        p = r;
    }
    p.x += m_translation.x;
    p.y += m_translation.y;
    p.z += m_translation.z;
    return p;
}

// The inverse of LocalToWorld. It subtracts the translation, rotates by the conjugate quaternion
// (the transposed rotation), then subtracts the local origin.
static inline __attribute__((always_inline)) Vector RotateVector(const Vector& v, const Quaternion& q)
{
    if (quaternionidentityoptimization != 0 && (q.w == 1.0f || q.w == -1.0f))
        return v;
    float x = q.x, y = q.y, z = q.z, w = q.w;
    float xx = x * x, yy = y * y, zz = z * z;
    float xy = x * y, xz = x * z, wx = x * w;
    float yz = y * z, wy = y * w;
    float wz = z * w;
    return Vector(
        v.x * (1.0f - ((yy + zz) + (yy + zz))) + v.y * ((xy - wz) + (xy - wz)) + v.z * ((xz + wy) + (xz + wy)),
        v.x * ((xy + wz) + (xy + wz)) + v.y * (1.0f - ((xx + zz) + (xx + zz))) + v.z * ((yz - wx) + (yz - wx)),
        v.x * ((xz - wy) + (xz - wy)) + v.y * ((yz + wx) + (yz + wx)) + v.z * (1.0f - ((xx + yy) + (xx + yy))));
}

Vector CSWCollisionMesh::WorldToLocal(const Vector& v)
{
    if (m_bTransformBaked)
        return v;

    Quaternion q = -m_rotation;
    Vector p = { v.x - m_translation.x, v.y - m_translation.y, v.z - m_translation.z };
    Vector vRot = RotateVector(p, q);
    Vector vLocal = { vRot.x - m_localOrigin.x, vRot.y - m_localOrigin.y, vRot.z - m_localOrigin.z };
    return vLocal;
}

// The same rotation as LocalToWorld without the translation, since normals rotate but do not move.
Vector CSWCollisionMesh::NormalLocalToWorld(const Vector& v)
{
    if (m_bTransformBaked)
        return v;

    float w = m_rotation.w;
    if (quaternionidentityoptimization != 0 && (w == 1.0f || w == -1.0f))
        return v;

    float x = m_rotation.x, y = m_rotation.y, z = m_rotation.z;
    float xx = x * x, yy = y * y, zz = z * z;
    float xy = x * y, xz = x * z, wx = w * x;
    float yz = y * z, wy = w * y, wz = w * z;
    Vector r;
    r.x = v.x * (1.0f - ((yy + zz) + (yy + zz))) + v.y * ((xy - wz) + (xy - wz)) + ((xz + wy) + (xz + wy)) * v.z;
    r.y = v.x * ((xy + wz) + (xy + wz)) + v.y * (1.0f - ((xx + zz) + (xx + zz))) + ((yz - wx) + (yz - wx)) * v.z;
    r.z = v.x * ((xz - wy) + (xz - wy)) + v.y * ((yz + wx) + (yz + wx)) + (1.0f - ((xx + yy) + (xx + yy))) * v.z;
    return r;
}

// The inverse of NormalLocalToWorld, rotating by the conjugate quaternion only.
Vector CSWCollisionMesh::NormalWorldToLocal(const Vector& v)
{
    if (m_bTransformBaked)
        return v;

    Quaternion q = -m_rotation;
    float w = q.w;
    if (quaternionidentityoptimization != 0 && (w == 1.0f || w == -1.0f))
        return v;

    float x = q.x, y = q.y, z = q.z;
    float nw = w;
    float xx = x * x, yy = y * y, zz = z * z;
    float xy = x * y, xz = x * z, wx = x * nw;
    float yz = y * z, wy = y * nw, wz = z * nw;
    Vector r;
    float tx = v.x * (1.0f - ((yy + zz) + (yy + zz))) + v.y * ((xy - wz) + (xy - wz));
    r.x = ((xz + wy) + (xz + wy)) * v.z + tx;
    float ty = v.x * ((xy + wz) + (xy + wz)) + v.y * (1.0f - ((xx + zz) + (xx + zz)));
    r.y = ((yz - wx) + (yz - wx)) * v.z + ty;
    float tz = v.x * ((xz - wy) + (xz - wy)) + v.y * ((yz + wx) + (yz + wx));
    r.z = (1.0f - ((xx + yy) + (xx + yy))) * v.z + tz;
    return r;
}

#if KOTOR1
// One vertex stored through the aligned-pointer array, which is taken by value.
static inline void WriteMeshVertex(CAlignedPtr<Vector> paVertices, int nVertex, const Vector& v)
{
    paVertices.SetPlain(nVertex, v);
}
#endif

// Bakes the transform into the vertices: records the offset, then adds the local origin and the
// translation to every vertex. The loop pragma keeps the body from being vectorised with runtime
// alias checks.
void CSWCollisionMesh::TransformToWorld(const Vector& offset)
{
    int i;
    if (m_bBinaryBacked == 0) {
        m_translation = offset;
        m_bTransformBaked = 1;
#pragma clang loop vectorize(disable) interleave(disable)
        for (i = 0; i < m_nVertexCount; i++)
#if KOTOR1
            WriteMeshVertex(m_paVertices, i, m_paVertices.Get(i) + m_localOrigin + m_translation);
#else
            m_paVertices[i] = m_paVertices[i] + m_localOrigin + m_translation;
#endif
    }
}

// Computes each triangle's normal and plane distance, plus the plane-D table the edge tests use.
void CSWCollisionMesh::ComputeMeshNormals()
{
    int tri;
    if (m_bBinaryBacked == 0) {
        unsigned int idx3 = 0;
        for (tri = 0; tri < m_nTriangleCount; tri++) {
#if KOTOR1
            Vector a = m_paVertices.Get(m_paTriVertIndices[3 * tri]);
            Vector b = m_paVertices.Get(m_paTriVertIndices[3 * tri + 1]);
            Vector c = m_paVertices.Get(m_paTriVertIndices[3 * tri + 2]);
            Vector n = NormalOf(a, b, c);
            m_paTriNormals.SetPlain(tri, n);
            m_paTriPlaneD.SetPlain(tri, -(n.x * a.x + n.y * a.y + n.z * a.z));
#else
            Vector a = m_paVertices[m_paTriVertIndices[idx3]];
            Vector b = m_paVertices[m_paTriVertIndices[idx3 + 1]];
            Vector c = m_paVertices[m_paTriVertIndices[idx3 + 2]];
            Vector n = NormalOf(a, b, c);
            m_paTriNormals[tri] = n;
            idx3 += 3;
            m_paTriPlaneD[tri] = -(n.x * a.x + n.y * a.y + n.z * a.z);
#endif
        }
    }
}

// The release build's debug-draw entry point draws nothing, and reports the walkable material mask
// instead.
void CSWCollisionMesh::RenderMesh(int flag, unsigned int color1, unsigned int color2)
{
    K2_UNUSED(flag); K2_UNUSED(color1); K2_UNUSED(color2);
    Vector v0, v1, v2;
    GetWalkableMaterialMask();
    if (m_nTriangleCount == 0)
        return;
    for (int i = 0; i < m_nTriangleCount; i++) {
        int n0 = m_paTriVertIndices[i * 3];
        int n1 = m_paTriVertIndices[i * 3 + 1];
        int n2 = m_paTriVertIndices[i * 3 + 2];
        if (n0 != -1 && n1 != -1 && n2 != -1) {
            GetVertex(n0, &v0);
            GetVertex(n1, &v1);
            GetVertex(n2, &v2);
        }
    }
}

// The three walkmesh-conversion console commands. Each splits its argument on the first space into a
// resref and a file name, and hands both to the matching converter.
//
// The success literal is spelled "SUSSESS". That is the engine's own typo, and it is a distinct
// string from every other success literal in the engine.
const char* ConvertDoor(char* pszArgs)
{
    CExoString resRefName;
    CExoString fileName(pszArgs);

    int nSpace = fileName.Find(' ', 0);
    resRefName = fileName.Left(nSpace);

    fileName = fileName.Right(fileName.GetLength() - nSpace - 1);

    return CSWCollisionMesh::ConvertDoor(CResRef(resRefName), fileName) == 1 ? "SUSSESS" : "FAILURE";
}

const char* ConvertPlaceable(char* pszArgs)
{
    CExoString resRefName;
    CExoString fileName(pszArgs);

    int nSpace = fileName.Find(' ', 0);
    resRefName = fileName.Left(nSpace);

    fileName = fileName.Right(fileName.GetLength() - nSpace - 1);

    return CSWCollisionMesh::ConvertPlaceable(CResRef(resRefName), fileName) == 1 ? "SUSSESS"
                                                                                  : "FAILURE";
}

const char* ConvertRooms(char* pszArgs)
{
    CExoString resRefName;
    CExoString fileName(pszArgs);

    int nSpace = fileName.Find(' ', 0);
    resRefName = fileName.Left(nSpace);

    fileName = fileName.Right(fileName.GetLength() - nSpace - 1);

    return CSWCollisionMesh::ConvertRooms(CResRef(resRefName), fileName) == 1 ? "SUSSESS" : "FAILURE";
}
