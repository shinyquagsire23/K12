#include "k2stdint.h"
#include "ObjectLookupTable.h"
#include "gameobjectarray.h"

#include <string.h>

CObjectLookupTable::CObjectLookupTable()
{
    m_paIDs = new unsigned long long[RING_SIZE];
    for (int i = 0; i < RING_SIZE; i++)
        m_paIDs[i] = OBJECT_INVALID;
    m_nReserved1 = 0;
    m_nCursorA = static_cast<unsigned int>(-1);
    m_nCursorB = 0;
}

CObjectLookupTable::~CObjectLookupTable()
{
    delete[] m_paIDs;
}

int CObjectLookupTable::AddID(unsigned long long nID)
{
    if (m_nCursorA == m_nCursorB || m_nCursorA == static_cast<unsigned int>(-1)) {
        m_nCursorA++;
        if (m_nCursorA == RING_SIZE)
            m_nCursorA = 0;
    }

    m_paIDs[m_nCursorB] = nID;

    unsigned int nSlot = m_nCursorB;

    m_nCursorB++;
    if (m_nCursorB == RING_SIZE)
        m_nCursorB = 0;
    return nSlot;
}

unsigned long long CObjectLookupTable::GetIDFromIndex(unsigned int nIndex)
{
    return m_paIDs[nIndex];
}

// Scans from the read cursor to the write cursor, wrapping at the end of the ring; a ring holding a
// single id still compares it. Returns -1 when the id is absent.
int CObjectLookupTable::GetIndexFromID(unsigned long long nID)
{
    unsigned int nIndex = m_nCursorA;
    if (nIndex == static_cast<unsigned int>(-1))
        return -1;

    do {
        if (m_paIDs[nIndex] == nID)
            return nIndex;
        if (++nIndex == RING_SIZE)
            nIndex = 0;
    } while (nIndex != m_nCursorB);
    return -1;
}

void CObjectLookupTable::Touch(uint32_l_t nIndex)
{
    unsigned long long nSaved = m_paIDs[nIndex];

    if (m_nCursorA > nIndex || m_nCursorA != m_nCursorB) {
        // Shifts the run back over the touched slot and appends it at the write end.
        memmove(&m_paIDs[nIndex], &m_paIDs[nIndex + 1],
                (m_nCursorB - nIndex - 1) * sizeof(unsigned long long));
        m_paIDs[m_nCursorB - 1] = nSaved;
        return;
    }

    // Shifts the span up by one and puts the touched slot at the read end; when the touched slot is
    // the read end there is nothing to move.
    if (m_nCursorA < nIndex) {
        memmove(&m_paIDs[m_nCursorA + 1], &m_paIDs[m_nCursorA],
                (nIndex - m_nCursorA) * sizeof(unsigned long long));
        m_paIDs[m_nCursorA] = nSaved;
    }

    m_nCursorA++;
    m_nCursorB++;
    if (m_nCursorA == RING_SIZE) {
        m_nCursorA = 0;
        m_nCursorB = 0;
    }
}

// Builds the block Update reads and reports its size. The function returns nothing, so the block is
// never handed over: sic, and nothing calls it.
void CObjectLookupTable::GetUpdate(void* pUnused, uint32_l_t* pnSize)
{
    K2_UNUSED(pUnused);

    if (m_nCursorA == m_nCursorB) {
        *pnSize = sizeof(CObjectLookupBlockHeader) + RING_SIZE * static_cast<unsigned int>(sizeof(unsigned long long));
        return;
    }

    unsigned int nSize = static_cast<unsigned int>(sizeof(CObjectLookupBlockHeader)) + m_nCursorB * static_cast<unsigned int>(sizeof(unsigned long long));
    *pnSize = nSize;
    char* pData = new char[nSize];
    *reinterpret_cast<unsigned int*>(pData) = m_nCursorA;
    memcpy(pData + sizeof(CObjectLookupBlockHeader), m_paIDs, m_nCursorB * sizeof(unsigned long long)); // idiom-exempt: runtime length
}

void CObjectLookupTable::Update(void* pBuffer, unsigned int nSize)
{
    unsigned int nReadCursor = *static_cast<unsigned int*>(pBuffer);
    size_t nDataBytes = nSize - 4;
    m_nCursorA = nReadCursor;
    m_nCursorB = (nDataBytes == RING_SIZE * static_cast<unsigned int>(sizeof(*m_paIDs))) ? nReadCursor : nDataBytes / sizeof(*m_paIDs);
    memcpy(m_paIDs, static_cast<char*>(pBuffer) + sizeof(CObjectLookupBlockHeader), nDataBytes); // idiom-exempt: runtime length
    operator delete[](pBuffer);
}

CObjectTableManager::CObjectTableManager()
    : m_nCount(0)
{
    for (int i = 0; i < MAX_PLAYERS; i++)
        m_pSlots[i] = 0;
}

CObjectTableManager::~CObjectTableManager()
{
    ClearAll();
}

void CObjectTableManager::ClearAll()
{
    for (uint64_t i = 0; i < m_nCount; i++)
    {
        CObjectLookupTable* pTable = m_pSlots[i];
        if (pTable)
        {
            delete pTable;
            m_pSlots[i] = 0;
        }
    }
}

bool CObjectTableManager::RemovePlayer(unsigned int playerId)
{
    if (playerId > MAX_PLAYERS - 1)
        return false;

    CObjectLookupTable* pTable = m_pSlots[playerId];
    if (pTable == 0)
        return false;

    delete pTable;
    m_pSlots[playerId] = 0;
    return true;
}

int CObjectTableManager::CreateNewPlayer(unsigned int playerId)
{
    if (!(playerId <= MAX_PLAYERS - 1))
        return 0;
    if (m_pSlots[playerId] != 0)
        return 0;

    CObjectLookupTable* pTable = new CObjectLookupTable;
    m_pSlots[playerId] = pTable;

    if (m_nCount > playerId)
        return 1;
    m_nCount = playerId + 1;
    return 1;
}

bool CObjectTableManager::Touch(unsigned int nIndex, unsigned int playerId)
{
    if (playerId > MAX_PLAYERS - 1)
        return false;

    CObjectLookupTable* pTable = m_pSlots[playerId];
    if (pTable == 0)
        return false;

    pTable->Touch(nIndex);
    return true;
}

// *pIndex is set before the bounds check.
bool CObjectTableManager::AddID(unsigned long long nID, unsigned int* pIndex, unsigned int playerId)
{
    *pIndex = INDEX_NONE;

    if (playerId > MAX_PLAYERS - 1)
        return false;

    CObjectLookupTable* pTable = m_pSlots[playerId];
    if (pTable == 0) {
        if (!CreateNewPlayer(playerId))
            return false;
        pTable = m_pSlots[playerId];
    }

    *pIndex = pTable->AddID(nID);
    return true;
}

unsigned long long CObjectTableManager::GetIDFromIndex(unsigned int nIndex, unsigned int playerId)
{
    if (playerId == static_cast<unsigned int>(-1))
        return OBJECT_INVALID;

#if KOTOR1
    // K1 calls CreateNewPlayer unconditionally (its own null check decides).
    CreateNewPlayer(playerId);
    return m_pSlots[playerId]->GetIDFromIndex(nIndex);
#else
    CObjectLookupTable* pTable = m_pSlots[playerId];
    if (pTable == 0) {
        CreateNewPlayer(playerId);
        pTable = m_pSlots[playerId];
    }
    return pTable->GetIDFromIndex(nIndex);
#endif
}

int CObjectTableManager::GetIndexFromID(unsigned long long nID, unsigned int playerId)
{
    if (playerId == static_cast<unsigned int>(-1))
        return -1;

#if KOTOR1
    // K1 calls CreateNewPlayer unconditionally (its own null check decides).
    CreateNewPlayer(playerId);
    return m_pSlots[playerId]->GetIndexFromID(nID);
#else
    CObjectLookupTable* pTable = m_pSlots[playerId];
    if (pTable == 0) {
        CreateNewPlayer(playerId);
        pTable = m_pSlots[playerId];
    }
    return pTable->GetIndexFromID(nID);
#endif
}
