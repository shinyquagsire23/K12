#include <string.h>
#include "port/aslpaths.h"
#include "k2stdint.h"
#include <stdio.h>
#if KOTOR1
#include <string>
#include <algorithm>
#endif
#include "exofileinternal.h"
#include "exobase.h"
#include "port/win32const.h"

CExoFileThread* g_ExoFileThread;

#include "port/libcstring.h"
#include "exostringinline.h"

CExoAliasListInternal::CExoAliasListInternal()
    : m_pList(0)
{
    m_sNotFound = "";
}

CExoAliasListInternal::~CExoAliasListInternal()
{
    for (CExoAlias* p = m_pList; p != 0; )
    {
        CExoAlias* pNext = p->m_pNext;
        delete p;
        p = pNext;
    }
}

// Inserts in sorted order. The alias is upper-cased before it becomes the sort key, and the stored
// path always ends in a separator.
void CExoAliasListInternal::Add(const CExoString& alias, const CExoString& path)
{
    CExoString sAlias(alias);
    CExoString sPath(path);
    if (sPath == "")
        return;

    sAlias = sAlias.UpperCase();

    const char* pszPath = sPath.CStr();
#if KOTOR1  // K1's port tests for a '/' terminator but still appends '\\'
    if (pszPath[sPath.GetLength() - 1] != '/')
#else
    if (pszPath[sPath.GetLength() - 1] != '\\')
#endif
        sPath = sPath + "\\";

    int bFound = 0;
    CExoAlias* pCur = m_pList;
    CExoAlias* pPrev = 0;
    while (!bFound && pCur != 0)
    {
        if (pCur->m_sAlias > sAlias)
            bFound = 1;
        else
        {
            pPrev = pCur;
            pCur = pCur->m_pNext;
        }
    }

    CExoAlias* pNew = new CExoAlias;
    pNew->m_sAlias = sAlias;
    pNew->m_sPath = sPath;

    if (m_pList == pCur)
        m_pList = pNew;
    pNew->m_pNext = pCur;
    pNew->m_pPrev = pPrev;
    if (pPrev != 0)
        pPrev->m_pNext = pNew;
    if (pCur != 0)
        pCur->m_pPrev = pNew;
}

// Re-points an existing entry's path rather than inserting a second one for the same alias.
void CExoAliasListInternal::ChangePath(const CExoString& alias, const CExoString& path)
{
    CExoString sAlias(alias);
    CExoString sPath(path);
    if (sPath == "")
        return;

    sAlias = sAlias.UpperCase();

    char* pPathStr = static_cast<char*>(sPath.CStr());
#if KOTOR1  // K1's port tests for a '/' terminator but still appends '\\'
    if (pPathStr[sPath.GetLength() - 1] != '/')
#else
    if (pPathStr[sPath.GetLength() - 1] != '\\')
#endif
        sPath = sPath + "\\";

    CExoAlias* pCur = m_pList;
    int bFound = 0;
    while ((pCur != 0) & !bFound)
    {
        if (pCur->m_sAlias == sAlias)
            bFound = 1;
        else
            pCur = pCur->m_pNext;
    }
    if (bFound)
        pCur->m_sPath = sPath;
    else if (pCur == 0)
        Add(sAlias, sPath);
}

void CExoAliasListInternal::Clear()
{
    CExoAlias* pEntry = m_pList;
    while (pEntry != 0)
    {
        CExoAlias* pNext = pEntry->m_pNext;
        delete pEntry;
        pEntry = pNext;
        m_pList = 0;
    }
}

// CompareNoCase returns non-zero when the strings match. The walk reads each entry's next link before
// its null test, so a missing alias reads through null (nothing in the tree calls Delete).
void CExoAliasListInternal::Delete(const CExoString& alias)
{
    CExoString sAlias(alias);
    if (sAlias == "")
        return;

    int bFound = 0;
    CExoAlias* pCur = m_pList;
    CExoAlias* pPrev = 0;
    CExoAlias* pNext = pCur->m_pNext;
    while (!bFound && pCur != 0)
    {
        if (pCur->m_sAlias.CompareNoCase(sAlias) != 0)
        {
            bFound = 1;
        }
        else
        {
            pPrev = pCur;
            pCur = pCur->m_pNext;
            pNext = pCur->m_pNext;
        }
    }
    if (bFound)
    {
        if (m_pList == pCur)
            m_pList = pCur->m_pNext;
        if (pPrev != 0)
            pPrev->m_pNext = pNext;
        if (pNext != 0)
            pNext->m_pPrev = pPrev;
        delete pCur;
    }
}

// flag is a prefix length; 0 means the whole alias. The empty alias never matches, and the empty
// string is also the miss value.
const CExoString& CExoAliasListInternal::GetAliasPath(const CExoString& alias, int flag) const
{
    CExoAlias* pCur;
    if (alias == "")
        return m_sNotFound;

    if (flag == 0)
        flag = alias.GetLength();

    int bFound = 0;
    pCur = m_pList;
    while (!bFound && pCur != 0)
    {
        if (pCur->m_sAlias.ComparePrefixNoCase(alias, flag) == 1)
            bFound = 1;
        else
            pCur = pCur->m_pNext;
    }

    if (bFound)
        return pCur->m_sPath;
    return m_sNotFound;
}

// "alias:sub/dir/file" + a resource type -> alias path + "/sub/dir/file.ext". The alias is everything
// up to the first ':'; a bare path or a leading ':' yields "". A doubled separator in the tail
// ("alias:\\sub") is skipped, and the extension is appended only when the resource type has one.
CExoString CExoAliasListInternal::ResolveFileName(const CExoString& path, unsigned short resType) const
{
    CExoString sResult;

    int nPos = path.Find(':', 0);
    if (nPos <= 0)
        return CExoString("");
#if KOTOR1  // K1 returns "" for an alias that resolves to an empty path
    if (g_pExoBase->m_pAliasList->GetAliasPath(path, nPos).GetLength() == 0)
        return CExoString("");
#endif

    int nSkip = nPos;
    if (path.CStr()[nPos + 1] == '\\')
        nSkip = nPos + 1;

    if (g_pExoBase->GetResourceExtension(resType).GetLength() != 0)
    {
        sResult.Format(const_cast<char*>("%s%s.%s"), g_pExoBase->m_pAliasList->GetAliasPath(path, nPos).CStr(),
                       path.CStr() + (nSkip + 1), g_pExoBase->GetResourceExtension(resType).CStr());
    }
    else
    {
        sResult.Format(const_cast<char*>("%s%s"), g_pExoBase->m_pAliasList->GetAliasPath(path, nPos).CStr(),
                       path.CStr() + (nSkip + 1));
    }
    return sResult;
}

extern "C" {
    int   ASL_ferror(FILE* f);
    int   ASL_feof(FILE* f);
}
#if KOTOR1
#include "port/k1obb.h"
bool HasTouchScreen();
#include "port/win32api.h"
#endif

CExoString g_sErrorString;

CExoFileInternal::CExoFileInternal(const CExoString& path, unsigned short resType, const CExoString& mode)
{
#if KOTOR1  // K1 tries the "?z?" compressed twin for 9997/9998, a "tv_" name off-touch, then the OBBs
    m_pFile = NULL;
    m_mode = mode;
    m_path = g_pExoBase->m_pAliasList->ResolveFileName(path, resType);
    std::string sPath(m_path.CStr());
    std::replace(sPath.begin(), sPath.end(), '\\', '/');
    m_bCompressed = 0;
    std::string sCompressed(sPath);
    std::string sTv(sPath);
    bool bTv = false;
    bool bCompressed = false;
    if (!(static_cast<unsigned int>(resType - 9997) < 2)) {
        static bool s_bHasTouchScreen = HasTouchScreen();
        if (!s_bHasTouchScreen && mode.CompareNoCase("rb")) {
            {
                size_t nSlash = sTv.rfind('/');
                if (nSlash != std::string::npos)
                    sTv.insert(nSlash + 1, "tv_", 3);
                else
                    sTv.insert(0, "tv_", 3);
            }
            m_pFile = SDL_RWFromFile(sTv.c_str(), mode.CStr());
            if (m_pFile)
                return;
            bTv = true;
        }
    } else {
        sCompressed.replace(sCompressed.size() - 2, 1, "z", 1);
        m_pFile = SDL_RWFromFile(sCompressed.c_str(), mode.CStr());
        bCompressed = true;
        if (m_pFile) {
            m_bCompressed = 1;
            return;
        }
    }
    m_pFile = SDL_RWFromFile(sPath.c_str(), mode.CStr());
    if (m_pFile)
        return;
    if (g_patchObbMounted) {
        if (bCompressed) {
            m_pFile = g_patchObb->RWFromFile(sCompressed.c_str());
            if (m_pFile) {
                m_bCompressed = 1;
                return;
            }
        } else if (bTv) {
            m_pFile = g_patchObb->RWFromFile(sTv.c_str());
            if (m_pFile)
                return;
        }
        m_pFile = g_patchObb->RWFromFile(sPath.c_str());
        if (m_pFile)
            return;
    }
    if (g_obbMounted) {
        if (bCompressed) {
            m_pFile = g_mainObb->RWFromFile(sCompressed.c_str());
            if (m_pFile) {
                m_bCompressed = 1;
                return;
            }
        } else if (bTv) {
            m_pFile = g_mainObb->RWFromFile(sTv.c_str());
            if (m_pFile)
                return;
        }
        m_pFile = g_mainObb->RWFromFile(sPath.c_str());
    }
#else
    CExoString resolvedPath;
    m_pFile = NULL;
    resolvedPath = g_pExoBase->m_pAliasList->ResolveFileName(path, resType);
    m_pFile = fopen(resolvedPath.CStr(), mode.CStr());
    m_path = resolvedPath;
#endif
}

CExoFileInternal::~CExoFileInternal()
{
#if KOTOR1
    if (m_pFile) {
        SDL_RWclose(m_pFile);
        m_pFile = NULL;
    }
#else
    if (m_pFile) {
        fclose(m_pFile);
        m_pFile = NULL;
    }
#endif
}

#if KOTOR1
bool CExoFileInternal::Flush()
{
    if (m_pFile && m_pFile->type == SDL_RWOPS_STDFILE)
        return fflush(static_cast<FILE*>(m_pFile->hidden.stdio.fp)) == 0;
    return false;
}
#endif

unsigned int CExoFileInternal::GetOffset()
{
#if KOTOR1
    if (m_pFile) return static_cast<unsigned int>(SDL_RWtell(m_pFile));
    return 0;
#else
    if (m_pFile) return static_cast<unsigned int>(ftell(m_pFile));
    return 0;
#endif
}

int CExoFileInternal::GetSize()
{
#if KOTOR1
    if (m_pFile) return static_cast<int>(SDL_RWsize(m_pFile));
    return -1;
#else
    if (!m_pFile) return static_cast<unsigned int>(-1);
    fflush(m_pFile);
    int pos = static_cast<int>(ftell(m_pFile));
    if (pos < 0) return static_cast<unsigned int>(-1);
    fseek(m_pFile, 0, 2);
    int size = static_cast<int>(ftell(m_pFile));
    fseek(m_pFile, pos, 0);
    return static_cast<unsigned int>(size);
#endif
}

#if KOTOR1
static inline size_t FileRead(void* pData, size_t nSize, size_t nCount, SDL_RWops* pFile)
{
    return SDL_RWread(pFile, pData, nSize, nCount);
}
#endif
unsigned int CExoFileInternal::Read(void* pBuffer, unsigned int elemSize, unsigned int count)
{
#if KOTOR1  // K1 reopens and retries a short read, logging to g_sErrorString
    if (m_pFile) {
        int nPos = static_cast<int>(SDL_RWtell(m_pFile));
        int bRecovered = 0;
        unsigned int nRead = static_cast<unsigned int>(FileRead(pBuffer, elemSize, count, m_pFile) * elemSize);
        unsigned int nWant = count * elemSize;
        int nAttempt = 0;
        while (nRead != nWant && nAttempt < 10) {
            bRecovered = 1;
            g_sErrorString.Format(const_cast<char*>("%sFAILED READ (%s) - ATTEMPT %d - Asked for %d bytes got %d bytes\n"),
                                  m_path.CStr(), g_sErrorString.CStr(), nAttempt, nWant, nRead);
            Sleep(500);
            if (m_pFile) {
                SDL_RWclose(m_pFile);
                m_pFile = NULL;
            } else {
                g_sErrorString.Format(const_cast<char*>("%sFile handle was null\n"), g_sErrorString.CStr(), nAttempt);
            }
            m_pFile = SDL_RWFromFile(m_path.CStr(), m_mode.CStr());
            if (m_pFile) {
                SDL_RWseek(m_pFile, nPos, RW_SEEK_SET);
                nRead = static_cast<unsigned int>(FileRead(pBuffer, elemSize, count, m_pFile) * elemSize);
            } else {
                g_sErrorString.Format(const_cast<char*>("%sFile handle failed to reopen\n"), g_sErrorString.CStr(), nAttempt);
            }
            ++nAttempt;
        }
        if (nRead != nWant)
            g_sErrorString.Format(const_cast<char*>("%sFile write failed.  Giving up\n"), g_sErrorString.CStr());
        else if (bRecovered)
            g_sErrorString.Format(const_cast<char*>("%sFile write recovered.\n"), g_sErrorString.CStr());
        return nRead;
    }
    return 0;
#else
    if (m_pFile) {
        uint64_t nRead = fread(pBuffer, elemSize, count, m_pFile);
        if (nRead == count || (ASL_ferror(m_pFile) == 0 && ASL_feof(m_pFile) == 0)) {
            return static_cast<unsigned int>(nRead) * elemSize;
        }
        // CStr() is called for its side effect only.
        m_path.CStr();
        clearerr(m_pFile);
    }
    return 0;
#endif
}

unsigned int CExoFileInternal::Read(CExoString* out, unsigned int count)
{
#if KOTOR1
    SDL_RWops* f = m_pFile;
    if (!f)
        return 0;
    char* pBuffer = new char[count + 1];
    unsigned int nRead = static_cast<unsigned int>(SDL_RWread(f, pBuffer, 1, count));
    pBuffer[nRead] = '\0';
    *out = pBuffer;
    delete[] pBuffer;
    return nRead;
#else
    if (m_pFile) {
        char* pBuffer = new char[count + 1];
        unsigned int nRead = static_cast<unsigned int>(fread(pBuffer, 1, count, m_pFile));
        if (nRead != count) {
            if (ASL_ferror(m_pFile)) {
                m_path.CStr();
                clearerr(m_pFile);
                return 0;
            }
            if (ASL_feof(m_pFile)) {
                m_path.CStr();
                clearerr(m_pFile);
                return 0;
            }
        }
        pBuffer[nRead] = '\0';
        *out = pBuffer;
        operator delete[](pBuffer);
        return nRead;
    }
    return 0;
#endif
}

#if KOTOR1
unsigned int CExoFileInternal::Write(const void* pBuffer, unsigned int elemSize, unsigned int count)
{
    if (m_pFile) {
        int bRecovered = 0;
        int nPos = static_cast<int>(SDL_RWtell(m_pFile));
        unsigned int nWritten = static_cast<unsigned int>(SDL_RWwrite(m_pFile, pBuffer, elemSize, count) * elemSize);
        unsigned int nWant = count * elemSize;
        int nAttempt = 0;
        while (nWritten != nWant && nAttempt < 10) {
            bRecovered = 1;
            g_sErrorString.Format(const_cast<char*>("%sFAILED WRITE (%s) - ATTEMPT %d - Tried to write %d bytes at position %d, "
                                                    "actually wrote %d bytes\n"),
                                  m_path.CStr(), g_sErrorString.CStr(), nAttempt, nWant, nPos, nWritten);
            Sleep(500);
            if (m_pFile) {
                SDL_RWclose(m_pFile);
                m_pFile = NULL;
            } else {
                g_sErrorString.Format(const_cast<char*>("%sFile handle was null\n"), g_sErrorString.CStr());
            }
            m_pFile = SDL_RWFromFile(m_path.CStr(), m_mode.CStr());
            if (m_pFile) {
                SDL_RWseek(m_pFile, nPos, RW_SEEK_SET);
                nWritten = static_cast<unsigned int>(SDL_RWwrite(m_pFile, pBuffer, elemSize, count) * elemSize);
            } else {
                g_sErrorString.Format(const_cast<char*>("%sFile handle failed to reopen\n"), g_sErrorString.CStr());
            }
            ++nAttempt;
        }
        if (nWritten != nWant)
            g_sErrorString.Format(const_cast<char*>("%sFile write failed.  Giving up\n"), g_sErrorString.CStr());
        else if (bRecovered)
            g_sErrorString.Format(const_cast<char*>("%sFile write recovered.\n"), g_sErrorString.CStr());
        return nWritten;
    }
    return 0;
}
#else
unsigned int CExoFileInternal::Write(const char* str)
{
    FILE* f = m_pFile;
    if (!f) return 0;
    uint64_t len = strlen(str);
    return static_cast<unsigned int>(fwrite(str, 1, len, f));
}
#endif

void CExoFileInternal::ReadAsync(void* pBuffer, unsigned int elemSize, unsigned int count)
{
#if KOTOR1
    CExoFileThread* pReq = g_ExoFileThread;
    SDL_RWops* f = m_pFile;
    pReq->m_lock.EnterCriticalSection();
    void* hThread = pReq->m_hThread;
    pReq->m_bComplete = 0;
    pReq->m_pBuffer = pBuffer;
    pReq->m_pFile = f;
    pReq->m_elemSize = elemSize;
    pReq->m_count = count;
    ResumeThread(hThread);
    pReq->m_lock.LeaveCriticalSection();
#else
    g_ExoFileThread->Read(pBuffer, elemSize, count, m_pFile);
#endif
}

unsigned int CExoFileInternal::ReadAsyncComplete()
{
    return g_ExoFileThread->m_bComplete;
}

unsigned int CExoFileInternal::ReadAsyncBytesRead()
{
    return g_ExoFileThread->m_bytesRead;
}

#include "port/win32api.h"

CExoFileThread::CExoFileThread()
{
    m_bComplete = 0;
    m_bShutDown = 0;
    m_pFile = 0;
    m_elemSize = 0;
    m_count = 0;
    m_bytesRead = 0;
    m_pBuffer = 0;
    unsigned int nThreadId = 0;
    // The parameter and thread-id arguments are swapped; the thread id lands in m_nThreadId, and
    // the worker ignores the zeroed local it is handed.
    m_hThread = CreateThread(0, 0, AsyncReadThreadProc, &nThreadId, 4, &m_nThreadId);
    SetThreadPriority(m_hThread, -2);
}

CExoFileThread::~CExoFileThread()
{
    m_bShutDown = 1;
    ResumeThread(m_hThread);
#if KOTOR1  // K1 uses NULL for an invalid handle
    if (m_hThread)
#else
    if (m_hThread != reinterpret_cast<void*>(-1))
#endif
    {
        WaitForSingleObject(m_hThread, INFINITE);
        CloseHandle(m_hThread);
    }
}

uint64_t AsyncReadThreadProc(void* pArg)
{
    K2_UNUSED(pArg);
    while (!g_ExoFileThread->m_bShutDown)
    {
        g_ExoFileThread->m_lock.EnterCriticalSection();
        g_ExoFileThread->AsyncRead();
        g_ExoFileThread->m_lock.LeaveCriticalSection();
        SuspendThread(g_ExoFileThread->m_hThread);
    }
    return 1;
}

void CExoFileThread::AsyncRead()
{
    m_lock.EnterCriticalSection();
    m_bytesRead = 0;
    if (m_pFile != 0)
    {
#if KOTOR1  // K1 reports the element count, without the elemSize scale
        m_bytesRead = static_cast<unsigned int>(SDL_RWread(m_pFile, m_pBuffer, m_elemSize, m_count));
#else
        m_bytesRead = m_elemSize *
                      static_cast<unsigned int>(fread(m_pBuffer, m_elemSize, m_count, m_pFile));
#endif
    }
    m_bComplete = 1;
    m_count = 0;
    m_elemSize = 0;
    m_pFile = 0;
    m_pBuffer = 0;
    m_lock.LeaveCriticalSection();
}

#if KOTOR1
void CExoFileThread::Read(void* pBuffer, unsigned int nElemSize, unsigned int nCount,
                          SDL_RWops* pFile)
#else
void CExoFileThread::Read(void* pBuffer, unsigned int nElemSize, unsigned int nCount,
                          FILE* pFile)
#endif
{
    m_lock.EnterCriticalSection();
    m_bComplete = 0;
    m_pBuffer = pBuffer;
    m_pFile = pFile;
    m_elemSize = nElemSize;
    m_count = nCount;
    ResumeThread(m_hThread);
    m_lock.LeaveCriticalSection();
}
