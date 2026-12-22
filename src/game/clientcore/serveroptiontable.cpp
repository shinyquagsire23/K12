#include "serverinfo.h"

#include "port/libcstring.h"

CServerInfo::CServerInfo()
  : m_nReserved2(0)
  , m_nReserved3(1)
  , m_nReserved4(0)
{
    m_nUpdatedFlags = 0;
    m_nServerStatus = 0;
    m_nMinCharacterLevel = 1;
#if KOTOR1
    m_nMaxCharacterLevel = 20;
#else
    m_nMaxCharacterLevel = 50;
#endif
    m_bPauseAndPlay = 1;
    m_bTutorialModule = 0;
    m_bReserved1 = 0;
    m_bWarnPlayersOnShutdown = 1;
    m_difficultyLevel = 2;
    m_bReserved2 = 0;

    m_Options[0] = ServerOption("Undefined", "UndefinedOption", 0, 0);
    m_Options[1] = ServerOption("JoiningRestrictions", "AllowLocal", &m_bAllowLocal, 1);
    m_Options[2] = ServerOption("JoiningRestrictions", "AllowServer", &m_bAllowServer, 1);
    m_Options[3] = ServerOption("JoiningRestrictions", "AllowVault", &m_bAllowVault, 1);
    m_Options[4] = ServerOption("JoiningRestrictions", "FixedParties", &m_bFixedParties, 1);
    m_Options[5] = ServerOption("JoiningRestrictions", "AllowFighter", &m_bAllowFighter, 1);
    m_Options[6] = ServerOption("JoiningRestrictions", "AllowBarbarian", &m_bAllowBarbarian, 1);
    m_Options[7] = ServerOption("JoiningRestrictions", "AllowRanger", &m_bAllowRanger, 1);
    m_Options[8] = ServerOption("JoiningRestrictions", "AllowPaladin", &m_bAllowPaladin, 1);
    m_Options[9] = ServerOption("JoiningRestrictions", "AllowWizard", &m_bAllowWizard, 1);
    m_Options[10] = ServerOption("JoiningRestrictions", "AllowSorcerer", &m_bAllowSorcerer, 1);
    m_Options[11] = ServerOption("JoiningRestrictions", "AllowCleric", &m_bAllowCleric, 1);
    m_Options[12] = ServerOption("JoiningRestrictions", "AllowDruid", &m_bAllowDruid, 1);
    m_Options[13] = ServerOption("JoiningRestrictions", "AllowRogue", &m_bAllowRogue, 1);
    m_Options[14] = ServerOption("JoiningRestrictions", "AllowBard", &m_bAllowBard, 1);
    m_Options[15] = ServerOption("JoiningRestrictions", "AllowMonk", &m_bAllowMonk, 1);
    m_Options[16] = ServerOption("JoiningRestrictions", "AllowHuman", &m_bAllowHuman, 1);
    m_Options[17] = ServerOption("JoiningRestrictions", "AllowElf", &m_bAllowElf, 1);
    m_Options[18] = ServerOption("JoiningRestrictions", "AllowDwarf", &m_bAllowDwarf, 1);
    m_Options[19] = ServerOption("JoiningRestrictions", "AllowGnome", &m_bAllowGnome, 1);
    m_Options[20] = ServerOption("JoiningRestrictions", "AllowHalfling", &m_bAllowHalfling, 1);
    m_Options[21] = ServerOption("JoiningRestrictions", "AllowHalfOrc", &m_bAllowHalfOrc, 1);
    m_Options[22] = ServerOption("JoiningRestrictions", "AllowHalfElf", &m_bAllowHalfElf, 1);
    m_Options[23] = ServerOption("JoiningRestrictions", "MaxPlayers", &m_nMaxPlayers, 2);
    m_Options[24] = ServerOption("JoiningRestrictions", "MaxParties", &m_nMaxParties, 2);
    m_Options[25] = ServerOption("JoiningRestrictions", "MaxItemPoints", &m_nMaxItemPoints, 2);
    m_Options[26] = ServerOption("JoiningRestrictions", "MaxStatTotal", &m_nMaxStatTotal, 2);
    m_Options[27] = ServerOption("JoiningRestrictions", "MinLevel", &m_nMinCharacterLevel, 2);
    m_Options[28] = ServerOption("JoiningRestrictions", "MaxLevel", &m_nMaxCharacterLevel, 2);
    m_Options[29] = ServerOption("PlayOptions", "AllKillable", &m_bAllKillable, 1);
    m_Options[30] = ServerOption("PlayOptions", "NonPartyKillable", &m_bNonPartyKillable, 1);
    m_Options[31] = ServerOption("PlayOptions", "RequireResurrection", &m_bRequireResurrection, 1);
    m_Options[32] = ServerOption("PlayOptions", "LoseStolenItems", &m_bLoseStolenItems, 1);
    m_Options[33] = ServerOption("PlayOptions", "LoseItems", &m_bLoseItems, 1);
    m_Options[34] = ServerOption("PlayOptions", "LoseExp", &m_bLoseExp, 1);
    m_Options[35] = ServerOption("PlayOptions", "LoseGold", &m_bLoseGold, 1);
    m_Options[36] = ServerOption("PlayOptions", "LoseGoldNum", &m_nLoseGoldNum, 2);
    m_Options[37] = ServerOption("PlayOptions", "LoseExpNum", &m_nLoseExpNum, 2);
    m_Options[38] = ServerOption("PlayOptions", "LoseItemsNum", &m_nLoseItemsNum, 2);
    m_Options[39] = ServerOption("ResetOption", "OnVacant", &m_bResetOnVacant, 1);
    m_Options[40] = ServerOption("ResetOption", "OnVictory", &m_bResetOnVictory, 1);
    m_Options[41] = ServerOption("ResetOption", "OnFailure", &m_bResetOnFailure, 1);
    m_Options[42] = ServerOption("ResetOption", "OnDeath", &m_bResetOnDeath, 1);
    m_Options[43] = ServerOption("ResetOption", "OnPartyDeath", &m_bResetOnPartyDeath, 1);
    m_Options[44] = ServerOption("AutoSave", "AtIntervals", &m_bAutoSaveAtIntervals, 1);
    m_Options[45] = ServerOption("AutoSave", "AtSavePoints", &m_bAutoSaveAtSavePoints, 1);
    m_Options[46] = ServerOption("AutoSave", "OnPlayerChange", &m_bAutoSaveOnPlayerChange, 1);
    m_Options[47] = ServerOption("AutoSave", "Interval", &m_nAutoSaveInterval, 2);
    m_Options[48] = ServerOption("Undefined", "UndefinedOption", 0, 0);
    m_Options[49] = ServerOption("PlayOptions", "PauseAndPlay", &m_bPauseAndPlay, 1);
}

int CServerInfo::FindOptionIndex(const CExoString& sCategory, const CExoString& sName)
{
    for (int i = 1; i < 50; i++)
    {
        if (strcmp(sCategory.CStr(), m_Options[i].m_szCategory) == 0 &&
            strcmp(sName.CStr(), m_Options[i].m_szName) == 0)
            return i;
    }
    return 0;
}

void CServerInfo::SetDifficultyLevel(int level)
{
    int clamped = level < 4 ? level : 4;
    if (clamped < 0)
        clamped = 0;
    m_difficultyLevel = clamped;
}

void CServerInfo::SetModuleName(const CExoString& name)
{
    m_sModuleName = name;
    bool bTutorial;
    if (m_sModuleName == "ebo_m12aa" || m_sModuleName == "tar_m02af")
        bTutorial = true;
    else
        bTutorial = (m_sModuleName == "ebo_m40ad") != 0;
    m_bTutorialModule = bTutorial;
}
