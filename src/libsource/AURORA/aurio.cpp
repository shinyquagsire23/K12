#include "k2stdint.h"
#include "port/aslpaths.h"
#include "aurres.h"
#include "aurio.h"
#include "AURORA/aurmodel.h"
#include "aurglcore.h"
#include "PointerMap.h"
#include "auremitter.h"
#include "aurtexman.h"
#include "resgff.h"
#define CEXO_ARRAYLIST_KEEP_ADDUNIQUE_OUT_OF_LINE 1
#include "CExoArrayListImpl.h"
#include <map>
#include <vector>
#include <stdio.h>
#include <string.h>

extern int usenewalpha;
extern float materialalpha;

char* FuncInterp(char* pszCommand);
char* dofile(char* pszName);
extern int g_nModelsRead;
extern Model* currentmodel;

Model* FindModel(char* pszName);
void  InsertModel(Model* pModel);
void  UpdateAnimFootprint(MdlNode* pNode, int nDelta);
void  ModelDestructor(void* pModel);
void  ModelParseField(void* pModel, char* pszLine);
CAurTexture* AurTextureGetReference(char* sName, char* sExtension);
extern int animationfootprint;
extern bool gHasRevComps_Mac;
extern int RyanTotalLevelVertices;
extern int RyanTotalLevelVertSize;
namespace ASL { unsigned int GetPrefAsUInt32(const char* pszKey, unsigned int nDefault); }
void  ByteSwap(uint64_t* p);
void  ByteSwap(uint32_l_t* p);
void  MdlNodeTriMeshGenVertices(void* pv);
void  MdlNodeTriMeshRemoveTemporaryArrays(void* pv);
void  MdlNodeAnimMeshGenVertices(void* pv);
void  MdlNodeAnimMeshRemoveTemporaryArrays(void* pv);
void  MdlNodeDanglyMeshGenVertices(void* pv);
void  MdlNodeDanglyMeshRemoveTemporaryArrays(void* pv);
void  MdlNodeSkinGenVertices(void* pv);
void  MdlNodeSkinRemoveTemporaryArrays(void* pv);

// The async-spawn queue's element, only ever held by pointer.
class AsyncEntry {
public:
    void* m_apReserved[3];
    void* m_pHandle;
};

// The binary .mdl importer, reached when a resource's first word is 0. An anonymous-namespace class
// of this file, so every one of its methods is file-local.
//
// The two leading fields are the .mdl header's two sizes, which Read stores as it consumes them.
// The four Reset* helpers take no `this`. The node or node slot comes first and the image base
// second, and ResetMdlNode and ResetAABBTree take the pointer slot because the body re-reads it
// after every call.
namespace {
class InputBinary {
public:
    uint64_t m_nMdlSize;
    unsigned int  m_nMdxSize;
#if defined(__arm__)  // the 32-bit source's slot is a pointer (no stack canary in ReadSync); the arm64 port's is a byte array
    void* m_pReserved1;
#else
    char  m_abReserved1[sizeof(void*)];
#endif
    void* m_pHandle;
    MaxTree* Read(void* pRes, void* pMdx);
    static void ResetMdlNode(MdlNode*& pNode, unsigned char* pBase);
    static void ResetAABBTree(AABB*& pAABB, unsigned char* pBase);
    static void ResetTriMeshParts(MdlNodeTriMesh* pMesh, unsigned char* pBase);
    static void ResetMdlNodeParts(MdlNode* pNode, unsigned char* pBase);
};
}

// One entry of the pointer-to-offset table. The two records are file-local: the armv7 image keeps
// the table's Add and the context's destructor out of line but unexported.
namespace {
struct MDLNodeLink {
    void*         m_pObject;   // a Model*, an Animation* or an MdlNode*
    uint64_t m_nOffset;   // where that object landed in the .mdl image
};

// The three fields share one object. The two tree walkers take it by address and read its
// m_nMdlSize as the running .mdl size, so &ctx is &m_links.
struct MDLWriteContext {
    List<MDLNodeLink*> m_links;
    unsigned int m_nMdlSize;
    unsigned int m_nMdxSize;

    MDLWriteContext() : m_nMdlSize(0), m_nMdxSize(0) {}
    void AddLink(MDLNodeLink* pLink) { m_links.Add(pLink); }
    // Owns the links, so the writer's normal exit and its landing pad both free every entry.
    ~MDLWriteContext() {
        for (int i = 0; i < m_links.m_count; i++)
            delete m_links.m_pData[i];
    }
};
}

#if defined(__arm__) && !defined(K2_HOST_BUILD)
// ARCH SPLIT (audit later): the 32-bit loader uses the .mdl image itself as the model. It rebases the
// pointers in place, and moves an object or array the image leaves misaligned to a heap copy.
//
// The copies one model needed, freed with the model by MaxTree's delete hook (aurmodel.cpp). The
// word below the image points to this record.
struct AlignedMemory {
    std::vector<void*> m_aArrays;
    int m_nSize;
};

static int s_nAlignedMemory;              // bytes in every live model's copies
static AlignedMemory* s_pAlignedMemory;   // the model being read
static MdlNode** s_ppAnimationRoot;       // its animation-root slot, repointed when that node moves

void CleanAlignedMemory(void* pBlock)
{
    AlignedMemory* pMemory = *static_cast<AlignedMemory**>(pBlock);
    for (std::vector<void*>::iterator it = pMemory->m_aArrays.begin(); it != pMemory->m_aArrays.end(); ++it)
        delete[] static_cast<unsigned int*>(*it);
    s_nAlignedMemory -= pMemory->m_nSize;
    delete pMemory;
}

void* AddTempAlignedArray(int nSize)
{
    void* pArray = new unsigned int[(nSize + 3) / 4];
    s_pAlignedMemory->m_aArrays.push_back(pArray);
    s_pAlignedMemory->m_nSize += nSize;
    s_nAlignedMemory += nSize;
    return pArray;
}

// The callers pass the element size as nAlign, so a 12-byte Vector array is copied unless its
// address is a multiple of 12.
template <class T>
T* align_array(T* pArray, int nAlign, int nCount)
{
    int nMisalign = reinterpret_cast<int>(pArray) % nAlign;
    if (pArray == 0 || nAlign == 1 || nMisalign == 0)
        return pArray;
    T* pAligned = static_cast<T*>(AddTempAlignedArray(nCount * sizeof(T)));
    memcpy(pAligned, pArray, nCount * sizeof(T));  // idiom-exempt: a bulk image copy
    return pAligned;
}

// The GL pool rows the mesh arrays are typed as.
struct RenderVertexV {
    float pos[3];
};
struct RenderVertexT {
    float uv[2];
};
struct RenderVertexN {
    float normal[3];
};

template <class T>
static inline T* Rebase(T* pOffset, unsigned char* pBase)
{
    return reinterpret_cast<T*>(reinterpret_cast<int>(pBase) + reinterpret_cast<int>(pOffset));
}
#endif

// The override path is a separate global from the IODispatcher singleton and its guard byte.
static char s_szOverridePath[64];

#include "port/libcbase.h"
#include "port/crtapi.h"

IODispatcher::IODispatcher() {
}

IODispatcher::~IODispatcher() {
}

IODispatcher* IODispatcher::GetRef() {
    static IODispatcher s_instance;
    return &s_instance;
}

// Writes the .mdl header bytes to a fixed d:\override\ path. The result is deliberately ignored,
// so every caller reads failure.
bool IODispatcher::Write(MaxTree* pTree, char* pszName) {
    MDLWriteContext ctx;
    if (pszName)
        sprintf(s_szOverridePath, "d:\\override\\%s", pszName);
    else
        sprintf(s_szOverridePath, "d:\\override\\%s.mdl", pTree->m_szName);
#if KOTOR1  // K1: the port's logging `_fopen`
    fclose(_fopen("E:/Work/aspyr/KOTOR_Android/GooglePlay/app/src/main/cpp/src/libsource/AURORA/aurio.cpp",
                  "Write", 498, s_szOverridePath, "wb"));
#else
    fclose(fopen(s_szOverridePath, "wb"));
#endif
    return false;
}

// The .mdl/.mdx loader. The first byte of AurResGetDataBytes(4, pRes) selects the format: non-zero
// is the old text form, where the path is rewritten to .mdl and dofile's line interpreter builds the
// tree; zero is the binary form, handed to the InputBinary importer.
MaxTree* IODispatcher::ReadSync(char* pszName) {
    char szPath[128];
    InputBinary sBinary;
    sBinary.m_pHandle = 0;

    g_nModelsRead = g_nModelsRead + 1;
    void* pMdl = AurResGet(pszName, const_cast<char*>(".mdl"), 0, true);
    void* pMdx = AurResGet(pszName, const_cast<char*>(".mdx"), 0, true);
    if (pMdl == 0)
        return 0;

    unsigned char* pData = AurResGetDataBytes(4, pMdl);
    if (pData == 0)
        return 0;

    if (*pData != 0) {
        if (pMdx != 0)
            AurResFree(pMdx, 0);
        AurResFreeDataBytes(pMdl, pData);
        AurResFree(pMdl, 0);

        sprintf(szPath, "%s%s", pszName, ".mdl");
        Model* pSaved = currentmodel;
        dofile(szPath);
        Model* pResult = currentmodel;
        currentmodel = pSaved;
        return pResult;
    }

    AurResFreeDataBytes(pMdl, pData);
    return sBinary.Read(pMdl, pMdx)->AsModel();
}

#if KOTOR1
MaxTree* IODispatcher::ReadSync(SDL_RWops* pMdlFile, SDL_RWops* pMdxFile) {
#else
// The stdio flavour runs the same first-byte format test, but the text branch interprets the lines
// itself rather than rewriting a path. The line scan is the same switch dofile carries, with a
// leading blank or tab skipped and the trailing blanks trimmed before interpretation.
MaxTree* IODispatcher::ReadSync(FILE* pMdlFile, FILE* pMdxFile) {
#endif
    InputBinary sBinary;
    sBinary.m_pHandle = 0;

    void* pMdl = AurResGet(pMdlFile);
    if (pMdl == 0)
        return 0;

    unsigned char* pData = AurResGetDataBytes(4, pMdl);
    if (pData == 0)
        return 0;

    unsigned char nFirst = *pData;
    AurResFreeDataBytes(pMdl, pData);

    if (nFirst == 0)
        return sBinary.Read(pMdl, AurResGet(pMdxFile))->AsModel();

    Model* pSaved = currentmodel;
    char* pLine = AurResGetNextLine();
    while (pLine) {
        for (;;) {
            switch (static_cast<unsigned char>(*pLine)) {
            case '\t':
            case ' ':
                pLine++;
                continue;
            case 0:
            case '#':
                break;
            default: {
                uint64_t nLen = strlen(pLine);
                char* p = pLine + nLen - 1;
                while (p >= pLine) {
                    if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
                        *p-- = 0;
                    else
                        break;
                }
                FuncInterp(pLine);
                break;
            }
            }
            break;
        }
        pLine = AurResGetNextLine();
    }

    AurResFree(pMdl, 0);
    Model* pResult = currentmodel;
    currentmodel = pSaved;
    return pResult;
}

// A stub that allocates a queue entry, nulls one field and queues it. The name is never read and
// nothing is ever spawned; RetreiveAsync is its matching half.
AsyncEntry* IODispatcher::PreSpawnAsync(char* pszName) {
    K2_UNUSED(pszName);
    AsyncEntry* pEntry = new AsyncEntry;
    pEntry->m_pHandle = 0;
    m_asyncList.Add(pEntry);
    return pEntry;
}

// Counts how many queued entries equal the handle, frees the handle when it was found, and always
// reports 0.
MaxTree* IODispatcher::RetreiveAsync(void* pHandle) {
    int nFound = m_asyncList.Contains(pHandle);
    if (nFound != 0)
        delete static_cast<AsyncEntry*>(pHandle);
    return 0;
}

// ================================================================================================
// The binary .mdl/.mdx importer (InputBinary, the inverse of the image writer below)
// ================================================================================================
//
// The .mdl image is the 32-bit relocatable form, where every pointer slot holds a 32-bit byte
// offset into the image. PointerMap converts each record (the *32 mirror to the runtime class,
// sign-extending the offsets into the 8-byte pointer slots), and the importer then walks the
// runtime tree re-pointing every slot: sub-records go back through PointerMap::Create*, flat arrays
// are copied into the active memory block with TakeBlockMemory, and the vertex and index payloads
// are uploaded into GLRender pools out of the .mdx image. ByteSwap is a no-op on this little-endian
// target.
//
// TakeBlockMemory counts 32-byte units, not bytes, and every caller passes a byte count, so the
// importer over-reserves 32-fold; the pool is sized to match, 1.5x the image in units. A
// K2_FIX_ENGINE_BUGS build packs the carves instead (PointerMap.cpp).

// Image addresses are formed by integer addition with the offset as the first operand. How the
// offset is widened (signed, unsigned, or not at all) is each call site's own cast, so the template
// parameter carries it.
static inline void* ImageAddress(int64_t nOffset, unsigned char* pBase)
{
    return reinterpret_cast<void*>(nOffset + reinterpret_cast<uintptr_t>(pBase));
}

// For a List<T> whose m_pData still holds an image offset, copies its m_count elements into block
// memory, or nulls it when empty. The count is re-read after TakeBlockMemory because the list is
// reached by reference.
//
// TOffset is how the slot's offset is read. The base node's and the derived kinds' lists read the
// full 8-byte slot, but ResetTriMeshParts reads its face list signed and its four index and bone
// lists as a 32-bit unsigned word.
template <class TOffset = uint64_t, class T>
static inline void RelocateList(List<T>& list, unsigned char* pBase)
{
    if (list.m_count == 0) {
        list.m_pData = 0;
    } else {
        void* pSource = ImageAddress(static_cast<TOffset>(reinterpret_cast<uintptr_t>(list.m_pData)), pBase);
        list.m_pData = static_cast<T*>(PointerMap::s_pointerMap.TakeBlockMemory(list.m_count * sizeof(T)));
        memcpy(static_cast<void*>(list.m_pData), pSource, list.m_count * sizeof(T));  // idiom-exempt: a bulk image copy
    }
}

// The same for a raw array whose element count lives in a separate field. The count is not re-read
// after the allocation: the byte size is computed once and feeds both calls.
template <class T>
static inline void RelocateArray(T*& pArray, int nCount, uint64_t nElementSize, unsigned char* pBase)
{
    if (nCount == 0) {
        pArray = 0;
    } else {
        void* pSource = ImageAddress(reinterpret_cast<uintptr_t>(pArray), pBase);
        uint64_t nSize = nCount * nElementSize;
        pArray = static_cast<T*>(PointerMap::s_pointerMap.TakeBlockMemory(static_cast<int>(nSize)));
        memcpy(pArray, pSource, nSize);  // idiom-exempt: a bulk image copy
    }
}

// Consumes the .mdl header (the two sizes after the zero word ReadSync already tested), copies the
// image and the .mdx payload out of the resource cache, opens a PointerMap block sized 1.5x the
// image, and relocates the Model: its string table, its animations (each with its event table and
// node tree), the animation root and the root node. The vertex payload goes into a fresh GLRender
// pool whose handle replaces the .mdx offset m_nPool carried in the image.
//
// The .mdx bytes are freed through the .mdl resource.
MaxTree* InputBinary::Read(void* pRes, void* pMdx)
{
    unsigned char* pData = AurResGetDataBytes(4, pRes);
    if (pData == 0)
        return 0;
    m_nMdlSize = *reinterpret_cast<unsigned int*>(pData);
    AurResFreeDataBytes(pRes, pData);
    pData = AurResGetDataBytes(4, pRes);
    m_nMdxSize = *reinterpret_cast<unsigned int*>(pData);
    AurResFreeDataBytes(pRes, pData);

    pData = AurResGetDataBytes(static_cast<unsigned int>(m_nMdlSize), pRes);
#if defined(__arm__) && !defined(K2_HOST_BUILD)
    unsigned int* pBlock = new unsigned int[(m_nMdlSize + sizeof(AlignedMemory*)) / sizeof(unsigned int) + 1];
    AlignedMemory* pOuterMemory = s_pAlignedMemory;
    s_pAlignedMemory = new AlignedMemory();
    *reinterpret_cast<AlignedMemory**>(pBlock) = s_pAlignedMemory;
    unsigned char* pMdl = reinterpret_cast<unsigned char*>(pBlock + 1);
#else
    unsigned char* pMdl = new unsigned char[m_nMdlSize];
#endif
    memcpy(pMdl, pData, m_nMdlSize);  // idiom-exempt: the raw .mdl image
#if !defined(__arm__) || defined(K2_HOST_BUILD)
    PointerMap::s_pointerMap.PushActiveBlock(
        PointerMap::s_pointerMap.AllocateMemoryBlock(static_cast<int>(m_nMdlSize * 1.5)));
#endif
    AurResFreeDataBytes(pRes, pData);

    pData = m_nMdxSize ? AurResGetDataBytes(m_nMdxSize, pMdx) : 0;
    unsigned char* pMdxData = 0;
    if (m_nMdxSize) {
        pMdxData = new unsigned char[m_nMdxSize];
        memcpy(pMdxData, pData, m_nMdxSize);  // idiom-exempt: the raw .mdx payload
    }
    AurResFreeDataBytes(pRes, pData);

#if defined(__arm__) && !defined(K2_HOST_BUILD)
    MaxTree* pTree = reinterpret_cast<MaxTree*>(pMdl);
#else
    MaxTree* pTree = PointerMap::s_pointerMap.CreateMaxTreeNode(reinterpret_cast<MaxTree32*>(pMdl));
#endif
    Model* pModel = static_cast<Model*>(pTree);
    ByteSwap(reinterpret_cast<uint64_t*>(&pModel->m_pMdlNode));
    ByteSwap(&pModel->m_nNodeCount);
    ByteSwap(&pModel->m_nFlags);
    ByteSwap(&pModel->m_nRefCount);
    ByteSwap(reinterpret_cast<uint64_t*>(&pModel->m_animations.m_pData));
    ByteSwap(&pModel->m_animations.m_count);
    ByteSwap(&pModel->m_animations.m_capacity);
    ByteSwap(&pModel->m_vBoundsMin.x);
    ByteSwap(&pModel->m_vBoundsMin.y);
    ByteSwap(&pModel->m_vBoundsMin.z);
    ByteSwap(&pModel->m_vBoundsMax.x);
    ByteSwap(&pModel->m_vBoundsMax.y);
    ByteSwap(&pModel->m_vBoundsMax.z);
    ByteSwap(&pModel->m_fRadius);
    ByteSwap(&pModel->m_fAnimScale);
    ByteSwap(reinterpret_cast<uint64_t*>(&pModel->m_pAnimationRoot));
    ByteSwap(&pModel->m_nPool);
    ByteSwap(reinterpret_cast<uint32_l_t*>(&pModel->m_nPoolSize));
    ByteSwap(reinterpret_cast<uint64_t*>(&pModel->m_listStrings.m_pData));
    ByteSwap(&pModel->m_listStrings.m_count);
    ByteSwap(&pModel->m_listStrings.m_capacity);

    pModel->m_pMdlResource = pRes;
    pModel->m_cType = static_cast<char>(pTree->GetType() | MaxTree::kTreeCompiled);
    pModel->m_pSuperModel = FindModel(pModel->m_szSuperModelName);
    if (pModel->m_pSuperModel)
        pModel->m_pSuperModel->AddRef(pModel);
    pTree->ResetFreeLists();

    // The image's `m_nPool` is the payload's offset into the .mdx; the pool handle replaces it.
    unsigned int nMdxOffset = pModel->m_nPool;
    GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(0), pModel->m_nPoolSize, 2, 0, &pModel->m_nPool);
    memcpy(GLRender::LockPool(pModel->m_nPool, 0, 0, 1), ImageAddress(nMdxOffset, pMdxData),
           static_cast<unsigned int>(pModel->m_nPoolSize));
    GLRender::UnlockPool(pModel->m_nPool);
    pTree->AddToFreeTokenList(pModel->m_nPool);

#if defined(__arm__) && !defined(K2_HOST_BUILD)
    if (pModel->m_listStrings.m_count) {
        pModel->m_listStrings.m_pData = Rebase(pModel->m_listStrings.m_pData, pMdl);
        pModel->m_listStrings.m_pData = align_array(pModel->m_listStrings.m_pData, sizeof(char*), pModel->m_listStrings.m_count);
    } else {
        pModel->m_listStrings.m_pData = 0;
    }
    for (int i = 0; i < pModel->m_listStrings.m_count; i++) {
        ByteSwap(reinterpret_cast<uint64_t*>(&pModel->m_listStrings[i]));
#if KOTOR1  // K1: through the member array
        pModel->m_listStrings.m_pData[i] = Rebase(pModel->m_listStrings.m_pData[i], pMdl);
#else
        pModel->m_listStrings[i] = Rebase(pModel->m_listStrings[i], pMdl);
#endif
    }

    pModel->m_animations.m_pData = pModel->m_animations.m_count ? Rebase(pModel->m_animations.m_pData, pMdl) : 0;
    pModel->m_animations.m_pData = align_array(pModel->m_animations.m_pData, sizeof(Animation*), pModel->m_animations.m_count);
    for (int i = 0; i < pModel->m_animations.m_count; i++) {
        ByteSwap(reinterpret_cast<uint64_t*>(&pModel->m_animations.m_pData[i]));
        pModel->m_animations.m_pData[i] = Rebase(pModel->m_animations.m_pData[i], pMdl);
        Animation*& pAnimation = pModel->m_animations.m_pData[i];
        Animation* pOldAnimation = pAnimation;
        if (reinterpret_cast<uintptr_t>(pOldAnimation) % 4) {
            pAnimation = static_cast<Animation*>(AddTempAlignedArray(sizeof(Animation)));
            memcpy(static_cast<void*>(pAnimation), pOldAnimation, sizeof(Animation));  // idiom-exempt: a bulk image copy
        }
        ByteSwap(reinterpret_cast<uint64_t*>(&pAnimation->m_pMdlNode));
        ByteSwap(&pAnimation->m_nNodeCount);
        ByteSwap(&pAnimation->m_fLength);
        ByteSwap(&pAnimation->m_fTransTime);
        ByteSwap(reinterpret_cast<uint64_t*>(&pAnimation->m_events.m_pData));
        ByteSwap(&pAnimation->m_events.m_count);
        ByteSwap(&pAnimation->m_events.m_capacity);
        pAnimation->m_pModel = pModel;
        if (pAnimation->m_events.m_count) {
            pAnimation->m_events.m_pData = Rebase(pAnimation->m_events.m_pData, pMdl);
            pAnimation->m_events.m_pData = align_array(pAnimation->m_events.m_pData, sizeof(AurKey<char[32]>), pAnimation->m_events.m_count);
            for (int j = 0; j < pAnimation->m_events.m_count; j++)
                ByteSwap(&pAnimation->m_events.m_pData[j].m_fTime);
        } else {
            pAnimation->m_events.m_pData = 0;
        }
        pAnimation->m_pMdlNode = Rebase(pAnimation->m_pMdlNode, pMdl);
        ResetMdlNode(pAnimation->m_pMdlNode, pMdl);
        UpdateAnimFootprint(pAnimation->m_pMdlNode, 1);
        animationfootprint = animationfootprint
                           + pAnimation->m_events.m_count * static_cast<int>(sizeof(AurKey<char[32]>))
                           + static_cast<int>(sizeof(Animation) + sizeof(Animation*));
        pAnimation->m_pfnDestructor = MaxTreeDestructor;
        pAnimation->m_pfnParseField = MaxTreeParseField;
    }

    if (pModel->m_pAnimationRoot) {
        pModel->m_pAnimationRoot = Rebase(pModel->m_pAnimationRoot, pMdl);
        s_ppAnimationRoot = &pModel->m_pAnimationRoot;
    }
    pModel->m_pMdlNode = Rebase(pModel->m_pMdlNode, pMdl);
    ResetMdlNode(pModel->m_pMdlNode, pMdl);
#else
    // The name table is an array of 32-bit string offsets, each string re-homed in block memory.
    // The table pointer is read before the count is cleared and narrowed to its 32-bit offset only
    // inside the if.
    int nStrings = pModel->m_listStrings.m_count;
    char** pStringTable = pModel->m_listStrings.m_pData;   // still an image offset
    pModel->m_listStrings.m_count = 0;
    if (nStrings > 0) {
        int* pStringOffsets = reinterpret_cast<int*>(pMdl + static_cast<int>(reinterpret_cast<intptr_t>(pStringTable)));
        pModel->m_listStrings.m_pData =
            static_cast<char**>(PointerMap::s_pointerMap.TakeBlockMemory(nStrings * sizeof(char*)));
        for (int i = 0; i < nStrings; i++) {
            char* pszSource = static_cast<char*>(ImageAddress(pStringOffsets[i], pMdl));
            char* pszName = static_cast<char*>(PointerMap::s_pointerMap.TakeBlockMemory(static_cast<int>(strlen(pszSource) + 1)));
            strcpy(pszName, pszSource);
            pModel->m_listStrings.Add(pszName);
        }
    }

    int nAnimations = pModel->m_animations.m_count;
    Animation** pAnimationTable = pModel->m_animations.m_pData;   // still an image offset
    pModel->m_animations.m_count = 0;
    if (nAnimations > 0) {
        int* pAnimationOffsets = reinterpret_cast<int*>(pMdl + static_cast<int>(reinterpret_cast<intptr_t>(pAnimationTable)));
        pModel->m_animations.m_pData =
            static_cast<Animation**>(PointerMap::s_pointerMap.TakeBlockMemory(nAnimations * sizeof(Animation*)));
        for (int i = 0; i < nAnimations; i++) {
            pModel->m_animations.Add(static_cast<Animation*>(PointerMap::s_pointerMap.CreateMaxTreeNode(
                static_cast<MaxTree32*>(ImageAddress(pAnimationOffsets[i], pMdl)))));
            // A reference to the slot, not a cached pointer, since the animation is re-loaded out
            // of the list after every call.
            Animation*& pAnimation = pModel->m_animations.m_pData[i];
            ByteSwap(reinterpret_cast<uint64_t*>(&pAnimation->m_pMdlNode));
            ByteSwap(&pAnimation->m_nNodeCount);
            ByteSwap(&pAnimation->m_fLength);
            ByteSwap(&pAnimation->m_fTransTime);
            ByteSwap(reinterpret_cast<uint64_t*>(&pAnimation->m_events.m_pData));
            ByteSwap(&pAnimation->m_events.m_count);
            ByteSwap(&pAnimation->m_events.m_capacity);
            // The writer zeroes an animation's owner slot, so offset 0, the model itself, is the
            // whole argument; the PointerMap already holds it.
            pAnimation->m_pModel =
                static_cast<Model*>(PointerMap::s_pointerMap.CreateMaxTreeNode(reinterpret_cast<MaxTree32*>(pMdl)));
            List<AurKey<char[32]> >& listEvents = pAnimation->m_events;
            if (listEvents.m_count != 0) {
                void* pEvents = ImageAddress(reinterpret_cast<uintptr_t>(listEvents.m_pData), pMdl);
                listEvents.m_pData = static_cast<AurKey<char[32]>*>(
                    PointerMap::s_pointerMap.TakeBlockMemory(listEvents.m_count * sizeof(AurKey<char[32]>)));
                memcpy(static_cast<void*>(listEvents.m_pData), pEvents,
                       listEvents.m_count * sizeof(AurKey<char[32]>));  // idiom-exempt: a bulk image copy
            } else {
                listEvents.m_pData = 0;
            }
            pAnimation->m_pMdlNode = PointerMap::s_pointerMap.CreateMdlNode(
                static_cast<MdlNode32*>(ImageAddress(static_cast<int>(reinterpret_cast<intptr_t>(pAnimation->m_pMdlNode)), pMdl)));
            ResetMdlNode(pAnimation->m_pMdlNode, pMdl);
            UpdateAnimFootprint(pAnimation->m_pMdlNode, 1);
            animationfootprint = animationfootprint
                               + pAnimation->m_events.m_count * static_cast<int>(sizeof(AurKey<char[32]>))
                               + static_cast<int>(sizeof(Animation) + sizeof(Animation*));
            pAnimation->m_pfnDestructor = MaxTreeDestructor;
            pAnimation->m_pfnParseField = MaxTreeParseField;
        }
    }

    if (pModel->m_pAnimationRoot)
        pModel->m_pAnimationRoot = PointerMap::s_pointerMap.CreateMdlNode(
            reinterpret_cast<MdlNode32*>(pMdl + static_cast<int>(reinterpret_cast<intptr_t>(pModel->m_pAnimationRoot))));
    pModel->m_pMdlNode = PointerMap::s_pointerMap.CreateMdlNode(
        static_cast<MdlNode32*>(ImageAddress(static_cast<int>(reinterpret_cast<intptr_t>(pModel->m_pMdlNode)), pMdl)));
    ResetMdlNode(pModel->m_pMdlNode, pMdl);
#endif
    pModel->m_pfnDestructor = ModelDestructor;
    pModel->m_pfnParseField = ModelParseField;
    InsertModel(pModel);
#if defined(__arm__) && !defined(K2_HOST_BUILD)
    s_ppAnimationRoot = 0;
#endif
    pTree->AsModel()->m_pMdxResource = pMdx;
    pTree->AsModel()->m_pMdlResource = pRes;
    AurResFree(pRes, 0);
    AurResRemove(pMdx);
#if defined(__arm__) && !defined(K2_HOST_BUILD)
    delete[] pMdxData;
    s_pAlignedMemory = pOuterMemory;
#else
    if (pMdxData)
        delete[] pMdxData;
    PointerMap::s_pointerMap.PopActiveBlock();
    delete[] pMdl;
#endif
    return pTree;
}

// Swaps the base record, then dispatches on the kind word. The tests compare against the
// MdlNode::MDLNODE_*_ID constants rather than literals, so this is an if-chain rather than a switch.
// The trimesh-family arms re-home their own arrays and then run ResetTriMeshParts, which does the
// base parts too; every other arm runs ResetMdlNodeParts directly.
void InputBinary::ResetMdlNode(MdlNode*& pNode, unsigned char* pBase)
{
    ByteSwap(reinterpret_cast<short*>(&pNode->m_nFlags));
    unsigned short nType = pNode->m_nFlags;
#if defined(__arm__) && !defined(K2_HOST_BUILD)
    MdlNode* pOldNode = pNode;
    int nSize = 0;
    if (nType == MdlNode::MDLNODE_AABB_ID)
        nSize = sizeof(MdlNodeAABB);
    else if (nType == MdlNode::MDLNODE_ANIM_ID)
        nSize = sizeof(MdlNodeAnimMesh);
    else if (nType == MdlNode::MDLNODE_BASE_ID || nType == MdlNode::MDLNODE_CAMERA_ID)
        nSize = sizeof(MdlNode);
    else if (nType == MdlNode::MDLNODE_DANGLY_ID)
        nSize = sizeof(MdlNodeDanglyMesh);
    else if (nType == MdlNode::MDLNODE_EMITTER_ID)
        nSize = sizeof(MdlNodeEmitter);
    else if (nType == MdlNode::MDLNODE_LIGHT_ID)
        nSize = sizeof(MdlNodeLight);
    else if (nType == MdlNode::MDLNODE_REFERENCE_ID)
        nSize = sizeof(MdlNodeReference);
    else if (nType == MdlNode::MDLNODE_SKIN_ID)
        nSize = sizeof(MdlNodeSkin);
    else if (nType == MdlNode::MDLNODE_TRIGGER_ID)
        nSize = sizeof(MdlNode);
    else if (nType == MdlNode::MDLNODE_LIGHTSABER_ID)
        nSize = sizeof(MdlNodeLightsaber);
    else if (nType == MdlNode::MDLNODE_TRIMESH_ID)
        nSize = sizeof(MdlNodeTriMesh);
    if (reinterpret_cast<uintptr_t>(pOldNode) % 4) {
        pNode = static_cast<MdlNode*>(AddTempAlignedArray(nSize));
        memcpy(static_cast<void*>(pNode), pOldNode, nSize);  // idiom-exempt: a bulk image copy
    }
#endif
    ByteSwap(&pNode->m_nNodeID);
    ByteSwap(&pNode->m_nNameIndex);
    ByteSwap(reinterpret_cast<uint64_t*>(&pNode->m_pTree));
    ByteSwap(reinterpret_cast<uint64_t*>(&pNode->m_pParent));
    ByteSwap(&pNode->m_vPosition.x);
    ByteSwap(&pNode->m_vPosition.y);
    ByteSwap(&pNode->m_vPosition.z);
    ByteSwap(&pNode->m_qOrientation.w);
    ByteSwap(&pNode->m_qOrientation.x);
    ByteSwap(&pNode->m_qOrientation.y);
    ByteSwap(&pNode->m_qOrientation.z);
    ByteSwap(reinterpret_cast<uint64_t*>(&pNode->m_listChildren.m_pData));
    ByteSwap(&pNode->m_listChildren.m_count);
    ByteSwap(&pNode->m_listChildren.m_capacity);
    ByteSwap(reinterpret_cast<uint64_t*>(&pNode->m_listControllers.m_pData));
    ByteSwap(&pNode->m_listControllers.m_count);
    ByteSwap(&pNode->m_listControllers.m_capacity);
    ByteSwap(reinterpret_cast<uint64_t*>(&pNode->m_listFloats.m_pData));
    ByteSwap(&pNode->m_listFloats.m_count);
    ByteSwap(&pNode->m_listFloats.m_capacity);

    if (nType == MdlNode::MDLNODE_AABB_ID) {
        MdlNodeAABB* pAABB = static_cast<MdlNodeAABB*>(pNode);
        ByteSwap(reinterpret_cast<uint64_t*>(&pAABB->m_pAABB));
#if defined(__arm__) && !defined(K2_HOST_BUILD)
        pAABB->m_pAABB = Rebase(pAABB->m_pAABB, pBase);
#else
        pAABB->m_pAABB = PointerMap::s_pointerMap.CreateAABB(
            static_cast<AABB32*>(ImageAddress(static_cast<unsigned int>(reinterpret_cast<uintptr_t>(pAABB->m_pAABB)), pBase)));
#endif
        ResetAABBTree(pAABB->m_pAABB, pBase);
        pAABB->m_pfnGenVertices = MdlNodeTriMeshGenVertices;
        pAABB->m_pfnRemoveTemporaryArrays = MdlNodeTriMeshRemoveTemporaryArrays;
        ResetTriMeshParts(pAABB, pBase);
    } else if (nType == MdlNode::MDLNODE_ANIM_ID) {
        MdlNodeAnimMesh* pAnim = static_cast<MdlNodeAnimMesh*>(pNode);
#if defined(__arm__) && !defined(K2_HOST_BUILD)
        if (pAnim->m_lAnimVerts.m_count)
            pAnim->m_lAnimVerts.m_pData = Rebase(pAnim->m_lAnimVerts.m_pData, pBase);
        else
            pAnim->m_lAnimVerts.m_pData = 0;
        pAnim->m_lAnimVerts.m_pData = align_array(pAnim->m_lAnimVerts.m_pData, sizeof(Vector), pAnim->m_lAnimVerts.m_count);
        if (pAnim->m_lAnimTVerts.m_count)
            pAnim->m_lAnimTVerts.m_pData = Rebase(pAnim->m_lAnimTVerts.m_pData, pBase);
        else
            pAnim->m_lAnimTVerts.m_pData = 0;
        pAnim->m_lAnimTVerts.m_pData = align_array(pAnim->m_lAnimTVerts.m_pData, sizeof(Vector), pAnim->m_lAnimTVerts.m_count);
        if (pAnim->m_lAnimNormals.m_count)
            pAnim->m_lAnimNormals.m_pData = Rebase(pAnim->m_lAnimNormals.m_pData, pBase);
        else
            pAnim->m_lAnimNormals.m_pData = 0;
        pAnim->m_lAnimNormals.m_pData = align_array(pAnim->m_lAnimNormals.m_pData, sizeof(Vector), pAnim->m_lAnimNormals.m_count);
        // Four bytes per frame here, not the arrays' 12/8-byte stride.
        if (pAnim->m_nVertexFrameCount)
            reinterpret_cast<float*&>(pAnim->m_paVertexFrames) = Rebase(reinterpret_cast<float*&>(pAnim->m_paVertexFrames), pBase);
        else
            reinterpret_cast<float*&>(pAnim->m_paVertexFrames) = 0;
        reinterpret_cast<float*&>(pAnim->m_paVertexFrames) = align_array(reinterpret_cast<float*&>(pAnim->m_paVertexFrames), sizeof(float), pAnim->m_nVertexFrameCount);
        if (pAnim->m_nTexCoordFrameCount)
            reinterpret_cast<float*&>(pAnim->m_paTexCoordFrames) = Rebase(reinterpret_cast<float*&>(pAnim->m_paTexCoordFrames), pBase);
        else
            reinterpret_cast<float*&>(pAnim->m_paTexCoordFrames) = 0;
        reinterpret_cast<float*&>(pAnim->m_paTexCoordFrames) = align_array(reinterpret_cast<float*&>(pAnim->m_paTexCoordFrames), sizeof(float), pAnim->m_nTexCoordFrameCount);
#else
        RelocateList(pAnim->m_lAnimVerts, pBase);
        RelocateList(pAnim->m_lAnimTVerts, pBase);
        RelocateList(pAnim->m_lAnimNormals, pBase);
        // Four bytes per frame here, not the arrays' 12/8-byte stride.
        RelocateArray(pAnim->m_paVertexFrames, pAnim->m_nVertexFrameCount, sizeof(float), pBase);
        RelocateArray(pAnim->m_paTexCoordFrames, pAnim->m_nTexCoordFrameCount, sizeof(float), pBase);
#endif
        pAnim->m_pfnGenVertices = MdlNodeAnimMeshGenVertices;
        pAnim->m_pfnRemoveTemporaryArrays = MdlNodeAnimMeshRemoveTemporaryArrays;
        ResetTriMeshParts(pAnim, pBase);
    } else if (nType == MdlNode::MDLNODE_BASE_ID) {
        ResetMdlNodeParts(pNode, pBase);
    } else if (nType == MdlNode::MDLNODE_CAMERA_ID) {
        ResetMdlNodeParts(pNode, pBase);
    } else if (nType == MdlNode::MDLNODE_DANGLY_ID) {
        MdlNodeDanglyMesh* pDangly = static_cast<MdlNodeDanglyMesh*>(pNode);
        ResetTriMeshParts(pDangly, pBase);
        ByteSwap(reinterpret_cast<uint64_t*>(&pDangly->m_lConstraints.m_pData));
        ByteSwap(&pDangly->m_lConstraints.m_count);
        ByteSwap(&pDangly->m_lConstraints.m_capacity);
        ByteSwap(&pDangly->m_fDisplacement);
        ByteSwap(&pDangly->m_fTightness);
        ByteSwap(&pDangly->m_fPeriod);
        ByteSwap(reinterpret_cast<uint64_t*>(&pDangly->m_pVertexSource));
        pDangly->m_pfnGenVertices = MdlNodeDanglyMeshGenVertices;
        pDangly->m_pfnRemoveTemporaryArrays = MdlNodeDanglyMeshRemoveTemporaryArrays;
#if defined(__arm__) && !defined(K2_HOST_BUILD)
        if (pDangly->m_lConstraints.m_count) {
            pDangly->m_lConstraints.m_pData = Rebase(pDangly->m_lConstraints.m_pData, pBase);
            pDangly->m_lConstraints.m_pData = align_array(pDangly->m_lConstraints.m_pData, sizeof(float), pDangly->m_lConstraints.m_count);
            for (int i = 0; i < pDangly->m_lConstraints.m_count; i++)
                ByteSwap(&pDangly->m_lConstraints.m_pData[i]);
        } else {
            pDangly->m_lConstraints.m_pData = 0;
        }
        if (static_cast<short>(pDangly->m_nVertexCount) > 0) {
            pDangly->m_pVertexSource = Rebase(pDangly->m_pVertexSource, pBase);
            pDangly->m_pVertexSource = reinterpret_cast<Vector3*>(align_array(
                reinterpret_cast<RenderVertexV*>(pDangly->m_pVertexSource), sizeof(RenderVertexV), static_cast<short>(pDangly->m_nVertexCount)));
            for (int i = 0; i < static_cast<short>(pDangly->m_nVertexCount); i++) {
                ByteSwap(&pDangly->m_pVertexSource[i].x);
                ByteSwap(&pDangly->m_pVertexSource[i].y);
                ByteSwap(&pDangly->m_pVertexSource[i].z);
            }
        }
#else
        RelocateList(pDangly->m_lConstraints, pBase);
        // The vertex count is signed here, as in ResetTriMeshParts.
        int64_t nVertices = static_cast<short>(pDangly->m_nVertexCount);
        if (nVertices > 0) {
            void* pSource = ImageAddress(reinterpret_cast<uintptr_t>(pDangly->m_pVertexSource), pBase);
            uint64_t nSize = nVertices * sizeof(Vector3);
            pDangly->m_pVertexSource = static_cast<Vector3*>(PointerMap::s_pointerMap.TakeBlockMemory(static_cast<int>(nSize)));
            memcpy(pDangly->m_pVertexSource, pSource, nSize);  // idiom-exempt: a bulk image copy
        }
#endif
    } else if (nType == MdlNode::MDLNODE_EMITTER_ID) {
        MdlNodeEmitter* pEmitter = static_cast<MdlNodeEmitter*>(pNode);
        ResetMdlNodeParts(pEmitter, pBase);
        ByteSwap(&pEmitter->m_fDeadSpace);
        ByteSwap(&pEmitter->m_fBlastRadius);
        ByteSwap(&pEmitter->m_fBlastLength);
        ByteSwap(&pEmitter->m_nNumBranches);
        ByteSwap(&pEmitter->m_bControlPtSmoothing);
        ByteSwap(&pEmitter->m_nXGrid);
        ByteSwap(&pEmitter->m_nYGrid);
        ByteSwap(&pEmitter->m_nSpawnType);
        ByteSwap(&pEmitter->m_nTwoSidedTex);
        ByteSwap(&pEmitter->m_nLoop);
        ByteSwap(&pEmitter->m_nRenderOrder);
        ByteSwap(reinterpret_cast<int*>(&pEmitter->m_nEmitterFlags));
    } else if (nType == MdlNode::MDLNODE_LIGHT_ID) {
        MdlNodeLight* pLight = reinterpret_cast<MdlNodeLight*&>(pNode);
        ResetMdlNodeParts(pLight, pBase);
        ByteSwap(&pLight->m_fFlareRange);
        ByteSwap(reinterpret_cast<uint64_t*>(&pLight->m_lFlareTextures.m_pData));
        ByteSwap(&pLight->m_lFlareTextures.m_count);
        ByteSwap(&pLight->m_lFlareTextures.m_capacity);
        ByteSwap(reinterpret_cast<uint64_t*>(&pLight->m_lFlareSizes.m_pData));
        ByteSwap(&pLight->m_lFlareSizes.m_count);
        ByteSwap(&pLight->m_lFlareSizes.m_capacity);
        ByteSwap(reinterpret_cast<uint64_t*>(&pLight->m_lFlarePositions.m_pData));
        ByteSwap(&pLight->m_lFlarePositions.m_count);
        ByteSwap(&pLight->m_lFlarePositions.m_capacity);
        ByteSwap(reinterpret_cast<uint64_t*>(&pLight->m_lFlareColourShifts.m_pData));
        ByteSwap(&pLight->m_lFlareColourShifts.m_count);
        ByteSwap(&pLight->m_lFlareColourShifts.m_capacity);
        ByteSwap(reinterpret_cast<uint64_t*>(&pLight->m_lFlareNames.m_pData));
        ByteSwap(&pLight->m_lFlareNames.m_count);
        ByteSwap(&pLight->m_lFlareNames.m_capacity);
        ByteSwap(&pLight->m_nPriority);
        ByteSwap(&pLight->m_bAmbientOnly);
        ByteSwap(&pLight->m_bIsDynamic);
        ByteSwap(&pLight->m_bAffectDynamic);
        ByteSwap(&pLight->m_bShadow);
        ByteSwap(&pLight->m_bGenerateFlare);
        ByteSwap(&pLight->m_nFadingEnabled);

#if defined(__arm__) && !defined(K2_HOST_BUILD)
        if (pLight->m_lFlareNames.m_count) {
            pLight->m_lFlareNames.m_pData = Rebase(pLight->m_lFlareNames.m_pData, pBase);
            pLight->m_lFlareNames.m_pData = align_array(pLight->m_lFlareNames.m_pData, sizeof(char*), pLight->m_lFlareNames.m_count);
            for (int i = 0; i < pLight->m_lFlareNames.m_count; i++) {
                ByteSwap(reinterpret_cast<uint64_t*>(&pLight->m_lFlareNames[i]));
                pLight->m_lFlareNames[i] = Rebase(pLight->m_lFlareNames[i], pBase);
            }
        } else {
            pLight->m_lFlareNames.m_pData = 0;
        }
        if (pLight->m_lFlareSizes.m_count) {
            pLight->m_lFlareSizes.m_pData = Rebase(pLight->m_lFlareSizes.m_pData, pBase);
            pLight->m_lFlareSizes.m_pData = align_array(pLight->m_lFlareSizes.m_pData, sizeof(float), pLight->m_lFlareSizes.m_count);
            for (int i = 0; i < pLight->m_lFlareSizes.m_count; i++)
                ByteSwap(&pLight->m_lFlareSizes.m_pData[i]);
        } else {
            pLight->m_lFlareSizes.m_pData = 0;
        }
        if (pLight->m_lFlarePositions.m_count) {
            pLight->m_lFlarePositions.m_pData = Rebase(pLight->m_lFlarePositions.m_pData, pBase);
            pLight->m_lFlarePositions.m_pData = align_array(pLight->m_lFlarePositions.m_pData, sizeof(float), pLight->m_lFlarePositions.m_count);
            for (int i = 0; i < pLight->m_lFlarePositions.m_count; i++)
                ByteSwap(&pLight->m_lFlarePositions.m_pData[i]);
        } else {
            pLight->m_lFlarePositions.m_pData = 0;
        }
        if (pLight->m_lFlareColourShifts.m_count) {
            pLight->m_lFlareColourShifts.m_pData = Rebase(pLight->m_lFlareColourShifts.m_pData, pBase);
            pLight->m_lFlareColourShifts.m_pData = align_array(pLight->m_lFlareColourShifts.m_pData, sizeof(Vector), pLight->m_lFlareColourShifts.m_count);
            for (int i = 0; i < pLight->m_lFlareColourShifts.m_count; i++) {
                ByteSwap(&pLight->m_lFlareColourShifts.m_pData[i].x);
                ByteSwap(&pLight->m_lFlareColourShifts.m_pData[i].y);
                ByteSwap(&pLight->m_lFlareColourShifts.m_pData[i].z);
            }
        } else {
            pLight->m_lFlareColourShifts.m_pData = 0;
        }
#else
        // The flare names are an offset table of strings, each re-homed in block memory.
        int nNames = pLight->m_lFlareNames.m_count;
        int* pNameOffsets = static_cast<int*>(ImageAddress(static_cast<unsigned int>(reinterpret_cast<uintptr_t>(pLight->m_lFlareNames.m_pData)), pBase));
        pLight->m_lFlareNames.m_count = 0;
        if (nNames > 0) {
            pLight->m_lFlareNames.m_pData =
                static_cast<char**>(PointerMap::s_pointerMap.TakeBlockMemory(nNames * sizeof(char*)));
            for (int i = 0; i < nNames; i++) {
                char* pszSource = static_cast<char*>(ImageAddress(pNameOffsets[i], pBase));
                char* pszName =
                    static_cast<char*>(PointerMap::s_pointerMap.TakeBlockMemory(static_cast<int>(strlen(pszSource) + 1)));
                strcpy(pszName, pszSource);
                pLight->m_lFlareNames.Add(pszName);
            }
        }
        RelocateList(pLight->m_lFlareSizes, pBase);
        RelocateList(pLight->m_lFlarePositions, pBase);
        RelocateList(pLight->m_lFlareColourShifts, pBase);
#endif
        // The texture list is rebuilt from the names; the image's texture slots are meaningless.
        pLight->m_lFlareTextures.SetSize(pLight->m_lFlareNames.m_count);
        int i = pLight->m_lFlareNames.m_count;
        while (i--)
            pLight->m_lFlareTextures.m_pData[i] =
                AurTextureGetReference(pLight->m_lFlareNames.m_pData[i], 0);
        pLight->AddToFreeList(pLight);
    } else if (nType == MdlNode::MDLNODE_REFERENCE_ID) {
        MdlNodeReference* pReference = static_cast<MdlNodeReference*>(pNode);
        ByteSwap(&pReference->m_bReattachable);
        ResetMdlNodeParts(pReference, pBase);
    } else if (nType == MdlNode::MDLNODE_SKIN_ID) {
        MdlNodeSkin* pSkin = static_cast<MdlNodeSkin*>(pNode);
        ResetTriMeshParts(pSkin, pBase);
        ByteSwap(reinterpret_cast<uint64_t*>(&pSkin->m_lWeights.m_pData));
        ByteSwap(&pSkin->m_lWeights.m_count);
        ByteSwap(&pSkin->m_lWeights.m_capacity);
        ByteSwap(reinterpret_cast<uint32_l_t*>(&pSkin->m_nBoneWeightsOfs));
        ByteSwap(reinterpret_cast<uint32_l_t*>(&pSkin->m_nBoneIndicesOfs));
        ByteSwap(&pSkin->m_nBoneCount);
        ByteSwap(reinterpret_cast<uint64_t*>(&pSkin->m_paBoneMap));
        ByteSwap(reinterpret_cast<uint64_t*>(&pSkin->m_lQBoneRefInv.m_pData));
        ByteSwap(&pSkin->m_lQBoneRefInv.m_count);
        ByteSwap(&pSkin->m_lQBoneRefInv.m_capacity);
        ByteSwap(reinterpret_cast<uint64_t*>(&pSkin->m_lTBoneRefInv.m_pData));
        ByteSwap(&pSkin->m_lTBoneRefInv.m_count);
        ByteSwap(&pSkin->m_lTBoneRefInv.m_capacity);
        ByteSwap(reinterpret_cast<uint64_t*>(&pSkin->m_lBoneConstantIndices.m_pData));
        ByteSwap(&pSkin->m_lBoneConstantIndices.m_count);
        ByteSwap(&pSkin->m_lBoneConstantIndices.m_capacity);
        // The skin's bone map holds 17 entries.
        for (int i = 0; i < static_cast<int>(sizeof(static_cast<MdlNodeSkin32*>(0)->m_aBoneNodeIndices) / sizeof(short)); i++)
            ByteSwap(&pSkin->m_aBoneNodeIndices[i]);
        pSkin->m_pfnGenVertices = MdlNodeSkinGenVertices;
        pSkin->m_pfnRemoveTemporaryArrays = MdlNodeSkinRemoveTemporaryArrays;
#if defined(__arm__) && !defined(K2_HOST_BUILD)
        if (pSkin->m_nBoneCount) {
            pSkin->m_paBoneMap = Rebase(pSkin->m_paBoneMap, pBase);
            pSkin->m_paBoneMap = align_array(pSkin->m_paBoneMap, sizeof(float), pSkin->m_nBoneCount);
            for (int i = 0; i < pSkin->m_nBoneCount; i++)
                ByteSwap(&pSkin->m_paBoneMap[i]);
        } else {
            pSkin->m_paBoneMap = 0;
        }
        if (pSkin->m_lQBoneRefInv.m_count) {
            pSkin->m_lQBoneRefInv.m_pData = Rebase(pSkin->m_lQBoneRefInv.m_pData, pBase);
            pSkin->m_lQBoneRefInv.m_pData = align_array(pSkin->m_lQBoneRefInv.m_pData, sizeof(Quaternion), pSkin->m_lQBoneRefInv.m_count);
            for (int i = 0, j = 0; i < pSkin->m_lQBoneRefInv.m_count; i++, j += 4) {
                ByteSwap(&reinterpret_cast<float*>(pSkin->m_lQBoneRefInv.m_pData)[j]);
                ByteSwap(&reinterpret_cast<float*>(pSkin->m_lQBoneRefInv.m_pData)[j + 1]);
                ByteSwap(&reinterpret_cast<float*>(pSkin->m_lQBoneRefInv.m_pData)[j + 2]);
                ByteSwap(&reinterpret_cast<float*>(pSkin->m_lQBoneRefInv.m_pData)[j + 3]);
            }
        } else {
            pSkin->m_lQBoneRefInv.m_pData = 0;
        }
        if (pSkin->m_lTBoneRefInv.m_count) {
            pSkin->m_lTBoneRefInv.m_pData = Rebase(pSkin->m_lTBoneRefInv.m_pData, pBase);
            pSkin->m_lTBoneRefInv.m_pData = align_array(pSkin->m_lTBoneRefInv.m_pData, sizeof(Vector), pSkin->m_lTBoneRefInv.m_count);
            for (int i = 0; i < pSkin->m_lTBoneRefInv.m_count; i++) {
                ByteSwap(&pSkin->m_lTBoneRefInv.m_pData[i].x);
                ByteSwap(&pSkin->m_lTBoneRefInv.m_pData[i].y);
                ByteSwap(&pSkin->m_lTBoneRefInv.m_pData[i].z);
            }
        } else {
            pSkin->m_lTBoneRefInv.m_pData = 0;
        }
        if (pSkin->m_lBoneConstantIndices.m_count) {
            pSkin->m_lBoneConstantIndices.m_pData = Rebase(pSkin->m_lBoneConstantIndices.m_pData, pBase);
            pSkin->m_lBoneConstantIndices.m_pData = align_array(pSkin->m_lBoneConstantIndices.m_pData, sizeof(int), pSkin->m_lBoneConstantIndices.m_count);
            for (int i = 0; i < pSkin->m_lBoneConstantIndices.m_count; i++)
                ByteSwap(&pSkin->m_lBoneConstantIndices.m_pData[i]);
        } else {
            pSkin->m_lBoneConstantIndices.m_pData = 0;
        }
#else
        RelocateArray(pSkin->m_paBoneMap, pSkin->m_nBoneCount, sizeof(float), pBase);
        RelocateList(pSkin->m_lQBoneRefInv, pBase);
        RelocateList(pSkin->m_lTBoneRefInv, pBase);
        RelocateList(pSkin->m_lBoneConstantIndices, pBase);
#endif
    } else if (nType == MdlNode::MDLNODE_TRIGGER_ID) {
        ResetMdlNodeParts(pNode, pBase);
    } else if (nType == MdlNode::MDLNODE_LIGHTSABER_ID) {
        MdlNodeLightsaber* pSaber = static_cast<MdlNodeLightsaber*>(pNode);
        ResetTriMeshParts(pSaber, pBase);
        ByteSwap(reinterpret_cast<uint64_t*>(&pSaber->m_paPositions));
        ByteSwap(reinterpret_cast<uint64_t*>(&pSaber->m_aTexCoords));
        ByteSwap(reinterpret_cast<uint64_t*>(&pSaber->m_aNormals));
        pSaber->m_pfnGenVertices = MdlNodeTriMeshGenVertices;
        pSaber->m_pfnRemoveTemporaryArrays = MdlNodeTriMeshRemoveTemporaryArrays;
        // The two blade pools take 32 bytes per piece vertex, and a 20-byte (three position floats
        // and two texture floats) vertex per segment vertex per back segment. NUM_SEGMENT_VERTS is
        // read signed here although its declared type is unsigned short.
        GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(0),
                              MdlNodeLightsaber::NUM_PIECE_VERTS * 32, 2, 0x1012,
                              &pSaber->m_anBladePools[0]);
        GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(0),
                              static_cast<short>(MdlNodeLightsaber::NUM_SEGMENT_VERTS)
                                  * MdlNodeLightsaber::NUM_BACK_SEGMENTS * 5 * sizeof(float),
                              2, 0x1010, &pSaber->m_anBladePools[1]);
#if defined(__arm__) && !defined(K2_HOST_BUILD)
        pSaber->m_paPositions = Rebase(pSaber->m_paPositions, pBase);
        pSaber->m_aTexCoords = Rebase(pSaber->m_aTexCoords, pBase);
        pSaber->m_aNormals = Rebase(pSaber->m_aNormals, pBase);
        pSaber->m_paPositions = reinterpret_cast<Vector3*>(align_array(
            reinterpret_cast<RenderVertexV*>(pSaber->m_paPositions), sizeof(RenderVertexV), static_cast<short>(pSaber->m_nVertexCount)));
        pSaber->m_aTexCoords = reinterpret_cast<Vector2*>(align_array(
            reinterpret_cast<RenderVertexT*>(pSaber->m_aTexCoords), sizeof(RenderVertexT), static_cast<short>(pSaber->m_nVertexCount)));
        pSaber->m_aNormals = reinterpret_cast<Vector3*>(align_array(
            reinterpret_cast<RenderVertexN*>(pSaber->m_aNormals), sizeof(RenderVertexN), static_cast<short>(pSaber->m_nVertexCount)));
#else
        void* pSource = ImageAddress(reinterpret_cast<uintptr_t>(pSaber->m_paPositions), pBase);
        uint64_t nSize = static_cast<short>(pSaber->m_nVertexCount) * sizeof(Vector3);
        pSaber->m_paPositions = static_cast<Vector3*>(PointerMap::s_pointerMap.TakeBlockMemory(static_cast<int>(nSize)));
        memcpy(pSaber->m_paPositions, pSource, nSize);  // idiom-exempt: a bulk image copy
        pSource = ImageAddress(reinterpret_cast<uintptr_t>(pSaber->m_aTexCoords), pBase);
        nSize = static_cast<short>(pSaber->m_nVertexCount) * sizeof(Vector2);
        pSaber->m_aTexCoords = static_cast<Vector2*>(PointerMap::s_pointerMap.TakeBlockMemory(static_cast<int>(nSize)));
        memcpy(pSaber->m_aTexCoords, pSource, nSize);  // idiom-exempt: a bulk image copy
        pSource = ImageAddress(reinterpret_cast<uintptr_t>(pSaber->m_aNormals), pBase);
        nSize = static_cast<short>(pSaber->m_nVertexCount) * sizeof(Vector3);
        pSaber->m_aNormals = static_cast<Vector3*>(PointerMap::s_pointerMap.TakeBlockMemory(static_cast<int>(nSize)));
        memcpy(pSaber->m_aNormals, pSource, nSize);  // idiom-exempt: a bulk image copy
#endif
        for (int64_t i = 0; i < static_cast<short>(pSaber->m_nVertexCount); i++) {
            ByteSwap(&pSaber->m_paPositions[i].x);
            ByteSwap(&pSaber->m_paPositions[i].y);
            ByteSwap(&pSaber->m_paPositions[i].z);
            ByteSwap(&pSaber->m_aTexCoords[i].u);
            ByteSwap(&pSaber->m_aTexCoords[i].v);
            ByteSwap(&pSaber->m_aNormals[i].x);
            ByteSwap(&pSaber->m_aNormals[i].y);
            ByteSwap(&pSaber->m_aNormals[i].z);
        }
    } else if (nType == MdlNode::MDLNODE_TRIMESH_ID) {
        MdlNodeTriMesh* pMesh = static_cast<MdlNodeTriMesh*>(pNode);
        pMesh->m_pfnGenVertices = MdlNodeTriMeshGenVertices;
        pMesh->m_pfnRemoveTemporaryArrays = MdlNodeTriMeshRemoveTemporaryArrays;
        ResetTriMeshParts(pMesh, pBase);
    } else {
        return;
    }
#if defined(__arm__) && !defined(K2_HOST_BUILD)
    if (pOldNode != pNode) {
        if (s_ppAnimationRoot && *s_ppAnimationRoot == pOldNode)
            *s_ppAnimationRoot = pNode;
        for (int i = 0; i < pNode->m_listChildren.m_count; i++)
            pNode->m_listChildren.m_pData[i]->m_pParent = pNode;
    }
#endif
}

// Re-points the bounding-box tree through PointerMap::CreateAABB, depth-first. The second child's
// recursion is a tail call, which becomes a loop back to the top.
void InputBinary::ResetAABBTree(AABB*& pAABB, unsigned char* pBase)
{
    ByteSwap(&pAABB->min.x);
    ByteSwap(&pAABB->min.y);
    ByteSwap(&pAABB->min.z);
    ByteSwap(&pAABB->max.x);
    ByteSwap(&pAABB->max.y);
    ByteSwap(&pAABB->max.z);
    ByteSwap(reinterpret_cast<uint64_t*>(&pAABB->pChild0));
    ByteSwap(reinterpret_cast<uint64_t*>(&pAABB->pChild1));
    ByteSwap(&pAABB->m_nIndex);
    ByteSwap(&pAABB->m_nDir);
    if (pAABB->pChild0) {
#if defined(__arm__) && !defined(K2_HOST_BUILD)
        pAABB->pChild0 = Rebase(pAABB->pChild0, pBase);
#else
        pAABB->pChild0 = PointerMap::s_pointerMap.CreateAABB(
            static_cast<AABB32*>(ImageAddress(static_cast<unsigned int>(reinterpret_cast<uintptr_t>(pAABB->pChild0)), pBase)));
#endif
        ResetAABBTree(pAABB->pChild0, pBase);
    }
    if (pAABB->pChild1) {
#if defined(__arm__) && !defined(K2_HOST_BUILD)
        pAABB->pChild1 = Rebase(pAABB->pChild1, pBase);
#else
        pAABB->pChild1 = PointerMap::s_pointerMap.CreateAABB(
            static_cast<AABB32*>(ImageAddress(static_cast<unsigned int>(reinterpret_cast<uintptr_t>(pAABB->pChild1)), pBase)));
#endif
        ResetAABBTree(pAABB->pChild1, pBase);
    }
#if defined(__arm__) && !defined(K2_HOST_BUILD)
    AABB* pOldAABB = pAABB;
    if (reinterpret_cast<uintptr_t>(pOldAABB) % 4) {
        pAABB = static_cast<AABB*>(AddTempAlignedArray(sizeof(AABB)));
        memcpy(static_cast<void*>(pAABB), pOldAABB, sizeof(AABB));  // idiom-exempt: a bulk image copy
    }
#endif
}

// Resets the trimesh body shared by every mesh kind, covering the base parts, the header swap, the
// vertex, face and index arrays, then the index payloads, one GLRender pool per bone segment plus
// the optional second pool, and finally the in-place swap of the model's shared vertex pool rows.
// K1 stops at the index pools: it swaps neither them nor the vertex rows.
// The index payloads are 16-bit unless the Mac's gHasRevComps_Mac path is on and the count exceeds
// the ATIMagic preference, in which case they are swapped as 32-bit words, half as many.
#if KOTOR1 && defined(K1_UI_XBOX)
// The swoop HUD's last gear segment (m17mg_camera's Plane14) frames the wide keycap its "abutton"
// texture is in the PC and phone art. The console build draws the pad's round A glyph there
// (aurtexman.cpp), which the keycap's rectangle cut off at both sides, so the quad's texture window
// is widened, about its centre and keeping its proportions, until its longer side spans the whole
// texture.
static void K1ConsoleFitGlyphUVs(unsigned char* pRows, unsigned int nStride, int nTexOfs, int nVertices)
{
    float fMinU = 1e9f, fMaxU = -1e9f, fMinV = 1e9f, fMaxV = -1e9f;
    for (int i = 0; i < nVertices; i++) {
        const float* pUV = reinterpret_cast<const float*>(pRows + nStride * static_cast<unsigned int>(i) + nTexOfs);
        fMinU = pUV[0] < fMinU ? pUV[0] : fMinU;
        fMaxU = pUV[0] > fMaxU ? pUV[0] : fMaxU;
        fMinV = pUV[1] < fMinV ? pUV[1] : fMinV;
        fMaxV = pUV[1] > fMaxV ? pUV[1] : fMaxV;
    }
    const float fSpan = fMaxU - fMinU > fMaxV - fMinV ? fMaxU - fMinU : fMaxV - fMinV;
    if (!(fSpan > 0.0f))
        return;
    const float fMidU = (fMinU + fMaxU) * 0.5f;
    const float fMidV = (fMinV + fMaxV) * 0.5f;
    for (int i = 0; i < nVertices; i++) {
        float* pUV = reinterpret_cast<float*>(pRows + nStride * static_cast<unsigned int>(i) + nTexOfs);
        pUV[0] = 0.5f + (pUV[0] - fMidU) / fSpan;
        pUV[1] = 0.5f + (pUV[1] - fMidV) / fSpan;
    }
}
#endif

void InputBinary::ResetTriMeshParts(MdlNodeTriMesh* pMesh, unsigned char* pBase)
{
    ResetMdlNodeParts(pMesh, pBase);
    ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_faces.m_pData));
    ByteSwap(&pMesh->m_faces.m_count);
    ByteSwap(&pMesh->m_faces.m_capacity);
    ByteSwap(&pMesh->m_vMin.x);
    ByteSwap(&pMesh->m_vMin.y);
    ByteSwap(&pMesh->m_vMin.z);
    ByteSwap(&pMesh->m_vMax.x);
    ByteSwap(&pMesh->m_vMax.y);
    ByteSwap(&pMesh->m_vMax.z);
    ByteSwap(&pMesh->m_fRadius);
    ByteSwap(&pMesh->m_vCentroid.x);
    ByteSwap(&pMesh->m_vCentroid.y);
    ByteSwap(&pMesh->m_vCentroid.z);
    ByteSwap(&pMesh->m_vDiffuse.x);
    ByteSwap(&pMesh->m_vDiffuse.y);
    ByteSwap(&pMesh->m_vDiffuse.z);
    ByteSwap(&pMesh->m_vAmbient.x);
    ByteSwap(&pMesh->m_vAmbient.y);
    ByteSwap(&pMesh->m_vAmbient.z);
    ByteSwap(&pMesh->m_nTransparencyHint);
    ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_lVertexIndices.m_pData));
    ByteSwap(&pMesh->m_lVertexIndices.m_count);
    ByteSwap(&pMesh->m_lVertexIndices.m_capacity);
    ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_lLeftOverFaces.m_pData));
    ByteSwap(&pMesh->m_lLeftOverFaces.m_count);
    ByteSwap(&pMesh->m_lLeftOverFaces.m_capacity);
    ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_lVertexIndicesCount.m_pData));
    ByteSwap(&pMesh->m_lVertexIndicesCount.m_count);
    ByteSwap(&pMesh->m_lVertexIndicesCount.m_capacity);
    ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_lIndexPoolOffsets.m_pData));
    ByteSwap(&pMesh->m_lIndexPoolOffsets.m_count);
    ByteSwap(&pMesh->m_lIndexPoolOffsets.m_capacity);
    ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_lIndexPools.m_pData));
    ByteSwap(&pMesh->m_lIndexPools.m_count);
    ByteSwap(&pMesh->m_lIndexPools.m_capacity);
    ByteSwap(&pMesh->m_nLeftOverPoolOffset);
    ByteSwap(&pMesh->m_nLeftOverPool);
    ByteSwap(reinterpret_cast<int*>(&pMesh->m_nLeftOverIndexCount));
    ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_nPrimitiveType));   // raw-offset: an 8-byte swap of a model file field read as 64-bit
    ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_pPostProcess));
    ByteSwap(&pMesh->m_nAnimateUV);
    ByteSwap(&pMesh->m_fUVDirectionX);
    ByteSwap(&pMesh->m_fUVDirectionY);
    ByteSwap(&pMesh->m_fUVJitter);
    ByteSwap(&pMesh->m_fUVJitterSpeed);
    ByteSwap(&pMesh->m_nVertexStride);
    ByteSwap(reinterpret_cast<uint32_l_t*>(&pMesh->m_uVertexFlags));
    ByteSwap(&pMesh->m_nVertexOfs);
    ByteSwap(&pMesh->m_nNormalOfs);
    ByteSwap(&pMesh->m_nColorOfs);
    ByteSwap(&pMesh->m_nTex0Ofs);
    ByteSwap(&pMesh->m_nTex1Ofs);
    ByteSwap(&pMesh->m_nTex2Ofs);
    ByteSwap(&pMesh->m_nTex3Ofs);
    ByteSwap(&pMesh->m_nTangentOfs);
    ByteSwap(&pMesh->m_nReserved1);
    ByteSwap(&pMesh->m_nReserved2);
    ByteSwap(&pMesh->m_nReserved3);
    ByteSwap(reinterpret_cast<short*>(&pMesh->m_nVertexCount));
    ByteSwap(reinterpret_cast<short*>(&pMesh->m_nTexCoordSets));
    ByteSwap(&pMesh->m_fSurfaceArea);
    ByteSwap(&pMesh->m_fReserved4);
    ByteSwap(&pMesh->m_nGeomBase);
    ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_paVertices));

#if !KOTOR1
    unsigned int nATIMagic = ASL::GetPrefAsUInt32("ATIMagic", 32);
#endif

#if defined(__arm__) && !defined(K2_HOST_BUILD)
    if (static_cast<short>(pMesh->m_nVertexCount) > 0) {
        pMesh->m_paVertices = Rebase(pMesh->m_paVertices, pBase);
        pMesh->m_paVertices = reinterpret_cast<float*>(align_array(
            reinterpret_cast<RenderVertexV*>(pMesh->m_paVertices), sizeof(RenderVertexV), static_cast<short>(pMesh->m_nVertexCount)));
        for (int i = 0; i < static_cast<short>(pMesh->m_nVertexCount); i++) {
            ByteSwap(&reinterpret_cast<RenderVertexV*>(pMesh->m_paVertices)[i].pos[0]);
            ByteSwap(&reinterpret_cast<RenderVertexV*>(pMesh->m_paVertices)[i].pos[1]);
            ByteSwap(&reinterpret_cast<RenderVertexV*>(pMesh->m_paVertices)[i].pos[2]);
        }
    } else {
        pMesh->m_paVertices = 0;
    }
    if (pMesh->m_faces.m_count) {
        pMesh->m_faces.m_pData = Rebase(pMesh->m_faces.m_pData, pBase);
        pMesh->m_faces.m_pData = align_array(pMesh->m_faces.m_pData, sizeof(MaxFace), pMesh->m_faces.m_count);
        for (int i = 0; i < pMesh->m_faces.m_count; i++) {
            ByteSwap(&pMesh->m_faces.m_pData[i].Normal().x);
            ByteSwap(&pMesh->m_faces.m_pData[i].Normal().y);
            ByteSwap(&pMesh->m_faces.m_pData[i].Normal().z);
            ByteSwap(&pMesh->m_faces.m_pData[i].m_fPlaneDist);
            ByteSwap(&pMesh->m_faces.m_pData[i].m_nMaterial);
            ByteSwap(&pMesh->m_faces.m_pData[i].m_anNeighbors[0]);
            ByteSwap(&pMesh->m_faces.m_pData[i].m_anNeighbors[1]);
            ByteSwap(&pMesh->m_faces.m_pData[i].m_anNeighbors[2]);
            ByteSwap(reinterpret_cast<short*>(&pMesh->m_faces.m_pData[i].m_anVertIndices[0]));
            ByteSwap(reinterpret_cast<short*>(&pMesh->m_faces.m_pData[i].m_anVertIndices[1]));
            ByteSwap(reinterpret_cast<short*>(&pMesh->m_faces.m_pData[i].m_anVertIndices[2]));
        }
    } else {
        pMesh->m_faces.m_pData = 0;
    }
    pMesh->m_lVertexIndices.m_pData = pMesh->m_lVertexIndices.m_count ? Rebase(pMesh->m_lVertexIndices.m_pData, pBase) : 0;
    pMesh->m_lVertexIndices.m_pData = align_array(pMesh->m_lVertexIndices.m_pData, sizeof(unsigned int*), pMesh->m_lVertexIndices.m_count);
    if (pMesh->m_lVertexIndicesCount.m_count) {
        pMesh->m_lVertexIndicesCount.m_pData = Rebase(pMesh->m_lVertexIndicesCount.m_pData, pBase);
        pMesh->m_lVertexIndicesCount.m_pData = align_array(pMesh->m_lVertexIndicesCount.m_pData, sizeof(int), pMesh->m_lVertexIndicesCount.m_count);
        for (int i = 0; i < pMesh->m_lVertexIndicesCount.m_count; i++)
            ByteSwap(&pMesh->m_lVertexIndicesCount.m_pData[i]);
    } else {
        pMesh->m_lVertexIndicesCount.m_pData = 0;
    }
    for (int i = 0; i < pMesh->m_lVertexIndices.m_count; i++) {
        ByteSwap(reinterpret_cast<uint64_t*>(&pMesh->m_lVertexIndices[i]));
        pMesh->m_lVertexIndices[i] = Rebase(pMesh->m_lVertexIndices[i], pBase);
    }
    if (pMesh->m_lLeftOverFaces.m_count) {
        pMesh->m_lLeftOverFaces.m_pData = Rebase(pMesh->m_lLeftOverFaces.m_pData, pBase);
        pMesh->m_lLeftOverFaces.m_pData = align_array(pMesh->m_lLeftOverFaces.m_pData, sizeof(unsigned int), pMesh->m_lLeftOverFaces.m_count);
        for (int i = 0; i < pMesh->m_lLeftOverFaces.m_count; i++)
            ByteSwap(reinterpret_cast<uint32_l_t*>(&pMesh->m_lLeftOverFaces.m_pData[i]));
    } else {
        pMesh->m_lLeftOverFaces.m_pData = 0;
    }
    if (pMesh->m_lIndexPools.m_count) {
        pMesh->m_lIndexPools.m_pData = Rebase(pMesh->m_lIndexPools.m_pData, pBase);
        pMesh->m_lIndexPools.m_pData = align_array(pMesh->m_lIndexPools.m_pData, sizeof(uint32_l_t), pMesh->m_lIndexPools.m_count);
        for (int i = 0; i < pMesh->m_lIndexPools.m_count; i++)
            ByteSwap(&pMesh->m_lIndexPools.m_pData[i]);
    } else {
        pMesh->m_lIndexPools.m_pData = 0;
    }
    if (pMesh->m_lIndexPoolOffsets.m_count) {
        pMesh->m_lIndexPoolOffsets.m_pData = Rebase(pMesh->m_lIndexPoolOffsets.m_pData, pBase);
        pMesh->m_lIndexPoolOffsets.m_pData = align_array(pMesh->m_lIndexPoolOffsets.m_pData, sizeof(uint32_l_t), pMesh->m_lIndexPoolOffsets.m_count);
        for (int i = 0; i < pMesh->m_lIndexPoolOffsets.m_count; i++)
            ByteSwap(&pMesh->m_lIndexPoolOffsets.m_pData[i]);
    } else {
        pMesh->m_lIndexPoolOffsets.m_pData = 0;
    }
#else
    // Every read of the vertex count here is signed.
    int64_t nVertices = static_cast<short>(pMesh->m_nVertexCount);
    if (nVertices > 0) {
        void* pSource = ImageAddress(static_cast<int>(reinterpret_cast<intptr_t>(pMesh->m_paVertices)), pBase);
        uint64_t nSize = nVertices * sizeof(Vector3);
        pMesh->m_paVertices = static_cast<float*>(PointerMap::s_pointerMap.TakeBlockMemory(static_cast<int>(nSize)));
        memcpy(pMesh->m_paVertices, pSource, nSize);  // idiom-exempt: a bulk image copy
    } else {
        pMesh->m_paVertices = 0;
    }
    RelocateList<int>(pMesh->m_faces, pBase);

    // The vertex-index lists stay inside the image, and only the pointers are rebased.
    pMesh->m_lVertexIndices.m_pData = pMesh->m_lVertexIndices.m_count
        ? static_cast<unsigned int**>(ImageAddress(reinterpret_cast<uintptr_t>(pMesh->m_lVertexIndices.m_pData), pBase)) : 0;
    RelocateList<unsigned int>(pMesh->m_lVertexIndicesCount, pBase);
    for (int64_t i = 0; i < pMesh->m_lVertexIndices.m_count; i++)
        pMesh->m_lVertexIndices.m_pData[i] =
            static_cast<unsigned int*>(ImageAddress(reinterpret_cast<uintptr_t>(pMesh->m_lVertexIndices.m_pData[i]), pBase));
    RelocateList<unsigned int>(pMesh->m_lLeftOverFaces, pBase);
    RelocateList<unsigned int>(pMesh->m_lIndexPools, pBase);
    RelocateList<unsigned int>(pMesh->m_lIndexPoolOffsets, pBase);

#endif

    // One index pool per bone segment, with the segment's short count at image offset from its own
    // pointer list. An odd count is rounded up and written back so the pool holds whole 32-bit
    // words.
    for (int i = 0; i < pMesh->m_lIndexPools.m_count; i++) {
        int nIndices = pMesh->m_lVertexIndicesCount.m_pData[i];
        unsigned int nOffset = pMesh->m_lIndexPoolOffsets.m_pData[i];
        if (nIndices & 1)
            pMesh->m_lVertexIndicesCount.m_pData[i] = ++nIndices;
        GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(1), nIndices * 2, 2, 0,
                              &pMesh->m_lIndexPools[i]);
        unsigned short* pIndices = static_cast<unsigned short*>(GLRender::LockPool(
            pMesh->m_lIndexPools.m_pData[i], 0, 0, 1));
        memcpy(pIndices, ImageAddress(nOffset, pBase),
               pMesh->m_lVertexIndicesCount.m_pData[i] * sizeof(unsigned short));
#if !KOTOR1
        if (gHasRevComps_Mac
            && static_cast<unsigned int>(pMesh->m_lVertexIndicesCount.m_pData[i]) > nATIMagic) {
            unsigned int* pWords = reinterpret_cast<unsigned int*>(pIndices);
            for (int64_t j = 0; j < pMesh->m_lVertexIndicesCount.m_pData[i] / 2; j++, pWords++)
                ByteSwap(pWords);
        } else {
            for (int64_t j = 0; j < pMesh->m_lVertexIndicesCount.m_pData[i]; j++, pIndices++)
                ByteSwap(pIndices);
        }
#endif
        GLRender::UnlockPool(pMesh->m_lIndexPools.m_pData[i]);
        pMesh->AddToFreeTokenList(pMesh->m_lIndexPools.m_pData[i]);
    }

    // The optional second index pool. Both counts are unsigned here, unlike the vertex counts.
    if (pMesh->m_nLeftOverPool != static_cast<unsigned int>(-1)) {
        unsigned int nIndices = pMesh->m_nLeftOverIndexCount;
        unsigned int nOffset = static_cast<unsigned int>(pMesh->m_nLeftOverPoolOffset);
        if (nIndices & 1)
            pMesh->m_nLeftOverIndexCount = ++nIndices;
        GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(1), nIndices * 2, 2, 0,
                              &pMesh->m_nLeftOverPool);
        unsigned short* pIndices =
            static_cast<unsigned short*>(GLRender::LockPool(pMesh->m_nLeftOverPool, 0, 0, 1));
        memcpy(pIndices, ImageAddress(nOffset, pBase),
               pMesh->m_nLeftOverIndexCount * sizeof(unsigned short));
#if !KOTOR1
        if (gHasRevComps_Mac && pMesh->m_nLeftOverIndexCount > nATIMagic) {
            unsigned int* pWords = reinterpret_cast<unsigned int*>(pIndices);
            for (uint64_t j = 0; j < pMesh->m_nLeftOverIndexCount / 2; j++, pWords++)
                ByteSwap(pWords);
        } else {
            for (uint64_t j = 0; j < pMesh->m_nLeftOverIndexCount; j++, pIndices++)
                ByteSwap(pIndices);
        }
#endif
        GLRender::UnlockPool(pMesh->m_nLeftOverPool);
        pMesh->AddToFreeTokenList(pMesh->m_nLeftOverPool);
    }

#if !KOTOR1
    // In the model's shared vertex pool (uploaded by Read out of the .mdx), swap this mesh's rows
    // in place, word by word, plus the colour word unless the Mac path owns it.
    unsigned char* pPool = static_cast<unsigned char*>(GLRender::LockPool(pMesh->m_pTree->AsModel()->m_nPool, 0, 0, 1));
    for (int i = 0; i < static_cast<short>(pMesh->m_nVertexCount); i++) {
        // The row offset is a 32-bit unsigned product narrowed to int, so the stride arithmetic is
        // unsigned.
        unsigned int* pWords = reinterpret_cast<unsigned int*>(pPool + (static_cast<int64_t>(pMesh->m_nGeomBase)
                                               + static_cast<int>(static_cast<unsigned int>(pMesh->m_nVertexStride) * i)));
        for (uint64_t j = 0; j < pMesh->m_nVertexStride / sizeof(unsigned int); j++, pWords++)
            ByteSwap(pWords);
        if (pMesh->m_nColorOfs != -1 && !gHasRevComps_Mac)
            ByteSwap(reinterpret_cast<unsigned int*>(pPool + static_cast<int>(static_cast<unsigned int>(pMesh->m_nVertexStride) * i) + pMesh->m_nGeomBase
                                     + pMesh->m_nColorOfs));
    }
    GLRender::UnlockPool(pMesh->m_pTree->AsModel()->m_nPool);
#elif defined(K1_UI_XBOX)
    if (pMesh->m_nTex0Ofs != -1 && strcasecmp(pMesh->m_szTexture, "abutton") == 0) {
        unsigned char* pPool = static_cast<unsigned char*>(GLRender::LockPool(pMesh->m_pTree->AsModel()->m_nPool, 0, 0, 1));
        K1ConsoleFitGlyphUVs(pPool + pMesh->m_nGeomBase, pMesh->m_nVertexStride, pMesh->m_nTex0Ofs,
                             static_cast<short>(pMesh->m_nVertexCount));
        GLRender::UnlockPool(pMesh->m_pTree->AsModel()->m_nPool);
    }
#endif
    RyanTotalLevelVertices += static_cast<short>(pMesh->m_nVertexCount);
    RyanTotalLevelVertSize += pMesh->m_nVertexStride * static_cast<short>(pMesh->m_nVertexCount);
}

// The base-node relocation every kind runs, covering the owning tree, the parent link, the children
// (each created and then recursively reset through ResetMdlNode), the controller table (whose
// target offsets are re-based to the 64-bit Part layout through Part::GetDefaultOffset64) and the
// controller key floats.
void InputBinary::ResetMdlNodeParts(MdlNode* pNode, unsigned char* pBase)
{
#if defined(__arm__) && !defined(K2_HOST_BUILD)
    pNode->m_pTree = Rebase(pNode->m_pTree, pBase);
    pNode->m_pParent = pNode->m_pParent ? Rebase(pNode->m_pParent, pBase) : 0;
    if (pNode->m_listChildren.m_count) {
        pNode->m_listChildren.m_pData = Rebase(pNode->m_listChildren.m_pData, pBase);
        pNode->m_listChildren.m_pData = align_array(pNode->m_listChildren.m_pData, sizeof(MdlNode*), pNode->m_listChildren.m_count);
        for (int i = 0; i < pNode->m_listChildren.m_count; i++) {
            ByteSwap(reinterpret_cast<uint64_t*>(&pNode->m_listChildren.m_pData[i]));
            pNode->m_listChildren.m_pData[i] = Rebase(pNode->m_listChildren.m_pData[i], pBase);
            ResetMdlNode(pNode->m_listChildren.m_pData[i], pBase);
        }
    } else {
        pNode->m_listChildren.m_pData = 0;
    }
    if (pNode->m_listControllers.m_count) {
        pNode->m_listControllers.m_pData = Rebase(pNode->m_listControllers.m_pData, pBase);
        pNode->m_listControllers.m_pData = align_array(pNode->m_listControllers.m_pData, sizeof(NewController), pNode->m_listControllers.m_count);
        for (int i = 0; i < pNode->m_listControllers.m_count; i++) {
            ByteSwap(&pNode->m_listControllers.m_pData[i].m_target.m_nOffset);
            ByteSwap(&pNode->m_listControllers.m_pData[i].m_target.m_nDefaultOffset);
            ByteSwap(&pNode->m_listControllers.m_pData[i].m_target.m_nKeyCount);
            ByteSwap(&pNode->m_listControllers.m_pData[i].m_keys.m_nTimeIndex);
            ByteSwap(&pNode->m_listControllers.m_pData[i].m_keys.m_nValueIndex);
        }
    } else {
        pNode->m_listControllers.m_pData = 0;
    }
    if (pNode->m_listFloats.m_count) {
        pNode->m_listFloats.m_pData = Rebase(pNode->m_listFloats.m_pData, pBase);
        pNode->m_listFloats.m_pData = align_array(pNode->m_listFloats.m_pData, sizeof(float), pNode->m_listFloats.m_count);
        for (int i = 0; i < pNode->m_listFloats.m_count; i++)
            ByteSwap(&pNode->m_listFloats.m_pData[i]);
    } else {
        pNode->m_listFloats.m_pData = 0;
    }
#else
    pNode->m_pTree = PointerMap::s_pointerMap.CreateMaxTreeNode(
        static_cast<MaxTree32*>(ImageAddress(static_cast<int>(reinterpret_cast<intptr_t>(pNode->m_pTree)), pBase)));
    pNode->m_pParent = pNode->m_pParent
        ? PointerMap::s_pointerMap.CreateMdlNode(
              static_cast<MdlNode32*>(ImageAddress(static_cast<unsigned int>(reinterpret_cast<uintptr_t>(pNode->m_pParent)), pBase)))
        : 0;

    int nChildren = pNode->m_listChildren.m_count;
    if (nChildren == 0) {
        pNode->m_listChildren.m_pData = 0;
    } else {
        int* pChildOffsets = static_cast<int*>(ImageAddress(static_cast<unsigned int>(reinterpret_cast<uintptr_t>(pNode->m_listChildren.m_pData)), pBase));
        pNode->m_listChildren.m_count = 0;
        if (nChildren > 0) {
            pNode->m_listChildren.m_pData =
                static_cast<MdlNode**>(PointerMap::s_pointerMap.TakeBlockMemory(nChildren * sizeof(MdlNode*)));
            for (int i = 0; i < nChildren; i++) {
                pNode->m_listChildren.Add(
                    PointerMap::s_pointerMap.CreateMdlNode(static_cast<MdlNode32*>(ImageAddress(pChildOffsets[i], pBase))));
                ResetMdlNode(pNode->m_listChildren.m_pData[i], pBase);
            }
        }
    }

    RelocateList(pNode->m_listControllers, pBase);
    // The flag and the argument go through one element address, since the store after the call
    // re-indexes; NewController's fields sit in an anonymous union, so the address has to be held or
    // m_pData is reloaded after the or-assign.
    for (int64_t i = 0; i < pNode->m_listControllers.m_count; i++) {
        NewController* pController = &pNode->m_listControllers.m_pData[i];
#if !defined(__arm__)
        pController->m_target.m_nOffset |= NewController::kTargetUnconverted;
#endif
        pNode->m_listControllers.m_pData[i].m_target.m_nDefaultOffset = static_cast<short>(Part::GetDefaultOffset64(pController->m_target.m_nDefaultOffset));
    }
    RelocateList(pNode->m_listFloats, pBase);
#endif
}

// Default controller offset per node format, from the controller's own table. A negative index
// returns the index itself, and an index with no entry returns -1.
//
// The attributes on this definition are deliberate, since the body has to live outside the class
// for the local static and its map to keep one shared instance.
inline int Part::GetDefaultOffset64(int nIndex) {
    int nOffset = nIndex;
    if (nIndex < 0)
        return nOffset;
    static std::map<int, int> offsetMapPart = { { 16, 24 }, { 28, 36 } };
    if (offsetMapPart.find(nIndex) == offsetMapPart.end())
        return -1;
    return offsetMapPart[nIndex];
}

// The .mdl/.mdx image writer, the inverse of ReadSync.
//
// The output is a relocatable image of the runtime Model tree, where every pointer field is
// rewritten with the byte offset of the object it pointed at, and the objects are appended in a
// fixed order. Two tree walkers do the heavy lifting, MDLWriteCollect (the sizes) and MDLWriteNode
// (the image).

// The writer's two tree walkers and their helpers, all file-local. The image they fill is the
// blitted runtime objects themselves, so a slot is addressed through the object's own type and an
// offset is stored where the pointer was.
static void MDLWriteCollect(MDLWriteContext* pCtx, MdlNode* pNode);
static void MDLWriteNode(MDLWriteContext* pCtx, MdlNode* pNode, unsigned char* pOut,
                         uint32_l_t* pnOffset);

// An image offset, stored where a blitted object's pointer was.
struct MDLImageOffset {
    uint64_t m_nOffset;
    template <class T> operator T*() const { return reinterpret_cast<T*>(m_nOffset); }
};

// A blitted object's image, at nBase in the image buffer.
template <class T>
static inline T* MDLImage(unsigned char* pOut, unsigned int nBase)
{
    return reinterpret_cast<T*>(pOut + nBase);
}

// The table an image pointer slot names: the slot already holds the table's image offset.
template <class T>
static inline T* MDLImageAt(unsigned char* pOut, T* pSlot)
{
    return reinterpret_cast<T*>(pOut + reinterpret_cast<uintptr_t>(pSlot));
}

// Appends a list's elements at *pnOffset and points the image's copy of the list at them. The
// image's capacity is set to the count, so the reader sees an exactly sized list.
template <class T>
static inline void MDLWriteList(List<T>& list, unsigned char* pOut, uint32_l_t* pnOffset,
                                List<T>& image)
{
    uint64_t nSize = list.m_count * sizeof(T);
    memcpy(pOut + *pnOffset, list.m_pData, nSize);  // idiom-exempt: a bulk image copy
    image.m_capacity = list.m_count;
    *pnOffset += static_cast<unsigned int>(nSize);
}

// A member of a blitted object's image: the member's address in an image at offset 0, moved to
// the object's own offset.
template <class T>
static inline T& MDLImageSlot(T& slot, unsigned int nBase)
{
    return *reinterpret_cast<T*>(reinterpret_cast<unsigned char*>(&slot) + nBase);
}

// The image offset an already written object landed at, or 0 when it has not been written.
static inline uint64_t MDLFindOffset(MDLWriteContext* pCtx, void* pObject)
{
    for (int64_t i = 0; i < pCtx->m_links.m_count; i++)
        if (pCtx->m_links.m_pData[i]->m_pObject == pObject)
            return pCtx->m_links.m_pData[i]->m_nOffset;
    return 0;
}

// Adds the base node's share of the .mdl size, its child, controller and float tables, then every
// child.
static inline void MDLWriteCollectParts(MDLWriteContext* pCtx, MdlNode* pNode)
{
    pCtx->m_nMdlSize += pNode->m_listControllers.m_count * sizeof(NewController);
    pCtx->m_nMdlSize += pNode->m_listFloats.m_count * sizeof(float);
    pCtx->m_nMdlSize += pNode->m_listChildren.m_count * sizeof(MdlNode*);
    for (int64_t i = 0; i < pNode->m_listChildren.m_count; i++)
        MDLWriteCollect(pCtx, pNode->m_listChildren.m_pData[i]);
}

// Adds a bare base node: its struct and its tables.
static inline void MDLWriteCollectBase(MDLWriteContext* pCtx, MdlNode* pNode)
{
    pCtx->m_nMdlSize += sizeof(MdlNode);
    MDLWriteCollectParts(pCtx, pNode);
}

// Adds a tri-mesh's share, its vertex, face and index tables, the bytes of every index pool it
// owns, and the base node's share.
static void MDLWriteCollectTriMesh(MDLWriteContext* pCtx, MdlNodeTriMesh* pMesh)
{
    pCtx->m_nMdlSize += static_cast<short>(pMesh->m_nVertexCount) * sizeof(Vector3);
    pCtx->m_nMdlSize += pMesh->m_faces.m_count * sizeof(MaxFace);
    pCtx->m_nMdlSize += pMesh->m_lVertexIndices.m_count * sizeof(unsigned int*);
    pCtx->m_nMdlSize += pMesh->m_lVertexIndicesCount.m_count * sizeof(int);
    pCtx->m_nMdlSize += pMesh->m_lLeftOverFaces.m_count * sizeof(unsigned int);
    pCtx->m_nMdlSize += pMesh->m_lIndexPools.m_count * (sizeof(unsigned int) + sizeof(unsigned int));
    for (int64_t i = 0; i < pMesh->m_lIndexPools.m_count; i++)
        pCtx->m_nMdlSize += GLRender::GetPoolSize(pMesh->m_lIndexPools.m_pData[i]);
    if (pMesh->m_nLeftOverPool != static_cast<unsigned int>(-1))
        pCtx->m_nMdlSize += GLRender::GetPoolSize(pMesh->m_nLeftOverPool);
    MDLWriteCollectParts(pCtx, pMesh);
}

static void MDLWriteCollectAABB(MDLWriteContext* pCtx, MdlNodeAABB* pAABB)
{
    pCtx->m_nMdlSize += sizeof(MdlNodeAABB);

    // Count the box tree breadth first, one level per pass.
    List<AABB*> level;
    List<AABB*> next;
    List<AABB*>* pLevel = &level;
    List<AABB*>* pNext = &next;
    pLevel->Add(pAABB->m_pAABB);
    int nBoxes = 0;
    while (pLevel->m_count > 0) {
        for (int i = 0; i < pLevel->m_count; i++) {
            nBoxes++;
            if (pLevel->m_pData[i]->pChild0)
                pNext->Add(pLevel->m_pData[i]->pChild0);
            if (pLevel->m_pData[i]->pChild1)
                pNext->Add(pLevel->m_pData[i]->pChild1);
        }
        pLevel->m_count = 0;
        List<AABB*>* pSwap = pLevel;
        pLevel = pNext;
        pNext = pSwap;
    }
    pCtx->m_nMdlSize += nBoxes * sizeof(AABB);

    MDLWriteCollectTriMesh(pCtx, pAABB);
}

static void MDLWriteCollectAnimMesh(MDLWriteContext* pCtx, MdlNodeAnimMesh* pAnim)
{
    // Three floats per vertex per position frame, two per texture-coordinate frame.
    pCtx->m_nMdlSize += sizeof(MdlNodeAnimMesh)
                      + (pAnim->m_nVertexFrameCount * 3 + pAnim->m_nTexCoordFrameCount * 2)
                        * static_cast<short>(pAnim->m_nVertexCount) * sizeof(float);
    MDLWriteCollectTriMesh(pCtx, pAnim);
}

static void MDLWriteCollectDanglyMesh(MDLWriteContext* pCtx, MdlNodeDanglyMesh* pDangly)
{
    pCtx->m_nMdlSize += sizeof(MdlNodeDanglyMesh);
    pCtx->m_nMdlSize += pDangly->m_lConstraints.m_count * sizeof(float);
    pCtx->m_nMdlSize += static_cast<short>(pDangly->m_nVertexCount) * sizeof(Vector3);
    MDLWriteCollectTriMesh(pCtx, pDangly);
}

static void MDLWriteCollectLight(MDLWriteContext* pCtx, MdlNodeLight* pLight)
{
    pCtx->m_nMdlSize += sizeof(MdlNodeLight);
    pCtx->m_nMdlSize += pLight->m_lFlareNames.m_count * sizeof(char*);
    for (int i = 0; i < pLight->m_lFlareNames.m_count; i++)
        pCtx->m_nMdlSize += static_cast<unsigned int>(strlen(pLight->m_lFlareNames.m_pData[i]) + 1);
    pCtx->m_nMdlSize += pLight->m_lFlareSizes.m_count * sizeof(float);
    pCtx->m_nMdlSize += pLight->m_lFlarePositions.m_count * sizeof(float);
    pCtx->m_nMdlSize += pLight->m_lFlareColourShifts.m_count * sizeof(Vector);
    MDLWriteCollectParts(pCtx, pLight);
}

static void MDLWriteCollectSkin(MDLWriteContext* pCtx, MdlNodeSkin* pSkin)
{
    pCtx->m_nMdlSize += sizeof(MdlNodeSkin);
    pCtx->m_nMdlSize += pSkin->m_nBoneCount * sizeof(float);
    pCtx->m_nMdlSize += pSkin->m_lQBoneRefInv.m_count * sizeof(Quaternion);
    pCtx->m_nMdlSize += pSkin->m_lTBoneRefInv.m_count * sizeof(Vector);
    pCtx->m_nMdlSize += pSkin->m_lBoneConstantIndices.m_count * sizeof(int);
    MDLWriteCollectTriMesh(pCtx, pSkin);
}

static void MDLWriteCollectLightsaber(MDLWriteContext* pCtx, MdlNodeLightsaber* pSaber)
{
    pCtx->m_nMdlSize += sizeof(MdlNodeLightsaber);
    pCtx->m_nMdlSize += static_cast<short>(pSaber->m_nVertexCount) * (2 * sizeof(Vector3) + sizeof(Vector2));
    MDLWriteCollectTriMesh(pCtx, pSaber);
}

// Walks a node tree accumulating the .mdl size of every node and of everything it points at.
static void MDLWriteCollect(MDLWriteContext* pCtx, MdlNode* pNode)
{
    if (pNode->m_nFlags == MdlNode::MDLNODE_AABB_ID) {
        MDLWriteCollectAABB(pCtx, static_cast<MdlNodeAABB*>(pNode));
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_ANIM_ID) {
        MDLWriteCollectAnimMesh(pCtx, static_cast<MdlNodeAnimMesh*>(pNode));
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_BASE_ID) {
        MDLWriteCollectBase(pCtx, pNode);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_CAMERA_ID) {
        MDLWriteCollectBase(pCtx, pNode);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_DANGLY_ID) {
        MDLWriteCollectDanglyMesh(pCtx, static_cast<MdlNodeDanglyMesh*>(pNode));
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_EMITTER_ID) {
        pCtx->m_nMdlSize += sizeof(MdlNodeEmitter);
        MDLWriteCollectParts(pCtx, pNode);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_LIGHT_ID) {
        MDLWriteCollectLight(pCtx, static_cast<MdlNodeLight*>(pNode));
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_REFERENCE_ID) {
        pCtx->m_nMdlSize += sizeof(MdlNodeReference);
        MDLWriteCollectParts(pCtx, pNode);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_SKIN_ID) {
        MDLWriteCollectSkin(pCtx, static_cast<MdlNodeSkin*>(pNode));
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_TRIGGER_ID) {
        // A trigger is written as a bare base node.
        MDLWriteCollectBase(pCtx, pNode);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_LIGHTSABER_ID) {
        MDLWriteCollectLightsaber(pCtx, static_cast<MdlNodeLightsaber*>(pNode));
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_TRIMESH_ID) {
        pCtx->m_nMdlSize += sizeof(MdlNodeTriMesh);
        MDLWriteCollectTriMesh(pCtx, static_cast<MdlNodeTriMesh*>(pNode));
    }
}

// Writes a box tree depth first, each box followed by its first subtree and then its second.
static void MDLWriteAABBTree(AABB* pBox, unsigned char* pOut, uint32_l_t* pnOffset)
{
    __builtin_memcpy(pOut + *pnOffset, pBox, sizeof(AABB));
    unsigned int nBase = *pnOffset;
    *pnOffset += sizeof(AABB);
    if (pBox->pChild0) {
        reinterpret_cast<AABB*>(&pOut[nBase])->pChild0 = MDLImageOffset{*pnOffset};
        MDLWriteAABBTree(pBox->pChild0, pOut, pnOffset);
    }
    if (pBox->pChild1) {
        reinterpret_cast<AABB*>(&pOut[nBase])->pChild1 = MDLImageOffset{*pnOffset};
        MDLWriteAABBTree(pBox->pChild1, pOut, pnOffset);
    }
}

// Writes the base node's tables after the node at nBase. The owning tree and the parent become the
// offsets they were written at, then the child table and every child, the controllers and the
// floats are written.
static void MDLWriteNodeParts(MDLWriteContext* pCtx, MdlNode* pNode, unsigned char* pOut,
                              uint32_l_t* pnOffset, unsigned int nBase)
{
    uint64_t nTree = MDLFindOffset(pCtx, pNode->m_pTree);
    MdlNode* pImage = reinterpret_cast<MdlNode*>(pOut + nBase);
    pImage->m_pTree = MDLImageOffset{nTree};
    if (pNode->m_pParent)
        pImage->m_pParent = MDLImageOffset{MDLFindOffset(pCtx, pNode->m_pParent)};

    pImage->m_listChildren.m_pData = MDLImageOffset{*pnOffset};
    MDLWriteList(pNode->m_listChildren, pOut, pnOffset, pImage->m_listChildren);
    MdlNode** pChildTable = MDLImageAt(pOut, pImage->m_listChildren.m_pData);
    for (int64_t i = 0; i < pNode->m_listChildren.m_count; i++) {
        pChildTable[i] = MDLImageOffset{*pnOffset};
        MDLWriteNode(pCtx, pNode->m_listChildren.m_pData[i], pOut, pnOffset);
    }

    if (pNode->m_listControllers.m_count < 1) {
        // No controllers: the image keeps the blitted list.
    } else {
        pImage->m_listControllers.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pNode->m_listControllers, pOut, pnOffset, pImage->m_listControllers);
    }
    if (pNode->m_listFloats.m_count > 0) {
        pImage->m_listFloats.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pNode->m_listFloats, pOut, pnOffset, pImage->m_listFloats);
    }
}

// The tri-mesh tables every mesh kind shares, then the base node's. A mesh with vertices also gets
// its vertex array and the contents of its index pools; the pool payload offsets go in m_lIndexPoolOffsets,
// which is resized on the live node to one entry per pool first.
static void MDLWriteTriMeshParts(MDLWriteContext* pCtx, MdlNodeTriMesh* pMesh, unsigned char* pOut,
                                 uint32_l_t* pnOffset, unsigned int nBase)
{
    MdlNodeTriMesh* pImage = reinterpret_cast<MdlNodeTriMesh*>(pOut + nBase);
    if (pMesh->m_faces.m_count > 0) {
        pImage->m_faces.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pMesh->m_faces, pOut, pnOffset, pImage->m_faces);
    }
    if (pMesh->m_lLeftOverFaces.m_count > 0) {
        pImage->m_lLeftOverFaces.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pMesh->m_lLeftOverFaces, pOut, pnOffset, pImage->m_lLeftOverFaces);
    }
    pImage->m_lVertexIndicesCount.m_pData = MDLImageOffset{*pnOffset};
    MDLWriteList(pMesh->m_lVertexIndicesCount, pOut, pnOffset, pImage->m_lVertexIndicesCount);
    pImage->m_lVertexIndices.m_pData = 0;

    if (pImage->m_nVertexCount != 0) {
        pImage->m_paVertices = MDLImageOffset{*pnOffset};
        memcpy(pOut + *pnOffset, pMesh->m_paVertices,  // idiom-exempt: a bulk image copy
               static_cast<short>(pMesh->m_nVertexCount) * sizeof(Vector3));
        *pnOffset += static_cast<short>(pMesh->m_nVertexCount) * sizeof(Vector3);

        pMesh->m_lIndexPoolOffsets.SetSize(pMesh->m_lIndexPools.m_count);
        memcpy(&pImage->m_lIndexPoolOffsets, &pMesh->m_lIndexPoolOffsets, sizeof(pImage->m_lIndexPoolOffsets));
        pImage->m_lIndexPoolOffsets.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pMesh->m_lIndexPoolOffsets, pOut, pnOffset, pImage->m_lIndexPoolOffsets);
        pImage->m_lIndexPools.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pMesh->m_lIndexPools, pOut, pnOffset, pImage->m_lIndexPools);

        // Each pool's payload offset is stored pointer-wide into the 4-byte table (4 bytes in the
        // 32-bit images, 8 on 64-bit), so on 64-bit every entry spills over the next one and the last
        // spills past the table.
        for (int i = 0; i < pMesh->m_lIndexPools.m_count; i++) {
            void* pPool = GLRender::LockPool(pMesh->m_lIndexPools.m_pData[i], 0, 0, 8);
            *static_cast<uint64_t*>(ImageAddress(reinterpret_cast<uintptr_t>(&pImage->m_lIndexPoolOffsets.m_pData[i]), pOut)) = *pnOffset;
            memcpy(pOut + *pnOffset, pPool,  // idiom-exempt: a pool's byte count
                   GLRender::GetPoolSize(pMesh->m_lIndexPools.m_pData[i]));
            *pnOffset += GLRender::GetPoolSize(pMesh->m_lIndexPools.m_pData[i]);
            GLRender::UnlockPool(pMesh->m_lIndexPools.m_pData[i]);
        }

        if (pMesh->m_nLeftOverPool != static_cast<unsigned int>(-1)) {
            void* pPool = GLRender::LockPool(pMesh->m_nLeftOverPool, 0, 0, 8);
            pImage->m_nLeftOverPoolOffset = *pnOffset;
            memcpy(pOut + *pnOffset, pPool,  // idiom-exempt: a pool's byte count
                   GLRender::GetPoolSize(pMesh->m_nLeftOverPool));
            *pnOffset += GLRender::GetPoolSize(pMesh->m_nLeftOverPool);
            GLRender::UnlockPool(pMesh->m_nLeftOverPool);
        } else {
            pImage->m_nLeftOverPoolOffset = -1;
            pImage->m_nLeftOverPool = static_cast<unsigned int>(-1);
        }
    }

    MDLWriteNodeParts(pCtx, pMesh, pOut, pnOffset, nBase);
}

static void MDLWriteAABB(MDLWriteContext* pCtx, MdlNodeAABB* pAABB, unsigned char* pOut, uint32_l_t* pnOffset)
{
    __builtin_memcpy(pOut + *pnOffset, pAABB, sizeof(MdlNodeAABB));
    unsigned int nBase = *pnOffset;
    *pnOffset += sizeof(MdlNodeAABB);
    if (pAABB->m_pAABB) {
        MDLImage<MdlNodeAABB>(pOut, nBase)->m_pAABB = MDLImageOffset{*pnOffset};
        MDLWriteAABBTree(pAABB->m_pAABB, pOut, pnOffset);
    }
    MDLWriteTriMeshParts(pCtx, pAABB, pOut, pnOffset, nBase);
}

static void MDLWriteAnimMesh(MDLWriteContext* pCtx, MdlNodeAnimMesh* pAnim, unsigned char* pOut, uint32_l_t* pnOffset)
{
    __builtin_memcpy(pOut + *pnOffset, pAnim, sizeof(MdlNodeAnimMesh));
    unsigned int nBase = *pnOffset;
    *pnOffset += sizeof(MdlNodeAnimMesh);
    if (pAnim->m_lAnimVerts.m_count > 0) {
        MDLImage<MdlNodeAnimMesh>(pOut, nBase)->m_lAnimVerts.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pAnim->m_lAnimVerts, pOut, pnOffset, MDLImage<MdlNodeAnimMesh>(pOut, nBase)->m_lAnimVerts);
    }
    if (pAnim->m_lAnimTVerts.m_count > 0) {
        MDLImage<MdlNodeAnimMesh>(pOut, nBase)->m_lAnimTVerts.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pAnim->m_lAnimTVerts, pOut, pnOffset, MDLImage<MdlNodeAnimMesh>(pOut, nBase)->m_lAnimTVerts);
    }
    if (pAnim->m_lAnimNormals.m_count > 0) {
        MDLImage<MdlNodeAnimMesh>(pOut, nBase)->m_lAnimNormals.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pAnim->m_lAnimNormals, pOut, pnOffset, MDLImage<MdlNodeAnimMesh>(pOut, nBase)->m_lAnimNormals);
    }
    if (pAnim->m_paVertexFrames) {
        MDLImage<MdlNodeAnimMesh>(pOut, nBase)->m_paVertexFrames = MDLImageOffset{*pnOffset};
        memcpy(pOut + *pnOffset, pAnim->m_paVertexFrames,  // idiom-exempt: a bulk image copy
               sizeof(Vector3) * pAnim->m_nVertexFrameCount * static_cast<short>(pAnim->m_nVertexCount));
        *pnOffset += pAnim->m_nVertexFrameCount * static_cast<short>(pAnim->m_nVertexCount) * sizeof(Vector3);
    }
    if (pAnim->m_paTexCoordFrames) {
        MDLImage<MdlNodeAnimMesh>(pOut, nBase)->m_paTexCoordFrames = MDLImageOffset{*pnOffset};
        memcpy(pOut + *pnOffset, pAnim->m_paTexCoordFrames,  // idiom-exempt: a bulk image copy
               sizeof(Vector2) * pAnim->m_nTexCoordFrameCount * static_cast<short>(pAnim->m_nVertexCount));
        *pnOffset += pAnim->m_nTexCoordFrameCount * static_cast<short>(pAnim->m_nVertexCount) * sizeof(Vector2);
    }
    MDLWriteTriMeshParts(pCtx, pAnim, pOut, pnOffset, nBase);
}

static void MDLWriteDanglyMesh(MDLWriteContext* pCtx, MdlNodeDanglyMesh* pDangly, unsigned char* pOut, uint32_l_t* pnOffset)
{
    __builtin_memcpy(pOut + *pnOffset, pDangly, sizeof(MdlNodeDanglyMesh));
    unsigned int nBase = *pnOffset;
    *pnOffset += sizeof(MdlNodeDanglyMesh);
    MDLImage<MdlNodeDanglyMesh>(pOut, nBase)->m_lConstraints.m_pData = MDLImageOffset{*pnOffset};
    MDLWriteList(pDangly->m_lConstraints, pOut, pnOffset, MDLImage<MdlNodeDanglyMesh>(pOut, nBase)->m_lConstraints);
    MDLImage<MdlNodeDanglyMesh>(pOut, nBase)->m_pVertexSource = MDLImageOffset{*pnOffset};
    memcpy(pOut + *pnOffset, pDangly->m_pVertexSource,  // idiom-exempt: a bulk image copy
           static_cast<short>(pDangly->m_nVertexCount) * sizeof(Vector3));
    *pnOffset += static_cast<short>(pDangly->m_nVertexCount) * sizeof(Vector3);
    MDLWriteTriMeshParts(pCtx, pDangly, pOut, pnOffset, nBase);
}

static void MDLWriteLight(MDLWriteContext* pCtx, MdlNodeLight* pLight, unsigned char* pOut, uint32_l_t* pnOffset)
{
    __builtin_memcpy(pOut + *pnOffset, pLight, sizeof(MdlNodeLight));
    unsigned int nBase = *pnOffset;
    *pnOffset += sizeof(MdlNodeLight);
    if (pLight->m_lFlareNames.m_count > 0) {
        MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareNames.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pLight->m_lFlareNames, pOut, pnOffset, MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareNames);
        char** pNameTable = static_cast<char**>(ImageAddress(
            reinterpret_cast<uint64_t>(MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareNames.m_pData), pOut));
        for (int64_t i = 0; i < pLight->m_lFlareNames.m_count; i++) {
            int nLength = static_cast<int>(strlen(pLight->m_lFlareNames.m_pData[i])) + 1;
            pNameTable[i] = MDLImageOffset{*pnOffset};
            memcpy(pOut + *pnOffset, pLight->m_lFlareNames.m_pData[i], nLength);  // idiom-exempt: a bulk image copy
            *pnOffset += nLength;
        }
    }
    // The flare textures are runtime references; the reader resolves them by name.
    if (pLight->m_lFlareTextures.m_count > 0) {
        MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareTextures.m_pData = 0;
        MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareTextures.m_count = 0;
        MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareTextures.m_capacity = 0;
    }
    if (pLight->m_lFlareSizes.m_count > 0) {
        MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareSizes.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pLight->m_lFlareSizes, pOut, pnOffset, MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareSizes);
    }
    if (pLight->m_lFlarePositions.m_count > 0) {
        MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlarePositions.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pLight->m_lFlarePositions, pOut, pnOffset, MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlarePositions);
    }
    if (pLight->m_lFlareColourShifts.m_count > 0) {
        MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareColourShifts.m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pLight->m_lFlareColourShifts, pOut, pnOffset, MDLImage<MdlNodeLight>(pOut, nBase)->m_lFlareColourShifts);
    }
    MDLWriteNodeParts(pCtx, pLight, pOut, pnOffset, nBase);
}

static void MDLWriteSkin(MDLWriteContext* pCtx, MdlNodeSkin* pSkin, unsigned char* pOut, uint32_l_t* pnOffset)
{
    __builtin_memcpy(pOut + *pnOffset, pSkin, sizeof(MdlNodeSkin));
    unsigned int nBase = *pnOffset;
    *pnOffset += sizeof(MdlNodeSkin);
    MDLImage<MdlNodeSkin>(pOut, nBase)->m_paBoneMap = MDLImageOffset{*pnOffset};
    memcpy(pOut + *pnOffset, pSkin->m_paBoneMap,  // idiom-exempt: a bulk image copy
           pSkin->m_nBoneCount * sizeof(float));
    *pnOffset += pSkin->m_nBoneCount * sizeof(float);
    MDLImage<MdlNodeSkin>(pOut, nBase)->m_lQBoneRefInv.m_pData = MDLImageOffset{*pnOffset};
    MDLWriteList(pSkin->m_lQBoneRefInv, pOut, pnOffset, MDLImage<MdlNodeSkin>(pOut, nBase)->m_lQBoneRefInv);
    MDLImage<MdlNodeSkin>(pOut, nBase)->m_lTBoneRefInv.m_pData = MDLImageOffset{*pnOffset};
    MDLWriteList(pSkin->m_lTBoneRefInv, pOut, pnOffset, MDLImage<MdlNodeSkin>(pOut, nBase)->m_lTBoneRefInv);
    MDLImage<MdlNodeSkin>(pOut, nBase)->m_lBoneConstantIndices.m_pData = MDLImageOffset{*pnOffset};
    MDLWriteList(pSkin->m_lBoneConstantIndices, pOut, pnOffset, MDLImage<MdlNodeSkin>(pOut, nBase)->m_lBoneConstantIndices);
    MDLWriteTriMeshParts(pCtx, pSkin, pOut, pnOffset, nBase);
}

static void MDLWriteLightsaber(MDLWriteContext* pCtx, MdlNodeLightsaber* pSaber, unsigned char* pOut, uint32_l_t* pnOffset)
{
    __builtin_memcpy(pOut + *pnOffset, pSaber, sizeof(MdlNodeLightsaber));
    unsigned int nBase = *pnOffset;
    *pnOffset += sizeof(MdlNodeLightsaber);
    MDLImage<MdlNodeLightsaber>(pOut, nBase)->m_paPositions = MDLImageOffset{*pnOffset};
    memcpy(pOut + *pnOffset, pSaber->m_paPositions,  // idiom-exempt: a bulk image copy
           static_cast<short>(pSaber->m_nVertexCount) * sizeof(Vector3));
    *pnOffset += static_cast<short>(pSaber->m_nVertexCount) * sizeof(Vector3);
    MDLImage<MdlNodeLightsaber>(pOut, nBase)->m_aNormals = MDLImageOffset{*pnOffset};
    memcpy(pOut + *pnOffset, pSaber->m_aNormals,  // idiom-exempt: a bulk image copy
           static_cast<short>(pSaber->m_nVertexCount) * sizeof(Vector3));
    *pnOffset += static_cast<short>(pSaber->m_nVertexCount) * sizeof(Vector3);
    MDLImage<MdlNodeLightsaber>(pOut, nBase)->m_aTexCoords = MDLImageOffset{*pnOffset};
    memcpy(pOut + *pnOffset, pSaber->m_aTexCoords,  // idiom-exempt: a bulk image copy
           static_cast<short>(pSaber->m_nVertexCount) * sizeof(Vector2));
    *pnOffset += static_cast<short>(pSaber->m_nVertexCount) * sizeof(Vector2);
    MDLWriteTriMeshParts(pCtx, pSaber, pOut, pnOffset, nBase);
}

// Serializes a node recursively. Records the node's offset, blits it at *pnOffset, appends the
// kind's own arrays and then the shared tri-mesh and base-node tables.
static void MDLWriteNode(MDLWriteContext* pCtx, MdlNode* pNode, unsigned char* pOut,
                         uint32_l_t* pnOffset)
{
    MDLNodeLink* pLink = new MDLNodeLink;
    pLink->m_pObject = pNode;
    pLink->m_nOffset = *pnOffset;
    pCtx->m_links.Add(pLink);

    if (pNode->m_nFlags == MdlNode::MDLNODE_AABB_ID) {
        MDLWriteAABB(pCtx, static_cast<MdlNodeAABB*>(pNode), pOut, pnOffset);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_ANIM_ID) {
        MDLWriteAnimMesh(pCtx, static_cast<MdlNodeAnimMesh*>(pNode), pOut, pnOffset);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_BASE_ID) {
        __builtin_memcpy(pOut + *pnOffset, pNode, sizeof(MdlNode));
        unsigned int nBase = *pnOffset;
        *pnOffset += sizeof(MdlNode);
        MDLWriteNodeParts(pCtx, pNode, pOut, pnOffset, nBase);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_CAMERA_ID) {
        __builtin_memcpy(pOut + *pnOffset, pNode, sizeof(MdlNodeCamera));
        unsigned int nBase = *pnOffset;
        *pnOffset += sizeof(MdlNodeCamera);
        MDLWriteNodeParts(pCtx, pNode, pOut, pnOffset, nBase);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_DANGLY_ID) {
        MDLWriteDanglyMesh(pCtx, static_cast<MdlNodeDanglyMesh*>(pNode), pOut, pnOffset);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_EMITTER_ID) {
        __builtin_memcpy(pOut + *pnOffset, pNode, sizeof(MdlNodeEmitter));
        unsigned int nBase = *pnOffset;
        *pnOffset += sizeof(MdlNodeEmitter);
        MDLWriteNodeParts(pCtx, pNode, pOut, pnOffset, nBase);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_LIGHT_ID) {
        MDLWriteLight(pCtx, static_cast<MdlNodeLight*>(pNode), pOut, pnOffset);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_REFERENCE_ID) {
        __builtin_memcpy(pOut + *pnOffset, pNode, sizeof(MdlNodeReference));
        unsigned int nBase = *pnOffset;
        *pnOffset += sizeof(MdlNodeReference);
        MDLWriteNodeParts(pCtx, pNode, pOut, pnOffset, nBase);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_SKIN_ID) {
        MDLWriteSkin(pCtx, static_cast<MdlNodeSkin*>(pNode), pOut, pnOffset);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_TRIGGER_ID) {
        __builtin_memcpy(pOut + *pnOffset, pNode, sizeof(MdlNode));
        unsigned int nBase = *pnOffset;
        *pnOffset += sizeof(MdlNode);
        MDLWriteNodeParts(pCtx, pNode, pOut, pnOffset, nBase);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_LIGHTSABER_ID) {
        MDLWriteLightsaber(pCtx, static_cast<MdlNodeLightsaber*>(pNode), pOut, pnOffset);
    } else if (pNode->m_nFlags == MdlNode::MDLNODE_TRIMESH_ID) {
        __builtin_memcpy(pOut + *pnOffset, pNode, sizeof(MdlNodeTriMesh));
        unsigned int nBase = *pnOffset;
        *pnOffset += sizeof(MdlNodeTriMesh);
        MDLWriteTriMeshParts(pCtx, static_cast<MdlNodeTriMesh*>(pNode), pOut, pnOffset, nBase);
    }
}

#if KOTOR1
typedef SDL_RWops MDLFile;
#else
typedef FILE MDLFile;
#endif

// The writer's levels are read off the images: the inlined grow loop of m_links.Add is peeled once more for every
// function between it and Write (8 copies for the model's link, 10 for an animation's), so the model's link sits five
// levels down and an animation's seven. The names are ours.
#ifndef _MSC_VER
// Records where an object lands in the image.
template <class T>
static inline void MDLWriteLink(MDLWriteContext* pCtx, T* pObject, uint64_t nOffset)
{
    MDLNodeLink* pLink = new MDLNodeLink;
    pLink->m_pObject = pObject;
    pLink->m_nOffset = nOffset;
    pCtx->AddLink(pLink);
}

static inline void MDLWriteAnimation(MDLWriteContext* pCtx, Animation* pAnim, unsigned char* pMdlBuf, uint32_l_t* pnOffset,
                                     Animation* pAnimImage0, unsigned int nObjOffset)
{
    MDLWriteLink(pCtx, pAnim, nObjOffset);

    __builtin_memcpy(pMdlBuf + *pnOffset, pAnim, sizeof(Animation));
    *pnOffset += sizeof(Animation);

    if (pAnim->m_events.m_count != 0) {
        MDLImageSlot(pAnimImage0->m_events, nObjOffset).m_pData = MDLImageOffset{*pnOffset};
        MDLWriteList(pAnim->m_events, pMdlBuf, pnOffset, MDLImageSlot(pAnimImage0->m_events, nObjOffset));
    }

    if (pAnim->m_pMdlNode != 0) {
        MDLImageSlot(pAnimImage0->m_pMdlNode, nObjOffset) = MDLImageOffset{*pnOffset};
        MDLWriteNode(pCtx, pAnim->m_pMdlNode, pMdlBuf, pnOffset);
    }

    MDLImageSlot(pAnimImage0->m_pModel, nObjOffset) = 0;
}

static inline void MDLWriteAnimations(MDLWriteContext* pCtx, Model* pModel, unsigned char* pMdlBuf, uint32_l_t* pnOffset,
                                      Model* pImage)
{
    pImage->m_animations.m_pData = MDLImageOffset{*pnOffset};
    {
        uint64_t nSize = pModel->m_animations.m_count * sizeof(Animation*);
        memcpy(pMdlBuf + *pnOffset, pModel->m_animations.m_pData, nSize);  // idiom-exempt: the size is a count
        pImage->m_animations.m_capacity = pModel->m_animations.m_count;
        *pnOffset += static_cast<unsigned int>(nSize);
    }

    Animation** pAnimTable = MDLImageAt(pMdlBuf, pImage->m_animations.m_pData);
    Animation* pAnimImage0 = MDLImage<Animation>(pMdlBuf, 0);
    for (int64_t i = 0; i < pModel->m_animations.m_count; i++) {
        unsigned int nObjOffset = *pnOffset;
        pAnimTable[i] = MDLImageOffset{nObjOffset};
        Animation* pAnim = pModel->m_animations.m_pData[i];

        MDLWriteAnimation(pCtx, pAnim, pMdlBuf, pnOffset, pAnimImage0, nObjOffset);
    }
}

// Fills the two buffers. The offset counter lives here and not in the caller.
static inline void MDLWriteImage(MDLWriteContext* pCtx, Model* pModel, List<char*>& listStrings, unsigned char* pMdlBuf, unsigned char* pMdxBuf)
{
    uint32_l_t nOffset = 0;

    MDLWriteLink(pCtx, pModel, 0);

    memcpy(pMdlBuf, pModel, sizeof(Model));  // idiom-exempt: the image is a raw byte copy
    nOffset = sizeof(Model);

    Model* pImage = MDLImage<Model>(pMdlBuf, 0);

    unsigned char* pPool = static_cast<unsigned char*>(GLRender::LockPool(pModel->m_nPool, 0, 0, 8));
    pImage->m_nPool = 0;
    __builtin_memcpy(pMdxBuf, pPool, static_cast<unsigned int>(pModel->m_nPoolSize));  // idiom-exempt: a runtime byte count
    GLRender::UnlockPool(pModel->m_nPool);

    pImage->m_listStrings.m_pData = MDLImageOffset{nOffset};
    MDLWriteList(listStrings, pMdlBuf, &nOffset, pImage->m_listStrings);
    for (int64_t i = 0; i < listStrings.m_count; i++) {
        unsigned int nAt = nOffset;
        MDLImageAt(pMdlBuf, pImage->m_listStrings.m_pData)[i] = MDLImageOffset{nAt};
        strcpy(reinterpret_cast<char*>(pMdlBuf + nAt), listStrings.m_pData[i]);
        nOffset = nAt + static_cast<unsigned int>(strlen(listStrings.m_pData[i])) + 1;
    }

    MDLWriteAnimations(pCtx, pModel, pMdlBuf, &nOffset, pImage);

    pImage->m_nRefCount = 0;

    if (pModel->m_pMdlNode != 0) {
        pImage->m_pMdlNode = MDLImageOffset{nOffset};
        MDLWriteNode(pCtx, pModel->m_pMdlNode, pMdlBuf, &nOffset);
    }

    if (pModel->m_pAnimationRoot != 0)
        pImage->m_pAnimationRoot = MDLImageOffset{MDLFindOffset(pCtx, pModel->m_pAnimationRoot)};
}

// Sizes the two buffers, has them filled and writes them. AsModel() is called here: the image reloads the list counts
// behind the copies, which it would not do for a Model* parameter.
static inline bool MDLWriteModel(MDLWriteContext* pCtx, MaxTree* pTree, MDLFile* pFile, MDLFile* pOut)
{
#if KOTOR1
    unsigned int nSize;
#endif
    Model* pModel = pTree->AsModel();

    pCtx->m_nMdlSize += sizeof(Model);
    pCtx->m_nMdxSize += pModel->m_nPoolSize;
    int nAnimations = pModel->m_animations.m_count;
    int j;
    pCtx->m_nMdlSize += nAnimations * sizeof(Animation*);

    for (j = 0; j < nAnimations; j++) {
        Animation* pAnim = pModel->m_animations.m_pData[j];
#if KOTOR1  // K1 reads the node before it adds the animation's size, K2 after
        MdlNode* pNode = pAnim->m_pMdlNode;
        pCtx->m_nMdlSize = pCtx->m_nMdlSize + pAnim->m_events.m_count * sizeof(AurKey<char[32]>) + sizeof(Animation);
        MDLWriteCollect(pCtx, pNode);
#else
        pCtx->m_nMdlSize = pCtx->m_nMdlSize + pAnim->m_events.m_count * sizeof(AurKey<char[32]>) + sizeof(Animation);
        MDLWriteCollect(pCtx, pAnim->m_pMdlNode);
#endif
    }

    pCtx->m_nMdlSize = pCtx->m_nMdlSize + pModel->m_listStrings.m_count * sizeof(char*);
    for (int k = 0; k < pModel->m_listStrings.m_count; k++)
        pCtx->m_nMdlSize = pCtx->m_nMdlSize
                       + static_cast<unsigned int>(strlen(pModel->m_listStrings.m_pData[k])) + 1;

    MDLWriteCollect(pCtx, pModel->m_pMdlNode);

#if KOTOR1  // K1: the two sizes are written byte-swapped
    nSize = pCtx->m_nMdlSize;
    ByteSwap(&nSize);
    SDL_RWwrite(pFile, &nSize, 4, 1);
    nSize = pCtx->m_nMdxSize;
    ByteSwap(&nSize);
    SDL_RWwrite(pFile, &nSize, 4, 1);
#else
    fwrite(&pCtx->m_nMdlSize, 4, 1, pFile);
    fwrite(&pCtx->m_nMdxSize, 4, 1, pFile);
#endif

    unsigned char* pMdlBuf = new unsigned char[pCtx->m_nMdlSize];
    memset(pMdlBuf, 0, pCtx->m_nMdlSize);  // idiom-exempt: the image is a raw byte buffer

    unsigned char* pMdxBuf = 0;
    if (pCtx->m_nMdxSize != 0)
        pMdxBuf = new unsigned char[pCtx->m_nMdxSize];

    MDLWriteImage(pCtx, pModel, pModel->m_listStrings, pMdlBuf, pMdxBuf);

#if KOTOR1  // K1: both images are byte-swapped word by word before the write
    // The first word is swapped on its own: both K1 images call ByteSwap once ahead of the loop.
    if (pCtx->m_nMdlSize != 0) {
        ByteSwap(reinterpret_cast<unsigned int*>(pMdlBuf));
        for (uint64_t i = 4; i < pCtx->m_nMdlSize; i += 4)
            ByteSwap(reinterpret_cast<unsigned int*>(pMdlBuf + i));
    }
    for (uint64_t i = 0; i < pCtx->m_nMdxSize; i += 4)
        ByteSwap(reinterpret_cast<unsigned int*>(pMdxBuf + i));
    SDL_RWwrite(pFile, pMdlBuf, 1, pCtx->m_nMdlSize);
    SDL_RWwrite(pOut, pMdxBuf, 1, pCtx->m_nMdxSize);
#else
    fwrite(pMdlBuf, 1, static_cast<uint64_t>(pCtx->m_nMdlSize), pFile);
    fwrite(pMdxBuf, 1, static_cast<uint64_t>(pCtx->m_nMdxSize), pOut);
#endif

    delete[] pMdxBuf;
    delete[] pMdlBuf;

    return true;
}

static inline bool MDLWriteFile(MDLWriteContext* pCtx, MaxTree* pTree, MDLFile* pFile, MDLFile* pOut)
{
    if (pFile == 0)
        return false;

#if KOTOR1
    uint64_t nZero = 0;
    SDL_RWwrite(pFile, &nZero, sizeof(nZero), 1);
#else
    uint64_t nZero = 0;
    fwrite(&nZero, sizeof(nZero), 1, pFile);
#endif

    return MDLWriteModel(pCtx, pTree, pFile, pOut);
}

#endif

#if KOTOR1
bool IODispatcher::Write(MaxTree* pTree, SDL_RWops* pFile, SDL_RWops* pOut) {
#else
bool IODispatcher::Write(MaxTree* pTree, FILE* pFile, FILE* pOut) {
#endif
    MDLWriteContext ctx;
#ifdef _MSC_VER
    K2_UNUSED(pTree); K2_UNUSED(pFile); K2_UNUSED(pOut);
    return false;
#else
    return MDLWriteFile(&ctx, pTree, pFile, pOut);
#endif
}
