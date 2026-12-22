// Item definition types shared by the client and server item classes.
#pragma once
#include "k2stdint.h"

// The shared item base, common to the client CSWCItem and the server CSWSItem. Both derived classes
// place their second base at the end of this one, which pins sizeof(CSWItem).
class CSWBaseItem;

class CSWItem {
public:
    CSWItem();
    virtual ~CSWItem();

    unsigned char m_aModelParts[6];
    int           m_baseItem;

    CSWBaseItem* GetBaseItem();
};

K2_LAYOUT_ASSERT(sizeof(CSWItem) == 0x18, "CSWItem must be 0x18 so the secondary base lands at 0x18");

// One row of baseitems.2da, the static definition of an item base type (wield category, required
// feats, name, icon and model resrefs). CSWBaseItemArray holds them in one array of fixed-size rows.
#include "exostring.h"
#include "exoresman.h"

class CSWBaseItem {
public:
    // m_weaponWieldType, baseitems.2da's WeaponWield: how the weapon is held, the stun baton, a
    // one-handed or two-handed melee weapon, a pistol, a rifle or a heavy weapon. NONE (an empty
    // cell) is not a weapon.
    enum {
        WEAPON_WIELD_NONE       = 0,
        WEAPON_WIELD_STUN_BATON = 1,
        WEAPON_WIELD_ONE_HANDED = 2,
        WEAPON_WIELD_TWO_HANDED = 3,
        WEAPON_WIELD_PISTOL     = 4,
        WEAPON_WIELD_RIFLE      = 5,
        WEAPON_WIELD_HEAVY      = 6,
    };
    // m_nWeaponSize, baseitems.2da's WeaponSize, on the creature-size scale it is measured against:
    // the stun baton, the short blades and pistols, the long blades and lightsabers, and the
    // two-handed weapons, rifles and heavy weapons.
    enum {
        WEAPON_SIZE_TINY   = 1,
        WEAPON_SIZE_SMALL  = 2,
        WEAPON_SIZE_MEDIUM = 3,
        WEAPON_SIZE_LARGE  = 4,
    };

    CSWBaseItem();

    ~CSWBaseItem();

    int            m_nNameStrRef;
    int            m_nEquipableSlots;
    unsigned char  m_weaponWieldType;
    unsigned char  m_nWeaponType;
    unsigned char  _pad0a[0x0c - 0x0a];
    int            m_nDamageFlags;
    int            m_nMinRange;
    int            m_nMaxRange;
    unsigned char  m_nModelType;
    unsigned char  m_nChargesStarting;
    unsigned char  m_bRangedWeapon;
    unsigned char  m_nWeaponSize;
    unsigned char  m_nNumDice;
    unsigned char  m_nDieToRoll;
    unsigned char  m_nCritThreat;
    unsigned char  m_nCritMultiplier;
    float          m_fBaseCost;
    unsigned short m_nStacking;
    int            m_nDescription;
    unsigned char  m_nMinProps;
    unsigned char  m_nMaxProps;
    unsigned char  m_nPropColumn;
    unsigned char  m_nStorePanel;
    unsigned char  m_nStorePanelSort;
    unsigned char  _pad31[0x34 - 0x31];
    float          m_fMaxRange;
    float          m_fPrefAttackDist;
    char           m_resRefStem[0x48 - 0x3c];
    int            m_bHasEnvMap;
    CResRef        m_defaultIconResRef;
    CResRef        m_defaultModelResRef;
    int            m_bCanRotateIcon;
    int            m_bContainer;
    int            m_bHasTextureVariation;
    unsigned char  m_nInvSoundType;
    unsigned short* m_pRequiredFeats;
    unsigned char  m_nRequiredFeats;
    int64_t           m_nBaseItemStatRef;
    unsigned char  m_bRotateOnGround;
    unsigned char  m_nTenthLbs;
    unsigned char  m_nBaseAC;
    unsigned char  m_nACEnchant;
    unsigned char  m_bIsPC;
    unsigned char  m_nArmorCheckPen;
    unsigned char  m_nAmmunitionType;
    int            m_bPoweredItem;
    CExoString     m_sPoweredSnd;
    CExoString     m_sPowerUpSnd;
    CExoString     m_sPowerDownSnd;
    unsigned char  m_nItemType;
    unsigned char  m_nMaxDexBonus;
    unsigned char  _pada[0xdb - 0xda];
    unsigned char  m_nBodyVar;
    unsigned short m_nWeaponSpecializationFeat;
    unsigned short m_nWeaponFocusFeat;
    unsigned char  m_nRaceRestriction;
    unsigned char  _pade1[0xe4 - 0xe1];
    int            m_nDenySubrace;
    CExoString     m_sArmorType;
    float          m_costMultiplier;

    unsigned short GetRequiredFeat(unsigned char nIndex);
    void           SetRequiredFeat(unsigned char nIndex, unsigned short value);
    void           SetRequiredFeatCount(unsigned char count);
    unsigned char  GetWeaponWieldType() { return m_weaponWieldType; }
    void           SetNameStrRef(int value) { m_nNameStrRef = value; }
    void           SetEquipableSlots(int value) { m_nEquipableSlots = value; }
    void           SetCanRotateIcon(int value) { m_bCanRotateIcon = value; }
    void           SetModelType(unsigned char value) { m_nModelType = value; }
    void           SetGenderSpecific(unsigned char value) { m_bHasTextureVariation = value; }
    void           SetPartEnvMap(int value) { m_bHasEnvMap = value; }
    void           SetIsContainer(int value) { m_bContainer = value; }
    void           SetWeaponWield(char value) { m_weaponWieldType = value; }
    void           SetWeaponType(unsigned char value) { m_nWeaponType = value; }
    void           SetDamageFlags(int value) { m_nDamageFlags = value; }
    void           SetWeaponSize(unsigned char value) { m_nWeaponSize = value; }
    void           SetRangedWeapon(unsigned char value) { m_bRangedWeapon = value; }
    void           SetMaxAttackRange(float value) { m_fMaxRange = value; }
    void           SetPrefAttackDist(float value) { m_fPrefAttackDist = value; }
    void           SetMinRange(int value) { m_nMinRange = value; }
    void           SetMaxRange(int value) { m_nMaxRange = value; }
    void           SetNumDice(unsigned char value) { m_nNumDice = value; }
    void           SetDieToRoll(unsigned char value) { m_nDieToRoll = value; }
    void           SetCritThreat(unsigned char value) { m_nCritThreat = value; }
    void           SetCritHitMult(unsigned char value) { m_nCritMultiplier = value; }
    void           SetBaseCost(float value) { m_fBaseCost = value; }
    void           SetMaxStackSize(unsigned short value) { m_nStacking = value; }
    void           SetCostMultiplier(float value) { m_costMultiplier = value; }
    void           SetDescription(int value) { m_nDescription = value; }
    void           SetInvSoundType(unsigned char value) { m_nInvSoundType = value; }
    void           SetMaxProps(unsigned char value) { m_nMaxProps = value; }
    void           SetMinProps(unsigned char value) { m_nMinProps = value; }
    void           SetPropColumn(unsigned char value) { m_nPropColumn = value; }
    void           SetArmorCheckPen(unsigned char value) { m_nArmorCheckPen = value; }
    void           SetChargesStarting(unsigned char value) { m_nChargesStarting = value; }
    void           SetBaseItemStatRef(int value) { m_nBaseItemStatRef = value; }
    void           SetStorePanel(unsigned char value) { m_nStorePanel = value; }
    void           SetStorePanelSort(unsigned char value) { m_nStorePanelSort = value; }
    void           SetRotateOnGround(unsigned char value) { m_bRotateOnGround = value; }
    void           SetTenthLBS(unsigned char value) { m_nTenthLbs = value; }
    void           SetBaseAC(unsigned char value) { m_nBaseAC = value; }
    void           SetACEnchantType(unsigned char value) { m_nACEnchant = value; }
    void           SetWeaponMatType(unsigned char value) { m_bIsPC = value; }
    void           SetAmmunitionType(unsigned char value) { m_nAmmunitionType = value; }
    void           SetPoweredItem(int value) { m_bPoweredItem = value; }
    void           SetPoweredSnd(const CExoString& value) { m_sPoweredSnd = value; }
    void           SetPowerDownSnd(const CExoString& value) { m_sPowerDownSnd = value; }
    void           SetPowerUpSnd(const CExoString& value) { m_sPowerUpSnd = value; }
    void           SetItemType(unsigned char value) { m_nItemType = value; }
    void           SetDroidOrHuman(unsigned char value) { m_nRaceRestriction = value; }
    void           SetBodyVar(unsigned char value) { m_nBodyVar = value; }
    void           SetSpecFeat(unsigned short value) { m_nWeaponSpecializationFeat = value; }
    void           SetFocFeat(unsigned short value) { m_nWeaponFocusFeat = value; }
    void           SetDenySubrace(int value) { m_nDenySubrace = value; }
    void           SetArmorType(const CExoString& value) { m_sArmorType = value; }
    void           SetDexBonus(char value) { m_nMaxDexBonus = value; }
    int            GetIsOneHanded();
    int            GetIsTwoHanded();
    void           SetDefaultIconResRef(const CResRef& r) { m_defaultIconResRef = r; }
    void           SetDefaultModelResRef(const CResRef& r) { m_defaultModelResRef = r; }
    // Copies up to 11 characters of the item class into m_resRefStem; inline in nwitem.cpp.
    void           SetItemClassResRefChunk(char* pszClass);

    // Builds the art resref for one appearance of this base item from m_resRefStem:
    //   icon "i%s_%c_%03d" / "i%s_%03d"    model "%s_%c_%03d" / "%s_%03d"
    // The lettered form is used only when a texture variation is asked for and the base item has
    // per-texture art.
    CResRef        GetIconResRef(short nModelVariation, char nTextureVariation);
    CResRef        GetModelResRef(short nModelVariation, char nTextureVariation);

    // The base item's display name, a TLK fetch off this row's name strref.
    CExoString     GetNameText();
};

K2_LAYOUT_ASSERT(sizeof(CSWBaseItem) == 0x100, "CSWBaseItem stride is pinned at 0x100 by GetBaseItem's x8<<8");

// The baseitems.2da table, a count plus a heap array of equally sized CSWBaseItem rows.
class CSWBaseItemArray {
public:
    int          m_count;
    CSWBaseItem* m_pItems;

    CSWBaseItemArray();
    ~CSWBaseItemArray();
    CSWBaseItem* GetBaseItem(int index) const;

    void Load();
};
