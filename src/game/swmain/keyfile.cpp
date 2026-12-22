#include "k2stdint.h"
#include "keyfile.h"

#include "port/libcbase.h"
#include <string.h>
#include "port/libcmath.h"
#include "port/libctime.h"
#include "port/crtapi.h"

#include "port/win32api.h"

// The generator the module uses throughout, with the obfuscation byte taken from the middle of the
// new state.
static const uint64_t kLcgMul = 214013;
static const uint64_t kLcgAdd = 2531011;

// The obfuscation stream's seed: every byte of a record, checksum included, is offset by it.
static const uint64_t kKeyFileSeed = 0x6b47;

// The on-disk record is a pointer-width checksum word followed by the image.
static const int kKeyFileImageSize = sizeof(KeyFileData);
static const int kKeyFileRecordSize = kKeyFileImageSize + sizeof(uint64_t);

static uint64_t KeyFileChecksum(const char* p, unsigned int nSize)
{
    uint64_t nSum = 0;
    for (unsigned int i = 0; i < nSize; i++) {
        nSum += static_cast<unsigned char>(p[i]);
    }
    return nSum;
}

int KeyFileRead(FILE* pFile, KeyFileData* pData)
{
    char szBuf[kKeyFileRecordSize];
    char szTemp[kKeyFileImageSize];   // the record image

    int nRead = static_cast<int>(fread(szBuf, 1, kKeyFileRecordSize, pFile));
    int nSize = nRead - static_cast<int>(sizeof(uint64_t));

    // Un-obfuscate every byte that was actually read, from a fixed seed.
    uint64_t nSeed = kKeyFileSeed;
    for (int i = 0; i < nRead; i++) {
        nSeed = nSeed * kLcgMul + kLcgAdd;
        szBuf[i] -= static_cast<char>(nSeed >> 16);
    }

    if (nSize < 0) {
        return 0;
    }

    // The header is the byte-sum of the payload that follows it.
    uint64_t nStored;
    memcpy(&nStored, szBuf, sizeof(nStored));
    if (nStored != KeyFileChecksum(szBuf + sizeof(uint64_t), nSize)) {
        return 0;
    }

    memcpy(szTemp, szBuf + sizeof(uint64_t), nSize);
    if (nSize != kKeyFileImageSize) {
        return 0;
    }

    memcpy(&pData->m_date.m_nMonth, szTemp, sizeof(int));
    memcpy(&pData->m_date.m_nDay, szTemp + 4, sizeof(int));
    memcpy(&pData->m_date.m_nYear, szTemp + 8, sizeof(int));
    memcpy(&pData->m_date.m_nVersion, szTemp + 12, sizeof(int));

    strncpy(pData->m_szName, szTemp + 16, sizeof(pData->m_szName));
    pData->m_szName[15] = 0;
    strncpy(pData->m_szKey, szTemp + 32, sizeof(pData->m_szKey));
    // The engine terminates the key here, sixteen bytes short of the field's end; the write path
    // uses the last byte instead.
    pData->m_szKey[sizeof(pData->m_szKey) - 17] = 0;
    return 1;
}

// Fills nSize bytes with the generator's stream, seeded from the clock.
static void KeyFileFillRandom(char* pBuf, int nSize)
{
    time_t nSeed = time(0);
    for (int i = 0; i < nSize; i++) {
        nSeed = nSeed * kLcgMul + kLcgAdd;
        pBuf[i] = static_cast<char>(nSeed >> 16);
    }
}

void KeyFileWrite(FILE* pFile, KeyFileData* pData)
{
    char szFile[kKeyFileRecordSize];  // the on-disk record
    char szTemp[kKeyFileImageSize];   // the record image

    memcpy(szTemp, &pData->m_date.m_nMonth, sizeof(int));
    memcpy(szTemp + 4, &pData->m_date.m_nDay, sizeof(int));
    memcpy(szTemp + 8, &pData->m_date.m_nYear, sizeof(int));
    memcpy(szTemp + 12, &pData->m_date.m_nVersion, sizeof(int));
    KeyFileFillRandom(szTemp + 16, kKeyFileImageSize - sizeof(KeyFileDate));

    pData->m_szName[15] = 0;
    strcpy(szTemp + 16, pData->m_szName);
    pData->m_szKey[sizeof(pData->m_szKey) - 1] = 0;
    strcpy(szTemp + 32, pData->m_szKey);

    uint64_t nSum = 0;
    memcpy(szFile, &nSum, sizeof(nSum));
    memcpy(szFile + sizeof(uint64_t), szTemp, sizeof(szTemp));

    for (int i = 0; i < kKeyFileImageSize; i++) {
        nSum += static_cast<unsigned char>(szFile[sizeof(uint64_t) + i]);
    }
    memcpy(szFile, &nSum, sizeof(nSum));

    uint64_t nSeed = kKeyFileSeed;
    for (int i = 0; i < kKeyFileRecordSize; i++) {
        nSeed = nSeed * kLcgMul + kLcgAdd;
        szFile[i] += static_cast<char>(nSeed >> 16);
    }

    fwrite(szFile, 1, kKeyFileRecordSize, pFile);
}

void KeyFileDestroy(FILE* pFile)
{
    char szBuf[kKeyFileRecordSize];   // the on-disk record

    KeyFileFillRandom(szBuf, kKeyFileRecordSize);

    fwrite(szBuf, 1, kKeyFileRecordSize, pFile);
}

bool KeyFileExpired(KeyFileData* pData, int nMonth, int nDay, int nYear)
{
    if (pData->m_date.m_nYear < nYear) {
        return true;
    }
    if (pData->m_date.m_nYear == nYear) {
        if (pData->m_date.m_nMonth < nMonth) {
            return true;
        }
        if (pData->m_date.m_nMonth == nMonth) {
            return pData->m_date.m_nDay <= nDay;
        }
    }
    return false;
}

void KeyFileGetCurrentTime(int* pnMonth, int* pnDay, int* pnYear)
{
    SYSTEMTIME st;
    GetSystemTime(&st);
    *pnMonth = st.wMonth;
    *pnDay = st.wDay;
    *pnYear = st.wYear;
}

int KeyFileValidate(char* pszFileName, char* pszName, int nMinVersion, KeyFileData* pData)
{
    FILE* pFile = fopen(pszFileName, "rb");
    if (pFile == 0) {
        return 1;
    }

    int nRead = KeyFileRead(pFile, pData);

    int nMonth;
    int nDay;
    int nYear;
    KeyFileGetCurrentTime(&nMonth, &nDay, &nYear);

    fclose(pFile);

    if (nRead == 0) {
        return 2;
    }
    if (KeyFileExpired(pData, nMonth, nDay, nYear)) {
        return 3;
    }
    if (pData->m_date.m_nVersion < nMinVersion) {
        return 4;
    }
    return _stricmp(pszName, pData->m_szName) == 0 ? 0 : 5;
}
