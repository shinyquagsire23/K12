#pragma once

#include "exostring.h"

// One row of skill.2da, owned by CSWRules as a heap array.
class CSWSkill {
public:
    // m_flags bits, from skills.2da's columns of the same names.
    enum {
        FLAG_HOSTILE             = 0x01,
        FLAG_UNTRAINED           = 0x02,
        FLAG_ARMOR_CHECK_PENALTY = 0x04,
        FLAG_ALL_CLASSES_CAN_USE = 0x08,
        FLAG_NPC_CAN_USE         = 0x10,
        FLAG_DROID_CAN_USE       = 0x20,
        FLAG_MASK                = 0x3f,
    };

    CSWSkill();
    ~CSWSkill();

    // The skill's display name as a fresh CExoString (talk-table lookup of the name StrRef).
    CExoString GetNameText();

    // The skill's description paragraph as a fresh CExoString (talk-table lookup of the description
    // StrRef).
    CExoString GetDescriptionText();

    void SetKeyAbility(int n) { m_nKeyAbility = n; }
    void SetHostile(int b) { m_bits.m_bHostile = b; }
    void SetUntrained(int b) { m_bits.m_bUntrained = b; }
    void SetArmorCheckPenalty(int b) { m_bits.m_bArmorCheckPenalty = b; }
    void SetAllClassesCanUse(int b) { m_bits.m_bAllClassesCanUse = b; }
    void SetNPCCanUse(int b) { m_bits.m_bNPCCanUse = b; }
    void SetDroidCanUse(int b) { m_bits.m_bDroidCanUse = b; }
    int GetNPCCanUse() { return m_bits.m_bNPCCanUse; }
    int GetUntrained() { return m_bits.m_bUntrained; }
    int GetDroidCanUse() { return m_bits.m_bDroidCanUse; }

    int           m_nNameStrRef;
    int           m_nDescriptionStrRef;
    int           m_nCategory;
    int           m_nMaxCR;
    CExoString    m_icon;
    int           m_nKeyAbility;
    union {
        unsigned char m_flags;
        struct {
            unsigned char m_bHostile : 1;
            unsigned char m_bUntrained : 1;
            unsigned char m_bArmorCheckPenalty : 1;
            unsigned char m_bAllClassesCanUse : 1;
            unsigned char m_bNPCCanUse : 1;
            unsigned char m_bDroidCanUse : 1;
        } m_bits;
    };
};
