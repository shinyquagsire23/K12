#include <string.h>
#include "nwmessage.h"
#include "nwcreaturelevelstats.h"
#include "nwupdatestats.h"
#include "nwspell.h"
#include "nwstrigger.h"
#include "nwsdoor.h"
#include "nwsobject.h"
#include "nwsplaceable.h"
#include "serverexoappinternal.h"
#include "nwsparty.h"
#include "nwsitem.h"
#include "nwsjournal.h"
#include "nwsencounter.h"
#include "nwseffectlist.h"
#include "CExoArrayListImpl.h"
#include "exostringinline.h"

const int CSWSMessage::GUI_PANEL_PLAYER_DEATH = 0;
const int CSWSMessage::GUI_PANEL_PARTY_INVITATION_RECEIVED = 1;

#include "port/crtapi.h"
extern int g_bEnableCombatDebugging;
int g_bEnableSavingThrowDebugging = 1;
extern int g_bEnableMovementSpeedDebugging;
#include "port/libcmath.h"
#include "nwmessagetypes.h"
#include "feedbackmessage.h"
#include "nwsaiaction.h"
#include "nwsscriptevent.h"
#include "restype.h"
#include "serveranimation.h"
#include "nwscriptconst.h"
#include "exolocstringinternal.h"
static const unsigned char CMessagePlayer_Chat_Talk = MSG_CHAT_TALK;

// The low bits of CGameEffect::m_durationTypeBits that hold the DURATION_TYPE_*.
enum { kEffectDurationTypeMask = 7 };

// The user-defined event the area's script receives when a party member breaks the party table's
// forfeit conditions (CSWSCreature's own copy is in nwscreature.cpp).
enum { USER_EVENT_FORFEIT_VIOLATED = 4001 };

CSWSMessage::CSWSMessage()
{
}

CSWSMessage::~CSWSMessage()
{
}

int CSWSMessage::HandlePlayerToServerQuickChatMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    K2_UNUSED(nType);
    if (MessageReadOverflow(1))
        return 0;

    unsigned short nChat = ReadWORD(16);

    if (MessageReadOverflow(1))
        return 0;

    if (MessageReadUnderflow(1))
        return 0;

    CGameObject* pObject = pPlayer->GetGameObject();
    if (pObject == 0)
        return 0;

    return SendServerToPlayerQuickChatMessage(pObject->m_objectId, nChat);
}

// Route a chat utterance by volume; the tell volume carries a tell target.
int CSWSMessage::HandlePlayerToServerChatMessage(CSWSPlayer* pPlayer, unsigned char nChatVolume)
{
    CExoString sText;
    CExoString sTellTargetName;
    unsigned int nTellPlayerId;
    CGameObject* pObject;

    if (MessageReadOverflow(1))
        return 0;

    if (nChatVolume == MSG_CHAT_TELL)
    {
        if (ReadBOOL())
        {
            sTellTargetName = ReadCExoString(32);
            nTellPlayerId = g_pAppManager->m_pServerExoApp->ResolvePlayerByFirstName(sTellTargetName);
        }
        else
        {
            nTellPlayerId = ReadDWORD(32);
        }
    }
    else
    {
        nTellPlayerId = 0xffffffff;
    }

    sText = ReadCExoString(32);

    if (MessageReadOverflow(1))
        return 0;
    if (MessageReadUnderflow(1))
        return 0;

    pObject = pPlayer->GetGameObject();
    if (pObject == 0)
        return 0;
    switch (nChatVolume) {
    case MSG_CHAT_TALK:
    case MSG_CHAT_SHOUT:
    case MSG_CHAT_WHISPER:
    case MSG_CHAT_TELL:
    case MSG_CHAT_PARTY:
    case MSG_CHAT_SILENT_SHOUT:
        break;
    default:
        return 0;
    }

    return SendServerToPlayerChatMessage(nChatVolume, pObject->m_objectId, sText, nTellPlayerId,
                                         sTellTargetName);
}

// Dispatches the debug cheat packets, a message-type switch gated on debug mode, plus three
// handlers that run before the gate.
int CSWSMessage::HandlePlayerToServerCheatMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    if (MessageReadOverflow(1))
        return 0;

    // Fetched before any type test; only the debug-mode arm uses it.
    CNetLayer* pNetLayer = g_pAppManager->m_pServerExoApp->GetNetLayer();

    // The debug-mode toggle is gated on the admin flag, and it falls through to the debug-mode gate
    // below.
    if (nType == MSG_CHEAT_DEBUG_MODE)
    {
        int bDebug = ReadBOOL();
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;

        CNetLayerPlayerInfo* pPlayerInfo = pNetLayer->GetPlayerInfo(pPlayer->m_nPlayerId);
        if (pPlayerInfo->m_isAdminPermitted == 0)
            return 1;

        g_pAppManager->m_pServerExoApp->SetDebugMode(bDebug);
        SendServerToPlayerCheatDebugMode(bDebug);
    }

    // Copy the PC's plot flag to the whole party (K1 sets the min-1-HP flag instead).
    if (nType == MSG_CHEAT_INVULNERABILITY)
    {
        int bResult = 0;
        if (g_pAppManager->m_pServerExoApp != 0 && g_pAppManager->m_pClientExoApp != 0 &&
            g_pAppManager->m_pClientExoApp->GetSWParty() != 0)
        {
            int nCount = g_pAppManager->m_pClientExoApp->GetSWParty()->m_nCharacterCount;
            CSWCCreature* pHero = g_pAppManager->m_pClientExoApp->GetSWParty()->GetPlayerCharacter();
            if (pHero != 0)
            {
                CSWSCreature* pServer = pHero->GetServerCreature();
                if (pServer != 0)
                {
#if !KOTOR1
                    int bPlot = (pServer->m_bPlot == 0);
#endif
                    for (int i = 0; i < nCount; ++i)
                    {
                        pHero = g_pAppManager->m_pClientExoApp->GetSWParty()->GetCharacter(i);
                        if (pHero != 0)
                        {
                            pServer = pHero->GetServerCreature();
                            if (pServer != 0)
#if KOTOR1
                                pServer->m_bMin1HP = 1;
#else
                                pServer->m_bPlot = bPlot;
#endif
                        }
                    }
                    bResult = 1;
                }
            }
        }
        return bResult;
    }

    // The heal/resurrect cheat, before the debug-mode gate (always allowed).
    if (nType == MSG_CHEAT_RESURRECT)
    {
        CSWSObject* pObject = pPlayer->GetGameObject();
        if (pObject == 0)
            return 0;

        CGameEffect* pEffect = new CGameEffect(1);
        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_RESURRECTION);
        pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                      (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
        pObject->ApplyEffect(pEffect, 0, 0);
        pEffect = new CGameEffect(1);
        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_HEAL);
        pEffect->SetInteger(0, pObject->GetMaxHitPoints(1));
        pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                      (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
        pObject->ApplyEffect(pEffect, 0, 0);
        if (pObject->AsSWSCreature() != 0)
        {
            CSWSCreatureStats* pStats = pObject->AsSWSCreature()->m_pStats;
            pStats->m_nCurrentForcePoints = pObject->AsSWSCreature()->GetMaxForcePoints();
        }
        return 1;
    }

    // Everything below only runs while cheat/debug mode is on.
    if (g_pAppManager->m_pServerExoApp->GetDebugMode() == 0)
    {
        ClearReadMessage();
        return 1;
    }

    // Level up to the next level.
    if (nType == MSG_CHEAT_LEVEL_UP)
    {
        if (pPlayer->GetGameObject() != 0)
        {
            CSWSCreatureStats* pStats = pPlayer->GetGameObject()->AsSWSCreature()->m_pStats;
#if KOTOR1  // K1's level cap is 20
            if (pStats->GetLevel(0) < 20)
#else
            if (pStats->GetLevel(0) < 50)
#endif
            {
                pPlayer->GetGameObject()->AsSWSCreature()->m_pStats->SetExperience(
                    pPlayer->GetGameObject()->AsSWSCreature()->m_pStats->GetExpNeededForLevelUp(), 1);
            }
        }
        return 0;
    }

    // Set a module byte.
    if (nType == MSG_CHEAT_PLAYER_PATHFIND_RULE)
    {
        CSWSModule* pModule = g_pAppManager->m_pServerExoApp->GetModule();
        unsigned char nByte = ReadBYTE(8);
        if (!MessageReadOverflow(1) && pModule != 0)
            pModule->m_nCheatValue = nByte;
        return 0;
    }

    // Walk to the nearest safe location.
    if (nType == MSG_CHEAT_COMPUTE_SAFE_LOCATION)
    {
        CSWSObject* pObject = pPlayer->GetGameObject();
        if (pObject == 0)
            return 0;
        CSWSCreature* pCreature = pObject->AsSWSCreature();
        if (pCreature == 0)
            return 0;
        CSWSArea* pArea = static_cast<CSWSArea*>(pCreature->GetArea());
        if (pArea == 0)
            return 0;

        Vector vSafe;
        unsigned long long nAreaId = pArea->m_objectId;
        int bRun = 1;
        float fPersonalSpace = pCreature->m_pPathfindInfo->m_fPersonalSpace;
        pCreature->m_pPathfindInfo->m_fPersonalSpace = 0.1f;
        pCreature->m_pPathfindInfo->ComputeStepTolerance();
        if (pArea->ComputeSafeLocation(pCreature->m_position, 10.0f, pCreature->m_pPathfindInfo, 1,
                                       &vSafe))
        {
            Vector vDelta = vSafe - pCreature->m_position;
            if (vDelta.x * vDelta.x + vDelta.y * vDelta.y + vDelta.z * vDelta.z > 0.01f)
            {
                pCreature->ClearAllActions(1);
                pCreature->AddAction(AIACTION_JUMP_TO_POINT, ACTION_GROUP_NEW,
                                     ACTION_PARAM_FLOAT, &vSafe.x, ACTION_PARAM_FLOAT, &vSafe.y,
                                     ACTION_PARAM_FLOAT, &vSafe.z,
                                     ACTION_PARAM_OBJECT, &nAreaId, ACTION_PARAM_INT, &bRun);
            }
        }
        pCreature->m_pPathfindInfo->m_fPersonalSpace = fPersonalSpace;
        pCreature->m_pPathfindInfo->ComputeStepTolerance();
        return 0;
    }

    // Apply a death effect from the given creator.
    if (nType == MSG_CHEAT_KILL)
    {
        CGameObject* pObject = 0;
        unsigned long long nCreator = ReadOBJECTIDServer();
        unsigned long long nTarget = ReadOBJECTIDServer();
        if (MessageReadOverflow(1))
            return 0;
        if (g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(nTarget, &pObject) !=
                CGameObjectArray::SUCCESS ||
            pObject == 0 || pObject->AsSWSObject() == 0)
            return 0;

        CGameEffect* pEffect = new CGameEffect(1);
        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_DEATH);
        pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                      (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
        pEffect->SetCreator(nCreator);
        pEffect->SetInteger(0, 1);
        pEffect->SetInteger(1, 1);
        pObject->AsSWSObject()->ApplyEffect(pEffect, 0, 0);
        return 1;
    }

    // Combat and saving-throw debug flags.
    if (nType == MSG_CHEAT_TOGGLE_COMBAT_DEBUGGING)
    {
        int bEnabled = ReadBOOL();
        if (MessageReadOverflow(1))
            return 0;
        g_bEnableCombatDebugging = bEnabled;
        g_bEnableSavingThrowDebugging = bEnabled;
        return 1;
    }

    // Movement-speed debug flag.
    if (nType == MSG_CHEAT_TOGGLE_MOVEMENT_SPEED_DEBUGGING)
    {
        int bEnabled = ReadBOOL();
        if (MessageReadOverflow(1))
            return 0;
        g_bEnableMovementSpeedDebugging = bEnabled;
        return 1;
    }

    // Cast a spell or force power.
    if (nType == MSG_CHEAT_CAST_SPELL)
    {
        CSWSObject* pObject = pPlayer->GetGameObject();
        if (pObject == 0)
            return 0;
        CSWSCreature* pCreature = pObject->AsSWSCreature();
        if (pCreature == 0)
            return 0;

        unsigned int nSpellId = ReadDWORD(32);
        unsigned char nFlags = ReadBYTE(8);
        unsigned long long nTarget = OBJECT_INVALID;
        Vector vTarget;
        if (MessageReadOverflow(1))
            return 0;
        int bHasPosition = 0;
        if (nFlags & 1)
        {
            nTarget = ReadOBJECTIDServer();
            if (MessageReadOverflow(1))
                return 0;
        }
        if (nFlags & 2)
        {
            float fX = ReadFLOAT(1.0f, 32);
            float fY = ReadFLOAT(1.0f, 32);
            float fZ = ReadFLOAT(1.0f, 32);
            if (MessageReadOverflow(1))
                return 0;
            vTarget = Vector(fX, fY, fZ);
            bHasPosition = 1;
        }
        pCreature->ActionManager(1);
        pCreature->AddCastSpellActions(nSpellId, 0xff, 0, 0, 0, vTarget, nTarget, 0, bHasPosition, 0, 0,
                                       0, 0, -1, 0xff, 0);
        return 1;
    }

    // Toggle the player's own flag.
    if (nType == MSG_CHEAT_TOGGLE_FLOATY_EFFECTS)
    {
        pPlayer->m_bCheatToggle = (pPlayer->m_bCheatToggle == 0);
        return 1;
    }

    // Run a script.
    if (nType == MSG_CHEAT_RUN_SCRIPT)
    {
        CSWSObject* pObject = pPlayer->GetGameObject();
        if (pObject == 0)
            return 0;
        CSWSCreature* pCreature = pObject->AsSWSCreature();
        if (pCreature != 0)
        {
            CExoString sScript = ReadCExoString(32);
            if (MessageReadOverflow(1) || MessageReadUnderflow(1))
                return 0;

            g_pVirtualMachine->RunScript(&sScript, pCreature->m_objectId, 1);
            return 1;
        }
        return 0;
    }

    if (nType == MSG_CHEAT_MOVE_TO_AREA)
    {
        CExoString sAreaName;
        CSWSObject* pObject;
        CSWSModule* pModule = g_pAppManager->m_pServerExoApp->GetModule();
        pObject = pPlayer->GetGameObject();
        if (pObject == 0)
            return 0;

        CSWSCreature* pCreature;
        float fX;
        float fY;
        float fZ;
        pCreature = pObject->AsSWSCreature();
        if (pCreature == 0)
            return 0;

        sAreaName = ReadCExoString(32);
        fX = ReadFLOAT(1.0f, 32);
        fY = ReadFLOAT(1.0f, 32);
        fZ = ReadFLOAT(1.0f, 32);
        if (MessageReadOverflow(1))
            return 0;

        CSWSArea* pArea = pModule->GetArea();
        if (pArea == 0)
        {
            pArea = static_cast<CSWSArea*>(pCreature->GetArea());
            if (pArea == 0)
            {
                CExoString sError;
                sError.Format(const_cast<char*>("Area %s not valid."), sAreaName.CStr());
                SendServerToPlayerChatMessage(5, OBJECT_INVALID, sError, pPlayer->m_nPlayerId, "");
                return 0;
            }
            if (sAreaName.GetLength() > 0)
            {
                CExoString sError;
                sError.Format(const_cast<char*>("Area %s is not a valid area."), sAreaName.CStr());
                SendServerToPlayerChatMessage(5, OBJECT_INVALID, sError, pPlayer->m_nPlayerId, "");
                return 0;
            }
        }

        if (fX < 0.0f || fX > pArea->m_nWidth * 10.0f)
        {
            CExoString sError;
            sError.Format(const_cast<char*>("X co-ordinate outside of area, should be in [%f, %f]"), 0.0,
                          static_cast<double>(pArea->m_nWidth * 10.0f));
            SendServerToPlayerChatMessage(5, OBJECT_INVALID, sError, pPlayer->m_nPlayerId, "");
            return 0;
        }
        else if (fY < 0.0f || fY > pArea->m_nHeight * 10.0f)
        {
            CExoString sError;
            sError.Format(const_cast<char*>("Y co-ordinate outside of area, should be in [%f, %f]"), 0.0,
                          static_cast<double>(pArea->m_nHeight * 10.0f));
            SendServerToPlayerChatMessage(5, OBJECT_INVALID, sError, pPlayer->m_nPlayerId, "");
            return 0;
        }
        else
        {
            unsigned long long nAreaId = pArea->m_objectId;
            int bRun = 0;
            {
                Vector vPos;
                Vector vSafe;
                vPos.x = fX;
                vPos.y = fY;
                vPos.z = fZ;
                if (!pArea->ComputeSafeLocation(vPos, 20.0f, pCreature->m_pPathfindInfo, 1, &vSafe))
                    vSafe = vPos;
                fX = vSafe.x;
                fY = vSafe.y;
                fZ = vSafe.z;
            }
            pCreature->AddAction(AIACTION_JUMP_TO_POINT, ACTION_GROUP_NEW,
                                 ACTION_PARAM_FLOAT, &fX, ACTION_PARAM_FLOAT, &fY,
                                 ACTION_PARAM_FLOAT, &fZ, ACTION_PARAM_OBJECT, &nAreaId,
                                 ACTION_PARAM_INT, &bRun);
            return 1;
        }
    }

    // Apply a visual effect.
    if (nType == MSG_CHEAT_PLAY_VISUAL_EFFECT)
    {
        unsigned long long nTarget = ReadOBJECTIDServer();
        unsigned short nVisualEffect = ReadWORD(16);
        float fDuration = ReadFLOAT(1.0f, 32);
        unsigned long long nSource = ReadOBJECTIDServer();
        unsigned char nOption = ReadBYTE(8);
        CGameObject* pObject = 0;
        if (MessageReadOverflow(1))
            return 0;
        unsigned char nResult =
            g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(nTarget, &pObject);
        if (nResult != CGameObjectArray::SUCCESS)
            return 0;

        CGameEffect* pEffect = new CGameEffect(1);
        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_VISUALEFFECT);
        pEffect->SetObjectID(0, nSource);
        pEffect->SetInteger(0, nVisualEffect);
        pEffect->SetInteger(1, nOption);
        if (fDuration == 0.0f)
        {
            pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                          (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
        }
        else
        {
            pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_TEMPORARY |
                                          (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
            pEffect->m_fDuration = fDuration;
        }
        static_cast<CSWSObject*>(pObject)->ApplyEffect(pEffect, 0, 0);
        return 1;
    }

    // Spawn the "goon" debug creature.
    if (nType == MSG_CHEAT_SUMMON_NASTY)
    {
        CResRef cItem;
        Vector vSpawn;
        ReadOBJECTIDServer();  // discarded
        unsigned char nAppearance = ReadBYTE(8);
        cItem = ReadCResRef(16);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;

        CSWSCreature* pGoon = new CSWSCreature(OBJECT_INVALID, 0);
        pGoon->m_appearance.m_nAppearanceType = nAppearance;
        pGoon->m_appearance.m_nPhenotype = 0;
        pGoon->m_appearance.m_nGender = 0;
        CExoLocString sName;
        CSWSArea* pArea;
        sName.AddString(0, "Hostile", 0);
        pGoon->m_pStats->m_firstName = sName;
        sName.AddString(0, "Nudist", 0);
        pGoon->m_pStats->m_lastName = sName;

        pArea = g_pAppManager->m_pServerExoApp->GetModule()->GetArea();
        if (pArea != 0)
        {
            CSWSObject* pPlayerObject;
            CSWSEncounter* pEncounter = new CSWSEncounter(OBJECT_INVALID);
            pEncounter->AddToArea(pArea, pEncounter->m_position.x, pEncounter->m_position.y,
                                  pEncounter->m_position.z, 1);
            pPlayerObject = pPlayer->GetGameObject();
            Vector vSearch;
            vSearch.x = pPlayerObject->m_position.x;
            vSearch.y = pPlayerObject->m_position.y + 15.0f;
            vSearch.z = pPlayerObject->m_position.z;
            CExoString sMsg;
            float fX;
            float fY;
            float fZ;
            CSWSItem* pItem;
            if (pArea->ComputeNonVisibleLocation(vSearch, pGoon->m_pPathfindInfo, 1, &vSpawn, 30.0f) == 1)
            {
                fX = vSpawn.x;
                fY = vSpawn.y;
                fZ = pArea->ComputeHeight(vSpawn, 1, 0, 0);
                sMsg.Format(const_cast<char*>("My spider sense tells me the goon is hiding at (%d, %d, %d)."),
                            static_cast<int>(fX), static_cast<int>(fY), static_cast<int>(fZ));
                pPlayer->GetGameObject()->AsSWSCreature()->AddAction(AIACTION_SPEAK,
                    ACTION_GROUP_NEW, ACTION_PARAM_STRING, &sMsg,
                    ACTION_PARAM_INT, const_cast<unsigned char*>(&CMessagePlayer_Chat_Talk));
            }
            else if (vSpawn.x == -1.0f && vSpawn.y == -1.0f && vSpawn.z == -1.0f)
            {
                sMsg.Format(const_cast<char*>("There was no place to spawn the goon."));
                pPlayer->GetGameObject()->AsSWSCreature()->AddAction(AIACTION_SPEAK,
                    ACTION_GROUP_NEW, ACTION_PARAM_STRING, &sMsg,
                    ACTION_PARAM_INT, const_cast<unsigned char*>(&CMessagePlayer_Chat_Talk));
                return 0;
            }
            else
            {
                fX = vSpawn.x;
                fY = vSpawn.y;
                fZ = pArea->ComputeHeight(vSpawn, 1, 0, 0);
                sMsg.Format(const_cast<char*>("The goon couldn't find a place to hide, he's at (%d, %d, %d)"),
                            static_cast<int>(fX), static_cast<int>(fY), static_cast<int>(fZ));
                pPlayer->GetGameObject()->AsSWSCreature()->AddAction(AIACTION_SPEAK,
                    ACTION_GROUP_NEW, ACTION_PARAM_STRING, &sMsg,
                    ACTION_PARAM_INT, const_cast<unsigned char*>(&CMessagePlayer_Chat_Talk));
            }
            pGoon->m_scripts[0] = CExoString("b_heart");
            pGoon->m_scripts[3] = CExoString("b_attacked");
            pGoon->m_scripts[4] = CExoString("b_damage");
            pGoon->m_scripts[10] = CExoString("b_death");
            pGoon->AddToArea(pArea, fX, fY, fZ, 0, 0);

            // The item spawns only when the template resource exists.
            if (g_pExoResMan->Exists(cItem, RESTYPE_UTI, static_cast<unsigned int*>(0)))
            {
                pItem = new CSWSItem(OBJECT_INVALID);
                pItem->LoadFromTemplate(cItem);
                static_cast<CSWSObject*>(pItem)->SetPosition(Vector(fX, fY, fZ), 1, 1, 0);
                pItem->AddToArea(pArea, fX, fY, fZ, 1);
            }
            return 1;
        }
    }

    // The "nasty" force-kill, a trigger blast that kills everything inside.
    if (nType == MSG_CHEAT_NASTY)
    {
        ReadBOOL();
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        CSWSCreature* pCreature = pPlayer->GetGameObject()->AsSWSCreature();
        CSWSArea* pArea = static_cast<CSWSArea*>(pCreature->GetArea());
        CSWSTrigger* pTrigger = new CSWSTrigger(OBJECT_INVALID);
        Vector vCenter = pCreature->m_position + (-pCreature->m_orientation) * 2.5f;
        pTrigger->CreateNewGeometry(2.5f, vCenter,
                                    static_cast<CSWSArea*>(pCreature->GetArea()));
        CSWSPlayer* pClient = g_pAppManager->m_pServerExoApp->GetClientObjectByObjectId(
            pCreature->m_objectId);
        if (pClient != 0)
        {
            CSWSMessage* pMessage = g_pAppManager->m_pServerExoApp->GetSWSMessage();
            pMessage->SendServerToPlayerCheatNasty(pClient->m_nPlayerId, pCreature->m_objectId);
        }

        unsigned long long nObjId;
        if (pArea->GetFirstObjectInArea(nObjId))
        {
            int bMore = 1;
            while (bMore)
            {
                CGameObject* pObject;
                if (g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(nObjId, &pObject) ==
                        CGameObjectArray::SUCCESS &&
                    pObject->AsSWSCreature() != 0 && pObject->m_objectId != pCreature->m_objectId)
                {
                    CSWSCreature* pTarget = pObject->AsSWSCreature();
                    if (pTrigger->InTrigger(pTarget->m_position))
                    {
                        CGameEffect* pEffect = new CGameEffect(1);
                        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_DAMAGE);
                        pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                                      (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
                        pEffect->SetNumIntegers(21);
                        pEffect->SetInteger(0, 10);
                        pEffect->SetInteger(16, 1000);
                        pEffect->SetObjectID(0, pCreature->m_objectId);
                        pTarget->ApplyEffect(pEffect, 0, 0);
                        pClient = g_pAppManager->m_pServerExoApp->GetClientObjectByObjectId(
                            pTarget->m_objectId);
                        if (pClient != 0)
                        {
                            CSWSMessage* pMessage = g_pAppManager->m_pServerExoApp->GetSWSMessage();
                            pMessage->SendServerToPlayerCheatNasty(pClient->m_nPlayerId,
                                                                   pCreature->m_objectId);
                        }
                    }
                }
                bMore = pArea->GetNextObjectInArea(nObjId);
            }
        }
        pCreature->SetAnimation(SERVER_ANIMATION_KNOCKDOWN_FROM_BEHIND);
        delete pTrigger;
        return 0;
    }

    // The "force-blast" around the player.
    if (nType == MSG_CHEAT_RAIN_OF_COWS)
    {
        ReadBOOL();
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        CSWSCreature* pCreature = pPlayer->GetGameObject()->AsSWSCreature();
        CSWSArea* pArea = static_cast<CSWSArea*>(pCreature->GetArea());
        unsigned long long nObjId;
        int i;
        if (pArea->GetFirstObjectInArea(nObjId))
        {
            Vector vPosition = pCreature->m_position + pCreature->m_orientation * 4.0f;
            CGameEffect* pEffect = new CGameEffect(1);
            pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_VISUALEFFECT);
            pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                          (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
            pEffect->SetCreator(pCreature->m_objectId);
            pEffect->SetInteger(0, 32);
            pArea->ApplyEffect(pEffect, vPosition, pCreature->m_orientation);
            pCreature->SetAnimation(SERVER_ANIMATION_CAST_1);
            int bMore = 1;
            while (bMore)
            {
                CSWSCreature* pTarget = g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nObjId);
                if (pTarget != 0 && pTarget->m_objectId != pCreature->m_objectId)
                {
                    for (i = 0; i < rand_wincompatible() % 3; ++i)
                    {
                        pEffect = new CGameEffect(1);
                        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_VISUALEFFECT);
                        pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                                      (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
                        pEffect->SetCreator(pCreature->m_objectId);
                        unsigned int nDelay = rand_wincompatible() % 2300 + 3000;
                        g_pAppManager->m_pServerExoApp->GetServerAIMaster()->AddEventDeltaTime(
                            0, nDelay, pCreature->m_objectId, pTarget->m_objectId,
                            CServerAIMaster::EVENT_APPLY_EFFECT, pEffect);

                        float fDistance = magnitude(pTarget->m_position - pCreature->m_position);
                        nDelay += static_cast<unsigned int>(fDistance / (logf(fDistance) * 3.0f + 2.0f) * 1000.0f);
                        pEffect = new CGameEffect(1);
                        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_VISUALEFFECT);
                        pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                                      (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
                        pEffect->SetCreator(pCreature->m_objectId);
                        g_pAppManager->m_pServerExoApp->GetServerAIMaster()->AddEventDeltaTime(
                            0, nDelay, pCreature->m_objectId, pTarget->m_objectId,
                            CServerAIMaster::EVENT_APPLY_EFFECT, pEffect);

                        pEffect = new CGameEffect(1);
                        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_VISUALEFFECT);
                        pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                                      (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
                        pEffect->SetCreator(pCreature->m_objectId);
                        pEffect->SetInteger(0, 61);
                        g_pAppManager->m_pServerExoApp->GetServerAIMaster()->AddEventDeltaTime(
                            0, nDelay, pCreature->m_objectId, pTarget->m_objectId,
                            CServerAIMaster::EVENT_APPLY_EFFECT, pEffect);

                        pEffect = new CGameEffect(1);
                        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_DAMAGE);
                        pEffect->m_durationTypeBits = CGameEffect::DURATION_TYPE_INSTANTANEOUS |
                                                      (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
                        pEffect->SetCreator(pCreature->m_objectId);
                        pEffect->SetNumIntegers(21);
                        pEffect->SetInteger(0, 50);
                        pEffect->SetInteger(1, -1);
                        pEffect->SetInteger(2, -1);
                        pEffect->SetInteger(3, -1);
                        pEffect->SetInteger(4, -1);
                        pEffect->SetInteger(5, -1);
                        pEffect->SetInteger(6, -1);
                        pEffect->SetInteger(7, -1);
                        pEffect->SetInteger(8, -1);
                        pEffect->SetInteger(9, -1);
                        pEffect->SetInteger(10, -1);
                        pEffect->SetInteger(11, -1);
                        pEffect->SetInteger(12, -1);
                        pEffect->SetInteger(16, 1000);
                        g_pAppManager->m_pServerExoApp->GetServerAIMaster()->AddEventDeltaTime(
                            0, nDelay, pCreature->m_objectId, pTarget->m_objectId,
                            CServerAIMaster::EVENT_APPLY_EFFECT, pEffect);
                    }
                }
                bMore = pArea->GetNextObjectInArea(nObjId);
            }
        }
        return 0;
    }
    return 0;
}

// Handles the client's answer to a dialog node by forwarding the packet to the object's
// ReplyDialog.
int CSWSMessage::HandlePlayerToServerDialogMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    CGameObject* pObject;
    int bOverflow = MessageReadOverflow(1);
    int nResult = 0;
    if (nType != MSG_DIALOG_REPLY || bOverflow)
        return nResult;

    unsigned long long nObjectId = ReadOBJECTIDServer();
    unsigned int nReply = ReadDWORD(32);
    int bFlag = ReadBYTE(8) != 0;
    unsigned int nSomething = ReadDWORD(32);
    if (MessageReadOverflow(1))
        return nResult;
    if (MessageReadUnderflow(1))
        return nResult;

    if (g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(nObjectId, &pObject)
            == CGameObjectArray::SUCCESS)
    {
        nResult = static_cast<CSWSObject*>(pObject)->ReplyDialog(pPlayer->m_nPlayerId, nReply, bFlag,
                                                      nSomething, 0);
    }
    return nResult;
}

// Per-object appearance, stats and placement edits from the client, dispatched on a letter byte
// ('A'..'T'); unknown letters fall through to the shared exit.
int CSWSMessage::HandlePlayerToServerGameObjectUpdate(CSWSPlayer* pPlayer, unsigned char nSub)
{
    CGameObject* pObject;
    int nResult = 0;
    int bOverflow = MessageReadOverflow(1);
    if (nSub != MSG_GAME_OBJECT_UPDATE_UPDATE || bOverflow)
        return nResult;

    CResRef resRef;
    CSWSModule* pModule = g_pAppManager->m_pServerExoApp->GetModule();
    CGameObjectArray* pObjectArray = g_pAppManager->m_pServerExoApp->GetObjectArray();
    CNetLayer* pNetLayer = g_pAppManager->m_pServerExoApp->GetNetLayer();
    if (pModule == 0 || pObjectArray == 0 || pNetLayer == 0)
    {
        ClearReadMessage();
        return nResult;
    }

    char nKind = ReadCHAR(8);
    if (MessageReadOverflow(1))
        return nResult;

    switch (nKind)
    {
    case 'A':
    {
        ReadOBJECTIDServer();
        float fX = ReadFLOAT(1.0f, 32);
        float fY = ReadFLOAT(1.0f, 32);
        float fZ = ReadFLOAT(1.0f, 32);
        unsigned char cFlag = ReadBYTE(8);
        ReadBYTE(8);
        ReadBYTE(8);
        resRef = ReadCResRef(16);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        if (g_pExoResMan->Exists(resRef, static_cast<unsigned short>(RESTYPE_UTI), static_cast<unsigned int*>(0)))
        {
            CSWSItem* pItem = new CSWSItem(OBJECT_INVALID);
            pItem->LoadFromTemplate(resRef);
            if (cFlag != 0)
                pItem->m_nModelVariation = cFlag;
            static_cast<CSWSObject*>(pItem)->SetPosition(Vector(fX, fY, fZ), 1, 1, 0);
            pItem->AddToArea(pModule->GetArea(), fX, fY, fZ, 1);
        }
        return 1;
    }
    case 'D':
    {
        unsigned long long nObjectId = ReadOBJECTIDServer();
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        pObjectArray->Delete(nObjectId, &pObject);
        if (pObject != 0)
        {
            CSWSItem* pItem = pObject->AsSWSItem();
            if (pItem != 0)
                delete pItem;
            return 1;
        }
        return 0;
    }
    case 'L':
    {
        unsigned long long nObjectId = ReadOBJECTIDServer();
        unsigned char nIndex = ReadBYTE(8);
        unsigned char nByte = ReadBYTE(8);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        pObjectArray->GetGameObject(nObjectId, &pObject);
        CSWSCreature* pCreature = pObject->AsSWSCreature();
        if (pCreature == 0)
            return 0;
        nResult = 1;
        switch (nIndex)
        {
        case 0:
            pCreature->m_appearance.m_nColorSkin = nByte;
            break;
        case 1:
            pCreature->m_appearance.m_nColorHair = nByte;
            break;
        case 6:
            pCreature->m_appearance.m_nColorTattoo1 = nByte;
            break;
        case 7:
            pCreature->m_appearance.m_nColorTattoo2 = nByte;
            break;
        }
        break;
    }
    case 'G':
    {
        unsigned long long nObjectId = ReadOBJECTIDServer();
        unsigned char nByte = ReadBYTE(8);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        pObjectArray->GetGameObject(nObjectId, &pObject);
        CSWSCreature* pCreature = pObject->AsSWSCreature();
        if (pCreature == 0)
            return 0;
        pCreature->m_appearance.m_nGender = nByte;
        return 1;
    }
    case 'R':
    {
        float fValue;
        unsigned long long nObjectId = ReadOBJECTIDServer();
        unsigned short nAppearance = ReadWORD(16);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        pObjectArray->GetGameObject(nObjectId, &pObject);
        CSWSCreature* pCreature = pObject->AsSWSCreature();
        if (pCreature == 0)
            return 0;
        pCreature->m_appearance.m_nAppearanceType = nAppearance;
        pCreature->m_pStats->m_nAppearanceType = nAppearance;
        pCreature->m_pStats->SetMovementRate(7);
        if (g_pRules->m_p2DArrays->m_pAppearance->GetFLOATEntry(
                nAppearance, CTwoDimArrays::COL2DA_APPEARANCETABLE_PERSPACE, &fValue) != 0)
        {
            CPathfindInformation* pInfo = pCreature->m_pPathfindInfo;
            pInfo->m_fPersonalSpace = fValue;
            pInfo->ComputeStepTolerance();
        }
        return 1;
    }
    case 'T':
    {
        unsigned long long nObjectId = ReadOBJECTIDServer();
        unsigned char nByte = ReadBYTE(8);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        pObjectArray->GetGameObject(nObjectId, &pObject);
        CSWSCreature* pCreature = pObject->AsSWSCreature();
        if (pCreature == 0)
            return 0;
        pCreature->m_appearance.m_nPhenotype = nByte;
        return 1;
    }
    case 'P':
    {
        unsigned long long nObjectId = ReadOBJECTIDServer();
        if (MessageReadOverflow(1))
            return 0;
        pObjectArray->GetGameObject(nObjectId, &pObject);
        CSWSCreature* pCreature = pObject->AsSWSCreature();
        if (pCreature == 0)
        {
            ClearReadMessage();
            return 0;
        }
        unsigned int nHeadId = ReadWORD(16);
        unsigned char nA = ReadBYTE(8);
        unsigned char nB = ReadBYTE(8);
        unsigned char nC = ReadBYTE(8);
        unsigned char nD = ReadBYTE(8);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        pCreature->m_appearance.m_nAppearanceType = static_cast<unsigned short>(nHeadId);
        pCreature->m_appearance.m_nPhenotype = nA;
        pCreature->m_appearance.m_nGender = nB;
        pCreature->m_appearance.m_nColorSkin = nC;
        pCreature->m_appearance.m_nColorHair = nD;
        pCreature->UpdatePersonalSpace();
        return 1;
    }
    case 'H':
    {
        unsigned long long nObjectId = ReadOBJECTIDServer();
        unsigned char nByte = ReadBYTE(8);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;
        pObjectArray->GetGameObject(nObjectId, &pObject);
        CSWSCreature* pCreature = pObject->AsSWSCreature();
        if (pCreature == 0)
            return 0;
        pCreature->m_appearance.m_nAppearanceHead = nByte;
        return 1;
    }
    case 'C':
    {
        unsigned long long nObjectId = ReadOBJECTIDServer();
        float fX = ReadFLOAT(1.0f, 32);
        float fY = ReadFLOAT(1.0f, 32);
        float fZ = ReadFLOAT(1.0f, 32);
        CExoString sParam = ReadCExoString(32);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
        {
            nResult = 0;
            break;
        }
        if (CSWSObject* pPlayerObject = pPlayer->GetGameObject())
            pPlayerObject = pPlayer->GetGameObject();
        CGameEffect* pEffect = new CGameEffect(1);
        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_SUMMON_CREATURE);
        pEffect->m_durationTypeBits =
            CGameEffect::DURATION_TYPE_INSTANTANEOUS | (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
        pEffect->SetObjectID(0, nObjectId);
        pEffect->SetFloat(0, fX);
        pEffect->SetFloat(1, fY);
        pEffect->SetFloat(2, fZ);
        pEffect->SetString(0, sParam);
        pPlayer->GetGameObject()->ApplyEffect(pEffect, 0, 0);
        nResult = 1;
        break;
    }
    case 'M':
    {
        unsigned long long nObjectId = ReadOBJECTIDServer();
        float fX = ReadFLOAT(1.0f, 32);
        float fY = ReadFLOAT(1.0f, 32);
        float fZ = ReadFLOAT(1.0f, 32);
        CExoString sParam = ReadCExoString(32);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
        {
            nResult = 0;
            break;
        }
        if (CSWSObject* pPlayerObject = pPlayer->GetGameObject())
            pPlayerObject = pPlayer->GetGameObject();
        CGameEffect* pEffect = new CGameEffect(1);
        pEffect->m_subType = static_cast<unsigned short>(CSWSEffectListHandler::EFFECT_SUMMON_PARTY);
        pEffect->m_durationTypeBits =
            CGameEffect::DURATION_TYPE_INSTANTANEOUS | (pEffect->m_durationTypeBits & ~kEffectDurationTypeMask);
        pEffect->SetObjectID(0, nObjectId);
        pEffect->SetFloat(0, fX);
        pEffect->SetFloat(1, fY);
        pEffect->SetFloat(2, fZ);
        pEffect->SetString(0, sParam);
        pPlayer->GetGameObject()->ApplyEffect(pEffect, 0, 0);
        nResult = 1;
        break;
    }
    default:
        return nResult;
    }

    return nResult;
}

// Client open or close of its own inventory screen.
int CSWSMessage::HandlePlayerToServerGuiInventoryMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    unsigned char bOpen = ReadBYTE(8);

    if (MessageReadOverflow(1) || MessageReadUnderflow(1))
        return 0;

    if (nType == MSG_GUI_INVENTORY_STATUS)
        pPlayer->m_pInventoryGUI->SetOpen(bOpen != 0);

    return 1;
}

// Client closing a container; the id resolves the placeable or item to dispatch CloseInventory on.
int CSWSMessage::HandlePlayerToServerGuiContainerMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    if (nType == MSG_GUI_CONTAINER_CLOSE)
    {
        unsigned long long objectId = ReadOBJECTIDServer();
        int bFlag = ReadBOOL();

        if (MessageReadOverflow(1) || MessageReadUnderflow(1))
            return 0;

        CGameObject* pObject;
        if (g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(objectId, &pObject)
                == CGameObjectArray::SUCCESS)
        {
            if (pObject->m_objectType == CGameObject::OBJECT_TYPE_PLACEABLE)
            {
                CSWSPlaceable* pPlaceable = pObject->AsSWSPlaceable();
                pPlaceable->CloseInventory(pPlayer->GetGameObject()->m_objectId, bFlag);
            }
            else if (pObject->m_objectType == CGameObject::OBJECT_TYPE_ITEM)
            {
                CSWSItem* pItem = pObject->AsSWSItem();
                pItem->CloseInventory(pPlayer->GetGameObject()->m_objectId, bFlag);
            }
        }
    }

    return 1;
}

// Client request to (re)open its character sheet, permission-gated to the player's own creature.
int CSWSMessage::HandlePlayerToServerCharacterSheetMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    CSWSCreature* pOldCreature;
    CSWSCreature* pNewCreature;
    unsigned char nAction = ReadCHAR(8);
    unsigned long long objectId = ReadOBJECTIDServer();
    if (MessageReadOverflow(1))
        return 0;
    if (MessageReadUnderflow(1))
        return 0;
    if (nType != MSG_GUI_CHARACTER_SHEET_STATUS)
        return 1;

    if (!pPlayer->PermittedToDisplayCharacterSheet(objectId))
    {
        SendServerToPlayerGUICharacterSheet_NotPermitted(pPlayer->m_nPlayerId, objectId);
        nAction = 0xff;
        objectId = OBJECT_INVALID;
    }

    pOldCreature = g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(
        pPlayer->m_pCharSheetGUI->m_objectId);
    if (pOldCreature)
        pOldCreature->m_nCharSheetViewers -= 1;

    pNewCreature =
        g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(objectId);
    if (pNewCreature)
        pNewCreature->m_nCharSheetViewers += 1;

    pPlayer->m_pCharSheetGUI->SetCreatureDisplayed(objectId);
    pPlayer->m_pCharSheetGUI->m_nAction = nAction;
    if (nAction == 0xff)
        pPlayer->m_pCharSheetGUI->m_pStatsUpdate->ClearEffectIcons();
    return 1;
}

// Handles a client drive command by resetting combat state and queuing a drive action.
int CSWSMessage::HandlePlayerToServerInputDriveControl(CSWSPlayer* pPlayer)
{
    float fX = ReadFLOAT(1.0f, 32);
    float fY = ReadFLOAT(1.0f, 32);
    unsigned short nHeading = ReadWORD(12);
    unsigned char bFlag1 = ReadBYTE(8);
    unsigned char bFlag2 = ReadBYTE(8);
    if (MessageReadOverflow(1))
        return 0;
    if (MessageReadUnderflow(1))
        return 0;
    CGameObject* pObject = pPlayer->GetGameObject();
    if (pObject == 0)
        return 0;
    Vector vPosition;
    vPosition.x = fX;
    vPosition.y = fY;
    vPosition.z = 0.0f;
    CSWSCreature* pCreature = pObject->AsSWSCreature();
    if (pCreature == 0)
        return 1;
#ifdef K2_HOST_BUILD
    {
        static int s_nLastWhy = -1;
        int nWhy = pCreature->m_inTransit != 0 ? 1 : pCreature->m_bCommandable != 1 ? 2 : 0;
        if (nWhy != s_nLastWhy)
            fprintf(stderr, "k2: drive control %s (commandable %d, in transit %d, actions %d)\n",
                    nWhy == 1 ? "refused: in transit" : nWhy == 2 ? "refused: not commandable" : "accepted",
                    static_cast<int>(pCreature->m_bCommandable), static_cast<int>(pCreature->m_inTransit),
                    pCreature->m_actionList.m_pInternal
                        ? static_cast<int>(pCreature->m_actionList.m_pInternal->m_nCount) : -1);
        s_nLastWhy = nWhy;
    }
#endif
    if (pCreature->m_inTransit != 0)
        return 0;
    if (pCreature->m_bCommandable != 1)
        return 1;
    pCreature->SetCombatMode(CSWSCreature::CREATURE_COMBAT_MODE_NONE, 1);
    pCreature->m_pCombatRound->ClearAllSpecialAttacks();
    pCreature->ClearAllActions(1);
    pCreature->ActionManager(8);
    pCreature->AddDriveAction(ACTION_GROUP_NEW, vPosition, nHeading, bFlag1, bFlag2, 2);
    return 1;
}

// Like the cancel handler below, but it clears only the drive-control action at the head of the
// creature's queue.
int CSWSMessage::HandlePlayerToServerInputAbortDriveControl(CSWSPlayer* pPlayer)
{
    if (MessageReadOverflow(1))
        return 0;

    if (MessageReadUnderflow(1))
        return 0;

    CGameObject* pObject = pPlayer->GetGameObject();
    if (pObject == 0)
        return 0;

    CSWSCreature* pCreature = pObject->AsSWSCreature();
    if (pCreature != 0 && pCreature->m_bCommandable == 1)
    {
        CExoLinkedListNode* pHead = pCreature->m_actionList.m_pInternal->m_pHead;
        if (pHead != 0)
        {
            CSWSObjectActionNode* pAction = static_cast<CSWSObjectActionNode*>(pHead->m_pData);
            if (pAction != 0 && pAction->m_nActionId == AIACTION_DRIVE) {
                int bCheckMoveToRun = 0;
                memcpy(&pAction->m_args.m_bCheckMoveToRun, &bCheckMoveToRun, sizeof(bCheckMoveToRun));
            }
        }
    }

    return 1;
}

int CSWSMessage::HandlePlayerToServerInputCancelGuiTimingEvent(CSWSPlayer* pPlayer)
{
    CGameObject* pObject = pPlayer->GetGameObject();
    if (pObject == 0)
        return 0;

    CSWSCreature* pCreature = pObject->AsSWSCreature();
    if (pCreature != 0 && pCreature->m_bCommandable == 1)
        pCreature->ClearAllActions(1);

    return 1;
}

// Handles a walk-to-waypoint drive command. It reads a waypoint id, a point, a client path id and
// flags, then walks the creature along its pathfind info.
int CSWSMessage::HandlePlayerToServerInputWalkToWaypoint(CSWSPlayer* pPlayer)
{
    int nResult = 0;

    unsigned long long nWaypointId = ReadOBJECTIDServer();
    float fX = ReadFLOAT(1.0f, 32);
    float fY = ReadFLOAT(1.0f, 32);
    float fZ = ReadFLOAT(1.0f, 32);
    int nClientPathId = ReadBYTE(8);
    int bFlag1 = ReadBOOL();
    int bFlag2 = ReadBOOL();
    unsigned char nGoalWithinReach = ReadBYTE(8);
    unsigned long long nTargetId = ReadOBJECTIDServer();

    if (MessageReadOverflow(1))
        return nResult;
    if (MessageReadUnderflow(1))
        return nResult;

    CSWSObject* pObject = pPlayer->GetGameObject();
    CGameObject* pSecond = pPlayer->GetGameObject();
    if (pObject == 0 || pSecond == 0)
        return nResult;
    if (pObject->GetArea() == 0)
        return nResult;

    CSWSCreature* pWaypointCreature = pPlayer->GetGameObject()->AsSWSCreature();
    if (pWaypointCreature != 0)
    {
        if (pPlayer->GetGameObject()->AsSWSCreature()->m_inTransit != 0)
            return nResult;

        CPathfindInformation* pPathfind = pPlayer->GetGameObject()->AsSWSCreature()->m_pPathfindInfo;
        Vector vDest;
        unsigned long long oidDestArea;
        if (pPathfind->m_bPointsReversed != 0)
        {
            vDest = Vector(pPathfind->m_vStartPoint.x, pPathfind->m_vStartPoint.y, pPathfind->m_vStartPoint.z);
            oidDestArea = pPathfind->m_oidStartArea;
        }
        else
        {
            vDest = Vector(pPathfind->m_goal.m_vPoint.x, pPathfind->m_goal.m_vPoint.y, pPathfind->m_goal.m_vPoint.z);
            oidDestArea = pPathfind->m_oidGoalArea;
        }

        Vector vDelta = Vector(fX, fY, fZ) - vDest;
        if (oidDestArea == nWaypointId && dot(vDelta, vDelta) < 0.01f)
        {
            pPathfind->m_nClientPathId = nClientPathId;
            return 1;
        }

        pPathfind->ResetAtEndOfPath();
        if (nGoalWithinReach == 1)
            pPathfind->m_bGoalWithinReach = nGoalWithinReach;
    }

    CSWSCreature* pCombat = pObject->AsSWSCreature();
    if (pCombat != 0)
    {
        CSWSCreature* pNear = pObject->AsSWSCreature();
        Vector vDeltaNear = pNear->m_position - Vector(fX, fY, fZ);
        if (vDeltaNear.x * vDeltaNear.x + vDeltaNear.y * vDeltaNear.y + vDeltaNear.z * vDeltaNear.z < 2.25f
            && pNear->m_nAIStateAction == 2)
        {
            unsigned long long nCombatTargetId = pNear->m_oidAIStateTarget;
            Vector vCross;
            Vector vPointDir;
            Vector vTargetDir;
            CGameObject* pTargetObject = g_pAppManager->m_pServerExoApp->GetGameObject(nCombatTargetId);
            if (pTargetObject == 0)
                return 1;
            if (pTargetObject->AsSWSObject() == 0)
                return 1;
            CSWSObject* pTarget = pTargetObject->AsSWSObject();
            if (pTarget == 0)
                return 1;

            pNear->m_pCombatRound->SetRoundPaused(1, pNear->m_objectId);
            pNear->m_pCombatRound->SetPauseTimer(500, 0);

            vTargetDir = normalize(pTarget->m_position - pNear->m_position);
            vPointDir = normalize(Vector(fX, fY, fZ) - pNear->m_position);
            vPointDir.z = vTargetDir.z;
            float fDot = vTargetDir.x * vPointDir.x + vTargetDir.y * vPointDir.y + vTargetDir.z * vPointDir.z;
            if (fDot >= 0.707f)
                pNear->DoCombatStep(2, 500, nCombatTargetId);
            else if (fDot <= -0.707f)
                pNear->DoCombatStep(3, 500, nCombatTargetId);
            else
            {
                vCross = cross(vTargetDir, vPointDir);
                if (vCross.z >= 0.0f)
                    pNear->DoCombatStep(4, 500, nCombatTargetId);
                else
                    pNear->DoCombatStep(5, 500, nCombatTargetId);
            }
            return 1;
        }
    }

    CSWSCreature* pCommandable = pObject->AsSWSCreature();
    if (pCommandable != 0 && pCommandable->m_bCommandable == 1)
    {
        pCommandable->ComputeAIState();
        unsigned char nAction = pCommandable->m_nAIStateAction;
        pObject->AsSWSCreature()->SetCombatMode(CSWSCreature::CREATURE_COMBAT_MODE_NONE, 1);
        pObject->AsSWSCreature()->m_pCombatRound->ClearAllSpecialAttacks();
        pObject->AsSWSCreature()->ActionManager(8);
        pObject->AsSWSCreature()->AddMoveToPointAction(
            (nAction != 1) ? static_cast<unsigned short>(ACTION_GROUP_NEW) : static_cast<unsigned short>(ACTION_GROUP_PREVIOUS),
            Vector(fX, fY, fZ),
            nWaypointId,
            nTargetId,
            bFlag1,
            0.0f,
            0.0f,
            bFlag2,
            nClientPathId,
            0,
            nGoalWithinReach,
            0,
            0,
            Vector(),
            0,
            0,
            0);
    }
    return 1;
}

// Walks the party lead to the point, as the group twin of the walk-to-waypoint handler; every value
// arrives as a parameter instead of being read off the wire.
int CSWSMessage::HandlePlayerToServerGroupInputWalkToWaypoint(CSWSPlayer* pPlayer,
    CSWSCreature* pCreature, unsigned long long nId, float fX, float fY, float fZ,
    unsigned char bFlag, int a, int b, unsigned long long c)
{
    K2_UNUSED(pPlayer);
    if (pCreature != 0)
    {
        CPathfindInformation* pPathfind = pCreature->m_pPathfindInfo;
        Vector vDest;
        unsigned long long oidDestArea;
        if (pPathfind->m_bPointsReversed != 0)
        {
            vDest = Vector(pPathfind->m_vStartPoint.x, pPathfind->m_vStartPoint.y, pPathfind->m_vStartPoint.z);
            oidDestArea = pPathfind->m_oidStartArea;
        }
        else
        {
            vDest = Vector(pPathfind->m_goal.m_vPoint.x, pPathfind->m_goal.m_vPoint.y, pPathfind->m_goal.m_vPoint.z);
            oidDestArea = pPathfind->m_oidGoalArea;
        }

        Vector vDelta = Vector(fX, fY, fZ) - vDest;
        if (oidDestArea == nId && dot(vDelta, vDelta) < 0.01f)
            pPathfind->m_nClientPathId = bFlag;

    }

    float fPending = 2.0f;

    if (pCreature != 0)
    {
        Vector vPoint(fX, fY, fZ);

        Vector vDeltaNear = pCreature->m_position - vPoint;
        if (vDeltaNear.x * vDeltaNear.x + vDeltaNear.y * vDeltaNear.y + vDeltaNear.z * vDeltaNear.z
                < 2.25f
            && pCreature->m_nAIStateAction == 2)
        {
            unsigned long long nCombatTargetId = pCreature->m_oidAIStateTarget;
            Vector vCross;
            Vector vPointDir;
            Vector vTargetDir;
            CGameObject* pTargetObject = g_pAppManager->m_pServerExoApp->GetGameObject(nCombatTargetId);
            if (pTargetObject == 0)
                return 1;
            if (pTargetObject->AsSWSObject() == 0)
                return 1;
            CSWSObject* pTarget = pTargetObject->AsSWSObject();
            if (pTarget == 0)
                return 1;

            pCreature->m_pCombatRound->SetRoundPaused(1, pCreature->m_objectId);
            pCreature->m_pCombatRound->SetPauseTimer(500, 0);

            vTargetDir = normalize(pTarget->m_position - pCreature->m_position);
            vPointDir = normalize(vPoint - pCreature->m_position);
            vPointDir.z = vTargetDir.z;
            float fDot = vTargetDir.x * vPointDir.x + vTargetDir.y * vPointDir.y + vTargetDir.z * vPointDir.z;
            if (fDot >= 0.707f)
                pCreature->DoCombatStep(2, 500, nCombatTargetId);
            else if (fDot <= -0.707f)
                pCreature->DoCombatStep(3, 500, nCombatTargetId);
            else
            {
                vCross = cross(vTargetDir, vPointDir);
                if (vCross.z >= 0.0f)
                    pCreature->DoCombatStep(4, 500, nCombatTargetId);
                else
                    pCreature->DoCombatStep(5, 500, nCombatTargetId);
            }
        }
        else if (pCreature->m_bCommandable == 1)
        {
            pCreature->ClearAllActions(1);
            pCreature->ActionManager(8);
            pCreature->AddMoveToPointAction(ACTION_GROUP_NEW, Vector(fX, fY, fZ), nId, c, a,
                                            2.0f, 0.0f, b, static_cast<int>(bFlag),
                                            0, 0, 0, 0, Vector(), 0, 0, 0);
            pCreature->m_pPathfindInfo->ResetAtEndOfPath();
            pCreature->AddAction(AIACTION_CHECK_MOVE_TO_POINT_RADIUS, ACTION_GROUP_NEW,
                                 ACTION_PARAM_FLOAT, &fX, ACTION_PARAM_FLOAT, &fY,
                                 ACTION_PARAM_FLOAT, &fZ, ACTION_PARAM_OBJECT, &nId,
                                 ACTION_PARAM_OBJECT, &c, ACTION_PARAM_INT, &a,
                                 ACTION_PARAM_FLOAT, &fPending);
        }
    }
    return 1;
}

// Client gold transfer; when the target is the "self" sentinel the drop position follows the
// amount. Note the creature may be uninitialized on the failure path, and TransferGold is called
// regardless.
int CSWSMessage::HandlePlayerToServerGoldMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    Vector vPosition;
#ifdef K2_FIX_ENGINE_BUGS
    CSWSCreature* pCreature = 0;
#else
    CSWSCreature* pCreature;
#endif
    CGameObject* pGameObject = pPlayer->GetGameObject();
    if (pGameObject != 0)
    {
        if (pGameObject->AsSWSCreature() != 0)
            pCreature = pGameObject->AsSWSCreature();
    }

    int bOverflow = MessageReadOverflow(1);
    if (nType != MSG_GOLD_TRANSFER || bOverflow)
        return 0;

    unsigned long long nObjectId = ReadOBJECTIDServer();
    int nGold = ReadINT(32);
    if (MessageReadOverflow(1))
        return 0;

    if (nObjectId == OBJECT_INVALID)
    {
        vPosition.x = ReadFLOAT(1.0f, 32);
        vPosition.y = ReadFLOAT(1.0f, 32);
        vPosition.z = ReadFLOAT(1.0f, 32);
    }
    if (MessageReadOverflow(1))
        return 0;
    if (MessageReadOverflow(1))
        return 0;
#ifdef K2_FIX_ENGINE_BUGS
    if (pCreature == 0)
        return 0;
#endif

    pCreature->TransferGold(nObjectId, vPosition, nGold);
    return 0;
}

int CSWSMessage::HandlePlayerToServerInputMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    CSWSCreature* pCreature = 0;
    CSWSCreatureStats* pStats = 0;
    CSWSObject* pObject = pPlayer->GetGameObject();
    if (pObject != 0)
    {
        pCreature = pObject->AsSWSCreature();
        if (pCreature != 0)
        {
            pStats = pCreature->m_pStats;
            if (pCreature->m_inTransit)
                pCreature = 0;
        }
    }

    if (MessageReadOverflow(1))
        return 0;

    switch (nType)
    {
        case MSG_INPUT_WALK_TO_WAYPOINT:
            return HandlePlayerToServerInputWalkToWaypoint(pPlayer);

        case MSG_INPUT_DRIVE_CONTROL:
            return HandlePlayerToServerInputDriveControl(pPlayer);

        case MSG_INPUT_ABORT_DRIVE_CONTROL:
            return HandlePlayerToServerInputAbortDriveControl(pPlayer);

        case MSG_INPUT_ATTACK:
        {
            unsigned long long oidTarget = ReadOBJECTIDServer();
            unsigned short nFeatId = ReadWORD(16);
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0)
                return 0;

#if !KOTOR1  // K1: no tagged-object choke point and no party-wide aggro relay
            // At the "darthnihilus" choke point, while that tagged object's local boolean is set,
            // the player refuses to attack anyone else. The target object is re-fetched through
            // GetGameObject before its variable table is consulted.
            unsigned long long oidTagged =
                g_pAppManager->m_pServerExoApp->GetModule()->FindObjectByTagOrdinal(
                    CExoString("darthnihilus"), 0);
            if (oidTagged != OBJECT_INVALID && oidTarget == oidTagged)
            {
                CGameObject* pTarget = g_pAppManager->m_pServerExoApp->GetGameObject(oidTarget);
                if (pTarget != 0 && static_cast<CSWSObject*>(pTarget)->m_varTable.GetLocalBoolean(52) != 0)
                    return 0;
            }
#endif

            pCreature->AddAttackActions(oidTarget, nFeatId, 1, 0, 0, 0, 0, 1, SERVER_ANIMATION_ATTACK, 1500,
                                        1, 0, 0, 4, 0);

#if !KOTOR1
            // Relay aggro party-wide. When not in solo mode with 2+ members and the target is
            // itself a creature, every other member with no current attack target
            // (m_attemptedAttackTargetId is the invalid-object sentinel) is told to jump in.
            if (pCreature->m_bInParty)
            {
                CGameObject* pTarget = g_pAppManager->m_pServerExoApp->GetGameObject(oidTarget);
                int bTargetCreature = 0;
                if (pTarget != 0 && pTarget->AsSWSCreature() != 0)
                    bTargetCreature = 1;
                int nMembers = g_pAppManager->m_pClientExoApp->GetSWParty()->m_nCharacterCount;
                if (!g_pAppManager->m_pServerExoApp->GetPartyTable()->m_soloMode && bTargetCreature)
                {
                    for (int i = 1; i < nMembers; ++i)
                    {
                        CSWSCreature* pMember = g_pAppManager->m_pClientExoApp->GetSWParty()
                                                    ->GetCharacter(i)->GetServerCreature();
                        if (pMember->m_attemptedAttackTargetId == OBJECT_INVALID)
                        {
                            pMember->AddAttackActions(oidTarget, 0, 0, 0, 1, 1, 1, 1, SERVER_ANIMATION_ATTACK,
                                                      1500, 1, 0, 0, 4, 0);
                            pMember->m_oidPendingAttackTarget = oidTarget;
                        }
                    }
                }
            }
#endif
            if (pCreature->m_attemptedAttackTargetId != oidTarget)
                pCreature->m_oidPendingAttackTarget = oidTarget;
            return 1;
        }

        case MSG_INPUT_USE_FEAT:
        {
            unsigned short nFeat = ReadWORD(16);
            unsigned short nSubFeat = ReadWORD(16);
            unsigned long long oidTarget = ReadOBJECTIDServer();
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0 ||
                pCreature->GetArea() == 0)
                return 0;
            pCreature->UseFeat(nFeat, nSubFeat, oidTarget,
                               static_cast<CSWSArea*>(pCreature->GetArea())->m_objectId);
            return 1;
        }

        case MSG_INPUT_USE_SKILL:
        {
            unsigned char nSkill = ReadBYTE(8);
            unsigned char nSubSkill = ReadBYTE(8);
            unsigned long long oidTarget = ReadOBJECTIDServer();
            Vector vTarget;
            vTarget.x = ReadFLOAT(1.0f, 32);
            vTarget.y = ReadFLOAT(1.0f, 32);
            vTarget.z = ReadFLOAT(1.0f, 32);
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0)
                return 0;
            pCreature->UseSkill(nSkill, nSubSkill, oidTarget, vTarget,
                                static_cast<CSWSArea*>(pCreature->GetArea())->m_objectId,
                                OBJECT_INVALID, 0);
        }
            return 0;

        case MSG_INPUT_USE_ITEM:
        {
            Vector vTarget;
            unsigned long long oidItem = ReadOBJECTIDServer();
            unsigned char nProp = ReadBYTE(8);
            unsigned char nInvSlot = ReadBOOL() ? ReadBYTE(8) : 0;
            unsigned long long oidTarget = ReadBOOL() == 1 ? ReadOBJECTIDServer()
                                                           : CGameObjectArray::INVALIDOBJID;
            if (ReadBOOL() == 1)
            {
                vTarget.x = ReadFLOAT(1.0f, 32);
                vTarget.y = ReadFLOAT(1.0f, 32);
                vTarget.z = ReadFLOAT(1.0f, 32);
            }
            if (MessageReadOverflow(1) || MessageReadUnderflow(1))
                return 0;
            if (pCreature != 0)
            {
                unsigned long long oidArea = static_cast<CSWSArea*>(pCreature->GetArea())->m_objectId;
                if (!pCreature->m_bCombatState)
                    pCreature->ActionManager(1);
                if (!pCreature->UseItem(oidItem, nProp, nInvSlot, oidTarget, vTarget, oidArea, 1))
                    pCreature->SendFeedbackMessage(FEEDBACK_CANNOT_USE_ITEM, 0);
            }
            break;
        }

        case MSG_INPUT_GIVE_ITEM:
        {
            unsigned long long oidCreature = ReadOBJECTIDServer();
            unsigned long long oidItem = ReadOBJECTIDServer();
            unsigned long long oidPlaceable = ReadOBJECTIDServer();
            int nAmount = ReadINT(32);
            if (!MessageReadOverflow(1) && !MessageReadUnderflow(1))
            {
                CSWSCreature* pGiver =
                    g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(oidCreature);
                CSWSItem* pItem = g_pAppManager->m_pServerExoApp->GetItemByGameObjectID(oidItem);
                CSWSPlaceable* pPlaceable =
                    g_pAppManager->m_pServerExoApp->GetPlaceableByGameObjectID(oidPlaceable);
                if (pGiver != 0 && pItem != 0 && pPlaceable != 0)
                    pGiver->AddGiveItemActions(oidItem, oidPlaceable, nAmount, 0);
            }
            return 0;
        }

        case MSG_INPUT_TOGGLE_MODE:
        {
            unsigned char nMode = ReadBYTE(8);
            if (!MessageReadOverflow(1))
            {
                unsigned long long oidTarget K2_UNSET;
                if (nMode == CSWSCreature::TOGGLE_MODE_COUNTERSPELL)
                    oidTarget = ReadOBJECTIDServer();
                if (!MessageReadOverflow(1) && !MessageReadUnderflow(1) && pCreature != 0 &&
                    pCreature->m_bCommandable)
                {
                    if (nMode == CSWSCreature::TOGGLE_MODE_COUNTERSPELL)
                        pCreature->AddCounterSpellActions(oidTarget);
                    pCreature->ToggleMode(nMode);
                }
            }
            return 0;
        }

        case MSG_INPUT_EXAMINE:
        {
            unsigned long long oidTarget = ReadOBJECTIDServer();
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0)
                return 0;
            CGameObject* pTarget;
            if (g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(oidTarget, &pTarget) ==
                CGameObjectArray::SUCCESS)
            {
                switch (pTarget->m_objectType)
                {
                    case GAME_OBJECT_TYPE_CREATURE:
                        return SendServerToPlayerExamineGui_CreatureData(pPlayer, oidTarget);
                    case GAME_OBJECT_TYPE_ITEM:
                        pCreature->UseLoreOnItem(oidTarget);
                        return SendServerToPlayerExamineGui_ItemData(pPlayer, oidTarget);
                    case GAME_OBJECT_TYPE_PLACEABLE:
                        return SendServerToPlayerExamineGui_PlaceableData(pPlayer, oidTarget);
                    case GAME_OBJECT_TYPE_TRIGGER:
                    {
                        unsigned long long oidArea =
                            static_cast<CSWSArea*>(pCreature->GetArea())->m_objectId;
                        pCreature->UseSkill(SKILL_DEMOLITIONS, SUBSKILL_EXAMINETRAP, oidTarget, Vector(),
                                            oidArea,
                                            OBJECT_INVALID, 0);
                        return 1;
                    }
                    case GAME_OBJECT_TYPE_DOOR:
                        return SendServerToPlayerExamineGui_DoorData(pPlayer, oidTarget);
                    default:
                    {
                        CExoString sMsg("Feature not implemented: Examine unhandled for this object type.");
                        SendServerToPlayerChatMessage(5, OBJECT_INVALID, sMsg, pPlayer->m_nPlayerId, "");
                        break;
                    }
                }
            }
            return 1;
        }

        case MSG_INPUT_USE_OBJECT:
        {
            unsigned long long oidTarget = ReadOBJECTIDServer();
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0)
                return 0;
            if (pCreature != 0)
            {
                pCreature->ActionManager(2);
                pCreature->AddUseObjectAction(oidTarget);
                return 1;
            }
            return 0;
        }

        case MSG_INPUT_CHANGE_DOOR_STATE:
        {
            unsigned long long oidDoor = ReadOBJECTIDServer();
            unsigned short nActionId = ReadWORD(16);
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0)
                return 0;
            if (pCreature != 0)
            {
                pCreature->ActionManager(2);
                if (nActionId == SERVER_ANIMATION_OPEN)
                    pCreature->AddOpenDoorAction(oidDoor, 0);
                else
                    pCreature->AddCloseDoorAction(oidDoor, 0);
                return 1;
            }
            return 0;
        }

        case MSG_INPUT_UNLOCK_OBJECT:
        {
            unsigned long long oidTarget = ReadOBJECTIDServer();
            unsigned long long oidKey = ReadOBJECTIDServer();
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0 ||
                !pCreature->m_bCommandable)
                return 0;
            pCreature->ActionManager(2);
            CGameObject* pTarget;
            if (g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(oidTarget, &pTarget) ==
                CGameObjectArray::SUCCESS)
            {
                if (pTarget->AsSWSDoor() != 0 && pTarget->AsSWSDoor()->m_bLocked)
                    pCreature->AddUnlockObjectAction(oidTarget, oidKey, 0);
                if (pTarget->AsSWSPlaceable() != 0 && pTarget->AsSWSPlaceable()->m_bLocked)
#if KOTOR1  // K1 unlocks a placeable with no item
                    pCreature->AddUnlockObjectAction(oidTarget, OBJECT_INVALID, 0);
#else
                    pCreature->AddUnlockObjectAction(oidTarget, oidKey, 0);
#endif
            }
            return 1;
        }

        case MSG_INPUT_LOCK_OBJECT:
        {
            unsigned long long oidTarget = ReadOBJECTIDServer();
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0)
                return 0;
            pCreature->ActionManager(2);
            CGameObject* pTarget;
            if (g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(oidTarget, &pTarget) ==
                CGameObjectArray::SUCCESS)
            {
                if (pTarget->AsSWSDoor() != 0 && !pTarget->AsSWSDoor()->m_bLocked)
                    pCreature->AddLockObjectAction(oidTarget);
                if (pTarget->AsSWSPlaceable() != 0 && !pTarget->AsSWSPlaceable()->m_bLocked)
                    pCreature->AddLockObjectAction(oidTarget);
            }
            return 1;
        }

        case MSG_INPUT_PLAY_ANIMATION:
        {
            unsigned short nAnimationId = ReadWORD(16);
            unsigned long long oidTarget = ReadOBJECTIDServer();
            float fX = ReadFLOAT(1.0f, 32);
            float fY = ReadFLOAT(1.0f, 32);
            float fZ = ReadFLOAT(1.0f, 32);
            int nAnimation;
            int bLooping;
            float fSpeed = 1.0f;
            float fDuration = 0.0f;
            nAnimation = nAnimationId;
            bLooping = 1;
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0 ||
                !pCreature->m_bCommandable)
                return 0;

            // While the "window closed / HUD suppressed" flag (activity bit 3, the idle-action bit)
            // is set, the current action chain is dropped before queuing the move.
            if (pCreature->m_activityFlags & 8)
                pCreature->ClearAllActions(1);
            if (pCreature->m_objectId == oidTarget)
            {
                pCreature->AddActionToFront(AIACTION_PLAY_ANIMATION, ACTION_GROUP_NEW,
                                            ACTION_PARAM_INT, &nAnimation, ACTION_PARAM_FLOAT, &fSpeed,
                                            ACTION_PARAM_FLOAT, &fDuration, ACTION_PARAM_INT, &bLooping, 0,
                                            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
            }
            else
            {
                if (oidTarget != OBJECT_INVALID)
                    pCreature->AddAction(AIACTION_CHANGE_FACING_OBJECT, ACTION_GROUP_NEW,
                                         ACTION_PARAM_OBJECT, &oidTarget);
                else
                    pCreature->AddAction(AIACTION_CHANGE_FACING_POINT, ACTION_GROUP_NEW,
                                         ACTION_PARAM_FLOAT, &fX, ACTION_PARAM_FLOAT, &fY,
                                         ACTION_PARAM_FLOAT, &fZ);
                pCreature->AddAction(AIACTION_PLAY_ANIMATION, ACTION_GROUP_PREVIOUS,
                                     ACTION_PARAM_INT, &nAnimation, ACTION_PARAM_FLOAT, &fSpeed,
                                     ACTION_PARAM_FLOAT, &fDuration, ACTION_PARAM_INT, &bLooping);
            }
            return 1;
        }

        case MSG_INPUT_DIALOG:
        {
            if (pCreature == 0)
                return 0;
            int bPrivateConversation;
            int bPrivate;
            int bPlayHello;
            unsigned long long oidTarget = ReadOBJECTIDServer();
            unsigned long long oidOther = OBJECT_INVALID;
            pCreature->ActionManager(8);
            CExoString sDialog("");
            bPrivateConversation = 0;
            bPrivate = 1;
            bPlayHello = 0;
            if (!pCreature->m_aiLevel)
                g_pAppManager->m_pServerExoApp->GetServerAIMaster()->SetAILevel(pObject, 1);
            pObject->AddAction(AIACTION_DIALOG_OBJECT, ACTION_GROUP_NEW,
                               ACTION_PARAM_OBJECT, &oidTarget, ACTION_PARAM_STRING, &sDialog,
                               ACTION_PARAM_INT, &bPrivateConversation, ACTION_PARAM_INT, &bPrivate,
                               ACTION_PARAM_INT, &bPlayHello, ACTION_PARAM_OBJECT, &oidOther);
            return 1;
        }

        case MSG_INPUT_REST:
            if (pCreature != 0 && pCreature->m_bCommandable)
            {
                if (!pCreature->GetActivity(CSWSCreature::ACTIVITY_RESTING))
                    pCreature->Rest(0);
            }
            else
                pCreature->SendFeedbackMessage(FEEDBACK_REST_NOT_COMMANDABLE, 0);
            return 0;

        // Drain the legacy spell-memorize blocks.
        case MSG_INPUT_SPELL_MEMORIZE:
        {
            unsigned char nMulticlass = ReadBYTE(8);
            unsigned int nSpell = ReadDWORD(32);
            unsigned char nDomain = ReadBYTE(8);
            unsigned char nMetaMagic = ReadBYTE(8);
            unsigned char nReady = ReadBYTE(8);
            static_cast<void>(nMulticlass);
            static_cast<void>(nSpell);
            static_cast<void>(nDomain);
            static_cast<void>(nMetaMagic);
            static_cast<void>(nReady);
            if (MessageReadOverflow(1) || MessageReadUnderflow(1))
                return 0;
        }
            return 0;

        case MSG_INPUT_SPELL_UNMEMORIZE:
        {
            unsigned char nMulticlass = ReadBYTE(8);
            unsigned char nLevel = ReadBYTE(8);
            unsigned char nSlot = ReadBYTE(8);
            static_cast<void>(nMulticlass);
            static_cast<void>(nLevel);
            static_cast<void>(nSlot);
            if (MessageReadOverflow(1) || MessageReadUnderflow(1))
                return 0;
        }
            return 0;

        case MSG_INPUT_CAST_SPELL:
        {
            int bTargetLocation = 0;
            Vector vTarget;
            unsigned long long oidTarget = OBJECT_INVALID;
            unsigned int nSpellId = ReadDWORD(32);
            unsigned char nClassIndex = ReadBYTE(8);
            unsigned char nDomainLevel = ReadBYTE(8);
            unsigned char nMetaMagic = ReadBYTE(8);
            unsigned char nFlags = ReadBYTE(8);
            if (nFlags & 1)
                oidTarget = ReadOBJECTIDServer();
            if (nFlags & 2)
            {
                vTarget.x = ReadFLOAT(1.0f, 32);
                vTarget.y = ReadFLOAT(1.0f, 32);
                vTarget.z = ReadFLOAT(1.0f, 32);
                bTargetLocation = 1;
            }
            int bItemSpell = (nFlags & 4) != 0;
            if (MessageReadOverflow(1) || MessageReadUnderflow(1))
                return 0;
            if (pCreature != 0 && pStats != 0)
            {
                g_pRules->GetSpell(nSpellId);
                if (!bItemSpell &&
                    pStats->GetSpellUsesLeft(nSpellId, nClassIndex, nDomainLevel, nMetaMagic) > 0)
                {
                    if (pCreature->m_bCombatState != 1)
                        pCreature->ActionManager(1);
                    pCreature->AddCastSpellActions(nSpellId, nClassIndex, nDomainLevel, nMetaMagic,
                                                   bItemSpell, vTarget, oidTarget, 1, bTargetLocation, 1,
                                                   0, 0, 0, -1, 0xff, 0);
#if !KOTOR1
                    if (pCreature->m_bInParty)
                    {
                        CSWPartyTable* pPartyTable = g_pAppManager->m_pServerExoApp->GetPartyTable();
                        if (pPartyTable != 0 &&
                            (pPartyTable->m_forfeitConditions & FORFEIT_NO_FORCE_POWERS))
                        {
                            pPartyTable->m_forfeitViolations = FORFEIT_NO_FORCE_POWERS;
                            CSWSArea* pArea = static_cast<CSWSArea*>(pCreature->GetArea());
                            if (pArea != 0)
                            {
                                CScriptEvent* pEvent = new CScriptEvent;
                                pEvent->m_eventType = CSWSSCRIPTEVENT_EVENTTYPE_ON_USER_DEFINED_EVENT;
                                pEvent->SetInteger(0, USER_EVENT_FORFEIT_VIOLATED);
                                g_pAppManager->m_pServerExoApp->GetServerAIMaster()->AddEventDeltaTime(
                                    0, 0, pArea->m_objectId, pArea->m_objectId,
                                    CServerAIMaster::EVENT_SIGNAL_EVENT, pEvent);
                            }
                        }
                    }
#endif
                }
            }
            return 0;
        }

        case MSG_INPUT_CANCEL_GUI_TIMING_EVENT:
            return HandlePlayerToServerInputCancelGuiTimingEvent(pPlayer);

        case MSG_INPUT_CAST_SPELL_LIKE_ABILITY:
        {
            Vector vTarget;
            unsigned long long oidTarget = OBJECT_INVALID;
            unsigned int nSpellId = ReadDWORD(32);
            unsigned char nLevel = ReadBYTE(8);
            unsigned char nFlags = ReadBYTE(8);
            if (nFlags & 1)
                oidTarget = ReadOBJECTIDServer();
            if (nFlags & 2)
            {
                vTarget.x = ReadFLOAT(1.0f, 32);
                vTarget.y = ReadFLOAT(1.0f, 32);
                vTarget.z = ReadFLOAT(1.0f, 32);
            }
            if (MessageReadOverflow(1) || MessageReadUnderflow(1))
                return 0;
            if (pCreature != 0 && pStats != 0)
            {
                g_pRules->GetSpell(nSpellId);
                pCreature->ActionManager(1);
                if (oidTarget != CGameObjectArray::INVALIDOBJID)
                    pCreature->AddUseTalentOnObjectActions(0, nSpellId, oidTarget, 0xfe,
                                                           CGameObjectArray::INVALIDOBJID, -1, nLevel, 0);
                else
                    pCreature->AddUseTalentAtLocationActions(0, nSpellId, vTarget, 0xfe,
                                                             CGameObjectArray::INVALIDOBJID, -1, nLevel, 0);
            }
            return 0;
        }

        case MSG_INPUT_CANCEL_ACTION:
        {
            unsigned short nGroupId = ReadWORD(16);
            unsigned short nActionId = ReadWORD(16);
            if (!MessageReadOverflow(1))
            {
                if (pCreature != 0)
                    pCreature->CancelAction(nGroupId, nActionId);
            }
            return 0;
        }

        case MSG_INPUT_GET_OBJECT_DEBUG_INFO:
        {
            unsigned long long oidTarget = ReadOBJECTIDServer();
            if (!MessageReadOverflow(1))
            {
                CGameObject* pTarget = g_pAppManager->m_pServerExoApp->GetGameObject(oidTarget);
                if (pTarget != 0)
                {
                    switch (pTarget->m_objectType)
                    {
                        case GAME_OBJECT_TYPE_CREATURE:
                            SendServerToPlayerDebugInfo_Creature(pPlayer, oidTarget);
                            break;
                        case GAME_OBJECT_TYPE_ITEM:
                            SendServerToPlayerDebugInfo_Item(pPlayer, oidTarget);
                            break;
                        case GAME_OBJECT_TYPE_PLACEABLE:
                            SendServerToPlayerDebugInfo_Placeable(pPlayer, oidTarget);
                            break;
                        case GAME_OBJECT_TYPE_AREA:
                            SendServerToPlayerDebugInfo_Area(pPlayer, oidTarget);
                            break;
                        default:
                            return 0;
                    }
                }
            }
            return 0;
        }

        // Merge one stack into another, possibly out of an open container.
        case MSG_INPUT_MERGE_ITEM:
        {
            int bCanMerge = 0;
            CSWSItem* pContainerItem = 0;
            CSWSItem* pMergeItem;
            unsigned long long oidItem = ReadOBJECTIDServer();
            unsigned long long oidMergeItem = ReadOBJECTIDServer();
            if (MessageReadOverflow(1))
                return 0;
            if (pCreature == 0 || !pCreature->m_bCommandable)
                break;
            CSWSItem* pItem = g_pAppManager->m_pServerExoApp->GetItemByGameObjectID(oidItem);
            pMergeItem = g_pAppManager->m_pServerExoApp->GetItemByGameObjectID(oidMergeItem);
            if (pItem == 0 || pMergeItem == 0)
                return 0;
            if (pItem->m_possessorId == pMergeItem->m_possessorId &&
                pCreature->m_objectId == pMergeItem->m_possessorId)
                bCanMerge = 1;
            if (pMergeItem->m_possessorId == pCreature->m_objectId)
            {
                bCanMerge = 1;
            }
            else
            {
                pContainerItem =
                    g_pAppManager->m_pServerExoApp->GetItemByGameObjectID(pMergeItem->m_possessorId);
                if (pContainerItem != 0 && pContainerItem->m_possessorId == pCreature->m_objectId)
                    bCanMerge = 1;
            }
            if (pPlayer->m_pContainerGUI->m_objectId == pMergeItem->m_possessorId &&
                pItem->m_possessorId == pCreature->m_objectId)
            {
                if (pContainerItem != 0)
                {
                    if (pContainerItem->m_objectId != pMergeItem->m_possessorId)
                        bCanMerge = 1;
                }
                else
                {
                    CSWSPlaceable* pPlaceable = g_pAppManager->m_pServerExoApp->GetPlaceableByGameObjectID(
                        pMergeItem->m_possessorId);
                    if (pPlaceable != 0)
                    {
                        pPlaceable->RemoveItem(pMergeItem);
                        if (!pCreature->GetItemRepository(1)->AddItem(&pMergeItem, 0, 0, 1))
                            pPlaceable->m_pItemRepository->AddItem(&pMergeItem, 0, 0, 1);
                        else
                        {
                            pMergeItem->SetPossessor(pCreature->m_objectId, 1, 0, OBJECT_INVALID);
                            bCanMerge = 1;
                        }
                    }
                }
            }
            if (bCanMerge != 1)
                return 0;
            pCreature->MergeItem(pItem, pMergeItem);
            pItem->SetPossessor(pCreature->m_objectId, 1, 0, OBJECT_INVALID);
            return 0;
        }

        case MSG_INPUT_SPLIT_ITEM:
        {
            unsigned long long oidItem = ReadOBJECTIDServer();
            unsigned short nCount = ReadWORD(16);
            if (!MessageReadOverflow(1) && pCreature != 0 && pCreature->m_bCommandable)
            {
                CSWSItem* pItem = g_pAppManager->m_pServerExoApp->GetItemByGameObjectID(oidItem);
                if (pItem != 0)
                    pCreature->SplitItem(pItem, nCount);
            }
            return 0;
        }

        case MSG_INPUT_TOGGLE_PAUSE:
            if (pCreature != 0 && !pCreature->m_inTransit && pCreature->GetArea() != 0 &&
                g_pAppManager->m_pServerExoApp->GetServerInfo()->m_bPauseAndPlay)
                g_pAppManager->m_pServerExoApp->TogglePauseState(2);
            return 0;

        case MSG_INPUT_SET_PAUSE_REQUEST:
        {
            int bPause = ReadBOOL();
            if (!MessageReadOverflow(1) && !MessageReadUnderflow(1) &&
                (pCreature == 0 || !pCreature->m_inTransit))
                g_pAppManager->m_pServerExoApp->SetPauseState(2, bPause);
            return 0;
        }

        case MSG_INPUT_EXPORT_REQUEST:
            g_pAppManager->m_pServerExoApp->GetSWSMessage()->SendServerToPlayerModule_ExportReply(pPlayer);
            return 0;

        case MSG_INPUT_ALWAYS_RUN:
            ReadBOOL();
            if (!MessageReadOverflow(1))
                pPlayer->m_bInputModeReceived = 1;
            return 0;

        case MSG_INPUT_TURN_ON_SPOT:
        {
            Vector vOrientation;
            vOrientation.x = ReadFLOAT(1.0f, 32);
            vOrientation.y = ReadFLOAT(1.0f, 32);
            vOrientation.Normalize();
            if (!MessageReadOverflow(1))
            {
                CSWSObject* pControlled = pPlayer->GetGameObject();
                if (pControlled == 0)
                    return 0;
                {
                    int bDeadTemp = 0;
                    if (pControlled->AsSWSCreature() != 0)
                        bDeadTemp = pControlled->AsSWSCreature()->GetDeadTemp();
                    if (pControlled->m_bCommandable && pControlled->GetIsPCDying() != 1 &&
                        pControlled->GetDead() != 1 && bDeadTemp != 1 &&
                        (pCreature == 0 || !pCreature->m_inTransit))
                        pControlled->SetOrientation(vOrientation);
                }
            }
        }
            return 0;

        case MSG_INPUT_CANCEL_DISGUISE:
        {
            unsigned long long oidCreature = ReadOBJECTIDServer();
            if (MessageReadOverflow(1))
                return 0;
            CExoArrayList<CGameEffect*>* pEffects = 0;
            CSWSCreature* pTarget = g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(oidCreature);
            if (pTarget != 0 && !pTarget->m_inTransit)
                pEffects = &pTarget->m_effects;
            if (pEffects != 0)
            {
                for (int i = 0; i < pEffects->m_count; ++i)
                {
                    if ((*pEffects)[i]->m_subType == CSWSEffectListHandler::EFFECT_DISGUISE)
                    {
                        pTarget->RemoveEffectById((*pEffects)[i]->m_effectId);
                        break;
                    }
                }
            }
            return 0;
        }

#if !KOTOR1  // K1 has no door-saber / switch-weapons / stance input messages
        case MSG_INPUT_DOOR_SABER:
        {
            CGameObject* pTarget = 0;
            unsigned long long oidDoor = ReadOBJECTIDServer();
            if (MessageReadOverflow(1) || MessageReadUnderflow(1) || pCreature == 0 ||
                !pCreature->m_bCommandable)
                return 0;
            pCreature->ActionManager(2);
            if (g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(oidDoor, &pTarget) ==
                CGameObjectArray::SUCCESS)
            {
                CSWSDoor* pDoor = pTarget->AsSWSDoor();
                if (pDoor == 0)
                    return 0;
                if (pDoor->m_bLocked)
                    pCreature->AddDoorSaberAction(oidDoor);
            }
            return 1;
        }

        case MSG_INPUT_SWITCH_WEAPONS:
        {
            ReadOBJECTIDServer();
            int bInstant = ReadBOOL();
            if (MessageReadOverflow(1))
                return 0;
            if (MessageReadUnderflow(1))
                return 0;
            CSWSCreature* pSwitcher = pPlayer->GetGameObject()->AsSWSCreature();
            if (pSwitcher == 0)
                return 0;
            return pSwitcher->AddSwitchWeaponsAction(bInstant);
        }

        case MSG_INPUT_STANCE:
        {
            char nStance = ReadCHAR(8);
            unsigned long long oidTarget = ReadOBJECTIDServer();
            if (MessageReadOverflow(1) || MessageReadUnderflow(1))
                return 0;
            pCreature->AddStanceActions(nStance, oidTarget, 1, 0, 0, 0);
            return 1;
        }
#endif

        default:
            break;
    }
    return 0;
}

int CSWSMessage::HandlePlayerToServerInventoryMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    CGameObject* pGameObj = 0;
    if (MessageReadOverflow(1))
        return 0;

    switch (nType)
    {
        case MSG_INVENTORY_EQUIP:
        {
            unsigned long long nObjectId = ReadOBJECTIDServer();
            unsigned int nFlags = ReadDWORD(32);
            if (MessageReadOverflow(1))
                return 0;
            if (MessageReadUnderflow(1))
                return 0;

            CSWSObject* pObject;
#if KOTOR1  // K1 has no top-menu override character
            pObject = pPlayer->GetGameObject()->AsSWSCreature();
#else
            int nOverride = g_pAppManager->m_pClientExoApp->GetInGameGui()->GetTopMenuOverrideCharacter();
            if (nOverride == -1)
            {
                pObject = pPlayer->GetGameObject()->AsSWSCreature();
            }
            else
            {
                pObject = static_cast<CSWSObject*>(g_pAppManager->m_pServerExoApp->GetGameObject(
                    g_pAppManager->m_pServerExoApp->GetPartyTable()->GetNPCObject(nOverride, 0, 1)));
                if (pObject == 0)
                    return 0;
            }
#endif

#if KOTOR1  // K1 has no second weapon set; the slot mask is tested as sent
            unsigned int nEqFlags2 = nFlags;
#else
            unsigned int nEqFlags = (nFlags == MSG_SLOT_LEFT_WEAPON_2)
                                   ? MSG_SLOT_LEFT_WEAPON_2 | MSG_SLOT_LEFT_WEAPON
                                   : nFlags;
            unsigned int nEqFlags2 = (nEqFlags == MSG_SLOT_RIGHT_WEAPON_2)
                                    ? MSG_SLOT_RIGHT_WEAPON_2 | MSG_SLOT_RIGHT_WEAPON
                                    : nEqFlags;
#endif

            if (pObject != 0 &&
                g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(nObjectId, &pGameObj)
                == CGameObjectArray::SUCCESS)
            {
                if (pGameObj->AsSWSItem() != 0)
                {
                    CSWBaseItem* pBase = g_pRules->GetBaseItem(pGameObj->AsSWSItem()->m_baseItem);
                    if ((pBase->m_nEquipableSlots & nEqFlags2) != 0)
                    {
                        pObject->ClearAllActions(1);
                        static_cast<CSWSCreature*>(pObject)->m_pCombatRound->RemoveAllActions();
#if KOTOR1  // K1 queues the equip behind the creature's actions, not in front
                        static_cast<CSWSCreature*>(pObject)->AddEquipItemActions(pGameObj->AsSWSItem(), nFlags, 0, 1, 0, 1, 0);
#else
                        static_cast<CSWSCreature*>(pObject)->AddEquipItemActions(pGameObj->AsSWSItem(), nFlags, 1, 1, 0, 1, 0, 0);
#endif

                        // Same combat-round/attack tail as UNEQUIP; the projectile id means no
                        // attack follows.
                        unsigned long long nTargetId = static_cast<CSWSCreature*>(pObject)->m_pCombatRound->m_oidAttackTarget;
                        if (nTargetId != OBJECT_INVALID)
#if KOTOR1  // K1 re-queues the attack without the commandable/pacified re-check
                            static_cast<CSWSCreature*>(pObject)->AddAttackActions(nTargetId, 0,
                                0, 0, 0, 0, 0, 1, SERVER_ANIMATION_ATTACK, 1500, 1, 0, 0, 4, 0);
#else
                            static_cast<CSWSCreature*>(pObject)->AddAttackActions(nTargetId, 0,
                                0, 0, 0, 0, 1, 1, SERVER_ANIMATION_ATTACK, 1500, 1, 0, 0, 4, 0);
#endif
                        return 1;
                    }
                }
            }

            CSWSMessage* pSWS = g_pAppManager->m_pServerExoApp->GetSWSMessage();
            pSWS->SendServerToPlayerInventory_EquipCancel(pPlayer->m_nPlayerId, nObjectId, nFlags);
            return 0;
        }

        case MSG_INVENTORY_EQUIP_CANCEL:
        case MSG_INVENTORY_DROP_CANCEL:
        case MSG_INVENTORY_PICKUP_CANCEL:
        case MSG_INVENTORY_UNEQUIP_CANCEL:
        case 9:
        case 10:
            return 0;

        case MSG_INVENTORY_DROP:
        {
            unsigned long long nObjectId = ReadOBJECTIDServer();
            float fX = ReadFLOAT(1.0f, 32);
            float fY = ReadFLOAT(1.0f, 32);
            float fZ = ReadFLOAT(1.0f, 32);
            if (MessageReadOverflow(1))
                return 0;
            if (MessageReadUnderflow(1))
                return 0;

            Vector vPos;
            vPos.x = fX;
            vPos.y = fY;
            vPos.z = fZ + 0.1f;

            CSWSCreature* pCreature = pPlayer->GetGameObject()->AsSWSCreature();
            if (pCreature != 0)
            {
                pCreature->ActionManager(2);
                pCreature->AddDropItemActions(nObjectId, vPos, 0);
            }
            else
            {
                CSWSMessage* pSWS = g_pAppManager->m_pServerExoApp->GetSWSMessage();
                pSWS->SendServerToPlayerInventory_DropCancel(pPlayer->m_nPlayerId, nObjectId);
                return 0;
            }
            return 1;
        }

        case MSG_INVENTORY_PICKUP:
        {
            unsigned long long nObjectId = ReadOBJECTIDServer();
            unsigned long long nContainerId = ReadOBJECTIDServer();
            unsigned char nUnknown = ReadBYTE(8);
            if (MessageReadOverflow(1))
                return 0;
            if (MessageReadUnderflow(1))
                return 0;

            CSWSCreature* pCreature = pPlayer->GetGameObject()->AsSWSCreature();
            if (pCreature != 0)
            {
                pCreature->ActionManager(2);
                pCreature->AddPickUpItemActions(nObjectId, nContainerId, nUnknown);
            }
            else
            {
                CSWSMessage* pSWS = g_pAppManager->m_pServerExoApp->GetSWSMessage();
                pSWS->SendServerToPlayerInventory_PickupCancel(pPlayer->m_nPlayerId, nObjectId);
                return 0;
            }
            return 1;
        }

        case MSG_INVENTORY_UNEQUIP:
        {
            unsigned long long nObjectId = ReadOBJECTIDServer();
            unsigned long long nContainerId = ReadOBJECTIDServer();
            if (MessageReadOverflow(1))
                return 0;
            if (MessageReadUnderflow(1))
                return 0;

            CSWSObject* pObject;
#if KOTOR1  // K1 has no top-menu override character
            pObject = pPlayer->GetGameObject()->AsSWSCreature();
#else
            int nOverride = g_pAppManager->m_pClientExoApp->GetInGameGui()->GetTopMenuOverrideCharacter();
            if (nOverride == -1)
            {
                pObject = pPlayer->GetGameObject()->AsSWSCreature();
            }
            else
            {
                pObject = static_cast<CSWSObject*>(g_pAppManager->m_pServerExoApp->GetGameObject(
                    g_pAppManager->m_pServerExoApp->GetPartyTable()->GetNPCObject(nOverride, 0, 1)));
                if (pObject == 0)
                    return 0;
            }
#endif

            if (pObject != 0
                && g_pAppManager->m_pServerExoApp->GetObjectArray()->GetGameObject(nObjectId, &pGameObj)
                    == CGameObjectArray::SUCCESS
                && pGameObj->AsSWSItem() != 0)
            {
                pObject->ClearAllActions(1);
                static_cast<CSWSCreature*>(pObject)->m_pCombatRound->RemoveAllActions();
#if KOTOR1  // K1 queues the unequip behind the creature's actions, not in front
                static_cast<CSWSCreature*>(pObject)->AddUnequipActions(pGameObj->AsSWSItem(), nContainerId, 0, 1, 0);
#else
                static_cast<CSWSCreature*>(pObject)->AddUnequipActions(pGameObj->AsSWSItem(), nContainerId, 1, 1, 0, 0, 0);
#endif

                // Same combat-round/attack tail as EQUIP; an invalid projectile id means no attack.
                unsigned long long nTargetId = static_cast<CSWSCreature*>(pObject)->m_pCombatRound->m_oidAttackTarget;
                if (nTargetId != OBJECT_INVALID)
#if KOTOR1
                    static_cast<CSWSCreature*>(pObject)->AddAttackActions(nTargetId, 0,
                        0, 0, 0, 0, 0, 1, SERVER_ANIMATION_ATTACK, 1500, 1, 0, 0, 4, 0);
#else
                    static_cast<CSWSCreature*>(pObject)->AddAttackActions(nTargetId, 0,
                        0, 0, 0, 0, 1, 1, SERVER_ANIMATION_ATTACK, 1500, 1, 0, 0, 4, 0);
#endif
                return 1;
            }

            CSWSMessage* pSWS = g_pAppManager->m_pServerExoApp->GetSWSMessage();
            pSWS->SendServerToPlayerInventory_UnequipCancel(pPlayer->m_nPlayerId, nObjectId);
            return 0;
        }

        case MSG_INVENTORY_EQUIP_TOGGLE:
        {
            int i;
            unsigned long long nObjectId = ReadOBJECTIDServer();
            int bReadExtra = ReadBOOL();
            if (MessageReadOverflow(1))
                return 0;

            unsigned long long nTargetId;
            if (bReadExtra)
                nTargetId = ReadOBJECTIDServer();
            else
                nTargetId = CGameObjectArray::INVALIDOBJID;

            if (MessageReadOverflow(1))
                return 0;
            if (MessageReadUnderflow(1))
                return 0;

            CSWSCreature* pCreature = pPlayer->GetGameObject()->AsSWSCreature();
            if (pCreature == 0)
                return 0;

            CSWInventory* pInventory = pCreature->m_pInventory;
            if (pInventory == 0)
                return 0;

            CSWSItem* pSrcItem = static_cast<CSWSItem*>(g_pAppManager->m_pServerExoApp->GetItemByGameObjectID(nObjectId));
            // Resolved even when the target id is invalid, which just yields null.
            CSWSItem* pDstItem = static_cast<CSWSItem*>(g_pAppManager->m_pServerExoApp->GetItemByGameObjectID(nTargetId));

            int bSrcInInventory = 0;
            if (pSrcItem != 0 && pInventory->GetItemInInventory(pSrcItem))
            {
                CSWBaseItem* pSrcBase = g_pRules->GetBaseItem(pSrcItem->m_baseItem);
                if (pSrcBase != 0)
                {
#if KOTOR1  // K1 has 14 equipment slots
                    for (i = 0; i < 14; i++)
#else
                    for (i = 0; i < 16; i++)
#endif
                    {
                        unsigned int nSlotBit = 1 << i;
                        if ((pSrcBase->m_nEquipableSlots & nSlotBit) != 0
                            && pInventory->GetSlotFromItem(pSrcItem) == nSlotBit
                            && (nTargetId == CGameObjectArray::INVALIDOBJID
                                || pInventory->GetSlotFromItem(pSrcItem) == MSG_SLOT_RIGHT_WEAPON))
                        {
                            bSrcInInventory = 1;
                        }
                    }
                }
            }

            // With no destination target there is nothing to check, so the flag starts set.
            int bDstInInventory = (nTargetId == CGameObjectArray::INVALIDOBJID) ? 1 : 0;
            if (!bDstInInventory && pInventory->GetItemInInventory(pDstItem))
            {
                CSWBaseItem* pDstBase = g_pRules->GetBaseItem(pDstItem->m_baseItem);
                if (pDstBase != 0)
                {
#if KOTOR1
                    for (i = 0; i < 14; i++)
#else
                    for (i = 0; i < 16; i++)
#endif
                    {
                        unsigned int nSlotBit = 1 << i;
                        if ((pDstBase->m_nEquipableSlots & nSlotBit) != 0
                            && pInventory->GetSlotFromItem(pDstItem) == nSlotBit)
                        {
                            bDstInInventory = 1;
                        }
                    }
                }
            }

            if (pSrcItem == 0)
                return 0;

            if (!(pCreature->GetItemRepository(1)->GetItemInRepository(pSrcItem, 1)
                  || pInventory->GetItemInInventory(pSrcItem)))
                return 0;

            if (bSrcInInventory && bDstInInventory)
            {
                pCreature->AddUnequipActions(pSrcItem, CGameObjectArray::INVALIDOBJID, 1, 0, 0, 0, 0);
                if (pDstItem != 0)
                    pCreature->AddUnequipActions(pDstItem, CGameObjectArray::INVALIDOBJID, 1, 0, 0, 0, 0);
                return 1;
            }

            // When equipping the destination, the base item's m_nWeaponType capability byte forces
            // the second weapon slot ahead of the descending chain.
            if (pDstItem != 0
                && (pCreature->GetItemRepository(1)->GetItemInRepository(pDstItem, 1)
                    || pInventory->GetItemInInventory(pDstItem)))
            {
                if (g_pRules->GetBaseItem(pDstItem->m_baseItem)->m_nWeaponType)
                {
                    pCreature->AddEquipItemActions(pDstItem, MSG_SLOT_LEFT_WEAPON, 1, 0, 0, 1, 0,
                                                   0);
                }
                else
                {
                    CSWBaseItem* pDstBase2 = g_pRules->GetBaseItem(pDstItem->m_baseItem);
                    if (pDstBase2 == 0)
                        return 0;
#if KOTOR1
                    for (i = 0; i < 18; i++)
#else
                    for (i = 0; i < 20; i++)
#endif
                    {
                        if ((1 << i) & pDstBase2->m_nEquipableSlots)
                        {
                            pCreature->AddEquipItemActions(pDstItem, 1 << i, 1, 0, 0, 1, 0, 0);
                            break;
                        }
                    }
                }
            }

            // The exchange re-equips the source item here. It was already vetted above, so there is
            // no null guard.
            if (pCreature->GetItemRepository(1)->GetItemInRepository(pSrcItem, 1)
                || pInventory->GetItemInInventory(pSrcItem))
            {
                CSWBaseItem* pSrcBase1 = g_pRules->GetBaseItem(pSrcItem->m_baseItem);
                if (pSrcBase1 == 0)
                    return 0;
                unsigned int nEquipSlot = 0;
                if (g_pRules->GetBaseItem(pSrcItem->m_baseItem)->m_nWeaponType
                    && (pSrcBase1->m_nEquipableSlots & MSG_SLOT_RIGHT_WEAPON) != 0)
                    nEquipSlot = MSG_SLOT_RIGHT_WEAPON;
                else
                {
#if KOTOR1
                    for (i = 0; i < 18; i++)
#else
                    for (i = 0; i < 20; i++)
#endif
                    {
                        if ((1 << i) & pSrcBase1->m_nEquipableSlots)
                        {
                            nEquipSlot = 1 << i;
                            break;
                        }
                    }
                }
                if (nEquipSlot != 0)
                    pCreature->AddEquipItemActions(pSrcItem, nEquipSlot, 1, 0, 0, 1, 0, 0);
            }

            // Sweep the slots so no half-done swap is left behind; the armour and second-weapon
            // slots act as the staging area.
            if (pDstItem != 0)
            {
                CSWSItem* pRightWeapon = static_cast<CSWSItem*>(pInventory->GetItemInSlot(MSG_SLOT_RIGHT_WEAPON));
                CSWSItem* pLeftWeapon = static_cast<CSWSItem*>(pInventory->GetItemInSlot(MSG_SLOT_LEFT_WEAPON));

                if (pRightWeapon != 0 && pRightWeapon->m_objectId != pSrcItem->m_objectId)
                    pCreature->AddUnequipActions(pRightWeapon, CGameObjectArray::INVALIDOBJID, 1, 0, 0, 0, 0);
                if (pLeftWeapon != 0 && pLeftWeapon->m_objectId != pDstItem->m_objectId)
                    pCreature->AddUnequipActions(pLeftWeapon, CGameObjectArray::INVALIDOBJID, 1, 0, 0, 0, 0);
            }

            break;
        }

        case MSG_INVENTORY_USE: // RunScript "itemuse"
        {
            unsigned long long nObjectId = ReadOBJECTIDServer();
            if (MessageReadOverflow(1))
                return 0;
            if (MessageReadUnderflow(1))
                return 0;

            CExoString sScript("itemuse");
            g_pVirtualMachine->RunScript(&sScript, nObjectId, 1);
            return 0;
        }

        case MSG_INVENTORY_LEARN_SCROLL:
        {
            unsigned long long nObjectId = ReadOBJECTIDServer();
            if (MessageReadOverflow(1))
                return 0;
            if (MessageReadUnderflow(1))
                return 0;

            CSWSMessage* pSWS = g_pAppManager->m_pServerExoApp->GetSWSMessage();
            CSWSCreature* pCreature = pPlayer->GetGameObject()->AsSWSCreature();
            if (pCreature == 0)
                return 0;
            pCreature->LearnScroll(nObjectId);
            pSWS->SendServerToPlayerInventory_LearnScroll(pPlayer->m_nPlayerId, nObjectId,
                                                          MSG_INVENTORY_LEARNED_SCROLL);
            return 1;
        }

        default:
            return 0;
    }
    return 1;
}

// Character load/create handshake; every arm forwards to LoadCharacterStart or LoadCharacterFinish.
int CSWSMessage::HandlePlayerToServerLoginMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    g_pAppManager->m_pServerExoApp->GetModule();
    if (MessageReadOverflow(1))
        return 0;
    if (nType == MSG_LOGIN_SERVER_CHARACTER || nType == MSG_LOGIN_SERVER_CHARACTER_JOIN || nType == MSG_LOGIN_SERVER_CHARACTER_CREATE)
    {
        CResRef sResRef = ReadCResRef(16);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1) != 0)
            return 0;
        g_pAppManager->m_pServerExoApp->LoadCharacterStart(nType, pPlayer, sResRef, 0, 0);
        return 1;
    }
    else if (nType == MSG_LOGIN_IFO_CHARACTER)
    {
        if (MessageReadUnderflow(1) != 0 || MessageReadOverflow(1))
            return 0;
        if (pPlayer->m_saveListIndex != -1)
        {
            CServerExoApp* pServerExoApp = g_pAppManager->m_pServerExoApp;
            pServerExoApp->LoadCharacterStart(MSG_LOGIN_IFO_CHARACTER, pPlayer, CResRef(""), 0, 0);
        }
        else
            SendServerToPlayerLogin_NeedCharacter(pPlayer->m_nPlayerId);
        return 1;
    }
    else if (nType == MSG_LOGIN_LOCAL_CHARACTER || nType == MSG_LOGIN_LOCAL_CHARACTER_JOIN)
    {
        unsigned int nSize = ReadDWORD(32);
        void* pData = ReadVOIDPtr(nSize);
        if (MessageReadOverflow(1) || MessageReadUnderflow(1) != 0)
            return 0;
        CServerExoApp* pServerExoApp = g_pAppManager->m_pServerExoApp;
        pServerExoApp->LoadCharacterStart(nType, pPlayer, CResRef(""), pData, nSize);
        return 1;
    }
    else if (nType == MSG_LOGIN_CHARACTER_RESPONSE)
    {
        int bSuccess = ReadBOOL();
        if (MessageReadOverflow(1) || MessageReadUnderflow(1) != 0)
            return 0;
        g_pAppManager->m_pServerExoApp->LoadCharacterFinish(pPlayer, bSuccess);
        return 1;
    }
    return 0;
}

// Packet dispatcher over the header's major, minor and sub bytes.
int CSWSMessage::HandlePlayerToServerMessage(unsigned int nPlayerId, unsigned char* pMessage,
                                             unsigned int nMessageLength)
{
    CExoString sMessageType;
    unsigned char nMajor = pMessage[0];
    unsigned char nMinor = pMessage[1];
    unsigned char nSub = pMessage[2];
    int bOverflow;
    int nRet;
    CSWSPlayer* pPlayer;

    SetReadMessage(pMessage + 3, nMessageLength - 3, MSG_PLAYERID_ALL_CLIENTS, 1);
    bOverflow = MessageReadOverflow(1);
    if (bOverflow)
        return 0;
    if (nMajor != MSG_PLAYER_TO_SERVER)
        return 0;

    pPlayer = static_cast<CSWSPlayer*>(g_pAppManager->m_pServerExoApp->GetClientObjectByPlayerId(nPlayerId, 1));
    if (pPlayer == 0)
        nRet = 1;
    else
    {
        sMessageType.Format(const_cast<char*>("unknown Major (0x%.2X)"), nMinor);
        nRet = 0;
        switch (nMinor - 1)
        {
            case MSG_MAJOR_SERVER_STATUS - 1:
                sMessageType = "ServerStatus";
                nRet = HandlePlayerToServerServerStatusMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_LOGIN - 1:
                sMessageType = "Login";
                nRet = HandlePlayerToServerLoginMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_MODULE - 1:
                sMessageType = "Module";
                nRet = HandlePlayerToServerModuleMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_INPUT - 1:
                sMessageType = "Input";
                nRet = HandlePlayerToServerInputMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_GOLD - 1:
                sMessageType = "Gold";
                HandlePlayerToServerGoldMessage(pPlayer, nSub);
                nRet = 0;
                break;
            case MSG_MAJOR_CHAT - 1:
                sMessageType = "Chat";
                nRet = HandlePlayerToServerChatMessage(pPlayer, nSub);
                break;
            case 10: // major 11
                sMessageType = "Chat";
                nRet = 1;
                break;
            case MSG_MAJOR_INVENTORY - 1:
                sMessageType = "Inventory";
                nRet = HandlePlayerToServerInventoryMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_GUI_INVENTORY - 1:
                sMessageType = "GuiInventory";
                nRet = HandlePlayerToServerGuiInventoryMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_GUI_CONTAINER - 1:
                sMessageType = "GuiContainer";
                nRet = HandlePlayerToServerGuiContainerMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_PARTY - 1:
                sMessageType = "Party";
                nRet = HandlePlayerToServerParty(pPlayer, nSub);
                break;
            case MSG_MAJOR_CHEAT - 1:
                sMessageType = "Cheat";
                nRet = HandlePlayerToServerCheatMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_CHAR_LIST - 1:
                sMessageType = "CharList";
                nRet = HandlePlayerToServerCharListMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_DIALOG - 1:
                sMessageType = "Dialog";
                nRet = HandlePlayerToServerDialogMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_GUI_CHARACTER_SHEET - 1:
                sMessageType = "GuiCharacterSheet";
                nRet = HandlePlayerToServerCharacterSheetMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_AREA - 1:
                sMessageType = "Area";
                nRet = HandlePlayerToServerAreaMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_QUICK_CHAT - 1:
                sMessageType = "QuickChat";
                nRet = HandlePlayerToServerQuickChatMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_LEVEL_UP - 1:
                sMessageType = "LevelUp";
                nRet = HandlePlayerToServerLevelUpMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_JOURNAL - 1:
                sMessageType = "Journal";
                nRet = HandlePlayerToServerJournalMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_GUI_QUICKBAR - 1:
                sMessageType = "GuiQuickbar";
                nRet = 1;
                break;
            case MSG_MAJOR_MAP_PIN - 1:
                sMessageType = "MapPin";
                nRet = HandlePlayerToServerMapPinMessage(pPlayer, nSub);
                break;
            case MSG_MAJOR_GAME_OBJECT_UPDATE - 1:
                sMessageType = "GameObjUpdate";
                nRet = HandlePlayerToServerGameObjectUpdate(pPlayer, nSub);
                break;
            case MSG_MAJOR_DEATH - 1:
                sMessageType = "Death";
                HandlePlayerToServerPlayerDeath(pPlayer, nSub);
                nRet = 1;
                break;
            case MSG_MAJOR_CHARACTER_DOWNLOAD - 1:
                sMessageType = "Character_Download";
                nRet = HandlePlayerToServerCharacterDownload(pPlayer, nSub);
                break;
            case MSG_MAJOR_SHUTDOWN_SERVER - 1:
                sMessageType = "ShutDownServer";
                nRet = HandlePlayerToServerShutDownServer(pPlayer, nSub);
                break;
            case MSG_MAJOR_PLAY_MODULE_CHARACTER_LIST - 1:
                sMessageType = "PlayModuleCharacterList";
                nRet = HandlePlayerToServerPlayModuleCharacterList(pPlayer, nSub);
                break;
        }

        CExoString sOverflow;
        if (MessageReadOverflow(0))
            sOverflow.Format(const_cast<char*>("Server message OVERFLOW in %s (0x%.2X)\nFIX this or dream up something nasty to do to the person responsible!"), sMessageType.CStr(), nSub);
        if (MessageReadUnderflow(0))
            sOverflow.Format(const_cast<char*>("Server message UNDERFLOW in %s (0x%.2X)\nFIX this or dream up something nasty to do to the person responsible!"), sMessageType.CStr(), nSub);
    }
    return nRet;
}

int CSWSMessage::HandlePlayerToServerServerStatusMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    int bOverflow = MessageReadOverflow(1);
    if (nType || bOverflow)
        return 0;

    return SendServerToPlayerServerStatus_Status(pPlayer->m_nPlayerId);
}

// Module sub-opcode dispatcher: 2 = DM, 4 = save, 5 = load, 7 = run.
int CSWSMessage::HandlePlayerToServerModuleMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    CExoString sSaveGameName;
    CExoString sModuleName;
    CExoString sModuleName2;
    unsigned int nSaveGameNameLength;

    if (MessageReadOverflow(1))
        return 0;

    switch (nType)
    {
        case MSG_MODULE_LOADED:
            if (pPlayer->m_connectionState != 1)
                return 1;
            if (g_pAppManager->m_pServerExoApp->GetServerMode() != 2)
                return 1;
            pPlayer->m_characterLoaded = 1;
            g_pAppManager->m_pServerExoApp->InitiateModuleForPlayer(pPlayer);
            return (SendServerToPlayerPlayerList_Add(CNetLayer::PLAYERID_ALL_PLAYERS, pPlayer) &
                    SendServerToPlayerPlayerList_All(pPlayer)) & 1;

        case MSG_MODULE_SAVE_GAME:
            nSaveGameNameLength = ReadDWORD(32);
            sSaveGameName = ReadCExoString(32);
            sModuleName2 = ReadCExoString(32);
            g_pAppManager->m_pServerExoApp->SetSaveGameName(sModuleName2);
            if (MessageReadUnderflow(1))
                return 0;
            if (!pPlayer->GetIsAllowedToSave())
                return 0;
            if (g_pAppManager->m_pServerExoApp->GetLoadingModule() == 1)
                return 0;
#if KOTOR1  // K1: the 4-argument SaveGame
            return g_pAppManager->m_pServerExoApp->SaveGame(nSaveGameNameLength, sSaveGameName, pPlayer, 0);
#else
            return g_pAppManager->m_pServerExoApp->SaveGame(nSaveGameNameLength, sSaveGameName, pPlayer, 0, 0);
#endif

        case MSG_MODULE_LOAD_GAME:
            nSaveGameNameLength = ReadDWORD(32);
            sSaveGameName = ReadCExoString(32);
            sModuleName = ReadCExoString(32);
            if (MessageReadUnderflow(1))
                return 0;
            if (!pPlayer->GetIsAllowedToSave())
                return 0;
            if (g_pAppManager->m_pServerExoApp->GetLoadingModule() == 1)
                return 0;
            g_pAppManager->m_pServerExoApp->SetLoadingModule(1);
            SendServerToPlayerModule_Loading(pPlayer);
            return g_pAppManager->m_pServerExoApp->LoadGame(nSaveGameNameLength, sSaveGameName, sModuleName, pPlayer);

        case MSG_MODULE_RUN_MODULE:
            if (MessageReadUnderflow(1))
                return 0;
            g_pAppManager->m_pServerExoApp->RunModule();
            return 1;

        default:
            return 0;
    }
}

int CSWSMessage::HandlePlayerToServerServerChatMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    K2_UNUSED(pPlayer); K2_UNUSED(nType);
    return 1;
}

// Party sub-opcode dispatcher; most arms send a CSWCCMessageData feedback message.
// K1 armv7 is still LEN (29 lines; not read since the decline arm's test order was fixed).
int CSWSMessage::HandlePlayerToServerParty(CSWSPlayer* pPlayer, unsigned char nType)
{
    int i;
    STR_RES strRes;
    CExoString sMemberName;
    int nResult = 0;
    CSWSCreature* pMember;
    CSWCCMessageData* pData;

    if (MessageReadOverflow(1) || pPlayer == 0)
        return nResult;

    switch (nType)
    {
    case MSG_PARTY_LIST_REQUEST:
    {
        if (pPlayer->GetGameObject() != 0)
        {
            CSWSCreature* pCreature = pPlayer->GetGameObject()->AsSWSCreature();
            CSWSFaction* pFaction = pCreature->GetFaction();
            SendServerToPlayerParty_List(pPlayer->m_nPlayerId, pFaction->m_members.m_count,
                                         pFaction->m_members.m_pArray, MSG_PARTY_LIST,
                                         pCreature->m_objectId);
        }
        else
        {
            SendServerToPlayerParty_List(pPlayer->m_nPlayerId, 0, 0, MSG_PARTY_LIST,
                                         OBJECT_INVALID);
        }
        return 1;
    }

    // The invitee ignores the invitation: a notice to each side on success, refusal otherwise.
    // GetClientObjectByObjectId's result is deliberately discarded.
    case MSG_PARTY_IGNORE_INVITATION:
    {
        unsigned long long nMemberId = ReadOBJECTIDServer();
        CSWSCreature* pCreature =
            g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nMemberId);
        CSWSPlayer* pClientObject =
            g_pAppManager->m_pServerExoApp->GetClientObjectByObjectId(nMemberId);
        K2_UNUSED(pClientObject);
        CSWSCreature* pSelfCreature = pPlayer->GetGameObject()->AsSWSCreature();
#ifdef K2_FIX_ENGINE_BUGS
        if (pSelfCreature == 0 || pCreature == 0)
            return 1;
#endif
        if (pSelfCreature != 0 && pSelfCreature->ReplyToInvitation(2, pCreature->m_objectId) == 1)
        {
            pData = new CSWCCMessageData;
            pData->SetObjectID(0, pCreature->m_objectId);
            pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_YOU_IGNORED_INVITATION, pData);

            pData = new CSWCCMessageData;
            pData->SetObjectID(0, pSelfCreature->m_objectId);
            pCreature->SendFeedbackMessage(FEEDBACK_PARTY_INVITATION_IGNORED, pData);
        }
        else
        {
            pData = new CSWCCMessageData;
            pData->SetObjectID(0, pSelfCreature->m_objectId);
            pCreature->SendFeedbackMessage(FEEDBACK_PARTY_INVITATION_EXPIRED, pData);
        }
        return 1;
    }

    // Leave party. The member id comes from the player; the wire id is consumed and discarded.
    // A server that blocks party changes refuses, otherwise the full RemoveMember fan-out.
    case MSG_PARTY_LEAVE:
    {
        unsigned long long nMemberId = ReadOBJECTIDServer();
        nMemberId = pPlayer->m_gameObjectId;
        CSWSCreature* pRemover =
            g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nMemberId);
#if !KOTOR1  // K1: no server-info party gate, always the faction path
        if (g_pAppManager->m_pServerExoApp->GetServerInfo()->m_bBlockPartyChanges == 1)
        {
            if (pRemover != 0)
            {
                new CSWCCMessageData;  // discarded
                pRemover->SendFeedbackMessage(FEEDBACK_PARTY_LEAVE_BLOCKED, 0);
            }
        }
        else
#endif
        {
            CSWSPlayer* pClientObject =
                g_pAppManager->m_pServerExoApp->GetClientObjectByObjectId(nMemberId);
            if (pRemover != 0 && pClientObject != 0)
            {
                CSWSFaction* pFaction = pRemover->GetFaction();
                if (pFaction != 0)
                {
                    pFaction->RemoveMember(nMemberId);
                    unsigned long long* paMembers = pFaction->m_members.m_pArray;
                    for (i = 0; i < pFaction->m_members.m_count; i++)
                    {
                        pMember = g_pAppManager->m_pServerExoApp
                                      ->GetCreatureByGameObjectID(paMembers[i]);
                        if (pMember != 0)
                        {
                            pData = new CSWCCMessageData;
                            pData->SetObjectID(0, nMemberId);
                            pMember->SendFeedbackMessage(FEEDBACK_PARTY_MEMBER_LEFT, pData);
                        }
                    }
                    CSWSCreature* pCreature = g_pAppManager->m_pServerExoApp
                                                  ->GetCreatureByGameObjectID(nMemberId);
                    if (pCreature != 0)
                        pCreature->SendFeedbackMessage(FEEDBACK_PARTY_YOU_LEFT, 0);
                }
            }
        }
        return 1;
    }

    // The invitee accepts; the "none" sentinel falls back to the pending inviter.
    // ReplyToInvitation(0) on self, then the inviter's faction is told.
    case MSG_PARTY_ACCEPT_INVITATION:
    {
        CSWSCreature* pSelfCreature = pPlayer->GetGameObject()->AsSWSCreature();
        if (pSelfCreature != 0)
        {
            unsigned long long nMemberId = ReadOBJECTIDServer();
            if (nMemberId == OBJECT_INVALID)
                nMemberId = pSelfCreature->m_oidInvitedToPartyBy;
            CSWSCreature* pCreature =
                g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nMemberId);
            if (pCreature != 0)
            {
                if (pSelfCreature->ReplyToInvitation(0, pCreature->m_objectId) == 1)
                {
                    unsigned long long* paMembers = pCreature->GetFaction()->m_members.m_pArray;
                    for (i = 0; i < pCreature->GetFaction()->m_members.m_count; i++)
                    {
                        pMember = g_pAppManager->m_pServerExoApp
                                      ->GetCreatureByGameObjectID(paMembers[i]);
                        if (pMember != 0)
                        {
                            pData = new CSWCCMessageData;
                            pData->SetObjectID(0, pSelfCreature->m_objectId);
                            pMember->SendFeedbackMessage(FEEDBACK_PARTY_JOINED, pData);
                        }
                    }
                }
                else
                {
                    pData = new CSWCCMessageData;
                    pData->SetObjectID(0, pCreature->m_objectId);
                    pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_INVITATION_EXPIRED, pData);
                }
            }
        }
        return 1;
    }

    // The invitee declines: a notice to each side on success, refusal otherwise.
    case MSG_PARTY_DECLINE_INVITATION:
    {
        unsigned long long nMemberId = ReadOBJECTIDServer();
        CSWSCreature* pCreature =
            g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nMemberId);
        CSWSCreature* pSelfCreature = pPlayer->GetGameObject()->AsSWSCreature();
        CSWSPlayer* pClientObject =
            g_pAppManager->m_pServerExoApp->GetClientObjectByObjectId(nMemberId);
        if (pClientObject != 0 && pCreature != 0 && pSelfCreature != 0)
        {
            if (pSelfCreature->ReplyToInvitation(1, pCreature->m_objectId) == 1)
            {
                pData = new CSWCCMessageData;
                pData->SetObjectID(0, pCreature->m_objectId);
                pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_YOU_REJECTED_INVITATION, pData);

                pData = new CSWCCMessageData;
                pData->SetObjectID(0, pSelfCreature->m_objectId);
                pCreature->SendFeedbackMessage(FEEDBACK_PARTY_INVITATION_REJECTED, pData);
            }
            else
            {
                pData = new CSWCCMessageData;
                pData->SetObjectID(0, pCreature->m_objectId);
                pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_INVITATION_EXPIRED, pData);
            }
        }
        return 1;
    }
    // A server that blocks party changes refuses, otherwise the full AttemptRemove flow (member
    // fan-out, the removal reply, and the m_bPassiveAttackBehaviour latch clear).
    case MSG_PARTY_KICK:
    {
        unsigned long long nMemberId = ReadOBJECTIDServer();
        CSWSCreature* pSelfCreature = pPlayer->GetGameObject()->AsSWSCreature();
#if !KOTOR1  // K1: no server-info party gate, always the faction path
        if (g_pAppManager->m_pServerExoApp->GetServerInfo()->m_bBlockPartyChanges == 1)
        {
            new CSWCCMessageData;  // discarded
            pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_KICK_BLOCKED, 0);
        }
        else
#endif
        {
            CSWSCreature* pCreature =
                g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nMemberId);
            CSWSPlayer* pClientObject =
                g_pAppManager->m_pServerExoApp->GetClientObjectByObjectId(nMemberId);
            CSWSFaction* pFaction = pSelfCreature->GetFaction();
            if (pSelfCreature != 0 && pCreature != 0 && pClientObject != 0 && pFaction != 0)
            {
                if (pFaction->AttemptRemove(nMemberId, pSelfCreature->m_objectId) == 1)
                {
                    unsigned long long* paMembers = pFaction->m_members.m_pArray;
                    for (i = 0; i < pFaction->m_members.m_count; i++)
                    {
                        pMember = g_pAppManager->m_pServerExoApp
                                      ->GetCreatureByGameObjectID(paMembers[i]);
                        if (pMember != 0)
                        {
                            pData = new CSWCCMessageData;
                            pData->SetObjectID(0, nMemberId);
                            pMember->SendFeedbackMessage(FEEDBACK_PARTY_MEMBER_KICKED, pData);
                        }
                    }
                    CSWSCreature* pResolved =
                        g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nMemberId);
                    if (pResolved != 0)
                        pResolved->SendFeedbackMessage(FEEDBACK_PARTY_KICKED_YOU, 0);
                }
                if (pCreature->m_bPassiveAttackBehaviour != 0)
                    pCreature->m_bPassiveAttackBehaviour = 0;
            }
        }
        return 1;
    }

    // Promoting to party transfers leadership to the candidate, then tells the members.
    case MSG_PARTY_TRANSFER_LEADERSHIP:
    {
        unsigned long long nCandidateId = ReadOBJECTIDServer();
        CSWSCreature* pCreature =
            g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nCandidateId);
        CSWSCreature* pSelfCreature = pPlayer->GetGameObject()->AsSWSCreature();
        CSWSFaction* pFaction = pSelfCreature->GetFaction();
        if (pCreature != 0 && pSelfCreature != 0 && pFaction != 0)
        {
            pFaction->TransferLeadership(nCandidateId, pSelfCreature->m_objectId);
            unsigned long long* paMembers = pFaction->m_members.m_pArray;
            for (i = 0; i < pFaction->m_members.m_count; i++)
            {
                pMember = g_pAppManager->m_pServerExoApp
                              ->GetCreatureByGameObjectID(paMembers[i]);
                if (pMember != 0)
                {
                    pData = new CSWCCMessageData;
                    pData->SetObjectID(0, nCandidateId);
                    pMember->SendFeedbackMessage(FEEDBACK_PARTY_NEW_LEADER, pData);
                }
            }
        }
        return 1;
    }

    // The invitation state machine invites when either side is already flagged, else runs the
    // GetNumInvited / GetIsInInvitationsIgnored / GetSingletonParty ladder ending in the
    // self-invite. The top rung sends the leadership pair and pops the full-name panel.
    case MSG_PARTY_INVITE:
    {
        unsigned long long nCandidateId = ReadOBJECTIDServer();
        CSWSCreature* pCreature =
            g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nCandidateId);
        CSWSCreature* pSelfCreature = pPlayer->GetGameObject()->AsSWSCreature();
        if (pCreature != 0 && pSelfCreature != 0)
        {
            if (pCreature->m_bInvitedToParty != 0 || pSelfCreature->m_bInvitedToParty != 0)
            {
                pData = new CSWCCMessageData;
                pData->SetObjectID(0, nCandidateId);
                pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_INVITATION_PENDING, pData);
            }
            else if (pCreature->GetNumInvited() != 0)
            {
                pData = new CSWCCMessageData;
                pData->SetObjectID(0, nCandidateId);
                pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_INVITEE_INVITING, pData);
            }
            else if (pCreature->GetIsInInvitationsIgnored(pSelfCreature->m_objectId) == 1)
            {
                pData = new CSWCCMessageData;
                pData->SetObjectID(0, nCandidateId);
                pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_INVITATION_IGNORED, pData);
            }
            else if (pCreature->GetFaction()->GetSingletonParty() != 0)
            {
                CSWSFaction* pFaction = pSelfCreature->GetFaction();
                CSWSPlayer* pClientObject =
                    g_pAppManager->m_pServerExoApp->GetClientObjectByObjectId(nCandidateId);
                if (pFaction != 0 && pClientObject != 0)
                {
                    if (pFaction->InviteMember(nCandidateId, pSelfCreature->m_objectId) == 1)
                    {
                        pData = new CSWCCMessageData;
                        pData->SetObjectID(0, pSelfCreature->m_objectId);
                        pCreature->SendFeedbackMessage(FEEDBACK_PARTY_RECEIVED_INVITATION, pData);

                        pData = new CSWCCMessageData;
                        pData->SetObjectID(0, nCandidateId);
                        pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_SENT_INVITATION, pData);

                        g_pAppManager->m_pServerExoApp->GetSWSMessage()->SendServerToPlayerPopUpGUIPanel(
                            nCandidateId, 1, 0, 0, 0, pSelfCreature->m_pStats->GetFullName());
                    }
                }
            }
            else
            {
                pData = new CSWCCMessageData;
                pData->SetObjectID(0, nCandidateId);
                pSelfCreature->SendFeedbackMessage(FEEDBACK_PARTY_INVITEE_IN_OTHER_PARTY, pData);
            }
        }
        return 1;
    }
    }
    return nResult;
}

// Character-list request: a character was picked, or the list itself is wanted.
int CSWSMessage::HandlePlayerToServerCharListMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    CResRef sResRef;
    int nResult = 0;
    if (MessageReadOverflow(1))
        return nResult;

    if (nType == MSG_CHAR_LIST_REQUEST)
    {
        if (MessageReadUnderflow(1))
            return nResult;
        if (g_pAppManager->m_pServerExoApp->GetServerMode() == 1 ||
            g_pAppManager->m_pServerExoApp->GetServerMode() == 2)
        {
            nResult = SendServerToPlayerCharList(pPlayer);
        }
        else
        {
            g_pAppManager->m_pServerExoApp->AddCharListRequest(pPlayer->m_nPlayerId);
            nResult = 1;
        }
    }
    else if (nType == MSG_CHAR_LIST_REQUEST_UPDATE)
    {
        unsigned char bAction = ReadBYTE(8);
        sResRef = ReadCResRef(16);
        if (MessageReadUnderflow(1))
            return nResult;
        nResult = SendServerToPlayerUpdateCharResponse(pPlayer, bAction, sResRef);
    }
    return nResult;
}

// Client has entered a new area; the player is moved and the party list re-synced.
int CSWSMessage::HandlePlayerToServerAreaMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    int bOverflow = MessageReadOverflow(1);
    int nResult = 0;
    if (nType != MSG_AREA_LOADED || bOverflow)
        return nResult;

    if (pPlayer->m_connectionState == 1)
        pPlayer->m_connectionState = 2;

    CAppManager** const ppAppManager = &g_pAppManager;
    if ((*ppAppManager)->m_pServerExoApp->GetServerMode() != 2)
        nResult = 1;
    else
    {
        (*ppAppManager)->m_pServerExoApp->MovePlayerToArea(pPlayer);
        nResult = SendServerToPlayerPlayerList_Add(CNetLayer::PLAYERID_ALL_PLAYERS, pPlayer);
        nResult &= SendServerToPlayerPlayerList_All(pPlayer);
        nResult &= 1;

        if ((*ppAppManager)->m_pServerExoApp->GetPauseState(1) == 1)
            SendServerToPlayerModule_SetPauseState(1, 1);
        if ((*ppAppManager)->m_pServerExoApp->GetPauseState(2) == 1)
            SendServerToPlayerModule_SetPauseState(2, 1);
    }
    return nResult;
}

// Level-up accept flow; the new level's record is validated and then confirmed to the client.
int CSWSMessage::HandlePlayerToServerLevelUpMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    unsigned char n;
    int i;
    int nResult = 0;
    if (MessageReadOverflow(1))
        return nResult;
    if (nType != MSG_LEVEL_UP_REQUEST)
        return nResult;

    CSWSCreature* pCreature = pPlayer->GetGameObject()->AsSWSCreature();
    if (pCreature == 0)
        return nResult;

    CSWLevelStats* pStats = new CSWLevelStats();
    pStats->m_nClass = ReadBYTE(8);

    if (((pCreature->m_pStats->GetLevel(0) + 1) & 3) == 0)
        pStats->m_nAbilityScoreIncrease = ReadBYTE(8);

    CSWClass* pClass = &g_pRules->m_paClasses[pStats->m_nClass];
    pStats->m_nHitPointGain = pClass->m_nHitDie;
    pStats->m_nForcePointGain = pClass->m_nForcePointGain;

    unsigned int nSkillMask = ReadDWORD(32);
    for (i = 0; i < g_pRules->m_nNumSkills; i++)
    {
        if ((nSkillMask & (1 << i)) != 0)
            pStats->SetSkillRankChange(static_cast<unsigned short>(i), ReadCHAR(8));
    }

    pStats->m_nSkillPoints = ReadWORD(16);

    for (n = ReadBYTE(8); n != 0; n--)
        pStats->AddFeat(ReadWORD(16));

    for (n = ReadBYTE(8); n != 0; n--)
        pStats->AddAddedKnownSpell(0, ReadDWORD(32));

    for (n = ReadBYTE(8); n != 0; n--)
        pStats->AddRemovedKnownSpell(0, ReadDWORD(32));

    if (MessageReadOverflow(1))
        return nResult;
    if (MessageReadUnderflow(1))
        return nResult;

    int bValid = pCreature->m_pStats->ValidateLevelUp(pStats);
    if (bValid == 0)
        delete pStats;

    nResult = SendServerToPlayerLevelUp_Confirmation(pPlayer->m_nPlayerId, bValid);
    if (pCreature->m_pStats->CanLevelUp() != 0)
        pCreature->SendFeedbackMessage(FEEDBACK_LEVEL_UP_AVAILABLE, 0);

#if !KOTOR1  // K1: no influence
    if (pCreature->m_bPlayerMadeCharacter != 0)
    {
        for (i = 0; i < 12; i++)
        {
            unsigned long long nNpcId =
                g_pAppManager->m_pServerExoApp->GetPartyTable()->GetNPCObject(i, 0, 1);
            if (nNpcId != OBJECT_INVALID)
            {
                CSWSCreature* pNpc =
                    g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(nNpcId);
                if (pNpc != 0)
                    pNpc->HandleAlignmentInfluence();
            }
        }
    }
#endif

    return nResult;
}

// Handles the journal GUI requests 0xa-0xe, screen open/close plus the two world-journal edits.
int CSWSMessage::HandlePlayerToServerJournalMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    CExoString sName;
    CExoString sText;
    CSWSModule* pModule = g_pAppManager->m_pServerExoApp->GetModule();

    int nResult = 1;
    unsigned int nDay;
    unsigned int nTime;
    int nIndex;
    int bByStrRef;
    switch (nType)
    {
    case MSG_JOURNAL_QUEST_SCREEN_OPEN:
        pPlayer->m_pJournalState->m_bQuestScreenOpen = 1;
        SendServerToPlayerJournalFullUpdate(pPlayer);
        break;
    case MSG_JOURNAL_QUEST_SCREEN_CLOSED:
        pPlayer->m_pJournalState->m_bQuestScreenOpen = 0;
        pPlayer->m_pJournalState->m_updates.SetSize(0);
        break;
    case MSG_JOURNAL_REQUEST_ADD:
    {
        sName = ReadCExoString(32);
        sText = ReadCExoString(32);
        if (MessageReadOverflow(1)) {
            nResult = 0;
            break;
        }
        if (MessageReadUnderflow(1)) {
            nResult = 0;
            break;
        }
        if (pModule != 0) {
            g_pAppManager->m_pServerExoApp->GetWorldTimer()->GetWorldTime(&nDay, &nTime);
            pModule->AddWorldJournalEntry(pModule->GetWorldJournalIndexUnique(), sText, sName,
                                          nDay, nTime);
        }
        break;
    }
    case MSG_JOURNAL_REQUEST_DELETE:
    {
        nIndex = ReadINT(32);
        bByStrRef = ReadBOOL();
        if (MessageReadOverflow(1)) {
            nResult = 0;
            break;
        }
        if (MessageReadUnderflow(1)) {
            nResult = 0;
            break;
        }
        if (pModule != 0) {
            if (bByStrRef)
                pModule->DeleteWorldJournalEntryStrref(nIndex);
            else
                pModule->DeleteWorldJournalEntry(nIndex);
        }
        break;
    }
    }
    return nResult;
}

int CSWSMessage::HandlePlayerToServerMapPinMessage(CSWSPlayer* pPlayer, unsigned char nType)
{
    if (nType == 2)
        return HandlePlayerToServerMapPinSetMapPinAt(pPlayer);
    else if (nType == 3)
        return HandlePlayerToServerMapPinDestroyMapPin(pPlayer);
    else if (nType == 5)
        return HandlePlayerToServerMapPinChangePin(pPlayer);

    return 1;
}

// Client reporting its player character's death; queues one script event.
int CSWSMessage::HandlePlayerToServerPlayerDeath(CSWSPlayer* pPlayer, unsigned char nType)
{
    if (nType == MSG_DEATH_RESPAWN)
    {
        unsigned long long nModuleId = g_pAppManager->m_pServerExoApp->GetModule()->m_objectId;

        CScriptEvent* pEvent = new CScriptEvent();
        pEvent->m_eventType = CSWSSCRIPTEVENT_EVENTTYPE_ON_RESPAWN_BUTTON_PRESSED;

        CServerAIMaster* pAI = g_pAppManager->m_pServerExoApp->GetServerAIMaster();
        pAI->AddEventDeltaTime(0, 0, pPlayer->GetGameObject()->m_objectId, nModuleId,
                               CServerAIMaster::EVENT_SIGNAL_EVENT, pEvent);
    }

    return 1;
}

int CSWSMessage::HandlePlayerToServerCharacterDownload(CSWSPlayer* pPlayer, unsigned char nType)
{
    int bOverflow = MessageReadOverflow(1);
    if (nType != 1 || bOverflow)
        return 0;

    if (pPlayer->m_state == 1)
        return SendServerToPlayerCharacterDownloadReply(pPlayer);

    return SendServerToPlayerCharacterDownloadFail(pPlayer);
}

int CSWSMessage::HandlePlayerToServerShutDownServer(CSWSPlayer* pPlayer, unsigned char nType)
{
    K2_UNUSED(pPlayer); K2_UNUSED(nType);
    if (MessageReadOverflow(1))
        return 0;

    int bValue = ReadBOOL();

    if (MessageReadOverflow(1))
        return 0;

    if (MessageReadUnderflow(1))
        return 0;

    g_pAppManager->m_pServerExoApp->Shutdown(bValue == 0, 1);
    return 1;
}

// Character-list sub-opcode dispatcher.
int CSWSMessage::HandlePlayerToServerPlayModuleCharacterList(CSWSPlayer* pPlayer, unsigned char nType)
{
    if (MessageReadOverflow(1))
        return 0;

    if (nType == 1)
        return HandlePlayerToServerPlayModuleCharacterList_Start(pPlayer);
    else if (nType == 2)
        return HandlePlayerToServerPlayModuleCharacterList_Stop(pPlayer);

    return 0;
}

int CSWSMessage::HandlePlayerToServerMapPinSetMapPinAt(CSWSPlayer* pPlayer)
{
    Vector vPosition;
    CExoString sLabel;
    CExoString sVarName;
    int bOverflow;
    CSWSObject* pObject;
    CSWSCreature* pCreature;
    CSWSScriptVarTable* pScriptVars;
    int nCount;
    bOverflow = MessageReadOverflow(1);
    if (bOverflow)
        return 0;

    vPosition.x = ReadFLOAT(1.0f, 32);
    vPosition.y = ReadFLOAT(1.0f, 32);
    vPosition.z = ReadFLOAT(1.0f, 32);
    sLabel = ReadCExoString(32);

    if (MessageReadUnderflow(1))
        return 0;

    pObject = pPlayer->GetGameObject();
    if (pObject == 0)
        return 0;

    pCreature = pObject->AsSWSCreature();
    if (pCreature == 0)
        return 0;

    pScriptVars = &pCreature->m_scriptVars;
    CExoString sName("NW_TOTAL_MAP_PINS");
    nCount = pScriptVars->GetInt(sName) + 1;
    pScriptVars->SetInt(sName, nCount, 0);

    sVarName.Format(const_cast<char*>("NW_MAP_PIN_NTRY_%i"), nCount);
    pScriptVars->SetString(sVarName, sLabel);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_XPOS_%i"), nCount);
    pScriptVars->SetFloat(sVarName, vPosition.x);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_YPOS_%i"), nCount);
    pScriptVars->SetFloat(sVarName, vPosition.y);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_ZPOS_%i"), nCount);
    pScriptVars->SetFloat(sVarName, vPosition.z);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_AREA_%i"), nCount);
    pScriptVars->SetObject(sVarName, static_cast<CSWSArea*>(pCreature->GetArea())->m_objectId);

    SendServerToPlayerMapPinAdded(pPlayer, vPosition, sLabel, nCount);
    return 1;
}

// Deletes the pin's five script variables.
int CSWSMessage::HandlePlayerToServerMapPinDestroyMapPin(CSWSPlayer* pPlayer)
{
    CExoString sVarName;
    int nIndex;
    CSWSObject* pObject;
    CSWSCreature* pCreature;
    CSWSScriptVarTable* pScriptVars;
    if (MessageReadOverflow(1))
        return 0;

    nIndex = ReadINT(32);

    if (MessageReadUnderflow(1))
        return 0;

    pObject = pPlayer->GetGameObject();
    if (pObject == 0)
        return 0;

    pCreature = pObject->AsSWSCreature();
    if (pCreature == 0)
        return 0;

    pScriptVars = &pCreature->m_scriptVars;
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_NTRY_%i"), nIndex);
    pScriptVars->DestroyString(sVarName);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_XPOS_%i"), nIndex);
    pScriptVars->DestroyFloat(sVarName);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_YPOS_%i"), nIndex);
    pScriptVars->DestroyFloat(sVarName);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_ZPOS_%i"), nIndex);
    pScriptVars->DestroyFloat(sVarName);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_AREA_%i"), nIndex);
    pScriptVars->DestroyObject(sVarName);
    return 1;
}

// Overwrites the pin's five script variables.
int CSWSMessage::HandlePlayerToServerMapPinChangePin(CSWSPlayer* pPlayer)
{
    CExoString sLabel;
    CExoString sVarName;
    float fX;
    float fY;
    float fZ;
    int nIndex;
    CSWSObject* pObject;
    CSWSCreature* pCreature;
    CSWSScriptVarTable* pScriptVars;
    if (MessageReadOverflow(1))
        return 0;

    fX = ReadFLOAT(1.0f, 32);
    fY = ReadFLOAT(1.0f, 32);
    fZ = ReadFLOAT(1.0f, 32);
    sLabel = ReadCExoString(32);
    nIndex = ReadDWORD(32);

    if (MessageReadUnderflow(1))
        return 0;

    pObject = pPlayer->GetGameObject();
    if (pObject == 0)
        return 0;

    pCreature = pObject->AsSWSCreature();
    if (pCreature == 0)
        return 0;

    pScriptVars = &pCreature->m_scriptVars;
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_NTRY_%i"), nIndex);
    pScriptVars->SetString(sVarName, sLabel);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_XPOS_%i"), nIndex);
    pScriptVars->SetFloat(sVarName, fX);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_YPOS_%i"), nIndex);
    pScriptVars->SetFloat(sVarName, fY);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_ZPOS_%i"), nIndex);
    pScriptVars->SetFloat(sVarName, fZ);
    sVarName.Format(const_cast<char*>("NW_MAP_PIN_AREA_%i"), nIndex);
    pScriptVars->SetObject(sVarName, static_cast<CSWSArea*>(pCreature->GetArea())->m_objectId);

    return 1;
}

// Walks the connected players and answers with each one's game object.
int CSWSMessage::HandlePlayerToServerPlayModuleCharacterList_Start(CSWSPlayer* pPlayer)
{
    if (MessageReadOverflow(1) || MessageReadUnderflow(1))
        return 0;

    CAppManager** const ppMgr = &g_pAppManager;
    CExoLinkedList<CSWSPlayer>* pList =
        reinterpret_cast<CExoLinkedList<CSWSPlayer>*>((*ppMgr)->m_pServerExoApp->GetPlayerList());
    CExoLinkedListNode* pNode = pList->m_pInternal->m_pHead;
    while (pNode != 0) {
        CSWSPlayer* pOther = pList->GetAtPos(pNode);
        if (pOther != 0 && pOther->GetGameObject() != 0) {
            unsigned long long objectId = pOther->GetGameObject()->m_objectId;
            if (objectId != CGameObjectArray::INVALIDOBJID) {
                CSWSMessage* pMsg = (*ppMgr)->m_pServerExoApp->GetSWSMessage();
                if (pMsg != 0)
                    pMsg->SendServerToPlayerPlayModuleCharacterListResponse(
                        pPlayer->m_nPlayerId, objectId, 1);
            }
        }
        pList->GetNext(pNode);
    }

    pPlayer->m_bPlayModuleListingCharacters = 1;
    return 1;
}

int CSWSMessage::HandlePlayerToServerPlayModuleCharacterList_Stop(CSWSPlayer* pPlayer)
{
    if (MessageReadOverflow(1) || MessageReadUnderflow(1))
        return 0;

    pPlayer->m_bPlayModuleListingCharacters = 0;
    return 1;
}
