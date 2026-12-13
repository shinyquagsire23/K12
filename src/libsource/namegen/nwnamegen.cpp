#include "nwnamegen.h"
#include "exostring.h"
#include "twodimarray.h"
#include "exoresman.h"

#include "port/crtapi.h"
#if KOTOR1
static const float kRandMax = 2147483647.0f;  // K1 draws from the C library, whose RAND_MAX is two billion
#else
static const float kRandMax = 32767.0f;
#endif
#include "port/libcstring.h"
#include "port/libcstdlib.h"
#include "exostringinline.h"

// The name tables' letter codes past 'a'..'z', and the species that picks the animal table.
enum {
    NAMECHAR_APOSTROPHE = 26,
    NAMECHAR_HYPHEN = 27,
    SPECIES_ANIMAL = 0xffff,
};

// Codes 0..25 are 'a'..'z'; the two extra codes the tables carry are apostrophe and hyphen.
static char NameChar(int nIndex)
{
    if (nIndex == NAMECHAR_APOSTROPHE)
        return '\'';
    char c = static_cast<char>(nIndex + 'a');
    if (nIndex == NAMECHAR_HYPHEN)
        c = '-';
    return c;
}

static int NameIndex(char c)
{
    if (c == '\'')
        return NAMECHAR_APOSTROPHE;
    if (c == '-')
        return NAMECHAR_HYPHEN;
    return c - 'a';
}

CSWNameGen::CSWNameGen()
{
    m_bTableLoaded = 0;
    m_nLoadedSpecies = 0;
    m_nLoadedGender = 1;
}

CSWNameGen::~CSWNameGen()
{
    UnloadNameTable();
}

void CSWNameGen::UnloadNameTable()
{
    if (m_bTableLoaded) {
        m_bTableLoaded = 0;
        m_pRes->Release();
    }
}

// Walks the loaded .ltr table: the first three letters come from the unigram, the bigram row it
// selects and that pair's trigram leaf, every later letter from the leaf's continue or end entry.
// Each draw scans the entry's cumulative distribution; a draw that runs past the entry backs the
// name up a letter or restarts it, and after five restarts the empty string comes back.
// EFFECTIVE: the leaf scans' `i3 < nCodes` exits compare signed in the image, unsigned in ours (i3 is in
// [0, nCodes]); the rest is block placement.
CExoString CSWNameGen::GetRandomName(unsigned char nLength)
{
    char szName[64];
    int i;
    CExoString sName;
#ifdef K2_FIX_ENGINE_BUGS
    if (m_bTableLoaded == 0)
        return sName;
#endif
    int nCodes = m_pRes->m_pHeader->m_nCodeCount;
    int nLen = 0;
    int i1 K2_UNSET, i2 K2_UNSET, i3 K2_UNSET;
    unsigned char nTries = 0;
    int bFirst = 1;
    int bEnd = 0;

    do {
        if (bEnd)
            break;
        if (bFirst) {
            int bFail;
            do {
                float f1;
                float f2;
                float f3;
                f1 = static_cast<float>(rand_wincompatible()) / kRandMax;
                for (i1 = 0; i1 < nCodes; i1++)
                    if (f1 < m_pRes->m_pUnigram[0][i1])
                        break;
                bFail = i1 >= nCodes;
                if (!bFail) {
                    f2 = static_cast<float>(rand_wincompatible()) / kRandMax;
                    for (i2 = 0; i2 < nCodes; i2++)
                        if (f2 < m_pRes->m_pBigram[0][i1][i2])
                            break;
                    if (i2 < nCodes) {
                        f3 = static_cast<float>(rand_wincompatible()) / kRandMax;
                        for (i3 = 0; i3 < nCodes; i3++)
                            if (f3 < m_pRes->m_pTrigram[0][i1][i2][i3])
                                break;
                    }
                }
            } while (i2 >= nCodes || i3 >= nCodes || bFail);
            szName[0] = NameChar(i1);
            szName[1] = NameChar(i2);
            szName[2] = NameChar(i3);
            nLen = 3;
        }

        if (i3 < nCodes) {
            i1 = i2;
            i2 = i3;
        }
        float f = static_cast<float>(rand_wincompatible()) / kRandMax;
        if (rand_wincompatible() % 12 <= nLen || (nLength != 0 && nLen == nLength - 1)) {
            for (i3 = 0; i3 < nCodes; i3++)
                if (f < m_pRes->m_pTrigram[2][i1][i2][i3])
                    break;
            if (i3 >= nCodes) {
                nTries++;
                bFirst = 1;
                bEnd = 0;
                continue;
            }
            bEnd = 1;
        } else {
            for (i3 = 0; i3 < nCodes; i3++)
                if (f < m_pRes->m_pTrigram[1][i1][i2][i3])
                    break;
            bEnd = 0;
        }
        if (i3 >= nCodes) {
            if (nLen >= 4)
            {
                i2 = NameIndex(szName[nLen - 2]);
                i1 = NameIndex(szName[nLen - 3]);
                bFirst = 0;
                nLen--;
                continue;
            }
            nTries++;
            bFirst = 1;
            continue;
        }
        szName[nLen++] = NameChar(i3);
        bFirst = 0;
    } while (nTries < 5);
    if (nTries >= 5)
        return CExoString("");

    szName[nLen] = '\0';
    szName[0] = static_cast<char>(toupper(szName[0]));
    sName = szName;
    {
        CExoString sEntry;
        int bOK;
        C2DA* p2da = new C2DA(CResRef("NameFilter"), 0);
        if (p2da->Load2DArray()) {
            bOK = 1;
            for (i = 0; i < p2da->m_nRows; i++) {
                int bFound = p2da->GetCExoStringEntry(i, CExoString("Name"), &sEntry);
                if (bFound && sEntry.CompareNoCase(sName) != 0) {
                    bOK = 0;
                    break;
                }
            }
            p2da->Unload2DArray();
            delete p2da;
            if (bOK)
                return sName;
            return GetRandomName(0);
        }
        delete p2da;
        return sName;
    }
}

// nGender is a part bitmask: 1 and 2 request a first name ("m" or "f" table suffix), 4 a last
// name ("l"); asking for both first-name bits is rejected. nLength is the length budget, split
// between the two parts when both are requested (0: no budget).
// EFFECTIVE (arm64): register choice and the re-materialised `/ 3` multiplier; block placement.
CExoString CSWNameGen::GetRandomName(unsigned short nSpecies, unsigned char nGender,
                                    unsigned char nLength)
{
    CExoString sTable;
    CExoString sFirst;
    CExoString sLast;

    if (nSpecies == SPECIES_ANIMAL) {
        sTable = "animal";
    } else {
        switch (nSpecies) {
        case 0: sTable = "dwarf";    break;
        case 1: sTable = "elf";      break;
        case 2: sTable = "gnome";    break;
        case 3: sTable = "halfling"; break;
        case 4:
            // A half-elf takes either the elf or the human table.
            if (rand_wincompatible() & 1)
                sTable = "elf";
            else
                sTable = "human";
            break;
        case 5: sTable = "halforc";  break;
        case 6: sTable = "human";    break;
        default: return CExoString("");
        }

        if (nGender == 1) {
            sFirst = sTable + CExoString("m");
        } else if (nGender == 4) {
            sLast = sTable + CExoString("l");
        } else if (nGender == 2) {
            sFirst = sTable + CExoString("f");
        } else {
            // A name cannot be both first and last, so the two first-name bits are exclusive.
            if ((nGender & 1) && (nGender & 2))
                return CExoString("");
            if (nGender & 1)
                sFirst = sTable + CExoString("m");
            else if (nGender & 2)
                sFirst = sTable + CExoString("f");
            if (nGender & 4)
                sLast = sTable + CExoString("l");

                int j;
            if (sFirst.GetLength() != 0 &&
                sLast.GetLength() != 0) {
                CExoString sFirstPart;
                CExoString sLastPart;

                UnloadNameTable();

                if (!nLength) {
                    if (!LoadNameTable(sFirst))
                        return CExoString("");
                    sFirstPart = GetRandomName(0);
                    UnloadNameTable();
                    if (!LoadNameTable(sLast))
                        return CExoString("");
                    sLastPart = GetRandomName(0);
                    UnloadNameTable();
                    if (sFirstPart.GetLength() >= 1 &&
                        sLastPart.GetLength() >= 1)
                        return sFirstPart + CExoString(" ") + sLastPart;
                    return CExoString("");
                }

                int nSplit = nLength / 3 + rand_wincompatible() % (nLength / 3);
                int nLimit = (nLength * 2) / 3;
                if (nSplit >= 1) {
                    for (; nSplit > 0; nSplit--) {
                        for (j = nSplit; j < nLimit; j++) {
                            if (!LoadNameTable(sFirst))
                                return CExoString("");
                            sFirstPart = GetRandomName(static_cast<unsigned char>(j));
                            UnloadNameTable();
                            if (!LoadNameTable(sLast))
                                return CExoString("");
                            sLastPart = GetRandomName(static_cast<unsigned char>(nLength - j));
                            UnloadNameTable();
                            if (sFirstPart.GetLength() >= 1 &&
                                sLastPart.GetLength() > 0)
                                break;
                        }
                        if (sFirstPart.GetLength() >= 1 &&
                            sLastPart.GetLength() >= 1)
                            return sFirstPart + CExoString(" ") + sLastPart;
                    }
                }
                return CExoString("");
            }
            return CExoString("");
        }
    }

    // The cached table is reused only for the same species and gender.
    if (m_bTableLoaded && m_nLoadedSpecies == nSpecies && m_nLoadedGender == (nGender & 0xfb))
        return CExoString("");
    UnloadNameTable();

    if (sFirst.GetLength() >= 1) {
        if (!LoadNameTable(sFirst))
            return CExoString("");
    } else if (sLast.GetLength() >= 1) {
        if (!LoadNameTable(sLast))
            return CExoString("");
    } else {
        return CExoString("");
    }

    m_nLoadedSpecies = nSpecies;
    m_nLoadedGender = nGender & ~4;
    return GetRandomName(nLength);
}

int CSWNameGen::LoadNameTable(const CExoString& sTableName)
{
    SetResRef(CResRef(sTableName), 0);
    if (m_pRes->Demand()) {
        m_bTableLoaded = 1;
        return 1;
    }
    return 0;
}
