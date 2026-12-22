#include "k2stdint.h"
#include "resset.h"

#include <string.h>
#include "port/libcbase.h"
#include "port/libcstring.h"

// The GENERAL section's Type value of a set file, "SET", read as a little-endian word.
enum {
    SET_FILE_TYPE = 'S' | ('E' << 8) | ('T' << 16),
};


CResSET::CResSET()
{
    m_bLoaded = 0;
    m_nSETSize = 0;
    m_pSectionTable = 0;
    m_nSectionCount = 0;
}

CResSET::~CResSET()
{
}

int CResSET::CopySETData(unsigned char* pDst)
{
    if (!m_bLoaded)
        return 0;
    memcpy(pDst, m_pFileData, m_nSETSize);  // idiom-exempt: runtime length
    return 1;
}

void* CResSET::GetSETDataPtr()
{
    return m_pFileData;
}

int CResSET::GetSETSize()
{
    return m_nSETSize;
}

int CResSET::IsLoaded()
{
    return m_bLoaded;
}

// Parses the .set file, requiring the general section to declare Type="SET" and Version="V1.0"
// before the resource counts as loaded.
int CResSET::OnResourceServiced()
{
    if (m_pFileData == 0)
        return 0;
    if (m_bLoaded)
        return 1;
    m_nSETSize = m_nSize;
    if (CreateSectionTable()) {
        char buf[256];
        GetSectionEntryValue(const_cast<char*>("GENERAL"), const_cast<char*>("Type"), buf);
        if (*reinterpret_cast<unsigned int*>(buf) == SET_FILE_TYPE) {
            GetSectionEntryValue(const_cast<char*>("GENERAL"), const_cast<char*>("Version"), buf);
            if (memcmp(buf, "V1.0", 5) == 0) {
                m_bLoaded = 1;
                return 1;
            }
        }
        m_nSETSize = 0;
    }
    return 0;
}

// Two-pass Windows-INI parser over the raw file buffer: pass 1 counts the [Section] headers, pass 2
// takes each section's name from its header line, counts its key=value lines, allocates that many
// SETEntry and parses each line into m_key/m_value. A parsed entry count that does not match the
// pre-count rejects the whole table.
int CResSET::CreateSectionTable()
{
    char szLine[256];
    char* pLine;
    char* pEnd;
    char* pEOL;
    char* pCR;
    char* pEquals;
    char* pTrim;
    unsigned int nOffset;
    unsigned int nEntryOffset;
    unsigned int nNumSections;
    unsigned int nSection;
    unsigned int nNumEntries;
    unsigned int nEntry;
    int bNewLine;

    nOffset = 0;
    nNumSections = 0;
    pLine = static_cast<char*>(m_pFileData);
    while (nOffset < m_nSETSize) {
        pLine = SkipWhiteSpace(pLine);
        if (*pLine == '[' && strchr(pLine, ']') != 0)
            nNumSections++;
        pLine = GetNextLine(nOffset, &nOffset);
    }

    m_pSectionTable = new SETSection[nNumSections];
    if (m_pSectionTable == 0)
        return 0;

    nOffset = 0;
    nSection = 0;
    pLine = static_cast<char*>(m_pFileData);
    while (nOffset < m_nSETSize) {
        pLine = SkipWhiteSpace(pLine);
        if (*pLine == '[') {
            pEnd = strchr(pLine, ']');
            if (pEnd != 0) {
                *pEnd = '\0';
                m_pSectionTable[nSection].m_name = pLine + 1;
                *pEnd = ']';

                nEntryOffset = nOffset;
                nNumEntries = 0;
                pLine = GetNextLine(nOffset, &nOffset);
                while (nOffset < m_nSETSize) {
                    pLine = SkipWhiteSpace(pLine);
                    if (*pLine == '[')
                        break;
                    nNumEntries++;
                    pLine = GetNextLine(nOffset, &nOffset);
                }

                m_pSectionTable[nSection].m_pEntries = new SETEntry[nNumEntries];
                if (m_pSectionTable[nSection].m_pEntries == 0)
                    return 0;

                nEntry = 0;
                pLine = GetNextLine(nEntryOffset, &nEntryOffset);
                while (nEntryOffset < m_nSETSize) {
                    pLine = SkipWhiteSpace(pLine);
                    if (*pLine == '[')
                        break;

                    pEOL = strchr(pLine, '\n');
                    pCR = strchr(pLine, '\r');
#ifdef K2_FIX_ENGINE_BUGS
                    bNewLine = (pEOL != 0 && (pCR == 0 || pCR >= pEOL));
#else
                    bNewLine = (pCR >= pEOL && pEOL != 0);
#endif
                    pEOL = bNewLine ? pEOL : pCR;
                    if (pEOL != 0)
                        *pEOL = '\0';
                    if (pEOL == 0) {
                        strncpy(szLine, pLine, m_nSETSize - nEntryOffset);
                        szLine[m_nSETSize - nEntryOffset] = '\0';
                    } else {
                        strcpy(szLine, pLine);
                    }

                    pEquals = strchr(szLine, '=');
                    if (pEquals == 0) {
                        pLine = GetNextLine(nEntryOffset, &nEntryOffset);
                        continue;
                    }

                    *pEquals = '\0';
                    pTrim = pEquals - 1;
                    while (*pTrim == ' ' || *pTrim == '\t')
                        pTrim--;
                    pTrim = szLine;
                    while (*pTrim == ' ' || *pTrim == '\t')
                        pTrim++;
                    m_pSectionTable[nSection].m_pEntries[nEntry].m_key = pTrim;

                    if (pEOL != 0)
                        strcpy(szLine, pLine);
                    else
                        strncpy(szLine, pLine, m_nSETSize - nEntryOffset);
                    pTrim = szLine + strlen(szLine) - 1;
                    while (*pTrim == ' ' || *pTrim == '\t')
                        pTrim--;
                    pTrim = strchr(szLine, '=') + 1;
                    while (*pTrim == ' ' || *pTrim == '\t')
                        pTrim++;
                    m_pSectionTable[nSection].m_pEntries[nEntry].m_value = pTrim;
                    nEntry++;

                    if (pEOL != 0)
                        *pEOL = bNewLine ? '\n' : '\r';
                    pLine = GetNextLine(nEntryOffset, &nEntryOffset);
                }
                nOffset = nEntryOffset;

                if (nEntry != nNumEntries)
                    return 0;
                m_pSectionTable[nSection].m_nEntries = nNumEntries;
                nSection++;
                continue;
            }
        }
        pLine = GetNextLine(nOffset, &nOffset);
    }

    if (nSection != nNumSections)
        return 0;
    m_nSectionCount = nNumSections;
    return 1;
}

int CResSET::OnResourceFreed()
{
    m_bLoaded = 0;
    m_nSETSize = 0;
    if (m_pSectionTable) {
        for (unsigned int i = 0; i < m_nSectionCount; i++)
            delete[] m_pSectionTable[i].m_pEntries;
        delete[] m_pSectionTable;
        m_pSectionTable = 0;
    }
    m_nSectionCount = 0;
    return 1;
}

// Copies the value of `key` in `sectionName` into `out`, or an empty string on a miss.
void CResSET::GetSectionEntryValue(char* sectionName, char* key, char* out)
{
    unsigned int i = 0;
    while (i < m_nSectionCount) {
        if (m_pSectionTable[i].m_name == sectionName)
            break;
        i++;
    }
    if (i == m_nSectionCount) {
        *out = 0;
        return;
    }
    unsigned int sectionIndex = i;
    i = 0;
    while (i < static_cast<unsigned>(m_pSectionTable[sectionIndex].m_nEntries)) {
        if (m_pSectionTable[sectionIndex].m_pEntries[i].m_key == key) {
            strcpy(out, m_pSectionTable[sectionIndex].m_pEntries[i].m_value.CStr());
            break;
        }
        i++;
    }
    if (i == static_cast<unsigned>(m_pSectionTable[sectionIndex].m_nEntries))
        *out = 0;
}

char* CResSET::SkipWhiteSpace(char* p)
{
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

// Returns the start of the line following the end-of-line run at `start`, storing the index just
// past it in *pEnd.
char* CResSET::GetNextLine(unsigned int start, unsigned int* pEnd)
{
    char* data = static_cast<char*>(m_pFileData);
    unsigned int idx = start;
    char* p = data + idx;
    while (idx < m_nSETSize) {
        if (*p == '\n' || *p == '\r')
            break;
        idx++;
        p++;
    }
    while (idx < m_nSETSize && (*p == '\r' || *p == '\n')) {
        idx++;
        p++;
    }
    *pEnd = idx;
    return p;
}
