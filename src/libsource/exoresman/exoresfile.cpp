// Accessors of the packed-file base and of the resource-image container. The container models
// themselves live in CExoPackedFile.h and CExoKeyTableFormats.h.

#include <string.h>
#include "k2stdint.h"
#include "exoresfile.h"
#include <stddef.h>
#include "CExoArrayListImpl.h"
#include "exobase.h"
#include "restype.h"
#include "crc32poly.h"

// The four-character tags at the head of each container file, read as little-endian words.
enum {
    FOURCC_BIFF = 0x46464942,  // "BIFF"
    FOURCC_KEY = 0x2059454b,   // "KEY "
    FOURCC_ERF = 0x20465245,   // "ERF "
    FOURCC_HAK = 0x204b4148,   // "HAK "
    FOURCC_MOD = 0x20444f4d,   // "MOD "
    FOURCC_V1 = 0x20203156,    // "V1  "
    FOURCC_V1_0 = 0x302e3156,  // "V1.0"
};

#if KOTOR1  // K1 allocates without the file and line tags the K2 macros carry
#include <stdio.h>
#include "resgff.h"
extern "C" int MacDecompress(void* pDst, uint64_t nDstSize, void* pSrc, uint64_t nSrcSize);
void* ExoMalloc(uint64_t nSize);
void ExoFree(void* p);
#endif

CExoPackedFile::CExoPackedFile()
{
    m_bFileOpened = 0;
    m_bHeaderLoaded = 0;
}

CExoPackedFile::~CExoPackedFile()
{
}

void* CExoPackedFile::GetFile()
{
    return m_pFile;
}

void* CExoPackedFile::GetAsyncFile()
{
    return m_pAsyncFile;
}

CResourceImageHeader* CExoResourceImageFile::GetHeader()
{
    return m_pHeader;
}

ResourceImageEntry* CExoResourceImageFile::GetKeyList()
{
    return reinterpret_cast<ResourceImageEntry*>(reinterpret_cast<unsigned char*>(m_pHeader) + m_pHeader->m_nEntriesOffset);  // raw-offset: ERF/RIM image: offsets from the file header
}

ResourceImageEntry CExoResourceImageFile::GetKeyListEntry(unsigned int index)
{
#if KOTOR1  // K1 byte-swaps the numeric fields of the returned copy
    ResourceImageEntry entry =
        reinterpret_cast<ResourceImageEntry*>(reinterpret_cast<unsigned char*>(m_pHeader) + m_pHeader->m_nEntriesOffset)[index];  // raw-offset: ERF/RIM image: offsets from the file header
    ByteSwap(&entry.m_resIDRaw);
    ByteSwap(&entry.m_nDataOffset);
    ByteSwap(&entry.m_nResourceSize);
    ByteSwap(&entry.m_resType);
    return entry;
#else
    return reinterpret_cast<ResourceImageEntry*>(reinterpret_cast<unsigned char*>(m_pHeader) + m_pHeader->m_nEntriesOffset)[index];  // raw-offset: ERF/RIM image: offsets from the file header
#endif
}

unsigned int CExoResourceImageFile::GetResourceSize(unsigned int resId)
{
#if KOTOR1  // K1 reads a byte-swapped copy of the entry
    unsigned char* pKeyList = reinterpret_cast<unsigned char*>(m_pHeader) + m_pHeader->m_nEntriesOffset;  // raw-offset: ERF/RIM image: offsets from the file header
    ResourceImageEntry entry =
        *reinterpret_cast<ResourceImageEntry*>(pKeyList + (resId & RESID_INDEX_MASK) * sizeof(ResourceImageEntry));
    ByteSwap(&entry.m_resIDRaw);
    ByteSwap(&entry.m_nDataOffset);
    ByteSwap(&entry.m_nResourceSize);
    ByteSwap(&entry.m_resType);
    return entry.m_nResourceSize;
#else
    // The entry index lives in the resource id's low 14 bits, the packed layout
    // AddResourceImageContents produces.
    unsigned char* pKeyList = reinterpret_cast<unsigned char*>(m_pHeader) + m_pHeader->m_nEntriesOffset;  // raw-offset: ERF/RIM image: offsets from the file header
    ResourceImageEntry* pEntry =
        reinterpret_cast<ResourceImageEntry*>(pKeyList + (resId & RESID_INDEX_MASK) * sizeof(ResourceImageEntry));
    return pEntry->m_nResourceSize;
#endif
}

void* CExoResourceImageFile::GetResource(unsigned int resId)
{
#if KOTOR1  // K1 reads a byte-swapped copy of the entry
    unsigned char* pHeader = reinterpret_cast<unsigned char*>(m_pHeader);
    unsigned char* pKeyList = pHeader + reinterpret_cast<CResourceImageHeader*>(pHeader)->m_nEntriesOffset;  // raw-offset: ERF/RIM image: offsets from the file header
    ResourceImageEntry entry =
        *reinterpret_cast<ResourceImageEntry*>(pKeyList + (resId & RESID_INDEX_MASK) * sizeof(ResourceImageEntry));
    ByteSwap(&entry.m_resIDRaw);
    ByteSwap(&entry.m_nDataOffset);
    ByteSwap(&entry.m_nResourceSize);
    ByteSwap(&entry.m_resType);
    return pHeader + entry.m_nDataOffset;  // raw-offset: ERF/RIM image: offsets from the file header
#else
    unsigned char* pKeyList = reinterpret_cast<unsigned char*>(m_pHeader) + m_pHeader->m_nEntriesOffset;  // raw-offset: ERF/RIM image: offsets from the file header
    ResourceImageEntry* pEntry =
        reinterpret_cast<ResourceImageEntry*>(pKeyList + (resId & RESID_INDEX_MASK) * sizeof(ResourceImageEntry));
    return reinterpret_cast<unsigned char*>(m_pHeader) + pEntry->m_nDataOffset;  // raw-offset: ERF/RIM image: offsets from the file header
#endif
}

void CExoResourceImageFile::DeleteRefCount()
{
    m_nRefCount = (m_nRefCount < 2) ? 0 : (m_nRefCount - 1);
}

int CExoResourceImageFile::Initialize()
{
    m_pFile = NULL;
    m_nDrives = 0;
    m_nFileSize = 0;
    m_nRefCount = 0;
    m_bFileOpened = 0;
    m_pHeader = NULL;
    return 1;
}

unsigned int CExoEncapsulatedFile::GetResourceSize(unsigned int resId)
{
    return m_pResListEntry[resId & RESID_INDEX_MASK].m_nResourceSize;
}

int CExoEncapsulatedFile::Initialize()
{
    m_nDrives = 0;
    m_nFileSize = 0;
    m_pFile = NULL;
    m_pAsyncFile = NULL;
    m_nRefCount = 0;
    m_nAsyncRefCount = 0;
    m_bFileOpened = 0;
    m_bAsyncFileOpened = 0;
    m_pEncapsulatedHeader = NULL;
    m_pResListEntry = NULL;
    m_nFormatTag = 0;
    return 1;
}

int CExoResFile::CloseFile()
{
    if (m_bFileOpened)
    {
        m_sFileName.CStr();  // sic: the result is computed and discarded
        if (m_pFile)
        {
            delete m_pFile;
            m_pFile = NULL;
        }
        m_bFileOpened = 0;
    }
    return 1;
}

CExoResFile::~CExoResFile()
{
    CloseFile();
}

int CExoEncapsulatedFile::CloseFile()
{
    if (m_bFileOpened)
    {
        if (m_pFile)
        {
            delete m_pFile;
            m_pFile = NULL;
        }
        m_bFileOpened = 0;
    }
    return 1;
}

CExoEncapsulatedFile::~CExoEncapsulatedFile()
{
    CloseFile();
}

int CExoResourceImageFile::CloseFile()
{
    if (m_bFileOpened)
    {
        // The header pointer owns the whole raw archive-header buffer.
        if (m_pHeader)
        {
            delete[] m_pHeader;
            m_pHeader = NULL;
        }
        m_bFileOpened = 0;
    }
    return 1;
}

CExoResourceImageFile::~CExoResourceImageFile()
{
    CloseFile();
}


CExoResFile::CExoResFile()
{
    m_nRefCount = 0;
    Initialize();
}

void CExoResFile::AddRefCount()
{
    if (m_nRefCount <= 0)
    {
        m_nRefCount = 0;
        OpenFile();
    }
    m_nRefCount++;
}

void CExoResFile::AddAsyncRefCount()
{
    if (m_nAsyncRefCount <= 0)
    {
        m_nAsyncRefCount = 0;
        OpenAsyncFile();
    }
    m_nAsyncRefCount++;
}

int CExoResFile::CloseAsyncFile()
{
    if (m_bAsyncFileOpened)
    {
        if (m_pAsyncFile)
        {
            delete m_pAsyncFile;
            m_pAsyncFile = NULL;
        }
        m_bAsyncFileOpened = 0;
    }
    return 1;
}

int CExoResFile::UnloadHeader()
{
    if (m_bHeaderLoaded)
    {
        if (m_pBiffVarResEntry)
        {
            delete[] m_pBiffVarResEntry;
            m_pBiffVarResEntry = NULL;
        }
        if (m_pBiffHeader)
        {
            delete m_pBiffHeader;
            m_pBiffHeader = NULL;
        }
        m_bHeaderLoaded = 0;
        DeleteRefCount();
    }
    return 1;
}

void CExoResFile::DeleteRefCount()
{
    int nRemaining = m_nRefCount - 1;
    if (nRemaining <= 0)
    {
        m_nRefCount = 0;
        CloseFile();
    }
    else
    {
        m_nRefCount = nRemaining;
    }
}

void CExoResFile::DeleteAsyncRefCount()
{
    int nRemaining = m_nAsyncRefCount - 1;
    if (nRemaining <= 0)
    {
        m_nAsyncRefCount = 0;
        CloseAsyncFile();
    }
    else
    {
        m_nAsyncRefCount = nRemaining;
    }
}

int CExoResFile::Initialize()
{
    // sic: another discarded CStr(), exactly like CloseFile's.
    m_sFileName.CStr();
    m_nDrives = 0;
    m_nFileSize = 0;
    m_pFile = NULL;
    m_pAsyncFile = NULL;
    m_nRefCount = 0;
    m_nAsyncRefCount = 0;
    m_bFileOpened = 0;
    m_bAsyncFileOpened = 0;
    m_pBiffHeader = NULL;
    m_pBiffVarResEntry = NULL;
    return 1;
}

int CExoResFile::OpenFile()
{
    if (m_bFileOpened)
        return 1;

    m_pFile = new CExoFile(m_sFileName, RESTYPE_BIF, "rb");
    if (!m_pFile)
        return 0;

    if (m_pFile->FileOpened())
    {
        m_sFileName.CStr();  // sic: discarded, as everywhere else in this class
        m_bFileOpened = 1;
        return 1;
    }

    if (m_pFile)
    {
        delete m_pFile;
    }
    m_pFile = NULL;
    return 0;
}

int CExoResFile::OpenAsyncFile()
{
    if (m_bAsyncFileOpened)
        return 1;

    m_pAsyncFile = new CExoFile(m_sFileName, RESTYPE_BIF, "rb");
    if (!m_pAsyncFile)
        return 0;

    if (m_pAsyncFile->FileOpened())
    {
        m_bAsyncFileOpened = 1;
        return 1;
    }

    if (m_pAsyncFile)
    {
        delete m_pAsyncFile;
    }
    m_pAsyncFile = NULL;
    return 0;
}

int CExoResFile::LoadHeader(unsigned char a)
{
    unsigned int i;
    K2_UNUSED(a);
    if (m_bHeaderLoaded)
        return 1;

    AddRefCount();
    if (!m_pFile)
    {
        m_nRefCount--;
        return 0;
    }

    m_sFileName.CStr();  // sic: discarded
    m_nFileSize = m_pFile->GetSize();

#if KOTOR1  // K1 does not check the read result; the header and every entry are byte-swapped
    m_pBiffHeader = new BIFFFILE_HEADER;
    m_pFile->Read(m_pBiffHeader, sizeof(BIFFFILE_HEADER), 1);
    ByteSwap(&m_pBiffHeader->m_fileType);
    ByteSwap(&m_pBiffHeader->m_fileVersion);
    ByteSwap(&m_pBiffHeader->m_nNumVariableResources);
    ByteSwap(&m_pBiffHeader->m_nFixedResourceCount);
    ByteSwap(reinterpret_cast<unsigned int*>(&m_pBiffHeader->m_nOffsetToVariableResourceTable));
    if (m_pBiffHeader->m_fileType == FOURCC_BIFF &&
        m_pBiffHeader->m_fileVersion == FOURCC_V1)
    {
        m_pBiffVarResEntry = NULL;
        if (m_pBiffHeader->m_nNumVariableResources)
        {
            m_pBiffVarResEntry = new BIFFFILE_VARRESENTRY_V1[m_pBiffHeader->m_nNumVariableResources];
            m_pFile->Seek(m_pBiffHeader->m_nOffsetToVariableResourceTable, 0);
            m_pFile->Read(m_pBiffVarResEntry, sizeof(BIFFFILE_VARRESENTRY_V1),
                          m_pBiffHeader->m_nNumVariableResources);
            for (i = 0; i < m_pBiffHeader->m_nNumVariableResources; i++) {
                ByteSwap(&m_pBiffVarResEntry[i].m_nResourceId);
                ByteSwap(&m_pBiffVarResEntry[i].m_nDataOffset);
                ByteSwap(&m_pBiffVarResEntry[i].m_nSize);
                ByteSwap(&m_pBiffVarResEntry[i].m_nResourceType);
            }
            m_bHeaderLoaded = 1;
            return 1;
        }
        if (m_pBiffHeader != NULL)
            delete m_pBiffHeader;
        m_pBiffHeader = NULL;
        DeleteRefCount();
        return 0;
    }
#else
    m_pBiffHeader = new BIFFFILE_HEADER;
    if (m_pFile->Read(m_pBiffHeader, sizeof(BIFFFILE_HEADER), 1) != sizeof(BIFFFILE_HEADER))
    {
        if (m_pBiffHeader != NULL)
            delete m_pBiffHeader;
        m_pBiffHeader = NULL;
        DeleteRefCount();
        return 0;
    }
    if (m_pBiffHeader->m_fileType == FOURCC_BIFF &&
        m_pBiffHeader->m_fileVersion == FOURCC_V1)
    {
        m_pBiffVarResEntry = NULL;
        if (m_pBiffHeader->m_nNumVariableResources)
        {
            m_pBiffVarResEntry = new BIFFFILE_VARRESENTRY_V1[m_pBiffHeader->m_nNumVariableResources];
            m_pFile->Seek(m_pBiffHeader->m_nOffsetToVariableResourceTable, 0);
            m_pFile->Read(m_pBiffVarResEntry, sizeof(BIFFFILE_VARRESENTRY_V1),
                          m_pBiffHeader->m_nNumVariableResources);
            m_bHeaderLoaded = 1;
            return 1;
        }
        if (m_pBiffHeader != NULL)
            delete m_pBiffHeader;
        m_pBiffHeader = NULL;
        DeleteRefCount();
        return 0;
    }
#endif

    if (m_pBiffHeader != NULL)
        delete m_pBiffHeader;
    m_pBiffHeader = NULL;
    DeleteRefCount();
    return 0;
}

int CExoResFile::ReadResource(unsigned int resId, void* pBuffer, unsigned int nSize, unsigned int nOffset)
{
    K2_UNUSED(nOffset);
    if (!m_bFileOpened || !pBuffer)
        return 0;

    unsigned int index = resId & RESID_INDEX_MASK;
    if (index >= m_pBiffHeader->m_nNumVariableResources)
        return 0;

    m_pFile->Seek(m_pBiffVarResEntry[index].m_nDataOffset, 0);
#if KOTOR1  // K1 reads a compressed BIF entry whole and decompresses it
    if (m_pFile->IsCompressed()) {
        unsigned int nUncompressedSize = m_pBiffVarResEntry[index].m_nSize;
        int nEnd;
        if (index + 1 < m_pBiffHeader->m_nNumVariableResources)
            nEnd = m_pBiffVarResEntry[index + 1].m_nDataOffset;
        else
            nEnd = m_pFile->GetSize();
        uint64_t nCompressedSize = nEnd - static_cast<int>(m_pBiffVarResEntry[index].m_nDataOffset);
        char* pCompressed = new char[nCompressedSize];
        char* pUncompressed = new char[nUncompressedSize];
        unsigned int nRead = m_pFile->Read(pCompressed, static_cast<unsigned int>(nCompressedSize), 1);
        MacDecompress(pUncompressed, nUncompressedSize, pCompressed, nRead);
        unsigned int nCopied = (m_pBiffVarResEntry[index].m_nSize > nSize)
                                   ? m_pBiffVarResEntry[index].m_nSize : nSize;
        memcpy(pBuffer, pUncompressed, nCopied);  // idiom-exempt: runtime length (the larger of entry and buffer, as the original)
        delete[] pCompressed;
        delete[] pUncompressed;
        return nCopied;
    }
#endif

    // Two calls rather than one clamped argument.
    if (m_pBiffVarResEntry[index].m_nSize > nSize)
        return m_pFile->Read(pBuffer, nSize, 1);
    return m_pFile->Read(pBuffer, m_pBiffVarResEntry[index].m_nSize, 1);
}

#if KOTOR1
void CExoResFile::ReadResourceAsync(unsigned int resId, void* pBuffer, unsigned int nSize,
                                    unsigned int nOffset)
#else
void CExoResFile::ReadResourceAsync(unsigned int resId, void* pBuffer, unsigned int nSize,
                                    unsigned int)
#endif
{
    if (!pBuffer || !m_bAsyncFileOpened)
        return;

    unsigned int index = resId & RESID_INDEX_MASK;
    if (index >= m_pBiffHeader->m_nNumVariableResources)
        return;

    m_pAsyncFile->Seek(m_pBiffVarResEntry[index].m_nDataOffset, 0);

    if (m_pBiffVarResEntry[index].m_nSize > nSize)
        m_pAsyncFile->ReadAsync(pBuffer, nSize, 1);
    else
        m_pAsyncFile->ReadAsync(pBuffer, m_pBiffVarResEntry[index].m_nSize, 1);
#if KOTOR1  // K1: a compressed file waits for the async read, then re-reads synchronously
    if (m_pFile->IsCompressed()) {
        while (!m_pAsyncFile->ReadAsyncComplete()) {
        }
        ReadResource(resId, pBuffer, nSize, nOffset);
    }
#endif
}


CExoEncapsulatedFile::CExoEncapsulatedFile()
{
    Initialize();
}

void CExoEncapsulatedFile::AddRefCount()
{
    if (m_nRefCount <= 0)
    {
        m_nRefCount = 0;
        OpenFile();
    }
    m_nRefCount++;
}

void CExoEncapsulatedFile::AddAsyncRefCount()
{
    if (m_nAsyncRefCount <= 0)
    {
        m_nAsyncRefCount = 0;
        OpenAsyncFile();
    }
    m_nAsyncRefCount++;
}

int CExoEncapsulatedFile::CloseAsyncFile()
{
    if (m_bAsyncFileOpened)
    {
        if (m_pAsyncFile)
        {
            delete m_pAsyncFile;
            m_pAsyncFile = NULL;
        }
        m_bAsyncFileOpened = 0;
    }
    return 1;
}

int CExoEncapsulatedFile::UnloadHeader()
{
    if (m_bHeaderLoaded)
    {
        if (m_pResListEntry)
        {
            delete[] m_pResListEntry;
            m_pResListEntry = NULL;
        }
        m_sDescription.ClearLocString();
        if (m_pEncapsulatedHeader)
        {
            delete m_pEncapsulatedHeader;
            m_pEncapsulatedHeader = NULL;
        }
        m_bHeaderLoaded = 0;
    }
    return 1;
}

void CExoEncapsulatedFile::DeleteRefCount()
{
    int nRemaining = m_nRefCount - 1;
    if (nRemaining <= 0)
    {
        m_nRefCount = 0;
        CloseFile();
    }
    else
    {
        m_nRefCount = nRemaining;
    }
}

void CExoEncapsulatedFile::DeleteAsyncRefCount()
{
    int nRemaining = m_nAsyncRefCount - 1;
    if (nRemaining <= 0)
    {
        m_nAsyncRefCount = 0;
        CloseAsyncFile();
    }
    else
    {
        m_nAsyncRefCount = nRemaining;
    }
}

int CExoEncapsulatedFile::OpenFile()
{
    if (m_bFileOpened)
        return 1;

    m_pFile = NULL;
    switch (m_nFormatTag)
    {
        case ENCAPSULATED_FORMAT_MOD: m_pFile = new CExoFile(m_sFileName, RESTYPE_MOD, "rb"); break;
        case ENCAPSULATED_FORMAT_SAV: m_pFile = new CExoFile(m_sFileName, RESTYPE_SAV, "rb"); break;
        case ENCAPSULATED_FORMAT_ERF: m_pFile = new CExoFile(m_sFileName, RESTYPE_ERF, "rb"); break;
        case ENCAPSULATED_FORMAT_HAK: m_pFile = new CExoFile(m_sFileName, RESTYPE_HAK, "rb"); break;
        case ENCAPSULATED_FORMAT_NWM: m_pFile = new CExoFile(m_sFileName, RESTYPE_NWM, "rb"); break;
    }

    int bOpened = 0;
    if (m_pFile)
    {
        if (m_pFile->FileOpened())
        {
            bOpened = 1;
        }
        else
        {
            delete m_pFile;
            m_pFile = NULL;
        }
    }
    m_bFileOpened = bOpened;
    return bOpened;
}

int CExoEncapsulatedFile::OpenAsyncFile()
{
    if (m_bAsyncFileOpened)
        return 1;

    m_pAsyncFile = NULL;
    switch (m_nFormatTag)
    {
        case ENCAPSULATED_FORMAT_MOD: m_pAsyncFile = new CExoFile(m_sFileName, RESTYPE_MOD, "rb"); break;
        case ENCAPSULATED_FORMAT_SAV: m_pAsyncFile = new CExoFile(m_sFileName, RESTYPE_SAV, "rb"); break;
        case ENCAPSULATED_FORMAT_ERF: m_pAsyncFile = new CExoFile(m_sFileName, RESTYPE_ERF, "rb"); break;
        case ENCAPSULATED_FORMAT_HAK: m_pAsyncFile = new CExoFile(m_sFileName, RESTYPE_HAK, "rb"); break;
        case ENCAPSULATED_FORMAT_NWM: m_pAsyncFile = new CExoFile(m_sFileName, RESTYPE_NWM, "rb"); break;
    }

    int bOpened = 0;
    if (m_pAsyncFile)
    {
        if (m_pAsyncFile->FileOpened())
        {
            bOpened = 1;
        }
        else
        {
            delete m_pAsyncFile;
            m_pAsyncFile = NULL;
        }
    }
    m_bAsyncFileOpened = bOpened;
    return bOpened;
}

int CExoEncapsulatedFile::ReadResource(unsigned int resId, void* pBuffer, unsigned int nSize,
                                       unsigned int nOffset)
{
    K2_UNUSED(nOffset);
    if (!m_bFileOpened || !pBuffer)
        return 0;

    unsigned int index = resId & RESID_INDEX_MASK;
    if (index >= m_pEncapsulatedHeader->m_nEntries)
        return 0;

    m_pFile->Seek(m_pResListEntry[index].m_nDataOffset, 0);
#if KOTOR1  // K1 reads a compressed ERF entry whole and decompresses it
    if (m_pFile->IsCompressed()) {
        unsigned int nUncompressedSize = m_pResListEntry[index].m_nResourceSize;
        int nEnd;
        if (index + 1 < m_pEncapsulatedHeader->m_nEntries)
            nEnd = m_pResListEntry[index + 1].m_nDataOffset;
        else
            nEnd = m_pFile->GetSize();
        uint64_t nCompressedSize = nEnd - static_cast<int>(m_pResListEntry[index].m_nDataOffset);
        char* pCompressed = new char[nCompressedSize];
        char* pUncompressed = new char[nUncompressedSize];
        unsigned int nRead = m_pFile->Read(pCompressed, static_cast<unsigned int>(nCompressedSize), 1);
        MacDecompress(pUncompressed, nUncompressedSize, pCompressed, nRead);
        unsigned int nCopied = (m_pResListEntry[index].m_nResourceSize > nSize)
                                   ? m_pResListEntry[index].m_nResourceSize : nSize;
        memcpy(pBuffer, pUncompressed, nCopied);  // idiom-exempt: runtime length (the larger of entry and buffer, as the original)
#ifdef K2_FIX_ENGINE_BUGS
        delete[] pCompressed;
        delete[] pUncompressed;
#else
        delete pCompressed;
        delete pUncompressed;
#endif
        return nCopied;
    }
    if (strstr(m_sFileName.CStr(), "swpc_tex_tpb"))
        puts("UNCOMPRESSED TEXTURE FILE USED FOR SOME REASON");
#endif
    if (m_pResListEntry[index].m_nResourceSize > nSize)
        return m_pFile->Read(pBuffer, nSize, 1);
    return m_pFile->Read(pBuffer, m_pResListEntry[index].m_nResourceSize, 1);
}

#if KOTOR1
void CExoEncapsulatedFile::ReadResourceAsync(unsigned int resId, void* pBuffer, unsigned int nSize,
                                             unsigned int nOffset)
#else
void CExoEncapsulatedFile::ReadResourceAsync(unsigned int resId, void* pBuffer, unsigned int nSize,
                                             unsigned int)
#endif
{
    if (!pBuffer || !m_bAsyncFileOpened)
        return;

    unsigned int index = resId & RESID_INDEX_MASK;
    if (index >= m_pEncapsulatedHeader->m_nEntries)
        return;

    m_pAsyncFile->Seek(m_pResListEntry[index].m_nDataOffset, 0);
    if (m_pResListEntry[index].m_nResourceSize > nSize)
        m_pAsyncFile->ReadAsync(pBuffer, nSize, 1);
    else
        m_pAsyncFile->ReadAsync(pBuffer, m_pResListEntry[index].m_nResourceSize, 1);
#if KOTOR1  // K1: a compressed file waits for the async read, then re-reads synchronously
    if (m_pFile->IsCompressed()) {
        while (!m_pAsyncFile->ReadAsyncComplete()) {
        }
        ReadResource(resId, pBuffer, nSize, nOffset);
    }
#endif
}


CExoResourceImageFile::CExoResourceImageFile()
{
    Initialize();
}

void CExoResourceImageFile::AddRefCount()
{
    if (m_nRefCount <= 0)
    {
        m_nRefCount = 0;
        OpenFile();
    }
    m_nRefCount++;
}

int CExoResourceImageFile::UnloadHeader()
{
    return 1;
}


int CExoEncapsulatedFile::LoadHeader(unsigned char nFormatTag)
{
    CExoString sText;
    char* pDescription;
    unsigned int nLength;
    int nLanguage;

    if (m_bHeaderLoaded)
        return 1;

    m_pFile = NULL;
    switch (nFormatTag)
    {
        case ENCAPSULATED_FORMAT_MOD: m_pFile = new CExoFile(m_sFileName, RESTYPE_MOD, "rb"); break;
        case ENCAPSULATED_FORMAT_SAV: m_pFile = new CExoFile(m_sFileName, RESTYPE_SAV, "rb"); break;
        case ENCAPSULATED_FORMAT_ERF: m_pFile = new CExoFile(m_sFileName, RESTYPE_ERF, "rb"); break;
        case ENCAPSULATED_FORMAT_HAK: m_pFile = new CExoFile(m_sFileName, RESTYPE_HAK, "rb"); break;
        case ENCAPSULATED_FORMAT_NWM: m_pFile = new CExoFile(m_sFileName, RESTYPE_NWM, "rb"); break;
    }

    if (!m_pFile)
        return 0;

    if (!m_pFile->FileOpened())
    {
        delete m_pFile;
        m_pFile = NULL;
        return 0;
    }

    m_nFormatTag = nFormatTag;
    m_nFileSize = m_pFile->GetSize();

    m_pEncapsulatedHeader = new ENCAPSULATED_HEADER;
    m_pFile->Read(m_pEncapsulatedHeader, sizeof(ENCAPSULATED_HEADER), 1);
#if KOTOR1  // K1 byte-swaps the eight header words
    ByteSwap(&m_pEncapsulatedHeader->m_fileType);
    ByteSwap(&m_pEncapsulatedHeader->m_version);
    ByteSwap(&m_pEncapsulatedHeader->m_nLanguageCount);
    ByteSwap(&m_pEncapsulatedHeader->m_nLocalizedStringSize);
    ByteSwap(&m_pEncapsulatedHeader->m_nEntries);
    ByteSwap(reinterpret_cast<unsigned int*>(&m_pEncapsulatedHeader->m_nOffsetToLocalizedString));
    ByteSwap(reinterpret_cast<unsigned int*>(&m_pEncapsulatedHeader->m_nOffsetToKeyList));
    ByteSwap(reinterpret_cast<unsigned int*>(&m_pEncapsulatedHeader->m_nOffsetToResourceList));
#endif

    // The per-tag magic chain; every arm shares the version check and the teardown.
    if (nFormatTag == ENCAPSULATED_FORMAT_ERF)
    {
        if (m_pEncapsulatedHeader->m_fileType != FOURCC_ERF) {
            delete m_pEncapsulatedHeader;
            m_pEncapsulatedHeader = NULL;
            delete m_pFile;
            m_pFile = NULL;
            return 0;
        }
    }
    else if (nFormatTag == ENCAPSULATED_FORMAT_HAK)
    {
        if (m_pEncapsulatedHeader->m_fileType != FOURCC_HAK) {
            delete m_pEncapsulatedHeader;
            m_pEncapsulatedHeader = NULL;
            delete m_pFile;
            m_pFile = NULL;
            return 0;
        }
    }
    else if (m_pEncapsulatedHeader->m_fileType != FOURCC_MOD)
    {
        delete m_pEncapsulatedHeader;
        m_pEncapsulatedHeader = NULL;
        delete m_pFile;
        m_pFile = NULL;
        return 0;
    }

    if (m_pEncapsulatedHeader->m_version != FOURCC_V1_0) {
        delete m_pEncapsulatedHeader;
        m_pEncapsulatedHeader = NULL;
        delete m_pFile;
        m_pFile = NULL;
        return 0;
    }

    m_pFile->Seek(m_pEncapsulatedHeader->m_nOffsetToLocalizedString, 0);
    if (m_pEncapsulatedHeader->m_nLocalizedStringSize)
    {
        pDescription = new char[m_pEncapsulatedHeader->m_nLocalizedStringSize];
        m_pFile->Read(pDescription, 1, m_pEncapsulatedHeader->m_nLocalizedStringSize);

        {
            unsigned int i = 0;
            char* pRecord = pDescription;
            while (i < m_pEncapsulatedHeader->m_nLanguageCount)
            {
                // The length is unsigned.
#if KOTOR1
                // K1 swaps a copy of each (the language in the lower slot)
                const CEncapsulatedLocalizedString* pEntry = reinterpret_cast<const CEncapsulatedLocalizedString*>(pRecord);
                nLanguage = pEntry->m_nLanguage;
                nLength = pEntry->m_nLength;
                ByteSwap(&nLanguage);
                ByteSwap(&nLength);
                pRecord += sizeof(CEncapsulatedLocalizedString);
                sText = CExoString(pRecord, nLength);
                pRecord += nLength;
                m_sDescription.AddString(nLanguage, sText, 0);
                i++;
#else
                const CEncapsulatedLocalizedString* pEntry = reinterpret_cast<const CEncapsulatedLocalizedString*>(pRecord);
                nLanguage = pEntry->m_nLanguage;
                nLength = pEntry->m_nLength;
                char* pText = pRecord + sizeof(CEncapsulatedLocalizedString);
                sText = CExoString(pText, nLength);
                m_sDescription.AddString(nLanguage, sText, 0);
                i++;
                pRecord = pText + nLength;
#endif
            }
        }
        delete[] pDescription;
    }

    m_pResListEntry = new ENCAPSULATED_RESLISTENTRY[m_pEncapsulatedHeader->m_nEntries];
    m_pFile->Seek(m_pEncapsulatedHeader->m_nOffsetToResourceList, 0);
    m_pFile->Read(m_pResListEntry, sizeof(ENCAPSULATED_RESLISTENTRY), m_pEncapsulatedHeader->m_nEntries);
#if KOTOR1
    for (unsigned int i = 0; i < m_pEncapsulatedHeader->m_nEntries; i++) {
        ByteSwap(&m_pResListEntry[i].m_nDataOffset);
        ByteSwap(&m_pResListEntry[i].m_nResourceSize);
    }
#endif
    m_bHeaderLoaded = 1;
    delete m_pFile;  // sic: not nulled
    return 1;
}


#include "port/libcbase.h"
#include "port/libcstring.h"
#include "port/libcstdlib.h"
#include "exostringinline.h"

int CExoResourceImageFile::OpenFile()
{
    if (m_bFileOpened)
        return 1;

    m_pFile = new CExoFile(m_sFileName, RESTYPE_RSV, "rb");
    if (!m_pFile)
        return 0;

    if (!m_pFile->FileOpened())
    {
        delete m_pFile;
        m_pFile = NULL;

        m_pFile = new CExoFile(m_sFileName, RESTYPE_RIM, "rb");
        if (!m_pFile)
            return 0;
        // sic: this arm leaks the second file object.
        if (!m_pFile->FileOpened())
            return 0;
    }

    // Held unsigned although GetSize returns int.
    unsigned int nFileSize = m_pFile->GetSize();
    m_nFileSize = nFileSize;
    m_pHeader = reinterpret_cast<CResourceImageHeader*>(new char[nFileSize]);
    if (m_pHeader == NULL)
    {
        delete m_pFile;
        m_pFile = NULL;
        return 0;
    }
    if (m_pFile->Read(m_pHeader, nFileSize, 1) != nFileSize)
    {
        delete m_pFile;
        m_pFile = NULL;
        return 0;
    }

    m_bFileOpened = 1;
    delete m_pFile;
    m_pFile = NULL;
    return 1;
}

int CExoResourceImageFile::ReadResource(unsigned int resId, void* pBuffer, unsigned int nSize,
                                        unsigned int nOffset)
{
    K2_UNUSED(nOffset);
    unsigned int nCopied = 0;
    if (!m_bFileOpened || !pBuffer)
        return nCopied;

    unsigned int index = resId & RESID_INDEX_MASK;
    if (index >= m_pHeader->m_nEntryCount)
        return 0;

    ResourceImageEntry** paKeyList =
        reinterpret_cast<ResourceImageEntry**>(reinterpret_cast<unsigned char*>(m_pHeader) + m_pHeader->m_nEntriesOffset);  // raw-offset: ERF/RIM image: offsets from the file header
    ResourceImageEntry* pEntry = paKeyList[index];

    nCopied = pEntry->m_nResourceSize;
    if (pEntry->m_nResourceSize > nSize)
        nCopied = nSize;
    unsigned char* pData = reinterpret_cast<unsigned char*>(m_pHeader) + pEntry->m_nDataOffset;  // raw-offset: ERF/RIM image: offsets from the file header
    memcpy(pBuffer, pData, nCopied);  // idiom-exempt: a runtime resource byte count, not a sizeof
    return nCopied;
}

void CExoResourceImageFile::ReadResourceAsync(unsigned int resId, void* pBuffer, unsigned int nSize,
                                              unsigned int nOffset)
{
    ReadResource(resId, pBuffer, nSize, nOffset);
}

void CExoResourceImageFile::AddAsyncRefCount()
{
}

int CExoResourceImageFile::CloseAsyncFile()
{
    return 1;
}

void CExoResourceImageFile::DeleteAsyncRefCount()
{
}

int CExoResourceImageFile::OpenAsyncFile()
{
    return 1;
}

int CExoResourceImageFile::LoadHeader(unsigned char a)
{
    K2_UNUSED(a);
    return 0;
}

#if !defined(K2_NO_FORTIFY)
static int sprintf_s(char* buf, uint64_t n, const char* fmt, ...)
{
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    int nResult = __vsprintf_chk(buf, 0, n, fmt, ap);
    __builtin_va_end(ap);
    return nResult;
}
#endif

// Placement new, declared by hand: <new> pulls in <cstdio>, and CExoFile.h forward-declares its own
// opaque file type, which conflicts with the real typedef.
inline void* operator new(size_t, void* p) throw() { return p; }


unsigned int CExoKeyTable::m_nCRC32[256];

CExoKeyTable::CExoKeyTable()
{
    int k;
    int i;
    m_bValid = 0;
    m_bLookupDisabled = 0;
    m_nInternalSubtype = 0;
    m_nTableSize = 0;
    m_nAddKeyProbes = 0;
    m_paEntries = NULL;
    m_nReserved1 = 0xffffffff;
    m_nSourceType = KEYTABLE_SOURCE_NONE;
    m_sFileName = "";
    m_nDependentFileCount = 0;
    m_paDependentFiles = NULL;

    for (i = 0; i < 256; i++) {
        unsigned int crc = static_cast<unsigned int>(i);
        for (k = 8; k > 0; k--)
            crc = (crc & 1) ? (CRC32_POLYNOMIAL ^ (crc >> 1)) : (crc >> 1);
        m_nCRC32[i] = crc;
    }
}

CExoKeyTable::~CExoKeyTable()
{
    void** paFiles = m_paDependentFiles;
    if (paFiles != NULL) {
        for (unsigned int i = 0; i < m_nDependentFileCount; i++) {
            CExoPackedFile* pFile = static_cast<CExoPackedFile*>(paFiles[i]);
            if (pFile != NULL) {
                pFile->UnloadHeader();
                paFiles = m_paDependentFiles;
                pFile = static_cast<CExoPackedFile*>(paFiles[i]);
                if (pFile != NULL) {
                    delete pFile;
                    paFiles = m_paDependentFiles;
                }
            }
        }
        delete[] paFiles;
    }

    delete[] m_paEntries;

    m_bValid = 0;
    m_bLookupDisabled = 1;
    m_nTableSize = 0;
    m_paEntries = NULL;
    m_nAddKeyProbes = 0;
    m_nReserved1 = 0xffffffff;
    m_nSourceType = KEYTABLE_SOURCE_NONE;
    m_sFileName = "";
    m_nDependentFileCount = 0;
    m_paDependentFiles = NULL;
}

int CExoKeyTable::Hash(const CResRef& resRef, unsigned short resType)
{
    unsigned int crc = 0;
    for (int i = 0; i < 16; i++) {
        unsigned char c = static_cast<unsigned char>(resRef.m_sResRef[i]);
        if (c == 0)
            break;
        int lc = tolower(c);
        crc = m_nCRC32[static_cast<unsigned char>((lc + resType) ^ crc)] ^ (crc >> 8);
    }
    return crc % m_nTableSize;
}

CKeyTableEntry* CExoKeyTable::FindKey(const CResRef& resRef, unsigned short resType)
{
    CKeyTableEntry* pResult = NULL;
    if (!(resRef == const_cast<char*>("")) && m_nTableSize != 0) {
        unsigned int startIndex = Hash(resRef, resType);
        unsigned int index = startIndex;
        int bStop = 0;
        int bWrapped = 0;
        while (!(bStop | bWrapped)) {
            if (m_paEntries[index].m_resRef == resRef && m_paEntries[index].m_resType == resType) {
                pResult = &m_paEntries[index];
                bStop = 1;
                bWrapped = 0;
            } else if (m_paEntries[index].m_resRef == const_cast<char*>("")) {
                bStop = 1;
                bWrapped = 0;
            } else {
                bStop = 0;
                index = (index + 1 < m_nTableSize) ? index + 1 : 0;
                if (index == startIndex)
                    bWrapped = 1;
            }
        }
    }
    return pResult;
}


CKeyTableEntry* CExoKeyTable::FindKey(CRes* pRes)
{
    if (pRes != NULL) {
        CKeyTableEntry* pEntry = pRes->m_pKeyEntry;
        if (pEntry != NULL)
            return FindKey(pEntry->m_resRef, pEntry->m_resType);
    }
    return NULL;
}

void* CExoKeyTable::GetRes(const CResRef& resRef, unsigned short resType)
{
    CKeyTableEntry* pEntry = FindKey(resRef, resType);
    return pEntry ? pEntry->m_pRes : NULL;
}

unsigned int CExoKeyTable::GetResID(const CResRef& resRef, unsigned short resType)
{
    CKeyTableEntry* pEntry = FindKey(resRef, resType);
    if (pEntry != NULL)
        return pEntry->m_dwResID;
    return RESID_INVALID;
}

bool CExoKeyTable::GetTableEntry(unsigned int index, CResRef& outResRef, unsigned short& outResType)
{
    if (m_paEntries == NULL || m_nTableSize <= index)
        return false;
    CKeyTableEntry* pEntry = &m_paEntries[index];
    outResRef = pEntry->m_resRef;
    outResType = pEntry->m_resType;
    return true;
}

bool CExoKeyTable::GetTableIndex(unsigned int& outIndex, const CResRef& resRef, unsigned short resType)
{
    if (m_paEntries == NULL)
        return false;
    for (unsigned int i = 0; i < m_nTableSize; i++) {
        CKeyTableEntry* pEntry = &m_paEntries[i];
        if (pEntry->m_resType == resType) {
            if (pEntry->m_resRef == resRef) {
                outIndex = i;
                return true;
            }
        }
    }
    return false;
}

// EFFECTIVE (K1): the orig shares the bIncludeStatic loop's latch; ours tail-duplicates it (block placement).
int CExoKeyTable::GetEntryCount(int bIncludeStatic)
{
    unsigned int i;
    int count = 0;
    for (i = 0; i < m_nTableSize; i++) {
        CKeyTableEntry* pEntry = &m_paEntries[i];
        if (pEntry == NULL)
            continue;
        unsigned short resType = pEntry->m_resType;
        if (resType != RESTYPE_INVALID) {
            if (bIncludeStatic || !g_pExoResMan->GetIsStaticType(resType))
                count++;
        }
    }
    return count;
}

CExoStringList* CExoKeyTable::GetKeysOfType(unsigned short resType)
{
    unsigned int i;
    CExoStringList* pList;
    if (resType == RESTYPE_INVALID || m_nTableSize == 0)
        return NULL;

    pList = new CExoStringList(0, 1, 5);
    for (i = 0; i < m_nTableSize; i++) {
        CKeyTableEntry* pEntry = &m_paEntries[i];
        if (pEntry->m_resType == resType) {
            char buf[17];
            pEntry->m_resRef.CopyToString(buf);
            CExoString* pStr = new CExoString(buf);
            pList->Add(pStr);
        }
    }
    if (pList->GetCount() > 0)
        return pList;
    delete pList;
    return NULL;
}

int CExoKeyTable::AddDirectoryContents(int a)
{
#if KOTOR1  // K1: no override subdirectories; two listings of the directory into one list
    CExoString curFile;
    CExoArrayList<CExoString> files;
    CResRef resRef;
    int nFiles;
    unsigned short resType;
    m_sFileName.CStr();
    g_pExoBase->GetDirectoryList(&files, m_sFileName, RESTYPE_INVALID, 0, 0, 0);
    g_pExoBase->GetDirectoryList(&files, m_sFileName, RESTYPE_INVALID, 0, 0, 1);
    nFiles = files.m_count;
    m_nTableSize = (nFiles * 2) | 1;
    m_paEntries = AllocateTable(m_nTableSize);
    if (m_paEntries == NULL)
        return 0;
    for (int i = 0; i < nFiles; i++) {
        curFile = files.m_pArray[i];
        resType = g_pExoResMan->GetResTypeFromFile(curFile);
        if (resType == RESTYPE_INVALID)
            continue;
        g_pExoResMan->GetResRefFromFile(resRef, curFile);
        if (resRef != const_cast<char*>("")) {
            AddKey(resRef, resType, (m_nRoutingTag << RESID_FILE_SHIFT) | RESID_DIRECTORY, a);
            curFile.CStr();
            resRef.GetResRefStr();
        }
    }
#else
    CExoString curFile;
    CExoArrayList<CExoString> topLevelFiles;
    CExoArrayList<CExoString> subdirNames;
    CExoArrayList<CExoArrayList<CExoString>> subdirFileLists;
    CResRef resRef;
    int nTopLevel;
    unsigned int newTableSize;
    unsigned short resType;
    unsigned int resID;

    CExoString overrideLit("OVERRIDE");
    int numSubdirs;
    if (m_sFileName.ComparePrefixNoCase(overrideLit, overrideLit.GetLength()) == 0) {
        numSubdirs = 0;
    } else {
        g_pExoBase->GetDirectoryList(&subdirNames, m_sFileName, RESTYPE_INVALID, 1, 0);
        numSubdirs = subdirNames.m_count;
    }

    CExoString scratch;
    int totalSubFiles = 0;
    for (int i = 0; i < numSubdirs; i++) {
        scratch = CExoString("OVERRIDE:") + subdirNames.m_pArray[i];

        CExoArrayList<CExoString> filesInSubdir;
        g_pExoBase->GetDirectoryList(&filesInSubdir, scratch, RESTYPE_INVALID, 0, 0);
        subdirFileLists.Add(filesInSubdir);

        totalSubFiles += subdirFileLists.m_pArray[i].m_count;
    }

    g_pExoBase->GetDirectoryList(&topLevelFiles, m_sFileName, RESTYPE_INVALID, 0, 0);
    nTopLevel = topLevelFiles.m_count;
    newTableSize = ((nTopLevel + static_cast<unsigned int>(totalSubFiles)) * 2) | 1;
    m_nTableSize = newTableSize;
    m_paEntries = AllocateTable(newTableSize);
    if (m_paEntries == NULL)
        return 0;

    for (int i = 0; i < nTopLevel; i++) {
        curFile = topLevelFiles.m_pArray[i];
        resType = g_pExoResMan->GetResTypeFromFile(curFile);
        if (resType != RESTYPE_INVALID) {
            g_pExoResMan->GetResRefFromFile(resRef, curFile);
            if (resRef != const_cast<char*>("")) {
                resID = (m_nRoutingTag << RESID_FILE_SHIFT) | RESID_DIRECTORY;
                AddKey(resRef, resType, resID, a, CExoString(""));
            }
        }
    }

    for (int i = 0; i < numSubdirs; i++) {
        scratch = subdirNames.m_pArray[i];
        for (int j = 0; j < subdirFileLists.m_pArray[i].m_count; j++) {
            curFile = subdirFileLists.m_pArray[i].m_pArray[j];
            resType = g_pExoResMan->GetResTypeFromFile(curFile);
            if (resType != RESTYPE_INVALID) {
                g_pExoResMan->GetResRefFromFile(resRef, curFile);
                if (resRef != const_cast<char*>("")) {
                    resID = (m_nRoutingTag << RESID_FILE_SHIFT) | RESID_DIRECTORY;
                    AddKey(resRef, resType, resID, a, CExoString(scratch));
                }
            }
        }
    }

#endif
    return 1;
}

#if KOTOR1  // K1 keeps no source file name per entry
CKeyTableEntry* CExoKeyTable::AddKey(const CResRef& resRef, unsigned short resType,
                                     unsigned int resID, int a)
#else
CKeyTableEntry* CExoKeyTable::AddKey(const CResRef& resRef, unsigned short resType,
                                     unsigned int resID, int a, CExoString sourceFile)
#endif
{
    K2_UNUSED(a);
    unsigned int i;
    unsigned int nHash;
    int bFound = 0;
    int bWrapped;

    do {
        bWrapped = 0;
        nHash = Hash(resRef, resType);
        i = nHash;
        if (resRef == const_cast<char*>(""))
            return 0;
        while (!bFound && !bWrapped) {
            if (m_paEntries[i].m_resRef == const_cast<char*>("")
                || (m_paEntries[i].m_resRef == resRef && m_paEntries[i].m_resType == resType)) {
                if (m_paEntries[i].m_dwResID != RESID_INVALID && m_paEntries[i].m_resRef != const_cast<char*>("")) {
                    char sMessage[100] = "CExoKeyTable::AddKey: Duplicate Resource ";
                    char szResRef[17];
                    m_paEntries[i].m_resRef.CopyToString(szResRef);
                    strcat(sMessage, szResRef);
                    strcat(sMessage, " - Ignoring Duplicate");
                    return 0;
                }
                m_paEntries[i].m_dwResID = resID;
                m_paEntries[i].m_dwResID = (m_paEntries[i].m_dwResID & ~(RESID_SLOT_MASK << RESID_SLOT_SHIFT))
                                           | (m_nRoutingTag << RESID_SLOT_SHIFT);
                m_paEntries[i].m_resRef = resRef;
                m_paEntries[i].m_resType = resType;
#if !KOTOR1
                m_paEntries[i].m_sFileName = sourceFile;
#endif
                m_nAddKeyProbes++;
                bFound = 1;
            } else {
                m_nAddKeyProbes++;
                i++;
                if (i >= m_nTableSize)
                    i = 0;
                bWrapped = (i == nHash);
            }
        }
    } while (bWrapped == 1);

    if (bFound)
        return &m_paEntries[i];

    return 0;
}

int CExoKeyTable::LocateBifFile(const CExoString& path)
{
    CExoFile* pFile = new CExoFile(path, RESTYPE_BIF, CExoString("rb"));
    bool bOpened = pFile->FileOpened();
    pFile->~CExoFile();
    operator delete(pFile);
    return bOpened;
}

CKeyTableEntry* CExoKeyTable::AllocateTable(unsigned int n)
{
    uint64_t i;
    CKeyTableEntry* entries = new CKeyTableEntry[n];
    CKeyTableEntry* p = entries;
    for (i = 0; i < n; i++, p++) {
        p->m_resRef = const_cast<char*>("");
        p->m_pRes = NULL;
        p->m_dwResID = RESID_INVALID;
        // The reset writes the padding between m_dwResID and m_resType too, so the three stores
        // coalesce into one. Nothing reads those bytes.
        p->_pad1c[0] = 0;  // idiom-exempt: the original writes this byte too
        p->_pad1c[1] = 0;  // idiom-exempt: the original writes this byte too
        p->m_resType = RESTYPE_INVALID;
#if !KOTOR1
        p->m_sFileName = "";
#endif
    }
    return entries;
}

int CExoKeyTable::AddResourceImageContents(int)
{
    unsigned int i;
    ResourceImageEntry entryBuf;
    CResRef resRef;

    m_nDependentFileCount = 1;
    m_paDependentFiles = static_cast<void**>(operator new[](sizeof(void*)));

    m_paDependentFiles[0] = new CExoResourceImageFile();

    if (m_paDependentFiles[0] == NULL) {
        delete[] m_paDependentFiles;
        m_paDependentFiles = NULL;
        return 0;
    }

    static_cast<CExoResourceImageFile*>(m_paDependentFiles[0])->m_sFileName = m_sFileName;

    int bOpened = static_cast<CExoPackedFile*>(m_paDependentFiles[0])->OpenFile();
    if (bOpened == 0)
        return 0;  // sic: leaks the file object and the entry array

    CResourceImageHeader* pHeader = static_cast<CExoResourceImageFile*>(m_paDependentFiles[0])->m_pHeader;
#if KOTOR1  // K1 byte-swaps the header's count and entry offset in place
    ByteSwap(&pHeader->m_nEntryCount);
    ByteSwap(&pHeader->m_nEntriesOffset);
#endif
    if (!(pHeader->m_nEntryCount != 0))
    {
        m_bValid = 0;
        delete static_cast<CExoPackedFile*>(m_paDependentFiles[0]);
        delete[] m_paDependentFiles;
        m_paDependentFiles = NULL;
        return 0;
    }
    m_nTableSize = static_cast<unsigned int>(pHeader->m_nEntryCount * 1.2);
    m_paEntries = AllocateTable(m_nTableSize);
    for (i = 0; i < pHeader->m_nEntryCount; i++) {
        entryBuf = static_cast<CExoResourceImageFile*>(m_paDependentFiles[0])->GetKeyListEntry(i);
        resRef = reinterpret_cast<unsigned char*>(&entryBuf);  // the raw 16 on-disk bytes, no NUL scan
        entryBuf.m_resIDRaw = (entryBuf.m_resIDRaw & RESID_LOCAL_MASK)
                              | ((m_nRoutingTag & RESID_FILE_MASK) << RESID_FILE_SHIFT)
                              | RESID_IMAGE;
#if KOTOR1
        AddKey(resRef, entryBuf.m_resType, entryBuf.m_resIDRaw, 0);
#else
        AddKey(resRef, entryBuf.m_resType, entryBuf.m_resIDRaw, 0, CExoString(""));
#endif
    }
    return 1;
}

int CExoKeyTable::AddEncapsulatedContents(int)
{
    unsigned int i;
    ENCAPSULATED_HEADER header;
    ENCAPSULATED_KEYLISTENTRY entry;
    CExoString unused1;
    CExoString unused2;
    CResRef resRef;

    int formatTag;
    CExoFile* pFile = new CExoFile(m_sFileName, RESTYPE_NWM, CExoString("rb"));
    if (pFile->FileOpened()) {
        formatTag = ENCAPSULATED_FORMAT_NWM;
    } else {
        pFile->~CExoFile();
        operator delete(pFile);
        pFile = new CExoFile(m_sFileName, RESTYPE_MOD, CExoString("rb"));
        if (pFile->FileOpened()) {
            formatTag = ENCAPSULATED_FORMAT_MOD;
        } else {
            pFile->~CExoFile();
            operator delete(pFile);
            pFile = new CExoFile(m_sFileName, RESTYPE_SAV, CExoString("rb"));
            if (pFile->FileOpened()) {
                formatTag = ENCAPSULATED_FORMAT_SAV;
            } else {
                pFile->~CExoFile();
                operator delete(pFile);
                pFile = new CExoFile(m_sFileName, RESTYPE_ERF, CExoString("rb"));
                if (pFile->FileOpened()) {
                    formatTag = ENCAPSULATED_FORMAT_ERF;
                } else {
                    pFile->~CExoFile();
                    operator delete(pFile);
                    pFile = new CExoFile(m_sFileName, RESTYPE_HAK, CExoString("rb"));
                    if (pFile->FileOpened()) {
                        formatTag = ENCAPSULATED_FORMAT_HAK;
                    } else {
                        pFile->~CExoFile();
                        operator delete(pFile);
                        m_bValid = 0;
                        return 0;
                    }
                }
            }
        }
    }

#if KOTOR1
    m_sFileName.CStr();  // K1: a stripped debug print's argument
#endif
    pFile->Read(&header, sizeof(header), 1);
#if KOTOR1  // K1: the read header words go through ByteSwap
    ByteSwap(&header.m_fileType);
    ByteSwap(&header.m_version);
    ByteSwap(&header.m_nEntries);
    ByteSwap(reinterpret_cast<unsigned int*>(&header.m_nOffsetToKeyList));
    ByteSwap(reinterpret_cast<unsigned int*>(&header.m_nOffsetToResourceList));
#endif

    if (formatTag == ENCAPSULATED_FORMAT_ERF) {
        if (header.m_fileType != FOURCC_ERF) {
            m_bValid = 0;
            pFile->~CExoFile();
            operator delete(pFile);
            return 0;
        }
    } else if (formatTag == ENCAPSULATED_FORMAT_HAK) {
        if (header.m_fileType != FOURCC_HAK) {
            m_bValid = 0;
            pFile->~CExoFile();
            operator delete(pFile);
            return 0;
        }
    } else {
        if (header.m_fileType != FOURCC_MOD) {
            m_bValid = 0;
            pFile->~CExoFile();
            operator delete(pFile);
            return 0;
        }
    }

    if (header.m_version != FOURCC_V1_0) {
        m_bValid = 0;
        pFile->~CExoFile();
        operator delete(pFile);
        return 0;
    }
    if (header.m_nEntries == 0) {
        m_bValid = 0;
        pFile->~CExoFile();
        operator delete(pFile);
        return 0;
    }

    m_nTableSize = static_cast<unsigned int>(header.m_nEntries * 1.2);
    m_paEntries = AllocateTable(m_nTableSize);
    pFile->Seek(header.m_nOffsetToKeyList, 0);
    for (i = 0; i < header.m_nEntries; i++) {
        pFile->Read(&entry, sizeof(entry), 1);
#if KOTOR1
        ByteSwap(&entry.m_resIDRaw);
        ByteSwap(&entry.m_resType);
#endif
#if KOTOR1  // K1 names the raw bytes in a loop-body local
        unsigned char* pRaw = reinterpret_cast<unsigned char*>(&entry);
        resRef = pRaw;  // the raw 16 on-disk bytes, no NUL scan
#else
        resRef = reinterpret_cast<unsigned char*>(&entry);  // the raw 16 on-disk bytes, no NUL scan
#endif
        entry.m_resIDRaw = (entry.m_resIDRaw & RESID_LOCAL_MASK)
                           | ((m_nRoutingTag & RESID_FILE_MASK) << RESID_FILE_SHIFT)
                           | RESID_ENCAPSULATED;
#if KOTOR1
        AddKey(resRef, entry.m_resType, entry.m_resIDRaw, 0);
#else
        AddKey(resRef, entry.m_resType, entry.m_resIDRaw, 0, CExoString(""));
#endif
    }
    pFile->~CExoFile();
    operator delete(pFile);

    m_nDependentFileCount = 1;
    m_paDependentFiles = new void*[1];

    m_paDependentFiles[0] = new CExoEncapsulatedFile();

    if (m_paDependentFiles[0] == NULL) {
        delete[] m_paDependentFiles;
        m_paDependentFiles = NULL;
        return 0;
    }

    static_cast<CExoEncapsulatedFile*>(m_paDependentFiles[0])->m_sFileName = m_sFileName;

    {
        static_cast<CExoPackedFile*>(m_paDependentFiles[0])->LoadHeader(static_cast<unsigned char>(formatTag));
    }
    return 1;

fail:
    m_bValid = 0;
    pFile->~CExoFile();
    operator delete(pFile);
    return 0;
}

int CExoKeyTable::AddKeyTableContents(int)
{
    CExoFile* pFile;
    unsigned int nCurrentFileTableSize;
    void* pTableBuf;
    int colonPos;
    BifTableEntry* pBifEntry;
    unsigned int i;
    int dotPos;
    KeyTableEntry entry;
    CExoString driveStr;       // this table's own path, up to its first ':' (e.g. "CD0")
    CExoString bifNameStr;     // one BIF's raw file-table basename (reused/reassigned per BIF)
    CExoString fallbackDrive;  // "CD0:" fallback prefix when LocateBifFile can't find a BIF
    KEYFILE_HEADER header;
    CResRef keyResRef;         // reused/reassigned per key-table record

    pFile = new CExoFile(m_sFileName, RESTYPE_KEY, CExoString("rb"));
    if (!pFile->FileOpened()) {
        m_bValid = 0;
        pFile->~CExoFile();
        operator delete(pFile);
        return 0;
    }

#if KOTOR1
    m_sFileName.CStr();  // K1: a stripped debug print's argument
#endif
    pFile->Read(&header, sizeof(header), 1);
#if KOTOR1  // K1: the six header words go through ByteSwap
    ByteSwap(&header.m_fileType);
    ByteSwap(&header.m_fileVersion);
    ByteSwap(&header.m_nBifCount);
    ByteSwap(&header.m_nKeyCount);
    ByteSwap(reinterpret_cast<unsigned int*>(&header.m_nOffsetToFileTable));
    ByteSwap(reinterpret_cast<unsigned int*>(&header.m_nOffsetToKeyTable));
#endif
    if (header.m_fileType != FOURCC_KEY) {
        m_bValid = 0;
        pFile->~CExoFile();
        operator delete(pFile);
        return 0;
    }
    if (header.m_fileVersion != FOURCC_V1) {
        m_bValid = 0;
        pFile->~CExoFile();
        operator delete(pFile);
        return 0;
    }
    if (header.m_nBifCount == 0 && header.m_nKeyCount == 0) {
        m_bValid = 0;
        pFile->~CExoFile();
        operator delete(pFile);
        return 0;
    }

    m_nTableSize = static_cast<unsigned int>(static_cast<float>(header.m_nKeyCount) / 0.85) + 1023;
    m_paEntries = AllocateTable(m_nTableSize);

    {
        nCurrentFileTableSize = header.m_nOffsetToKeyTable - header.m_nOffsetToFileTable;
#if KOTOR1
        pTableBuf = ExoMalloc(nCurrentFileTableSize);
#else
        pTableBuf = EXOMALLOC(nCurrentFileTableSize,
            "C:/Users/Vu/Documents/AndroidStudioProjects/KOTOR1-2/KOTOR2_Android/app/src/main/cpp/"
            "kotor2/CODE/libsource/exoresman/exoresfile.cpp", 991);
#endif
        if (pTableBuf == NULL) {
            m_bValid = 0;
            delete[] m_paEntries;
            m_paEntries = NULL;
            pFile->~CExoFile();
            operator delete(pFile);
            return 0;
        }

        pFile->Seek(header.m_nOffsetToFileTable, 0);
        pFile->Read(pTableBuf, nCurrentFileTableSize, 1);

        colonPos = m_sFileName.Find(':', 0);
        if (colonPos < 1)
            return 0;  // sic: leaks the file, the table buffer and the entry array
        driveStr = m_sFileName.SubString(0, colonPos);

        m_nDependentFileCount = header.m_nBifCount;
        m_paDependentFiles = new void*[header.m_nBifCount];

        for (i = 0; i < header.m_nBifCount; i++) {
            pBifEntry = &static_cast<BifTableEntry*>(pTableBuf)[i];
#if KOTOR1
            ByteSwap(&pBifEntry->m_nFileSize);
            ByteSwap(&pBifEntry->m_nFilenameOffset);
            ByteSwap(&pBifEntry->m_nFilenameSize);
            ByteSwap(&pBifEntry->m_nDrives);
#endif
            m_paDependentFiles[i] = new CExoResFile();

            if (m_paDependentFiles[i] == NULL) {
                delete[] m_paDependentFiles;
                m_paDependentFiles = NULL;
                delete[] m_paEntries;
                m_paEntries = NULL;
#if KOTOR1
                ExoFree(pTableBuf);
#else
                EXOFREE(pTableBuf,
                    "C:/Users/Vu/Documents/AndroidStudioProjects/KOTOR1-2/KOTOR2_Android/app/"
                    "src/main/cpp/kotor2/CODE/libsource/exoresman/exoresfile.cpp", 1081);
#endif
                pFile->~CExoFile();
                operator delete(pFile);
                return 0;
            }

            static_cast<CExoResFile*>(m_paDependentFiles[i])->m_nDrives = pBifEntry->m_nDrives;
            static_cast<CExoResFile*>(m_paDependentFiles[i])->m_nFileSize = pBifEntry->m_nFileSize;
            pBifEntry->m_nFilenameOffset -= header.m_nOffsetToFileTable;
            bifNameStr = static_cast<const char*>(pTableBuf) + pBifEntry->m_nFilenameOffset;
#if KOTOR1
            bifNameStr.CStr();  // K1: a stripped debug print's argument
#endif

            dotPos = bifNameStr.Find('.', 0);
            if (dotPos < 0) {
                delete[] m_paDependentFiles;
                m_paDependentFiles = NULL;
                delete[] m_paEntries;
                m_paEntries = NULL;
#if KOTOR1
                ExoFree(pTableBuf);
#else
                EXOFREE(pTableBuf,
                    "C:/Users/Vu/Documents/AndroidStudioProjects/KOTOR1-2/KOTOR2_Android/app/"
                    "src/main/cpp/kotor2/CODE/libsource/exoresman/exoresfile.cpp", 1119);
#endif
                pFile->~CExoFile();
                operator delete(pFile);
                return 0;
            }

            static_cast<CExoResFile*>(m_paDependentFiles[i])->m_sFileName =
                driveStr + CExoString(":") + bifNameStr.SubString(0, dotPos);

            if (static_cast<CExoResFile*>(m_paDependentFiles[i])->m_nDrives != 1
                && !LocateBifFile(static_cast<CExoResFile*>(m_paDependentFiles[i])->m_sFileName)) {
                fallbackDrive = "CD0:";
                static_cast<CExoResFile*>(m_paDependentFiles[i])->m_sFileName =
                    fallbackDrive + bifNameStr.SubString(0, dotPos);
            }

            static_cast<CExoPackedFile*>(m_paDependentFiles[i])->LoadHeader(0);
        }

        pFile->Seek(header.m_nOffsetToKeyTable, 0);
        for (i = 0; i < header.m_nKeyCount; i++) {
            pFile->Read(entry.m_resRef, sizeof(entry.m_resRef), 1);
            pFile->Read(&entry.m_resType, 2, 1);
            pFile->Read(&entry.m_resID, 4, 1);
#if KOTOR1
            ByteSwap(&entry.m_resType);
            ByteSwap(&entry.m_resID);
#endif
            keyResRef = entry.m_resRef;
            entry.m_resID &= ~RESID_SOURCE_BITS;
#if KOTOR1
            unsigned int nResID = entry.m_resID;
            AddKey(keyResRef, entry.m_resType, nResID, 0);
#else
            AddKey(keyResRef, entry.m_resType, entry.m_resID, 0, CExoString(""));
#endif
        }

        pFile->~CExoFile();
        operator delete(pFile);
#if KOTOR1
        ExoFree(pTableBuf);
#else
        EXOFREE(pTableBuf,
            "C:/Users/Vu/Documents/AndroidStudioProjects/KOTOR1-2/KOTOR2_Android/app/src/main/cpp/"
            "kotor2/CODE/libsource/exoresman/exoresfile.cpp", 1213);
#endif
        return 1;
    }
}

int CExoKeyTable::BuildNewTable(unsigned int routingType, const CExoString& name,
                                 unsigned int routingTag, int arg)
{
    if (name == "")
        return 0;

    m_sFileName = name;

    switch (routingType) {
    case KEYTABLE_SOURCE_FIXED:
        m_nRoutingTag = routingTag;
        m_nSourceType = KEYTABLE_SOURCE_FIXED;
        return AddKeyTableContents(arg);
    case KEYTABLE_SOURCE_DIRECTORY:
        m_nRoutingTag = routingTag;
        m_nSourceType = KEYTABLE_SOURCE_DIRECTORY;
        return AddDirectoryContents(arg);
    case KEYTABLE_SOURCE_ENCAPSULATED:
        m_nRoutingTag = routingTag;
        m_nSourceType = KEYTABLE_SOURCE_ENCAPSULATED;
        return AddEncapsulatedContents(arg);
    case KEYTABLE_SOURCE_IMAGE:
        m_nRoutingTag = routingTag;
        m_nSourceType = KEYTABLE_SOURCE_IMAGE;
        return AddResourceImageContents(arg);
    default:
        return 0;
    }
}

void CExoKeyTable::DestroyTable()
{
    CExoKeyTable* pFoundTable = NULL;
    CKeyTableEntry* pFoundEntry = NULL;
    m_bLookupDisabled = 1;
    for (unsigned int i = 0; i < m_nTableSize; i++) {
        if (m_paEntries[i].m_pRes == NULL) {
            continue;
        }

        if ((m_paEntries[i].m_dwResID >> RESID_SOURCE_SHIFT) != RESSOURCE_IMAGE) {
            g_pExoResMan->GetKeyEntry(m_paEntries[i].m_resRef, m_paEntries[i].m_resType, &pFoundTable,
                                      &pFoundEntry);
        } else {
            pFoundEntry = NULL;
            pFoundTable = NULL;
        }

        if (pFoundEntry == NULL) {
            if (m_paEntries[i].m_pRes->m_nDemandCount != 0) {
                CExoString msg;
                char buf[256];
                m_paEntries[i].m_resRef.CopyToString(msg);
                sprintf_s(buf, sizeof(buf),
                    "CExoKeyTable::DestroyTable: Resource %s still in demand during table deletion",
                    msg.CStr());
                m_paEntries[i].m_pRes->m_dwFlags |= CRes::RESFLAG_ORPHANED;
            } else {
                m_paEntries[i].m_pRes->Dump(0);
                m_paEntries[i].m_pRes->m_pKeyEntry = NULL;
                m_paEntries[i].m_pRes->m_dwResID = RESID_INVALID;
            }
        } else {
            pFoundEntry->m_pRes = m_paEntries[i].m_pRes;
            pFoundEntry->m_pRes->m_dwResID = pFoundEntry->m_dwResID;
            m_paEntries[i].m_pRes->m_pKeyEntry = pFoundEntry;
            m_paEntries[i].m_pRes = NULL;
            if (pFoundEntry->m_pRes->m_nDemandCount != 0) {
                pFoundEntry->m_pRes->m_dwFlags |= CRes::RESFLAG_FREE_PENDING;
            } else {
                pFoundEntry->m_pRes->Dump(0);
            }
        }
    }
}
void CExoKeyTable::RebuildTable()
{
    unsigned int j;
    unsigned int i;
    CKeyTableEntry* pFoundEntry = NULL;
    CExoKeyTable* pFoundTable = NULL;
    unsigned int nIndex = 0;

    CKeyTableEntry* oldEntries = m_paEntries;
    if (oldEntries == NULL) {
        if (m_nSourceType != KEYTABLE_SOURCE_NONE && m_sFileName != "") {
            BuildNewTable(m_nSourceType, m_sFileName, m_nRoutingTag, 1);
        }
        return;
    }

    unsigned int oldTableSize = m_nTableSize;

    if (m_nSourceType == KEYTABLE_SOURCE_IMAGE && m_paDependentFiles != NULL) {
        static_cast<CExoPackedFile*>(m_paDependentFiles[0])->CloseFile();
    }

#if !KOTOR1
#ifdef K2_FIX_ENGINE_BUGS
    printf("#### Rebuild Table: %p %s\n", static_cast<void*>(m_paEntries), m_sFileName.CStr());
#else
    printf("#### Rebuild Table: %x %s\n", m_paEntries, m_sFileName.CStr());
#endif
#endif

    unsigned int sourceType = m_nSourceType;
    unsigned int routingTag = m_nRoutingTag;
    m_nTableSize = 0;
    m_paEntries = NULL;
    BuildNewTable(sourceType, m_sFileName, routingTag, 0);

    m_bLookupDisabled = 1;

    for (i = 0; i < oldTableSize; i++) {
        CKeyTableEntry* pOld = &oldEntries[i];
        if (pOld->m_pRes == NULL) {
            continue;
        }

        if (GetTableIndex(nIndex, pOld->m_resRef, pOld->m_resType)) {
            CKeyTableEntry* pNew = &m_paEntries[nIndex];
            pNew->m_pRes = pOld->m_pRes;
            pNew->m_pRes->m_dwResID = pNew->m_dwResID;
            pOld->m_pRes = NULL;
            pNew->m_pRes->m_pKeyEntry = pNew;
            continue;
        }

        g_pExoResMan->GetKeyEntry(pOld->m_resRef, pOld->m_resType, &pFoundTable, &pFoundEntry);
        if (pFoundEntry != NULL) {
            pFoundEntry->m_pRes = pOld->m_pRes;
            pFoundEntry->m_pRes->m_dwResID = pFoundEntry->m_dwResID;
            pOld->m_pRes = NULL;
            pFoundEntry->m_pRes->m_pKeyEntry = pFoundEntry;
            if (pFoundEntry->m_pRes->m_nDemandCount != 0) {
                pFoundEntry->m_pRes->m_dwFlags |= CRes::RESFLAG_FREE_PENDING;
            } else {
                pFoundEntry->m_pRes->Dump(0);
            }
            continue;
        }

        if (pOld->m_pRes->m_nDemandCount != 0) {
            pOld->m_pRes->m_dwFlags |= CRes::RESFLAG_ORPHANED;
        } else {
            pOld->m_pRes->Dump(0);
            // The orphan is detached from the old entry, which is deleted below.
            pOld->m_pRes->m_pKeyEntry = NULL;
            pOld->m_pRes->m_dwResID = RESID_INVALID;
        }
    }

    delete[] oldEntries;

    for (j = 0; j < m_nTableSize; j++) {
        if (m_paEntries[j].m_pRes != NULL) {
            continue;
        }

        g_pExoResMan->GetKeyEntry(m_paEntries[j].m_resRef, m_paEntries[j].m_resType,
                                  &pFoundTable, &pFoundEntry);
        if (pFoundEntry == NULL || pFoundEntry->m_pRes == NULL) {
            continue;
        }
        if (pFoundTable->m_nRoutingTag >= m_nRoutingTag) {
            continue;
        }

        if (pFoundEntry->m_pRes->m_nDemandCount != 0) {
            pFoundEntry->m_pRes->m_dwFlags |= CRes::RESFLAG_FREE_PENDING;
        } else {
            pFoundEntry->m_pRes->Dump(0);
        }
        m_paEntries[j].m_pRes = pFoundEntry->m_pRes;
        m_paEntries[j].m_pRes->m_dwResID = m_paEntries[j].m_dwResID;
        pFoundEntry->m_pRes = NULL;
        m_paEntries[j].m_pRes->m_pKeyEntry = &m_paEntries[j];
    }

    m_bLookupDisabled = 0;
}
unsigned int CExoResFile::GetResourceSize(unsigned int resId)
{
    return m_pBiffVarResEntry[resId & RESID_INDEX_MASK].m_nSize;
}
