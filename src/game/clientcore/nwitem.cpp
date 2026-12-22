// baseitems.2da row accessors.

#include <string.h>
#include "k2stdint.h"
#include "nwitem.h"
#include "twodimarray.h"
#include "exolocstringinternal.h"
#include <stdio.h>
#include "nwsrules.h"
#include "port/libcstring.h"
#include "nwscriptconst.h"
#include "exostringinline.h"

// m_nMaxDexBonus for an item that does not cap the dexterity bonus, and GetRequiredFeat's answer
// past the end of the list.
enum {
    MAX_DEX_BONUS_NONE = 0xff,
    FEAT_NONE          = 0xffff,
};

// Resets every field to its default row value; the name strref and the armour max-Dex cap are the
// two nonzero defaults.
CSWBaseItem::CSWBaseItem()
{
    m_nEquipableSlots = 0;
    m_nNameStrRef = -1;
    m_nModelType = 0;
    memset(m_resRefStem, 0, sizeof(m_resRefStem));
    m_bHasEnvMap = 0;
    m_nInvSoundType = 0;
    m_pRequiredFeats = 0;
    m_nRequiredFeats = 0;
    m_bRotateOnGround = 0;
    m_nBodyVar = 1;
    m_nWeaponSpecializationFeat = 0;
    m_nWeaponFocusFeat = 0;
    m_nDenySubrace = 0;
    m_nMaxDexBonus = MAX_DEX_BONUS_NONE;
}

unsigned short CSWBaseItem::GetRequiredFeat(unsigned char nIndex)
{
    if (m_nRequiredFeats <= nIndex)
        return FEAT_NONE;
    return m_pRequiredFeats[nIndex];
}

void CSWBaseItem::SetRequiredFeat(unsigned char nIndex, unsigned short value)
{
    if (m_nRequiredFeats <= nIndex)
        return;
    m_pRequiredFeats[nIndex] = value;
}

// Reallocates the required-feat array to `count` entries (freeing any prior one).
void CSWBaseItem::SetRequiredFeatCount(unsigned char count)
{
    if (m_pRequiredFeats) {
        delete[] m_pRequiredFeats;
        m_pRequiredFeats = 0;
    }
    if (count != 0)
        m_pRequiredFeats = new unsigned short[count];
    m_nRequiredFeats = count;
}

int CSWBaseItem::GetIsOneHanded()
{
    if (GetWeaponWieldType() == WEAPON_WIELD_STUN_BATON || GetWeaponWieldType() == WEAPON_WIELD_ONE_HANDED || GetWeaponWieldType() == WEAPON_WIELD_PISTOL)
        return 1;
    return 0;
}

int CSWBaseItem::GetIsTwoHanded()
{
    if (GetWeaponWieldType() == WEAPON_WIELD_TWO_HANDED || GetWeaponWieldType() == WEAPON_WIELD_RIFLE || GetWeaponWieldType() == WEAPON_WIELD_HEAVY)
        return 1;
    return 0;
}

CSWBaseItemArray::CSWBaseItemArray()
{
    m_count = 0;
    m_pItems = 0;
}

CSWBaseItem* CSWBaseItemArray::GetBaseItem(int index) const
{
    if (m_pItems && index >= 0 && index < m_count)
        return &m_pItems[index];
    return 0;
}

CSWBaseItem::~CSWBaseItem()
{
    delete[] m_pRequiredFeats;
}

CSWBaseItemArray::~CSWBaseItemArray()
{
    if (m_pItems) {
        delete[] m_pItems;
        m_pItems = 0;
        m_count = 0;
    }
}

inline void CSWBaseItem::SetItemClassResRefChunk(char* pszClass)
{
    strncpy(m_resRefStem, pszClass, sizeof(m_resRefStem) - 1);
}

// Loads the whole baseitems.2da table: one C2DA round trip, one array of rows, then a flat per-row
// run of column reads. The column order below is the table's own read order, not the struct's
// offset order.
void CSWBaseItemArray::Load()
{
    int i;
    C2DA* pTable = new C2DA(CResRef("BASEITEMS"), 0);
    pTable->Load2DArray();

    m_count = pTable->m_nRows;
    m_pItems = new CSWBaseItem[m_count];

    int nValue;
    float fValue;
    CExoString sValue;
    for (int nRow = 0; nRow < m_count; nRow++) {
        pTable->GetINTEntry(nRow, CExoString("Name"), &nValue);
        m_pItems[nRow].SetNameStrRef(nValue);

        pTable->GetINTEntry(nRow, CExoString("EquipableSlots"), &nValue);
        m_pItems[nRow].SetEquipableSlots(nValue);

        pTable->GetINTEntry(nRow, CExoString("CanRotateIcon"), &nValue);
        m_pItems[nRow].SetCanRotateIcon(nValue);

        pTable->GetINTEntry(nRow, CExoString("ModelType"), &nValue);
        m_pItems[nRow].SetModelType(static_cast<unsigned char>(nValue));

        pTable->GetCExoStringEntry(nRow, CExoString("ItemClass"), &sValue);
        m_pItems[nRow].SetItemClassResRefChunk(sValue.CStr());

        pTable->GetINTEntry(nRow, CExoString("GenderSpecific"), &nValue);
        m_pItems[nRow].SetGenderSpecific(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("PartEnvMap"), &nValue);
        m_pItems[nRow].SetPartEnvMap(nValue);

        pTable->GetCExoStringEntry(nRow, CExoString("DefaultModel"), &sValue);
        m_pItems[nRow].SetDefaultModelResRef(CResRef(sValue));

        pTable->GetCExoStringEntry(nRow, CExoString("DefaultIcon"), &sValue);
        m_pItems[nRow].SetDefaultIconResRef(CResRef(sValue));

        pTable->GetINTEntry(nRow, CExoString("Container"), &nValue);
        m_pItems[nRow].SetIsContainer(nValue);

        pTable->GetINTEntry(nRow, CExoString("WeaponWield"), &nValue);
        m_pItems[nRow].SetWeaponWield(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("WeaponType"), &nValue);
        m_pItems[nRow].SetWeaponType(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("DamageFlags"), &nValue);
        m_pItems[nRow].SetDamageFlags(nValue);

        pTable->GetINTEntry(nRow, CExoString("WeaponSize"), &nValue);
        m_pItems[nRow].SetWeaponSize(static_cast<unsigned char>(nValue));

        if (pTable->GetINTEntry(nRow, CExoString("RangedWeapon"), &nValue))
            m_pItems[nRow].SetRangedWeapon(static_cast<unsigned char>(nValue));
        else
            m_pItems[nRow].SetRangedWeapon(0);

        pTable->GetFLOATEntry(nRow, CExoString("MaxAttackRange"), &fValue);
        m_pItems[nRow].SetMaxAttackRange(fValue);

        pTable->GetFLOATEntry(nRow, CExoString("PrefAttackDist"), &fValue);
        m_pItems[nRow].SetPrefAttackDist(fValue);

        pTable->GetINTEntry(nRow, CExoString("MinRange"), &nValue);
        m_pItems[nRow].SetMinRange(nValue);

        pTable->GetINTEntry(nRow, CExoString("MaxRange"), &nValue);
        m_pItems[nRow].SetMaxRange(nValue);

        pTable->GetINTEntry(nRow, CExoString("NumDice"), &nValue);
        m_pItems[nRow].SetNumDice(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("DieToRoll"), &nValue);
        m_pItems[nRow].SetDieToRoll(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("CritThreat"), &nValue);
        m_pItems[nRow].SetCritThreat(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("CritHitMult"), &nValue);
        m_pItems[nRow].SetCritHitMult(static_cast<unsigned char>(nValue));

        pTable->GetFLOATEntry(nRow, CExoString("BaseCost"), &fValue);
        m_pItems[nRow].SetBaseCost(fValue);

        pTable->GetINTEntry(nRow, CExoString("Stacking"), &nValue);
        m_pItems[nRow].SetMaxStackSize(static_cast<unsigned short>(nValue));
        m_pItems[nRow].SetCostMultiplier(1.0f);

        pTable->GetINTEntry(nRow, CExoString("Description"), &nValue);
        m_pItems[nRow].SetDescription(nValue);

        if (pTable->GetINTEntry(nRow, CExoString("InvSoundType"), &nValue))
            m_pItems[nRow].SetInvSoundType(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("MaxProps"), &nValue);
        m_pItems[nRow].SetMaxProps(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("MinProps"), &nValue);
        m_pItems[nRow].SetMinProps(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("PropColumn"), &nValue);
        m_pItems[nRow].SetPropColumn(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("ArmorCheckPen"), &nValue);
        m_pItems[nRow].SetArmorCheckPen(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("ChargesStarting"), &nValue);
        m_pItems[nRow].SetChargesStarting(static_cast<unsigned char>(nValue));

        if (!pTable->GetINTEntry(nRow, CExoString("BaseItemStatRef"), &nValue))
            nValue = -1;
        m_pItems[nRow].SetBaseItemStatRef(nValue);

        pTable->GetINTEntry(nRow, CExoString("StorePanel"), &nValue);
        m_pItems[nRow].SetStorePanel(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("StorePanelSort"), &nValue);
        m_pItems[nRow].SetStorePanelSort(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("RotateOnGround"), &nValue);
        m_pItems[nRow].SetRotateOnGround(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("TenthLBS"), &nValue);
        m_pItems[nRow].SetTenthLBS(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("BaseAC"), &nValue);
        m_pItems[nRow].SetBaseAC(static_cast<unsigned char>(nValue));

        // The absent-column value here is -1, not 0.
        if (pTable->GetINTEntry(nRow, CExoString("AC_Enchant"), &nValue))
            m_pItems[nRow].SetACEnchantType(static_cast<unsigned char>(nValue));
        else
            m_pItems[nRow].SetACEnchantType(static_cast<unsigned char>(-1));

        pTable->GetINTEntry(nRow, CExoString("WeaponMatType"), &nValue);
        m_pItems[nRow].SetWeaponMatType(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("AmmunitionType"), &nValue);
        m_pItems[nRow].SetAmmunitionType(static_cast<unsigned char>(nValue));

        pTable->GetINTEntry(nRow, CExoString("PoweredItem"), &nValue);
        m_pItems[nRow].SetPoweredItem(nValue);

        pTable->GetCExoStringEntry(nRow, CExoString("PoweredSnd"), &sValue);
        m_pItems[nRow].SetPoweredSnd(sValue);

        pTable->GetCExoStringEntry(nRow, CExoString("PowerDownSnd"), &sValue);
        m_pItems[nRow].SetPowerDownSnd(sValue);

        pTable->GetCExoStringEntry(nRow, CExoString("PowerUpSnd"), &sValue);
        m_pItems[nRow].SetPowerUpSnd(sValue);

        pTable->GetINTEntry(nRow, CExoString("ItemType"), &nValue);
        m_pItems[nRow].SetItemType(static_cast<unsigned char>(nValue));

        if (!pTable->GetINTEntry(nRow, CExoString("DroidOrHuman"), &nValue))
            nValue = 0;
        m_pItems[nRow].SetDroidOrHuman(static_cast<unsigned char>(nValue));

        pTable->GetCExoStringEntry(nRow, CExoString("BodyVar"), &sValue);
        m_pItems[nRow].SetBodyVar(1);
        // The returned copy is discarded.
        sValue.UpperCase();
#if KOTOR1
        if (sValue.GetLength() == 1
            && sValue[0] >= 'A' && sValue[0] <= 'J')
#else
        if (sValue.GetLength() == 1
            && sValue[0] >= 'A' && sValue[0] <= 'Z')
#endif
            m_pItems[nRow].SetBodyVar(sValue[0] - '@');

        unsigned char nReqFeatCount = 0;
        CExoString sReqFeat;
        for (i = 0; i < 5; i++) {
            sReqFeat.Format(const_cast<char*>("ReqFeat%d"), i);
            if (pTable->GetINTEntry(nRow, CExoString(sReqFeat.CStr()), &nValue))
                nReqFeatCount++;
        }
        if (nReqFeatCount != 0) {
            m_pItems[nRow].SetRequiredFeatCount(nReqFeatCount);
            unsigned char nFeat = 0;
            for (i = 0; i < 5; i++) {
                sReqFeat.Format(const_cast<char*>("ReqFeat%d"), i);
                if (pTable->GetINTEntry(nRow, CExoString(sReqFeat.CStr()), &nValue)) {
                    m_pItems[nRow].SetRequiredFeat(nFeat, static_cast<unsigned short>(nValue));
                    nFeat++;
                }
            }
        }

        if (pTable->GetINTEntry(nRow, CExoString("SpecFeat"), &nValue))
            m_pItems[nRow].SetSpecFeat(static_cast<unsigned short>(nValue));

        if (pTable->GetINTEntry(nRow, CExoString("FocFeat"), &nValue))
            m_pItems[nRow].SetFocFeat(static_cast<unsigned short>(nValue));

        if (pTable->GetINTEntry(nRow, CExoString("DenySubrace"), &nValue))
            m_pItems[nRow].SetDenySubrace(nValue);

        if (pTable->GetCExoStringEntry(nRow, CExoString("ArmorType"), &sValue))
            m_pItems[nRow].SetArmorType(sValue);

        if (pTable->GetINTEntry(nRow, CExoString("DEXBONUS"), &nValue))
            m_pItems[nRow].SetDexBonus(static_cast<unsigned char>(nValue));
    }
    delete pTable;
}

CExoString CSWBaseItem::GetNameText()
{
    STR_RES res;
    g_pTlkTable->Fetch(m_nNameStrRef, res, CTlkTable::GENDER_MALE);
    return res.text;
}

// The icon resref for one appearance variation, used only for a nonzero texture variation on a row
// that carries variation art.
CResRef CSWBaseItem::GetIconResRef(short nModelVariation, char nTextureVariation)
{
    char szName[17];
    if (m_bHasTextureVariation != 0 && nTextureVariation != 0)
        sprintf(szName, "i%s_%c_%03d", m_resRefStem, nTextureVariation, nModelVariation);
    else
        sprintf(szName, "i%s_%03d", m_resRefStem, nModelVariation);
    return CResRef(szName);
}

// The same pair for the model resref, with no icon prefix.
CResRef CSWBaseItem::GetModelResRef(short nModelVariation, char nTextureVariation)
{
    char szName[17];
    if (m_bHasTextureVariation != 0 && nTextureVariation != 0)
        sprintf(szName, "%s_%c_%03d", m_resRefStem, nTextureVariation, nModelVariation);
    else
        sprintf(szName, "%s_%03d", m_resRefStem, nModelVariation);
    return CResRef(szName);
}

// The shared client/server item root.

CSWItem::CSWItem()
    : m_baseItem(BASE_ITEM_SONIC_GRENADE)
{
    memset(m_aModelParts, 0, sizeof(m_aModelParts));
}

CSWItem::~CSWItem()
{
}


CSWBaseItem* CSWItem::GetBaseItem()
{
    return g_pRules->GetBaseItem(m_baseItem);
}
