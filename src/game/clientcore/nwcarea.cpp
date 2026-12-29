#include "k2stdint.h"
#include "port/aslpaths.h"
#include "nwcarea.h"
#include "AURORA/aurmodel.h"
#include "CExoArrayListImpl.h"
#include "appmanager.h"
#include "clientexoapp.h"
#include "serverexoapp.h"
#include "nwccreature.h"
#include "aurscene.h"
#include "exosound.h"
#include "nwcmappin.h"
#include "nwcplaceable.h"
#include "nwsplaceable.h"
#include "nwcobject.h"
#include "nwctrigger.h"
#include "nwssoundobject.h"
#include "nwcambientsound.h"
#include "nwsarea.h"
#include "nwsmodule.h"
#include "exostring.h"
#include "swminigame.h"
#include "swmgtrackfollower.h"
#include "nwcvisualeffect.h"
#include "gameobjectarray.h"
#include "nwcdoor.h"
#include "nwcanimbase.h"
#include "nwcmodule.h"
#include "nwsrules.h"
#include "clientoptions.h"
#include "Quaternion.h"
#include "guiingame.h"
#include "clientaimaster.h"
#include "worldtimer.h"
#include "serverexoappinternal.h"
#include "auremitter.h"
#include "lyt.h"
#include "aurgrass.h"
#include "swbehaviorattachsound.h"
#include "nwchandlemessage.h"
#include "serveranimation.h"

extern CExoSound* g_pExoSound;
extern float shadowalpha;
extern CAurCamera* g_pWeatherCamera;
extern float projectionalpha;
#include "port/crtapi.h"
#include "port/libcbase.h"
#include "port/libcstdlib.h"

#if !defined(K2_NO_FORTIFY)
static int sprintf_s(char* buf, uint64_t n, const char* fmt, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    int nResult = __vsprintf_chk(buf, 0, n, fmt, ap);
    __builtin_va_end(ap);
    return nResult;
}
#endif

// The rows of surfacemat.2da the grass setup walks.
enum {
    SURFACE_MATERIAL_ROWS = 32,
};
extern bool s_oondarDone;
void AurGrassClearInfo();
int AurControlPart(char* cmd);
void SetClearColor(char* s);
int AurSetGlobalWind(Vector v);
int AurSetGlobalWindVariation(float a, float b);

CAurScene* NewCAurScene(char* pszName);
void AurGrassAddInfo(int nRow, const CAurGrassInfo& info);
void AurEnableInterleavedAnimations();
void AurDisableInterleavedAnimations();
void AurTextureMakeCurrent();
void AurTextureSuspendUpdates();
void AurTextureResumeUpdates();
void PlayRoomSoundEvent(CAurObject* pObject, char* pszEvent, void* pUserData);

int RyanTotalLevelVertices;
int RyanTotalLevelVertSize;
int RyanStartTextureSize;
int RyanStartParts;
int RyanEndParts;
int RyanEndTextureSize;
int RyanLevelTextureSize;
int RyanLevelTotalParts;
int RyanLevelVertSize;
int RyanLevelVertices;
extern int usedtexturememory;
extern int countpart;

static float s_shadowAlphaSaved;

static const float s_fWindScale[3]      = {0.0f, 1.0f, 2.0f};
static const float s_fWindVariationA[3] = {0.0f, 100.0f, 150.0f};
static const float s_fWindVariationB[3] = {0.0f, 3.0f, 5.0f};

CSWCArea* CSWCArea::AsSWCArea()
{
    return this;
}

// A client-side stub; line of sight always reports clear.
int CSWCArea::ClearLineOfSightOneWay(Vector from, Vector to, Vector* pOut)
{
    K2_UNUSED(from); K2_UNUSED(to); K2_UNUSED(pOut);
    return 1;
}

// A client-side stub that always reports walkable.
int CSWCArea::TestLineWalkable(CSWCCreature* pCreature, Vector from, Vector to, float f)
{
    K2_UNUSED(pCreature); K2_UNUSED(from); K2_UNUSED(to); K2_UNUSED(f);
    return 1;
}

int CSWCArea::GetObjectsAtPositionVisible(const Vector& pos)
{
    K2_UNUSED(pos);
    return 1;
}

int CSWCArea::LoadBorder()
{
    return 1;
}

// Splits a bit-compressed tile address into remainder and quotient against m_nWidth.
// A null this returns 0 without touching the out-params.
int CSWCArea::TranslateBitCompressedAddress(int a, int b, int* outRem, int* outQuo)
{
    if (reinterpret_cast<uintptr_t>(this) == 0)
        return 0;
    int n = m_nWidth;
    int t = b + (a << 3);
    *outQuo = t / n;
    *outRem = t % n;
    return 1;
}

int CSWCArea::GetRoomIndex(const Vector& pos, int a)
{
    return g_pAppManager->m_pServerExoApp->GetRoomIndex(m_areaResRef, pos, a);
}

void CSWCArea::EmptyCAurObjectToHitCheckIgnoreList()
{
    while (m_hitCheckIgnoreList.m_pInternal->m_pHead != 0)
        m_hitCheckIgnoreList.RemoveHead();
}

void CSWCArea::AddCAurObjectToHitCheckIgnoreList(CAurObject* pObject)
{
    CExoLinkedListNode* pPos = m_hitCheckIgnoreList.GetHeadPos();
    CAurObject* pData = m_hitCheckIgnoreList.GetHead();
    while (pData != pObject && pPos != 0)
        pData = m_hitCheckIgnoreList.GetNext(pPos);
    if (pData == 0)
        m_hitCheckIgnoreList.AddTail(pObject);
}

int CSWCArea::TestDirectLine(unsigned long long objectId, const Vector& from, const Vector& to,
                             const float& hitFraction, float f, int g, CWalkHitInfo* pHit)
{
    if (g_pAppManager->m_pServerExoApp != 0)
        return g_pAppManager->m_pServerExoApp->TestDirectLine(objectId, m_areaResRef, from, to,
                                                              hitFraction, f, g, pHit);
    return 0;
}

void CSWCArea::UpdateShadowingLights()
{
    if (m_pSunGob != 0) {
        CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetPlayerCreature();
        if (pPlayer != 0)
            pPlayer->GetCreatureLight(1);
    }
}

int CSWCArea::GetIsObjectCorpse(unsigned long long objectId)
{
    for (int i = 0; i < 4; i++)
        if (m_aCorpseIds[i] == objectId)
            return 1;
    return 0;
}

void CSWCArea::ClearTilePathNodes()
{
    m_tilePathNodesB.SetSize(0);
    m_tilePathNodesA.SetSize(0);
}

void* CSWCArea::GetPlaceableObjectLight(unsigned long long objectId)
{
    for (int i = 0; i < m_placeableObjectLights.m_count; i++) {
        CSWCPlaceableObjectLight* pEntry = m_placeableObjectLights.m_pArray[i];
        if (pEntry != 0 && pEntry->m_objectId == objectId)
            return pEntry->m_pLight;
    }
    return 0;
}

#if KOTOR1
int CSWCArea::AddPlaceableObjectLight(unsigned long long objectId, unsigned char nPlaceableId, Vector pos)
#else
int CSWCArea::AddPlaceableObjectLight(unsigned long long objectId, int nPlaceableId, Vector pos)
#endif
{
    Quaternion qRoot = {1.0f, 0.0f, 0.0f, 0.0f};
    Vector vColor = {0.0f, 0.0f, 0.0f};
    Vector vOffset = {0.0f, 0.0f, 0.0f};
    Vector vRootPos = {0.0f, 0.0f, 0.0f};
    int nColorRow;
    int bGot;
    bGot = g_pRules->m_p2DArrays->m_pPlaceables->GetINTEntry(nPlaceableId, CExoString("LightColor"),
                                                             &nColorRow);
    if (bGot == 0) {
        return 1;
    }
    CSWCPlaceableObjectLight* pEntry = nullptr;
    bool bFound = false;
    for (int i = 0; i < m_placeableObjectLights.m_count; i++) {
        pEntry = m_placeableObjectLights.m_pArray[i];
        if (pEntry != 0 && pEntry->m_objectId == objectId) {
            bFound = true;
            break;
        }
    }
    if (!bFound)
        pEntry = new CSWCPlaceableObjectLight;

    pEntry->m_pLight = static_cast<Gob*>(NewCAurObject(const_cast<char*>("fx_placeable01"), const_cast<char*>("placeablelight"),
                                           0, 0));
    if (pEntry->m_pLight == 0) {
        delete pEntry;
        return 0;
    }
    pEntry->m_objectId = objectId;

    {
        C2DA* p2DA = g_pRules->m_p2DArrays->m_pLightColor;
        int nRow = nColorRow;
        CExoString sCol("RED");
        p2DA->GetFLOATEntry(nRow, sCol, &vColor.x);
    }
    {
        C2DA* p2DA = g_pRules->m_p2DArrays->m_pLightColor;
        int nRow = nColorRow;
        CExoString sCol("GREEN");
        p2DA->GetFLOATEntry(nRow, sCol, &vColor.y);
    }
    {
        C2DA* p2DA = g_pRules->m_p2DArrays->m_pLightColor;
        int nRow = nColorRow;
        CExoString sCol("BLUE");
        p2DA->GetFLOATEntry(nRow, sCol, &vColor.z);
    }
    int bGotX;
    {
        C2DA* p2DA = g_pRules->m_p2DArrays->m_pPlaceables;
        CExoString sCol("LightOffsetX");
        bGotX = p2DA->GetFLOATEntry(nPlaceableId, sCol, &vOffset.x);
    }
    if (bGotX == 0)
        vOffset.x = 0.0f;
    {
        C2DA* p2DA = g_pRules->m_p2DArrays->m_pPlaceables;
        CExoString sCol("LightOffsetY");
        bGotX = p2DA->GetFLOATEntry(nPlaceableId, sCol, &vOffset.y);
    }
    if (bGotX == 0)
        vOffset.y = 0.0f;
    {
        C2DA* p2DA = g_pRules->m_p2DArrays->m_pPlaceables;
        CExoString sCol("LightOffsetZ");
        bGotX = p2DA->GetFLOATEntry(nPlaceableId, sCol, &vOffset.z);
    }
    if (bGotX == 0)
        vOffset.z = 3.0f;

    pEntry->m_pLight->GetPartLocalPosition(const_cast<char*>("root"), &vRootPos, &qRoot);
    Vector vNewPos;
    vNewPos.x = vRootPos.x + vOffset.x;
    vNewPos.y = vRootPos.y + vOffset.y;
    vNewPos.z = vRootPos.z + vOffset.z;
    pEntry->m_pLight->SetPartLocalPosition(const_cast<char*>("root"), vNewPos, qRoot);
    pEntry->m_pLight->SetPosition(pos);
    pEntry->m_pLight->AttachToScene(m_pScene);

    if (bFound == false)
        m_placeableObjectLights.Add(pEntry);
    return 1;
}

#if KOTOR1
int CSWCArea::AddPlaceableObjectStatic(unsigned long long objectId, unsigned char nPlaceableId,
#else
int CSWCArea::AddPlaceableObjectStatic(unsigned long long objectId, int nPlaceableId,
#endif
                                       Vector vPos, Vector vFacing)
{
    CGameObjectArray* pArray = g_pAppManager->m_pClientExoApp->GetGameObjectArray();
    CSWCPlaceable* pPlaceable =
        g_pAppManager->m_pClientExoApp->GetPlaceableByGameObjectID(objectId);
    if (pPlaceable == 0) {
        CExoString sModelName;
        CClientOptions* pOptions;
        C2DA* p2DA;
        int nRow = nPlaceableId;
        pOptions = g_pAppManager->m_pClientExoApp->GetClientOptions();
        p2DA = g_pRules->m_p2DArrays->m_pPlaceables;
        if (pOptions->m_nViolenceLevel == 0) {
            int bGot;
            {
                CExoString sColumn("LowGore");
                bGot = p2DA->GetCExoStringEntry(nRow, sColumn, &sModelName);
            }
            if (bGot == 0) {
                p2DA = g_pRules->m_p2DArrays->m_pPlaceables;
                CExoString sColumn("ModelName");
                p2DA->GetCExoStringEntry(nRow, sColumn, &sModelName);
            }
        } else {
            CExoString sColumn("ModelName");
            p2DA->GetCExoStringEntry(nRow, sColumn, &sModelName);
        }
        pPlaceable = new CSWCPlaceable;
        pPlaceable->SetAppearance(nPlaceableId);
        pPlaceable->SetId(objectId);
        pPlaceable->SetArea(this);
        if (pArray->AddExternalObject(objectId, static_cast<CGameObject*>(pPlaceable), 1) !=
            CGameObjectArray::SUCCESS)
            return 0;
        pPlaceable->SetPosition(vPos);
        pPlaceable->SetOrientation(vFacing);
        // The yaw was already applied from the raw Vector above, so this call's result is unused.
        Quaternion qFacing = YawPitchRoll(Yaw(vFacing), 0.0f, 0.0f);
    }
    pPlaceable->m_bPlot = 1;
    pPlaceable->m_bLockable = 0;
    pPlaceable->m_bLocked = 0;
    pPlaceable->m_bHasDescription = 0;
    pPlaceable->m_bHostileFaction = 0;
    pPlaceable->m_bIgnoreHitcheck = 0;
    pPlaceable->m_bReserved1 = 0;
    pPlaceable->m_bTrapDisarmable = 0;
    pPlaceable->SetAnimation(0, 0, 0);
    g_pAppManager->m_pClientExoApp->RemoveObjectFromHitcheckIgnoreList(objectId);
    m_staticPlaceableIdList.Add(objectId);
    return 1;
}

void CSWCArea::RemovePlaceableObjectLight(unsigned long long objectId, int bDeleteLight)
{
    for (int i = 0; i < m_placeableObjectLights.m_count; i++) {
        CSWCPlaceableObjectLight* pEntry = m_placeableObjectLights.m_pArray[i];
        if (pEntry != 0 && pEntry->m_objectId == objectId) {
            if (bDeleteLight != 0)
                delete pEntry->m_pLight;
            delete m_placeableObjectLights.m_pArray[i];
            m_placeableObjectLights.DelIndex(i);
            return;
        }
    }
}

int CSWCArea::GetIsDark()
{
    if (m_pScene != 0) {
        CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetPlayerCreature();
        if (pPlayer != 0)
            pPlayer->GetCreatureLight(0);
        m_bIsDark = 0;
    }
    return 0;
}

void CSWCArea::ForceBrightSunAndMoon()
{
    m_sunFogOn = 0;
    m_vMoonAmbient = Vector(0.0f, 0.0f, 0.0f);
    m_vSunAmbient = m_vMoonAmbient;
    m_vMoonDiffuse = Vector(1.0f, 1.0f, 1.0f);
    m_vSunDiffuse = m_vMoonDiffuse;
    if (m_isNight != 0)
        SetAsNight();
    else
        SetAsDay();
}

void CSWCArea::SetAsDawn()
{
    if (m_dayNightCycle == 0) {
        if (m_isNight != 0) {
            SetAsNight();
            return;
        }
        SetAsDay();
        return;
    }
    projectionalpha = 0.0f;
    shadowalpha = static_cast<float>(m_shadowOpacity) / 100.0f;
    m_bDayNightSwitchPending = 1;
    m_v2iDawnDusk.x = 1;
    m_v2iDawnDusk.y = 0;
    m_isNight = 1;
    UpdateShadowingLights();
}

void CSWCArea::SetAsDusk()
{
    if (m_dayNightCycle == 0) {
        if (m_isNight != 0) {
            SetAsNight();
            return;
        }
        SetAsDay();
        return;
    }
    projectionalpha = 0.05f;
    shadowalpha = static_cast<float>(m_shadowOpacity) / 100.0f;
    m_bDayNightSwitchPending = 1;
    m_v2iDawnDusk.y = 1;
    m_v2iDawnDusk.x = 0;
    m_isNight = 0;
    UpdateShadowingLights();
}

void CSWCArea::SetAsDay()
{
    if (m_dayNightCycle == 0 && m_isNight != 0) {
        SetAsNight();
        return;
    }
    projectionalpha = 0.05f;
    shadowalpha = static_cast<float>(m_shadowOpacity) / 100.0f;
    m_bDayNightSwitchPending = 1;
    m_v2iDawnDusk.x = 0;
    m_v2iDawnDusk.y = 0;
    m_isNight = 0;
    SetFog(m_sunFogNear, m_sunFogFar, m_vDayFogColor);
    SetGlobalLightAmbient(1, m_vSunAmbient);
    SetGlobalLightDiffuse(1, m_vSunDiffuse);
    UpdateShadowingLights();
}

void CSWCArea::SetAsNight()
{
    if (m_dayNightCycle == 0 && m_isNight == 0) {
        SetAsDay();
        return;
    }
    projectionalpha = 0.0f;
    shadowalpha = static_cast<float>(m_shadowOpacity) / 100.0f;
    m_bDayNightSwitchPending = 1;
    m_v2iDawnDusk.x = 0;
    m_v2iDawnDusk.y = 0;
    m_isNight = 1;
    SetFog(m_moonFogNear, m_moonFogFar, m_vNightFogColor);
    SetGlobalLightAmbient(1, m_vMoonAmbient);
    SetGlobalLightDiffuse(1, m_vMoonDiffuse);
    UpdateShadowingLights();
}

void CSWCArea::AttachmentFromServerArea(CSWSArea* pServerArea)
{
    m_pServerArea = pServerArea;
}

void CSWCArea::DetachFromServerArea()
{
    m_pServerArea = 0;
}

void CSWCArea::StartWeather(unsigned char nWeatherType)
{
    m_weatherType = nWeatherType;
    m_weatherTransitionTime = 6000;
}

// The weather-type argument is ignored; the area always clears to calm.
void CSWCArea::StopWeather(unsigned char nWeatherType)
{
    K2_UNUSED(nWeatherType);
    m_weatherType = WEATHER_CLEAR;
    m_weatherTransitionTime = 6000;
}

int CSWCArea::SetWeather(unsigned char nWeather, float f)
{
    int i;
    CExoString sAnim;
    unsigned char nLightningWeather;
    if (f != 0.0f) {
        if (m_nCurrentWeather != nWeather) {
            for (i = 0; i < 6; i++) {
                if (m_apWeatherGobs[i] != 0) { delete m_apWeatherGobs[i]; m_apWeatherGobs[i] = 0; }
            }
            switch (nWeather) {
            case WEATHER_CLEAR:
                break;
            case WEATHER_RAIN:
#if !KOTOR1
                if (m_chanceRain != 0) {
#else
                {
#endif
                    for (i = 0; i < 6; i++) {
                        Gob* pWeatherGob = static_cast<Gob*>(NewCAurObject(const_cast<char*>("fx_rain"), const_cast<char*>("weather"), 0, 0));
                        m_apWeatherGobs[i] = pWeatherGob;
                        if (m_apWeatherGobs[i] == 0) return 0;
#if !KOTOR1
                        pWeatherGob->SetEmitterAsWeather(1);
#endif
                    }
                }
                break;
            case WEATHER_SNOW:
#if KOTOR1
                for (i = 0; i < 6; i++) {
                    m_apWeatherGobs[i] = static_cast<Gob*>(NewCAurObject(const_cast<char*>("fx_snow"), const_cast<char*>("weather"), 0, 0));
                    if (m_apWeatherGobs[i] == 0) return 0;
                }
#else
                for (i = 0; i < 6; i++) {
                    m_apWeatherGobs[i] = static_cast<Gob*>(NewCAurObject(const_cast<char*>("fx_snow"), const_cast<char*>("weather"), 0, 0));
                    if (m_apWeatherGobs[i] == 0) return 0;
                    m_apWeatherGobs[i]->SetEmitterAsWeather(1);
                }
#endif
                break;
            default:
                return 0;
            }
            for (i = 0; i < 6; i++) {
                if (m_apWeatherGobs[i] != 0)
                    m_apWeatherGobs[i]->AttachToScene(m_pScene);
            }
            m_nCurrentWeather = nWeather;
        }
        if (m_chanceLightning != 0) {
            nLightningWeather = nWeather;
            if (m_pLightningGob != 0) {
                delete m_pLightningGob;
                nLightningWeather = m_nCurrentWeather;
                m_pLightningGob = 0;
            }
            if (nLightningWeather == WEATHER_RAIN) {
                m_pLightningGob = static_cast<Gob*>(NewCAurObject(const_cast<char*>("fx_lightning01"), const_cast<char*>("weatherlight"), 0, 0));
            } else if (nLightningWeather == WEATHER_SNOW) {
                m_pLightningGob = static_cast<Gob*>(NewCAurObject(const_cast<char*>("fx_lightning01"), const_cast<char*>("weatherlight"), 0, 0));
            } else {
                return 0;
            }
            if (m_pLightningGob != 0)
                m_pLightningGob->AttachToScene(m_pScene);
        } else {
            if (m_pLightningGob != 0) {
                delete m_pLightningGob;
                m_pLightningGob = 0;
            }
        }
    } else {
        for (i = 0; i < 6; i++) {
            if (m_apWeatherGobs[i] != 0) { delete m_apWeatherGobs[i]; m_apWeatherGobs[i] = 0; }
        }
        if (m_pLightningGob != 0) { delete m_pLightningGob; m_pLightningGob = 0; }
        m_nCurrentWeather = WEATHER_CLEAR;
    }
    if (nWeather == WEATHER_RAIN)
        sAnim = const_cast<char*>("rain");
    else if (nWeather == WEATHER_SNOW)
        sAnim = const_cast<char*>("snow");
    float fLen, fCur;
    float fSpeed = f / 100.0f;
    for (i = 0; i < 6; i++) {
        if (m_apWeatherGobs[i] != 0) {
            m_apWeatherGobs[i]->PlayAnimation(static_cast<char*>(sAnim.CStr()), 0.0f, AnimRun::kAnimRemove, 0.0f);
            m_apWeatherGobs[i]->PlayAnimation(static_cast<char*>(sAnim.CStr()), fSpeed, 0, 0.0f);
            m_apWeatherGobs[i]->GetAnimation(static_cast<char*>(sAnim.CStr()), &fLen, &fCur);
            static_cast<CAurObject*>(m_apWeatherGobs[i])->AnimateExternal(fCur);
            m_apWeatherGobs[i]->PlayAnimation(static_cast<char*>(sAnim.CStr()), 0.0f, 0, 0.0f);
        }
    }
    return 1;
}

void CSWCArea::UnloadArea()
{
#if !KOTOR1
    s_oondarDone = 0;
#endif
    if (g_pAppManager->m_pClientExoApp->GetInGameGui() != 0)
        g_pAppManager->m_pClientExoApp->GetInGameGui()->FadeAndStopDialogAmbientTrack();
    AurGrassClearInfo();
    ClearTilePathNodes();
    m_triggerIdList.SetSize(0);
    int i;
    for (i = 0; i < 6; i++) {
        if (m_apWeatherGobs[i] != 0) { delete m_apWeatherGobs[i]; m_apWeatherGobs[i] = 0; }
    }
    CGameObjectArray* pArray = g_pAppManager->m_pClientExoApp->GetGameObjectArray();
    CClientAIMaster* pAIMaster = g_pAppManager->m_pClientExoApp->GetClientAIMaster();
    int nSounds = m_soundObjectIdList.m_count;
    for (i = 0; i < nSounds; i++) {
        CSWCSoundObject* pSound = g_pAppManager->m_pClientExoApp->GetSoundObjectByGameObjectID(
            m_soundObjectIdList.m_pArray[i]);
        if (pSound != 0) {
            pSound->Stop();
            pAIMaster->RemoveObject(static_cast<CSWCObject*>(pSound));
            pArray->Delete(m_soundObjectIdList.m_pArray[i]);
            delete pSound;
        }
    }
    m_soundObjectIdList.SetSize(0);
    if (m_pAmbientSound != 0)
        m_pAmbientSound->StopSounds(0);
    if (m_pLightningGob != 0) {
        delete m_pLightningGob;
        m_pLightningGob = 0;
    }
    m_vWeatherPercentWindTimer.x = 0.0f;
    m_vWeatherPercentWindTimer.y = 0.0f;
    m_fLightningDelay = 0.0f;
    m_fLightningFlashTime = 0.0f;
    m_fReserved1 = 0.0f;
    m_weatherTransitionTime = 0;
    m_nCurrentWeather = WEATHER_CLEAR;
    m_weatherType = WEATHER_CLEAR;
    ClearAllMapPins();
    if (m_pSunGob != 0) {
        delete m_pSunGob;
        m_pSunGob = 0;
    }
    if (m_pScene != 0) {
        delete m_pScene;
        m_pScene = 0;
    }
    while (m_behaviorAttachSounds.m_pInternal->m_pHead != 0) {
        CSWBehaviorAttachSound* pObject = m_behaviorAttachSounds.RemoveHead();
        if (pObject != 0)
            delete pObject;
    }
    EmptyCAurObjectToHitCheckIgnoreList();
    for (i = m_placeableObjectLights.m_count - 1; i >= 0; i--) {
        CSWCPlaceableObjectLight* pEntry = m_placeableObjectLights.m_pArray[i];
        if (pEntry != 0) {
            if (pEntry->m_pLight != 0)
                delete pEntry->m_pLight;
            delete m_placeableObjectLights.m_pArray[i];
            m_placeableObjectLights.DelIndex(i);
        }
    }
    for (i = m_staticPlaceableIdList.m_count - 1; i >= 0; i--) {
        CGameObject* pObj;
        CGameObjectArray* pArr = g_pAppManager->m_pClientExoApp->GetGameObjectArray();
        if (pArr->Delete(m_staticPlaceableIdList.m_pArray[i], &pObj) == CGameObjectArray::SUCCESS &&
            pObj != 0 && pObj->AsSWCPlaceable() != 0 && pObj != 0)
            delete pObj;
        m_staticPlaceableIdList.DelIndex(i);
    }
    if (m_pReserved1 != 0) {
        operator delete[](m_pReserved1);
        m_pReserved1 = 0;
        m_nReserved2 = 0xffff;
        m_nReserved3 = 0xff;
        m_nReserved4 = 0;
    }
    for (i = 0; i < 4; i++) {
        CSWCCreature* pCreature = g_pAppManager->m_pClientExoApp->GetCreatureByGameObjectID(
            m_aCorpseIds[i]);
        if (pCreature != 0) {
            CClientAIMaster* pMaster = g_pAppManager->m_pClientExoApp->GetClientAIMaster();
            pMaster->m_list.RemoveObject(static_cast<CSWCObject*>(pCreature));
            CGameObject* pObj;
            CGameObjectArray* pArr = g_pAppManager->m_pClientExoApp->GetGameObjectArray();
            if (pArr->Delete(m_aCorpseIds[i], &pObj) == CGameObjectArray::SUCCESS &&
                pObj != 0 && static_cast<CSWCCreature*>(pObj->AsSWCCreature()) == pCreature)
                delete pCreature;
        }
        m_aCorpseIds[i] = OBJECT_INVALID;
    }
    m_nOldestCorpse = 0;
    m_nNextCorpse = 1;
}

CSWCRoom* CSWCArea::GetRoom(int nRoom)
{
    if (nRoom == -1)
        return 0;
    return &m_paRooms[nRoom];
}

CSWCMapPin* CSWCArea::GetMapPin(unsigned int nId, int nType)
{
    int nCount = m_mapPins.m_count;
    for (int i = 0; i < nCount; i++) {
        CSWCMapPin* pPin = m_mapPins.m_pArray[i];
        if (pPin != 0 && pPin->m_nPinId == nId && pPin->m_nPinType == nType)
            return pPin;
    }
    return 0;
}

void CSWCArea::SetHideFadeGeometryMode(unsigned char mode)
{
    if (m_pScene == 0)
        return;
    int nMode;
#ifdef K2_FIX_ENGINE_BUGS
    nMode = mode;
#endif
    switch (mode) {
    case 0:
        nMode = CAurScene::ENABLE_FADE;
        break;
    case 1:
        nMode = CAurScene::DISABLE_FADE;
        break;
    case 2:
        nMode = CAurScene::ALWAYS_FADE;
        break;
    }
    m_pScene->SetGeomFadeProperties(nMode);
}

int CSWCArea::SetFog(float fNear, float fFar, const Vector& color)
{
    if (m_pScene == 0)
        return 0;
    m_pScene->SetFogRange(fNear, fFar);
    m_fogNear = fNear;
    m_fogFar = fFar;
    SetFogColor(color);
    return 1;
}

// Pushes the fog color to the renderer as a "r g b" console string and caches it in m_fogColor.
int CSWCArea::SetFogColor(const Vector& color)
{
    if (m_pScene == 0)
        return 0;
    m_pScene->SetFogColor(color);
    CExoString s;
    s.Format(const_cast<char*>("%f %f %f"), color.x, color.y, color.z);
    SetClearColor(static_cast<char*>(s.CStr()));
    m_fogColor = color;
    return 1;
}

int CSWCArea::SetWind(unsigned char nWind)
{
    Vector v;
    v.x = 1.0f;
    v.y = 1.0f;
    v.z = 0.0f;
    v = normalize(v);
    if (nWind <= 2) {
        float b = s_fWindVariationB[static_cast<signed char>(nWind)];
        float a = s_fWindVariationA[static_cast<signed char>(nWind)];
        float k = s_fWindScale[static_cast<signed char>(nWind)];
        AurSetGlobalWind(Vector{v.x * k, v.y * k, v.z * k});
        AurSetGlobalWindVariation(a, b);
        m_windPower = nWind;
        return 1;
    }
    return 0;
}

CSWMiniGame* CSWCArea::RestartMiniGame()
{
    if (m_pMiniGame == 0)
        return 0;
    CSWMiniGame* pNew = new CSWMiniGame(this);
    int i;
    int nTracks = m_pMiniGame->m_protoTracks.m_count;
    for (i = 0; i < nTracks; i++) {
        SWMGTrackInfo* pTrack = m_pMiniGame->GetProtoTrack(i);
        pNew->AddTrack(pTrack->m_resTrack, pTrack->m_vPosition);
    }
    int nObstacles = m_pMiniGame->m_obstacleIds.m_count;
    for (i = 0; i < nObstacles; i++) {
        CSWMGObstacle* pObstacle = m_pMiniGame->GetObstacle(i);
        CAurObject* pGob = pObstacle->m_pGob;
        CResRef resName(static_cast<char*>(pGob->GetModelName()));  // CAurObject::GetModelName is void*
        pNew->AddObstacle(resName, pGob->GetPosition());
    }
    if (pNew->Load() == 0)
        return 0;
    pNew->SetCamera(m_pMiniGame->m_pCamera);
    delete m_pMiniGame;
    m_pMiniGame = pNew;
    pNew->Go();
    return m_pMiniGame;
}

CSWCRoom* CSWCArea::GetRoom(const Vector& pos)
{
    int nRoom = GetRoomIndex(pos, 0);
    if (nRoom == -1)
        return 0;
    return &m_paRooms[nRoom];
}

CSWCRoom* CSWCArea::GetRoom(const CExoString& sRoom)
{
    CSWCRoom* pFound = 0;
    for (int i = 0; i < m_nRooms; i++) {
        CResRef resRoom = m_paRooms[i].GetResRef();
        CExoString sName;
        resRoom.CopyToString(sName);
        if (sRoom.CompareNoCase(sName.CStr()) != 0) {
            pFound = &m_paRooms[i];
            break;
        }
    }
    return pFound;
}

// Resolves the server area from this area's object id on first use, then back-attaches.
CSWSArea* CSWCArea::GetServerArea()
{
    if (m_pServerArea == 0) {
        CServerExoApp* pApp = g_pAppManager->m_pServerExoApp;
        m_pServerArea = pApp->GetAreaByGameObjectID(pApp->ClientToServerObjectId(m_objectId));
        if (m_pServerArea != 0)
            m_pServerArea->AttachmentFromClientArea(this);
    }
    return m_pServerArea;
}

void CSWCArea::StartSounds()
{
    g_pExoSound->SetSoundMode(CExoSound::CEXOSOUND_MODE_GENERIC, 0);
    g_pAppManager->m_pClientExoApp->StopMenuMusic();
#if KOTOR1
    g_pAppManager->m_pClientExoApp->StopLoadMusic();
    m_pAmbientSound->StartSounds();
#else
    m_pAmbientSound->StartSounds();
    g_pAppManager->m_pClientExoApp->StopLoadMusic();
#endif
}

void CSWCArea::DisplayAllTriggers(int b)
{
    int i;
    for (i = m_triggerIdList.m_count - 1; i >= 0; i--) {
        CSWCTrigger* pTrigger = g_pAppManager->m_pClientExoApp->GetTriggerByGameObjectID(
            m_triggerIdList.m_pArray[i]);
        pTrigger->SpecialDisplayTrigger(b);
    }
}

void CSWCArea::UpdateSoundObjectsTimeOfDay()
{
    int nCount = m_soundObjectIdList.m_count;
    for (int i = 0; i < nCount; i++) {
        CSWCSoundObject* pSound = g_pAppManager->m_pClientExoApp->GetSoundObjectByGameObjectID(
            m_soundObjectIdList.m_pArray[i]);
        if (pSound != 0)
            pSound->UpdateTimeOfDay();
    }
}

// Drives the day/night transition. While one is latched it lerps the sun ambient and diffuse
// colors, the fog color and the fog near/far between the night and day sets against the module's
// time-of-day fraction, settles on the end state (dawn to day, dusk to night) at fraction 1, then
// updates every sound object and the ambient sound. deltaTime is unused: the fraction comes from the
// module clock.
void CSWCArea::UpdateDayNightCycle(float deltaTime)
{
    K2_UNUSED(deltaTime);
    Vector vFogColor = {0.0f, 0.0f, 0.0f};
    CSWCAreaVector2 vFog;
    Vector vSunAmb;
    Vector vSunDiff;
    if (m_v2iDawnDusk.x == 0 && m_v2iDawnDusk.y == 0)
        return;
    CSWCModule* pModule = g_pAppManager->m_pClientExoApp->GetModule();
    if (pModule == 0)
        return;
    float fTime = pModule->m_fTimeOfDay;
    float fMax = pModule->m_fHourLengthSec;
    int nDawn = m_v2iDawnDusk.x;
    if (m_bDayNightTransitioning == 0)
        m_bDayNightTransitioning = 1;
    if (nDawn != 0) {
        if (fTime >= fMax) {
            // dawn complete: settle on day
            projectionalpha = 0.05f;
            shadowalpha = static_cast<float>(m_shadowOpacity) / 100.0f;
            m_bDayNightTransitioning = 0;
            m_v2iDawnDusk.x = 0;
            vSunAmb = m_vSunAmbient;
            vSunDiff = m_vSunDiffuse;
            vFogColor = m_vDayFogColor;
            vFog.x = m_sunFogNear;
            vFog.y = m_sunFogFar;
            UpdateShadowingLights();
            m_isNight = 0;
        } else {
            // dawn in progress: night -> day
            float fRatio = fTime / fMax;
            projectionalpha = fRatio * 0.05f + 0.0f;
            Vector vAmbDelta = m_vSunAmbient - m_vMoonAmbient;
            Vector vDiffDelta = m_vSunDiffuse - m_vMoonDiffuse;
            Vector vFogDelta = m_vDayFogColor - m_vNightFogColor;
            vSunAmb = vAmbDelta * fRatio + m_vMoonAmbient;
            vSunDiff = vDiffDelta * fRatio + m_vMoonDiffuse;
            vFogColor = vFogDelta * fRatio + m_vNightFogColor;
            vFog.x = m_moonFogNear + fRatio * (m_sunFogNear - m_moonFogNear);
            vFog.y = m_moonFogFar + fRatio * (m_sunFogFar - m_moonFogFar);
        }
    } else if (m_v2iDawnDusk.y != 0) {
        if (fTime >= fMax) {
            // dusk complete: settle on night
            projectionalpha = 0.0f;
            shadowalpha = static_cast<float>(m_shadowOpacity) / 100.0f;
            m_v2iDawnDusk.y = 0;
            m_bDayNightTransitioning = 0;
            vSunAmb = m_vMoonAmbient;
            vSunDiff = m_vMoonDiffuse;
            vFogColor = m_vNightFogColor;
            vFog.x = m_fogNear;
            vFog.y = m_fogFar;
            UpdateShadowingLights();
            m_isNight = 1;
        } else {
            // dusk in progress: day -> night
            float fRatio = fTime / fMax;
            projectionalpha = 0.05f - fRatio * 0.05f;
            Vector vAmbDelta = m_vMoonAmbient - m_vSunAmbient;
            Vector vDiffDelta = m_vMoonDiffuse - m_vSunDiffuse;
            Vector vFogDelta = m_vNightFogColor - m_vDayFogColor;
            vSunAmb = vAmbDelta * fRatio + m_vSunAmbient;
            vSunDiff = vDiffDelta * fRatio + m_vSunDiffuse;
            vFogColor = vFogDelta * fRatio + m_vDayFogColor;
            vFog.x = m_sunFogNear + fRatio * (m_moonFogNear - m_sunFogNear);
            vFog.y = m_sunFogFar + fRatio * (m_moonFogFar - m_sunFogFar);
        }
    } else {
        vSunDiff = Vector{0.0f, 0.0f, 0.0f};
        vSunAmb = Vector{0.0f, 0.0f, 0.0f};
    }
    float fHalf = fMax * 0.5f;
    if (fTime >= fHalf && m_bDayNightSwitchPending != 0) {
        if (m_v2iDawnDusk.y != 0)
            m_isNight = 1;
        else if (m_v2iDawnDusk.x != 0)
            m_isNight = 0;
        UpdateShadowingLights();
        m_bDayNightSwitchPending = 0;
    }
    if (fTime < fMax) {
        if (m_bDayNightSwitchPending != 0)
            shadowalpha = static_cast<float>(m_shadowOpacity) / 100.0f -
                (fTime / fHalf) * (static_cast<float>(m_shadowOpacity) / 100.0f);
        else
            shadowalpha = (fTime / fHalf + -1.0f) * (static_cast<float>(m_shadowOpacity) / 100.0f) + 0.0f;
    }
    char buf[128];
    sprintf_s(buf, sizeof(buf), "sun gidy_sun_amb color %f %f %f", vSunAmb.x, vSunAmb.y, vSunAmb.z);
    AurControlPart(buf);
    sprintf_s(buf, sizeof(buf), "sun gidy_sun_diff color %f %f %f", vSunDiff.x, vSunDiff.y, vSunDiff.z);
    AurControlPart(buf);
    m_fogNear = vFog.x;
    m_fogFar = vFog.y;
    m_pScene->SetFogRange(vFog.x, vFog.y);
    m_pScene->SetFogColor(vFogColor);
    sprintf_s(buf, sizeof(buf), "%f %f %f", vFogColor.x, vFogColor.y, vFogColor.z);
    SetClearColor(buf);
    UpdateSoundObjectsTimeOfDay();
    m_pAmbientSound->UpdateTimeOfDay();
}

struct CSWCAreaVec3 {
    float x, y, z;
    CSWCAreaVec3(float a, float b, float c) : x(a), y(b), z(c) {}
};

// Runs the client area's per-frame tick. It repositions the weather emitters around the camera,
// drives the lightning state machine, ticks the wind, day/night and weather-transition timers,
// animates the scene and drains the emitter list awaiting deletion.
void CSWCArea::Update(float deltaTime)
{
    int i;
    unsigned int nDay, nTime;
    unsigned int dDay, dTime;
    CAurCamera* pCamera;
    CWorldTimer* pTimer = g_pAppManager->m_pClientExoApp->GetWorldTimer();
    pTimer->GetWorldTime(&nDay, &nTime);
    pTimer = g_pAppManager->m_pClientExoApp->GetWorldTimer();
    pTimer->SubtractWorldTimes(nDay, nTime, m_nLastUpdateDay, m_nLastUpdateTime, &dDay, &dTime);
    m_nLastUpdateDay = nDay;
    m_nLastUpdateTime = nTime;
    float fDelta = static_cast<float>(dTime) / 1000.0f;
    if (m_pScene == 0)
        return;
    CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetPlayerCreature();
    pCamera = g_pAppManager->m_pClientExoApp->GetModuleCamera();
#if !KOTOR1
    g_pWeatherCamera = pCamera;
#endif
#if KOTOR1
    // K1 places the six weather emitters on a fixed 3x2 grid in the camera's ground-plane frame, 10
    // apart, anchored at the player's position 15 above the ground; every emitter is lowered 5 except
    // the player's own (index 4). There is no per-room weather disable, and a strike plays "flash0N"
    // with no thunder.
    if (pPlayer != 0 && pCamera != 0) {
        Vector vPosition;
        Vector vDir;
        Vector vRight;
        vPosition = pPlayer->m_position;
        vPosition.z += 15.0f;
        vDir = pCamera->GetOrientation().zdir();
        vDir.z = 0.0f;
        vDir = normalize(vDir);
        vRight = cross(vDir, Vector(0.0f, 0.0f, 1.0f));
        vRight = normalize(vRight) * 10.0f;
        Vector vForward = vDir * 10.0f;
        vRight.z = 0.0f;
        vForward.z = 0.0f;
        vPosition -= vRight;
        for (short j = 0, nEffect = 0; j < 2; j++) {
            for (short k = 0; k < 3; k++, nEffect++) {
                if (m_apWeatherGobs[nEffect] != 0) {
                    m_apWeatherGobs[nEffect]->SetOrientation(YawPitchRoll(Yaw(vDir), 0.0f, 0.0f));
                    if (k == 1 && j == 0) {
                        m_apWeatherGobs[nEffect]->SetPosition(vPosition + vRight * k + vForward * j);
                    } else {
                        m_apWeatherGobs[nEffect]->SetPosition(vPosition + vRight * k + vForward * j - Vector(0.0f, 0.0f, 5.0f));
                    }
                }
            }
        }
        if (m_pLightningGob != 0) {
            int bDo;
            if (!(m_fLightningFlashTime != 0.0f)) {
                bDo = 1;
            } else if (m_fLightningFlashTime <= fDelta) {
                m_fLightningFlashTime = 0.0f;
                SetLightningDone();
                bDo = 1;
            } else {
                m_fLightningFlashTime = m_fLightningFlashTime - fDelta;
                bDo = 0;
            }
            int bStrike = bDo;
            if (m_fLightningDelay != 0.0f) {
                if (m_fLightningDelay <= fDelta) {
                    m_fLightningDelay = 0.0f;
                } else {
                    m_fLightningDelay = m_fLightningDelay - fDelta;
                    bStrike = 0;
                }
            }
            if (bStrike) {
                m_fLightningDelay = static_cast<float>(rand_wincompatible() % 5000) / 1000.0f + 5.0f;
                if (rand_wincompatible() % 100 < m_chanceLightning) {
                    if ((rand_wincompatible() & 1) != 0) {
                        float fX = pPlayer->m_position.x;
                        float fY = pPlayer->m_position.y;
                        float fZ = pPlayer->m_position.z + 10.0f;
                        int nSignX = rand_wincompatible();
                        int nRandX = rand_wincompatible();
                        float fDX = static_cast<float>(nRandX % 100) / 10.0f;
                        if ((nSignX & 1) == 0)
                            fDX = -fDX;
                        fX = fX + fDX;
                        int nSignY = rand_wincompatible();
                        int nRandY = rand_wincompatible();
                        float fDY = static_cast<float>(nRandY % 100) / 10.0f;
                        if ((nSignY & 1) == 0)
                            fDY = -fDY;
                        fY = fY + fDY;
                        m_pLightningGob->AttachToScene(m_pScene);
                        Vector vStrike;
                        vStrike.x = fX;
                        vStrike.y = fY;
                        vStrike.z = fZ;
                        m_pLightningGob->SetPosition(vStrike);
                        char buf[16];
                        sprintf_s(buf, sizeof(buf), "flash0%i", rand_wincompatible() % 3 + 1);
                        float fParam, fDuration;
                        m_pLightningGob->GetAnimation(buf, &fParam, &fDuration);
                        m_fLightningFlashTime = fDuration;
                        m_pLightningGob->PlayAnimation(buf, 1.0f, 3, 0.0f);
                        s_shadowAlphaSaved = shadowalpha;
                        shadowalpha = shadowalpha * 0.4f;
                        g_pAppManager->m_pClientExoApp->GetInGameGui();
                    }
                }
            }
        }
    }
#else
    if (pPlayer != 0 && pCamera != 0) {
        Vector vPosition;
        Vector vDir;
        Vector vRight;
        Vector vForward;
        Vector vPos = pPlayer->m_position;
        char cDisable = 0;
#if !KOTOR1
        CSWSArea* pServerArea = GetServerArea();
        if (pServerArea != 0) {
            unsigned char bHasWeather = 0;
            for (short j = 0; j < 6; j++) {
                if (m_apWeatherGobs[j] != 0) {
                    bHasWeather = 1;
                    break;
                }
            }
            cDisable = pServerArea->GetRoomDisableWeather(vPos);
            if (cDisable != 0) {
                if (bHasWeather)
                    SetWeather(0, 0.0f);
            } else if (!bHasWeather) {
                SetWeather(m_weatherType, m_vWeatherPercentWindTimer.x);
            }
        }
#endif
        vPosition = pCamera->GetPosition();
        vPosition.z = vPos.z + 8.0f;
        vDir = pCamera->GetOrientation().zdir();
        vDir.z = 0.0f;
        vDir = normalize(vDir);
        vRight = cross(vDir, Vector(0.0f, 0.0f, 1.0f));
        vForward = vDir;
        vRight.z = 0.0f;
        vForward.z = 0.0f;
        static const CSWCAreaVec3 s_weatherOffsets[6] = {
            CSWCAreaVec3(0.0f, 4.5f, 0.0f),
            CSWCAreaVec3(-3.8971145f, 2.2499998f, 5.0f),
            CSWCAreaVec3(-3.8971145f, -2.2499998f, 5.0f),
            CSWCAreaVec3(0.0f, -4.5f, 0.0f),
            CSWCAreaVec3(3.8971145f, -2.2499998f, 5.0f),
            CSWCAreaVec3(3.8971145f, 2.2499998f, 5.0f),
        };
        for (short j = 0; j < 6; j++) {
            if (m_apWeatherGobs[j] != 0) {
                m_apWeatherGobs[j]->SetOrientation(YawPitchRoll(Yaw(vDir), 0.0f, 0.0f));
                m_apWeatherGobs[j]->SetPosition(vPosition + vRight * s_weatherOffsets[j].x + vForward * s_weatherOffsets[j].y +
                                                Vector(0.0f, 0.0f, s_weatherOffsets[j].z));
            }
        }
        if (m_pLightningGob != 0 && cDisable == 0) {
            int bDo;
            if (!(m_fLightningFlashTime != 0.0f)) {
                bDo = 1;
            } else if (m_fLightningFlashTime <= fDelta) {
                m_fLightningFlashTime = 0.0f;
                SetLightningDone();
                bDo = 1;
            } else {
                m_fLightningFlashTime = m_fLightningFlashTime - fDelta;
                bDo = 0;
            }
            int bStrike = bDo;
            if (m_fLightningDelay != 0.0f) {
                if (m_fLightningDelay <= fDelta) {
                    m_fLightningDelay = 0.0f;
                } else {
                    m_fLightningDelay = m_fLightningDelay - fDelta;
                    bStrike = 0;
                }
            }
            if (bStrike) {
                m_fLightningDelay = static_cast<float>(rand_wincompatible() % 5000) / 1000.0f + 5.0f;
                if (rand_wincompatible() % 100 < m_chanceLightning) {
                    if ((rand_wincompatible() & 1) != 0) {
                        float fX = pPlayer->m_position.x;
                        float fY = pPlayer->m_position.y;
                        float fZ = pPlayer->m_position.z + 10.0f;
                        int nSignX = rand_wincompatible();
                        int nRandX = rand_wincompatible();
                        float fDX = static_cast<float>(nRandX % 100) / 10.0f;
                        if ((nSignX & 1) == 0)
                            fDX = -fDX;
                        fX = fX + fDX;
                        int nSignY = rand_wincompatible();
                        int nRandY = rand_wincompatible();
                        float fDY = static_cast<float>(nRandY % 100) / 10.0f;
                        if ((nSignY & 1) == 0)
                            fDY = -fDY;
                        fY = fY + fDY;
                        m_pLightningGob->AttachToScene(m_pScene);
                        Vector vStrike;
                        vStrike.x = fX;
                        vStrike.y = fY;
                        vStrike.z = fZ;
                        m_pLightningGob->SetPosition(vStrike);
                        char buf[16];
                        sprintf_s(buf, sizeof(buf), "flash0%i", rand_wincompatible() % 3 + 1);
                        float fParam, fDuration;
                        m_pLightningGob->GetAnimation(buf, &fParam, &fDuration);
                        m_fLightningFlashTime = fDuration;
                        m_pLightningGob->PlayAnimation(buf, 1.0f, AnimRun::kAnimOnce | AnimRun::kAnimNoBlendIn | AnimRun::kAnimNoReuse, 0.0f);
                        s_shadowAlphaSaved = shadowalpha;
                        shadowalpha = shadowalpha * 0.4f;
                        m_pAmbientSound->Thunder(0);
                        g_pAppManager->m_pClientExoApp->GetInGameGui();
                    } else {
                        m_pAmbientSound->Thunder(1);
                    }
                }
            }
        }
    }
#endif
    if (m_windPower == 1 || m_windPower == 2) {
        if (m_vWeatherPercentWindTimer.y <= fDelta) {
            switch (m_windPower) {
            case 1:
                rand_wincompatible();
                break;
            case 2:
                rand_wincompatible();
                break;
            }
            m_vWeatherPercentWindTimer.y = static_cast<float>(rand_wincompatible() % 5000) / 1000.0f + 5.0f;
        } else {
            m_vWeatherPercentWindTimer.y -= fDelta;
        }
    }
    if (m_dayNightCycle != 0)
        UpdateDayNightCycle(fDelta);
    if (m_isNight != 0 && m_bShadowLightsChanged != 0)
        m_bShadowLightsChanged = 0;
    if (m_weatherTransitionTime != 0) {
        if (m_weatherTransitionTime > dTime) {
            m_vWeatherPercentWindTimer.x = (static_cast<float>(6000 - m_weatherTransitionTime) / 6000.0f) * 100.0f;
            switch (m_weatherType) {
            case WEATHER_RAIN:
                SetWeather(WEATHER_RAIN, m_vWeatherPercentWindTimer.x);
                break;
            case WEATHER_SNOW:
                SetWeather(WEATHER_SNOW, m_vWeatherPercentWindTimer.x);
                break;
            case WEATHER_CLEAR:
                m_vWeatherPercentWindTimer.x = (static_cast<float>(m_weatherTransitionTime) / 6000.0f) * 100.0f;
                SetWeather(m_nCurrentWeather, m_vWeatherPercentWindTimer.x);
                break;
            }
            m_weatherTransitionTime -= dTime;
        } else {
            m_weatherTransitionTime = 0;
            SetWeather(m_weatherType, 100.0f);
        }
    }
    m_pAmbientSound->Update();
    CWorldTimer* pAnimTimer = g_pAppManager->m_pClientExoApp->GetAnimationTimer();
    pAnimTimer->SetSnapshotTime();
    CAurScene* pScene = m_pScene;
    pAnimTimer = g_pAppManager->m_pClientExoApp->GetAnimationTimer();
    long long nDiff = pAnimTimer->GetSnapshotTimeDifference();
    pScene->Animate(static_cast<float>(nDiff) / 1000000.0f);
    if (m_pMiniGame != 0)
        m_pMiniGame->Update(deltaTime);
#if !KOTOR1
    for (i = m_toBeDeletedEmitters.m_count - 1; i >= 0; i--) {
        Gob* pEmitter = static_cast<Gob*>(m_toBeDeletedEmitters[i]);
        if (pEmitter != 0) {
            // The live-particle count belongs to PartEmitter, not to Part, so the part is
            // downcast.
            PartEmitter* pOmen = static_cast<PartEmitter*>(pEmitter->GetPart(const_cast<char*>("OmenEmitter01")));
            if (pOmen != 0) {
                if (pOmen->m_lParticles.m_count == 0) {
                    pEmitter->AttachToScene(0);
                    delete pEmitter;
                    m_toBeDeletedEmitters.DelIndex(i);
                }
            } else {
                pEmitter->AttachToScene(0);
                delete pEmitter;
                m_toBeDeletedEmitters.DelIndex(i);
            }
        }
    }
#endif
}

unsigned int CSWCArea::GetSurfaceMaterial(Vector pos)
{
    if (g_pAppManager->m_pServerExoApp == 0)
        return 0;
    CSWSModule* pModule = g_pAppManager->m_pServerExoApp->GetModule();
    if (pModule == 0)
        return 0;
    CSWSArea* pArea = pModule->GetArea();
    if (pArea == 0)
        return 0;
    return pArea->GetSurfaceMaterial(pos);
}

void CSWCArea::UnhighlightAreaTransitions()
{
    int i = m_triggerIdList.m_count;
    while (i > 0) {
        i--;
        CSWCTrigger* pTrig = g_pAppManager->m_pClientExoApp->GetTriggerByGameObjectID(
            m_triggerIdList.m_pArray[i]);
        if (pTrig != 0 && pTrig->m_bIsTrap == 0 && pTrig->m_displayState != 0) {
            if (g_pAppManager->m_pClientExoApp->GetDebugMode() == 0)
                pTrig->DisplayTrigger(0);
        } else {
            CSWCDoor* pDoor = g_pAppManager->m_pClientExoApp->GetDoorByGameObjectID(
                m_triggerIdList.m_pArray[i]);
            if (pDoor != 0) {
                pDoor->GetAnimationBase()->SetOverlayAnimation(SERVER_ANIMATION_DOOR_TRANSITION, 0);
                if (pDoor->GetState() == CSWCDoor::DOOR_STATE_CLOSED)
                    pDoor->SetAnimation(SERVER_ANIMATION_CLOSED, 0, 0);
                else if (pDoor->GetState() == CSWCDoor::DOOR_STATE_OPEN1)
                    pDoor->SetAnimation(SERVER_ANIMATION_DOOR_OPEN1, 0, 0);
                else if (pDoor->GetState() == CSWCDoor::DOOR_STATE_OPEN2)
                    pDoor->SetAnimation(SERVER_ANIMATION_DOOR_OPEN2, 0, 0);
                else if (pDoor->GetState() == CSWCDoor::DOOR_STATE_DESTROYED)
                    pDoor->SetAnimation(SERVER_ANIMATION_DESTROYED, 0, 0);
                m_triggerIdList.Remove(pDoor->m_objectId);
            }
        }
    }
}

void CSWCArea::HiliteAreaObjects(int bHilite)
{
    for (int i = 0; i < m_objectIdList.m_count; i++) {
        CGameObject* pObj = g_pAppManager->m_pClientExoApp->GetGameObject(m_objectIdList.m_pArray[i]);
        if (pObj == 0)
            continue;
        CSWCObject* pCObj = static_cast<CSWCObject*>(pObj->AsSWCObject());
        if (pCObj == 0)
            continue;
        if (pCObj->m_fadeState == 0)
            continue;
        switch (pCObj->m_objectType) {
        case GAME_OBJECT_TYPE_CREATURE: {
            CSWCCreature* pCreature = pCObj->AsSWCCreature();
            if (bHilite != 0) {
                if (pCreature == g_pAppManager->m_pClientExoApp->GetPlayerCreature())
                    pCObj->Hilite(Vector{1.0f, 1.0f, 1.0f}, 2, 0.0f, 1);
                else if (pCreature->m_nReputation == 1)
                    pCObj->Hilite(Vector{0.3f, 1.0f, 0.3f}, 2, 0.0f, 1);
                else if (pCreature->m_nReputation == 0)
                    pCObj->Hilite(Vector{0.4f, 0.4f, 1.0f}, 2, 0.0f, 1);
                else
                    pCObj->Hilite(Vector{1.0f, 0.1f, 0.1f}, 2, 0.0f, 1);
            } else {
                pCreature->SetPopUpBubbleDecayTime(0.0f);
                pCObj->UnHilite(2);
            }
            break;
        }
        case GAME_OBJECT_TYPE_ITEM:
            if (bHilite != 0)
                pCObj->Hilite(Vector{0.3f, 1.0f, 1.0f}, 2, 0.0f, 1);
            else
                pCObj->UnHilite(2);
            break;
        case GAME_OBJECT_TYPE_PLACEABLE:
            if (bHilite != 0)
                pCObj->Hilite(Vector{0.3f, 1.0f, 1.0f}, 2, 0.0f, 1);
            else
                pCObj->UnHilite(2);
            break;
        case GAME_OBJECT_TYPE_DOOR:
            if (bHilite != 0)
                pCObj->Hilite(Vector{0.3f, 1.0f, 1.0f}, 2, 0.0f, 1);
            else
                pCObj->UnHilite(2);
            break;
        }
    }
}

int CSWCArea::ApplyFireAndForgetVisualEffect(unsigned short nEffect, Vector pos)
{
    CSWCVisualEffect* pEffect = new CSWCVisualEffect(1);
    if (pEffect->LoadEffect(nEffect) == 0) {
        delete pEffect;
        return 0;
    }
    pEffect->AttachToScene(m_pScene);
    pEffect->m_bImpactOnly = 1;
    pEffect->m_bDeleteWhenFinished = 1;
    pEffect->SetPosition(pos);
    pEffect->SetAnimation(1);
    pEffect->DoVFXRumble();
    return 1;
}

int CSWCArea::SetGlobalLightAmbient(int a, Vector color)
{
    K2_UNUSED(a);
    if (m_pScene == 0)
        return 0;
    char buf[128];
    sprintf_s(buf, sizeof(buf), "sun gidy_sun_amb color %f %f %f", color.x, color.y, color.z);
    AurControlPart(buf);
    return 1;
}

void CSWCArea::AddMapPin(CSWCMapPin* pPin)
{
    m_mapPins.Add(pPin);
}

void CSWCArea::RemoveMapPin(unsigned int nId)
{
    int nCount = m_mapPins.m_count;
    for (int i = 0; i < nCount; i++) {
        CSWCMapPin* pPin = m_mapPins.m_pArray[i];
        if (pPin->m_nPinId != nId)
            continue;
        if (pPin->m_nPinType != 1)
            continue;
        m_mapPins.DelIndex(i);
        delete pPin;
    }
}

// Adds a corpse id to a ring of 4. On wraparound (insert caught up with oldest) the overwritten
// corpse is faded out (and its body-bag placeable flagged visible) before the slot is recycled.
void CSWCArea::AddCorpse(unsigned long long objectId)
{
    unsigned char nOld = m_nNextCorpse;
    unsigned char nInsert = nOld + 1;
    m_nNextCorpse = nInsert;
    m_aCorpseIds[nOld] = objectId;
    if (nInsert > 3) {
        m_nNextCorpse = 0;
        nInsert = 0;
    }
    if (m_nOldestCorpse == nInsert) {
        CSWCCreature* pCorpse = g_pAppManager->m_pClientExoApp->GetCreatureByGameObjectID(
            m_aCorpseIds[nInsert]);
        if (pCorpse != 0) {
            CSWCPlaceable* pPlaceable = g_pAppManager->m_pClientExoApp->GetPlaceableByGameObjectID(
                pCorpse->m_oidBodyBag);
            if (pPlaceable != 0) {
                CSWSPlaceable* pServerPlaceable = pPlaceable->GetServerPlaceable();
                if (pServerPlaceable != 0)
                    pServerPlaceable->m_bIsBodyBagVisible = 1;
                static_cast<CSWCObject*>(pPlaceable)->SetDesiredFadeState(1, 0, 0, 0);
            }
            static_cast<CSWCObject*>(pCorpse)->SetFadeState(1);
            static_cast<CSWCObject*>(pCorpse)->SetDesiredFadeState(0, 1, 45000, 1000);
            static_cast<CSWCObject*>(pCorpse)->m_bPendingRemoval = 1;
        }
        m_aCorpseIds[m_nOldestCorpse] = OBJECT_INVALID;
        unsigned char nOldest = m_nOldestCorpse + 1;
        if (nOldest > 3)
            nOldest = 0;
        m_nOldestCorpse = nOldest;
    }
}

int CSWCArea::ParentCorpseExists(unsigned long long objectId)
{
    for (int i = 0; i < 4; i++) {
        CSWCCreature* pCorpse = g_pAppManager->m_pClientExoApp->GetCreatureByGameObjectID(
            m_aCorpseIds[i]);
        if (pCorpse != 0 && pCorpse->m_oidBodyBag == objectId)
            return 1;
    }
    return 0;
}

#if !KOTOR1
void CSWCArea::AddToBeDeletedEmitter(CAurObject* pEmitter)
{
    if (pEmitter == 0)
        return;
    m_toBeDeletedEmitters.Add(pEmitter);
}
#endif

void CSWCArea::ClearAllMapPins()
{
    int nCount = m_mapPins.m_count;
    for (int i = 0; i < nCount; i++) {
        CSWCMapPin* pPin = m_mapPins.m_pArray[i];
        if (pPin != 0)
            delete pPin;
    }
    m_mapPins.SetSize(0);
}

void CSWCArea::ChangeTriggerDisplay(int b)
{
    int i;
    for (i = m_triggerIdList.m_count - 1; i >= 0; i--) {
        CSWCTrigger* pTrigger = g_pAppManager->m_pClientExoApp->GetTriggerByGameObjectID(
            m_triggerIdList.m_pArray[i]);
        if (pTrigger == 0)
            continue;
        if (pTrigger->m_bAreaTransition != 0)
            continue;
        if (pTrigger->m_bIsTrap != 0)
            continue;
        pTrigger->DisplayTrigger(b);
    }
}

int CSWCArea::SetGlobalLightDiffuse(int b, Vector color)
{
    if (m_pSunGob == 0)
        return 0;
    if (b != 0) {
        char buf[128];
        sprintf_s(buf, sizeof(buf), "sun gidy_sun_diff color %f %f %f", color.x, color.y, color.z);
        AurControlPart(buf);
    } else {
        m_pSunGob->AttachToScene(0);
    }
    return 1;
}

void CSWCArea::SetLightningDone()
{
    shadowalpha = s_shadowAlphaSaved;
    m_fLightningDelay = static_cast<float>(rand_wincompatible() % 5000) / 1000.0f + 5.0f;
    if (m_pLightningGob != 0)
        m_pLightningGob->AttachToScene(0);
}

int CSWCArea::LoadArea(CAurCamera* pCamera, CGuiAreaLoadscreen* pLoadscreen, int nFlags)
{
    K2_UNUSED(pLoadscreen); K2_UNUSED(nFlags);
    CSWCMessage* pMsg = g_pAppManager->m_pClientExoApp->GetSWCMessage();
    if (pMsg == 0)
        return 0;

    m_objectId = pMsg->ReadOBJECTIDClient();
    CResRef resArea;
    resArea = pMsg->ReadCResRef(16);
    m_areaResRef = resArea;
    m_areaName = pMsg->ReadCExoLocStringClient();
    m_oidLastWeaponUsed = pMsg->ReadINT(32);
    m_nEntryY = pMsg->ReadINT(32);
    m_nEntryZ = pMsg->ReadINT(32);
    m_nAreaFlags = pMsg->ReadDWORD(32);
    m_cameraStyle = pMsg->ReadINT(32);
    m_defaultEnvMap = pMsg->ReadCResRef(16);

    if (pMsg->ReadBYTE(8)) {
        m_pMiniGame = new CSWMiniGame(this);
        AurDisableInterleavedAnimations();
    } else {
        AurEnableInterleavedAnimations();
    }

    m_moonAmbientColor = pMsg->ReadDWORD(32);
    m_moonDiffuseColor = pMsg->ReadDWORD(32);
    m_moonFogOn = pMsg->ReadBYTE(8);
    m_moonFogColor = pMsg->ReadDWORD(32);
    m_moonFogNear = pMsg->ReadFLOAT(1.0f, 32);
    m_moonFogFar = pMsg->ReadFLOAT(1.0f, 32);
    m_moonShadows = pMsg->ReadBOOL();
    m_sunAmbientColor = pMsg->ReadDWORD(32);
    m_sunDiffuseColor = pMsg->ReadDWORD(32);
    m_sunFogOn = pMsg->ReadBYTE(8);
    m_nFogColor = pMsg->ReadDWORD(32);
    m_sunFogNear = pMsg->ReadFLOAT(1.0f, 32);
    m_sunFogFar = pMsg->ReadFLOAT(1.0f, 32);
    m_sunShadows = pMsg->ReadBOOL();
    m_dayNightCycle = pMsg->ReadBYTE(8) & 0xff;
    m_isNight = pMsg->ReadBYTE(8) & 0xff;
    m_dynAmbientColor = pMsg->ReadDWORD(32);
    m_noRest = pMsg->ReadBYTE(8) & 0xff;
    m_shadowOpacity = pMsg->ReadBYTE(8);
    m_pAmbientSound->LoadFromMessage(pMsg);

    CSWCModule* pModule = g_pAppManager->m_pClientExoApp->GetModule();
    unsigned char nModState = pMsg->ReadBYTE(8);
    unsigned int nModTimeMs = pMsg->ReadDWORD(32);
    int nModCalendarHour = pMsg->ReadBYTE(8) & 0xff;
    int nModCalendarDay = pMsg->ReadBYTE(8) & 0xff;
    int nModCalendarMonth = pMsg->ReadBYTE(8) & 0xff;
    unsigned int nModCalendarYear = pMsg->ReadDWORD(32);
    unsigned char bModEc = pMsg->ReadBYTE(8);
    unsigned char bModEd = pMsg->ReadBYTE(8);

    m_grassTexName = pMsg->ReadCResRef(16);
    m_grassDensity = pMsg->ReadFLOAT(1.0f, 32);
    m_grassQuadSize = pMsg->ReadFLOAT(1.0f, 32);
    m_grassDiffuse = pMsg->ReadDWORD(32);
    m_grassAmbient = pMsg->ReadDWORD(32);
#if !KOTOR1
    m_grassEmissive = pMsg->ReadDWORD(32);
#endif
    for (int i = 0; i < 4; i++)
        m_grassProb[i] = pMsg->ReadFLOAT(1.0f, 32);
    CAurGrassInfo grassInfo;
    m_grassTexName.CopyToString(grassInfo.m_sName);
    grassInfo.m_fDensity = m_grassDensity;
    grassInfo.m_fQuadSize = m_grassQuadSize;
    grassInfo.m_vAmbient.x = static_cast<float>(m_grassAmbient & 0xff) / 255.0f;
    grassInfo.m_vAmbient.y = static_cast<float>((m_grassAmbient >> 8) & 0xff) / 255.0f;
    grassInfo.m_vAmbient.z = static_cast<float>((m_grassAmbient >> 16) & 0xff) / 255.0f;
    grassInfo.m_vDiffuse.x = static_cast<float>(m_grassDiffuse & 0xff) / 255.0f;
    grassInfo.m_vDiffuse.y = static_cast<float>((m_grassDiffuse >> 8) & 0xff) / 255.0f;
    grassInfo.m_vDiffuse.z = static_cast<float>((m_grassDiffuse >> 16) & 0xff) / 255.0f;
#if !KOTOR1
    grassInfo.m_vEmissive.x = static_cast<float>(m_grassEmissive & 0xff) / 255.0f;
    grassInfo.m_vEmissive.y = static_cast<float>((m_grassEmissive >> 8) & 0xff) / 255.0f;
    grassInfo.m_vEmissive.z = static_cast<float>((m_grassEmissive >> 16) & 0xff) / 255.0f;
#endif
    for (int i = 0; i < 4; i++)
        grassInfo.m_fProb[i] = m_grassProb[i];
    int row;
    int nGrass;
    for (row = 0; row < SURFACE_MATERIAL_ROWS; row++) {
        g_pRules->m_p2DArrays->m_pSurfaceMaterial->GetINTEntry(row, CExoString(const_cast<char*>("Grass")), &nGrass);
        if (nGrass != 0)
            AurGrassAddInfo(row, grassInfo);
    }

    m_chanceLightning = pMsg->ReadBYTE(8);
    m_windPower = pMsg->ReadBYTE(8);
    unsigned char nWeatherTypeByte = pMsg->ReadBYTE(8);
    int bHasWeather = pMsg->ReadBOOL();
#if !KOTOR1
    unsigned char nRainByte = pMsg->ReadBYTE(8);
#endif
    m_alphaTest = pMsg->ReadFLOAT(1.0f, 32);

    // The per-area environmental audio effects are name/type/value triples, shared and applied
    // identically to every room via SetRoomEnvAudioProps below.
    CExoString* aEnvNames = 0;
    int* aEnvTypes = 0;
    float* aEnvValues = 0;
    int nEnvAudio = pMsg->ReadINT(32);
    if (nEnvAudio != 0) {
        aEnvNames = new CExoString[nEnvAudio];
        aEnvTypes = new int[nEnvAudio];
        aEnvValues = new float[nEnvAudio];
    }
    for (int i = 0; i < nEnvAudio; i++) {
        aEnvNames[i] = pMsg->ReadCExoString(32);
        aEnvTypes[i] = pMsg->ReadINT(32);
        aEnvValues[i] = pMsg->ReadFLOAT(1.0f, 32);
    }

    // The per-room ambient sound attaches are room name / part name / event name / sound resref
    // quadruples, matched on each room's own resref in the spawn loop below.
    int nRoomSounds = pMsg->ReadINT(32);
    CExoString* aRoomNames = new CExoString[nRoomSounds];
    CExoString* aPartNames = new CExoString[nRoomSounds];
    CExoString* aEventNames = new CExoString[nRoomSounds];
    CResRef* aSoundResRefs = new CResRef[nRoomSounds];
    int i;
    for (i = 0; i < nRoomSounds; i++) {
        aRoomNames[i] = pMsg->ReadCExoString(32);
        pMsg->ReadBOOL();  // discarded
        aPartNames[i] = pMsg->ReadCExoString(32);
        aEventNames[i] = pMsg->ReadCExoString(32);
        aSoundResRefs[i] = pMsg->ReadCResRef(16);
    }

    pMsg->ReadDWORD(32);  // discarded
    m_nWidth = pMsg->ReadINT(32);
    m_nHeight = pMsg->ReadINT(32);
    if (pMsg->MessageReadOverflow(1) != 0) {
        return 0;
    }
    if (bHasWeather)
        StartWeather(nWeatherTypeByte);
    else
        StartWeather(WEATHER_CLEAR);
#if !KOTOR1
    m_chanceRain = nRainByte;
#endif

    m_pScene = NewCAurScene(const_cast<char*>("mainscene"));
    if (m_pScene == 0)
        return 0;
    m_pScene->InitBSP(m_nWidth, m_nHeight, 5, true, 10.0f);

    CLYT* pLayout = new CLYT();
    pLayout->LoadLayout(m_areaResRef);
    m_nRooms = pLayout->GetRoomCount();
    if (m_nRooms != 0)
        m_paRooms = new CSWCRoom[m_nRooms];

    AurTextureMakeCurrent();
    RyanStartTextureSize = usedtexturememory;
    RyanTotalLevelVertices = 0;
    RyanTotalLevelVertSize = 0;
    RyanStartParts = countpart;

    int nWalkableIdx = 0;
    for (i = 0; i < m_nRooms; i++) {
        if ((i % 5) == 0 || i == m_nRooms - 1) {
            g_pAppManager->m_pClientExoApp->SetLoadBarProgress(
                static_cast<int>(static_cast<float>(g_pAppManager->m_pClientExoApp->GetLoadStep(2)) *
                        (static_cast<float>(i + 1) / static_cast<float>(m_nRooms)) +
                    static_cast<float>(g_pAppManager->m_pClientExoApp->GetLoadStep(3)) +
                    static_cast<float>(g_pAppManager->m_pClientExoApp->GetLoadStep(1)) +
                    static_cast<float>(g_pAppManager->m_pClientExoApp->GetLoadStep(0))), 1);
            UpdateScreen(0.033333335f, 0, 0);
        }

        m_paRooms[i].SetRoomInfo(pLayout->GetRoomName(i), pLayout->GetRoomPosition(i));
        m_paRooms[i].SetRoomEnvAudioProps(nEnvAudio, aEnvNames, aEnvTypes, aEnvValues);
        CSWCRoom* pRoom = &m_paRooms[i];
        if (pRoom->m_bRoomNameIsWildcard) {
            pRoom->m_nSceneRoomIndex = -1;
        } else {
            pRoom->m_nSceneRoomIndex = nWalkableIdx;
            nWalkableIdx++;
        }

        Gob* pRoomModel = pRoom->SpawnRoom(m_pScene);
        if (pRoomModel != 0) {
            pRoomModel->PlayAnimation(const_cast<char*>("animloop1"), 1.0f, 8, 0.0f);
            pRoomModel->PlayAnimation(const_cast<char*>("animloop2"), 1.0f, 8, 0.0f);
            pRoomModel->PlayAnimation(const_cast<char*>("animloop3"), 1.0f, 8, 0.0f);
        }

        // Attach this room's ambient sounds where its resref matches a table entry.
        CExoString sCurRoomName(CResRef(m_paRooms[i].m_resRoom).GetResRefStr());
        for (int k = 0; k < nRoomSounds; k++) {
            if (aRoomNames[k] == sCurRoomName && pRoomModel != 0) {
                Gob* pDummy = static_cast<Gob*>(NewCAurObject(const_cast<char*>("MGB_null"), const_cast<char*>("sounddummy"), 0, 0));
                Part* pPart = pRoomModel->GetPart(static_cast<char*>(aPartNames[k].CStr()));
                if (pPart != 0) {
                    CSWBehaviorAttachSound* pBehavior = new CSWBehaviorAttachSound(
                        static_cast<CAurObject*>(pDummy), static_cast<CAurObject*>(pRoomModel), pPart,
                        CResRef(aSoundResRefs[k].GetResRefStr()));
                    pDummy->SetBehavior(pBehavior);
                    pDummy->AttachToScene(m_pScene);
                    pDummy->EnableAlwaysRender();
#if KOTOR1  // K1: the out-of-line IsEmpty
                    if (!aEventNames[k].IsEmpty()) {
#else
                    if (aEventNames[k].m_sString != 0 && *aEventNames[k].m_sString != 0) {
#endif
                        pRoomModel->RegisterCallBack(PlayRoomSoundEvent,
                            static_cast<char*>(aEventNames[k].CStr()), pBehavior, 9999.0f, false);
                    } else {
                        pBehavior->PlaySoundA();
                    }

                    m_behaviorAttachSounds.AddHead(pBehavior);
                }
            }
        }
    }

    delete[] aRoomNames;
    delete[] aPartNames;
    delete[] aEventNames;
    delete[] aSoundResRefs;

    AurTextureMakeCurrent();
    RyanEndParts = countpart;
    RyanEndTextureSize = usedtexturememory;
    RyanLevelTextureSize = RyanEndTextureSize - RyanStartTextureSize;
    RyanLevelTotalParts = RyanEndParts - RyanStartParts;
    RyanLevelVertices = RyanTotalLevelVertices;
    RyanLevelVertSize = RyanTotalLevelVertSize;

    delete[] aEnvNames;
    delete[] aEnvTypes;
    delete[] aEnvValues;

    if (m_pMiniGame != 0) {
        int nTracks = pLayout->GetTrackCount();
        if (nTracks > 0) {
            char sName[17];  // CopyToString writes 17 bytes (NUL at [16])
            for (i = 0; i < nTracks; i++) {
                pLayout->GetTrackName(i).CopyToString(sName);
                m_pMiniGame->AddTrack(CResRef(sName), pLayout->GetTrackPosition(i));
            }
        }
        int nObstacles = pLayout->GetObstacleCount();
        if (nObstacles > 0) {
            char sName[17];
            for (i = 0; i < nObstacles; i++) {
                pLayout->GetObstacleName(i).CopyToString(sName);
                m_pMiniGame->AddObstacle(CResRef(sName), pLayout->GetObstaclePosition(i));
            }
        }
        if (m_pMiniGame->Load() == 0) {
            delete pLayout;
            delete[] m_paRooms;
            m_paRooms = 0;
            return 0;
        }
    }

    pLayout->UnloadLayout();
    delete pLayout;

    if (m_pScene->LoadVisibility(m_areaResRef.GetResRefStr())) {
        m_pScene->SetCurrentRoom(0);
        m_pScene->EnableVisibilityGraph();
    } else {
        m_pScene->DisableVisibilityGraph();
    }

    AurTextureSuspendUpdates();
    g_pAppManager->m_pClientExoApp->GetInGameGui();

    Vector vPosition;
    int nMapPins = pMsg->ReadINT(32);
    int nPin;
    for (nPin = 0; nPin < nMapPins; nPin++) {
        CSWCMapPin* pPin = new CSWCMapPin();
        pPin->m_nPinId = pMsg->ReadOBJECTIDClient();
        vPosition.x = pMsg->ReadFLOAT(1.0f, 32);
        vPosition.y = pMsg->ReadFLOAT(1.0f, 32);
        vPosition.z = pMsg->ReadFLOAT(1.0f, 32);
        pPin->SetPosition(vPosition);
        pPin->m_bActive = pMsg->ReadBOOL();
        pPin->m_sName = pMsg->ReadCExoLocStringClient();
        pPin->m_nPinType = 0;
        AddMapPin(pPin);
    }
    int nReferencePins = pMsg->ReadINT(32);
    for (nPin = 0; nPin < nReferencePins; nPin++) {
        CSWCMapPin* pPin = new CSWCMapPin();
        pPin->m_nPinId = pMsg->ReadINT(32);
        pPin->m_sName = pMsg->ReadCExoString(32);
        vPosition.x = pMsg->ReadFLOAT(1.0f, 32);
        vPosition.y = pMsg->ReadFLOAT(1.0f, 32);
        vPosition.z = pMsg->ReadFLOAT(1.0f, 32);
        pPin->SetPosition(vPosition);
        pPin->m_bActive = 1;
        pPin->m_nPinType = 1;
        AddMapPin(pPin);
    }

    CGameObjectArray* pGameObjArray = g_pAppManager->m_pClientExoApp->GetGameObjectArray();
    unsigned short nSoundObjs = pMsg->ReadWORD(16);
    unsigned short nSoundObj;
    for (nSoundObj = 0; nSoundObj < nSoundObjs; nSoundObj++) {
        CSWCSoundObject* pSound = new CSWCSoundObject();
        pSound->LoadFromMessage(pMsg);
        pSound->AddToArea(this, pGameObjArray);
    }

    unsigned long long oidPlaceable;
#if KOTOR1  // K1: the placeable appearance id is a BYTE on the wire
    unsigned char nPlaceableId;
#else
    int nPlaceableId;
#endif
    Vector vPlaceablePosition;
    Vector vPlaceableOrientation;
    unsigned short nLights = pMsg->ReadWORD(16);
    for (i = 0; i < nLights; i++) {
        oidPlaceable = pMsg->ReadOBJECTIDClient();
#if KOTOR1
        nPlaceableId = pMsg->ReadBYTE(8);
#else
        nPlaceableId = pMsg->ReadINT(32);
#endif
        vPlaceablePosition.x = pMsg->ReadFLOAT(1.0f, 32);
        vPlaceablePosition.y = pMsg->ReadFLOAT(1.0f, 32);
        vPlaceablePosition.z = pMsg->ReadFLOAT(1.0f, 32);
        if (pMsg->MessageReadOverflow(1) != 0)
            break;
        AddPlaceableObjectLight(oidPlaceable, nPlaceableId, vPlaceablePosition);
    }

    unsigned short nStatics = pMsg->ReadWORD(16);
    for (i = 0; i < nStatics; i++) {
        oidPlaceable = pMsg->ReadOBJECTIDClient();
#if KOTOR1
        nPlaceableId = pMsg->ReadBYTE(8);
#else
        nPlaceableId = pMsg->ReadINT(32);
#endif
        vPlaceablePosition.x = pMsg->ReadFLOAT(1.0f, 32);
        vPlaceablePosition.y = pMsg->ReadFLOAT(1.0f, 32);
        vPlaceablePosition.z = pMsg->ReadFLOAT(1.0f, 32);
        vPlaceableOrientation.x = pMsg->ReadFLOAT(1.0f, 32);
        vPlaceableOrientation.y = pMsg->ReadFLOAT(1.0f, 32);
        vPlaceableOrientation.z = pMsg->ReadFLOAT(1.0f, 32);
        if (pMsg->MessageReadOverflow(1) != 0)
            break;
        AddPlaceableObjectStatic(oidPlaceable, nPlaceableId, vPlaceablePosition, vPlaceableOrientation);
    }

    AurTextureResumeUpdates();

    if (pMsg->MessageReadOverflow(1) || pMsg->MessageReadUnderflow(1))
    {
        delete m_pScene;
        m_pScene = 0;
        return 0;
    }
    m_pSunGob = static_cast<Gob*>(NewCAurObject(const_cast<char*>("gidy_sun"), const_cast<char*>("sun"), 0, 0));
    if (m_pSunGob == 0)
    {
        delete m_pScene;
        m_pScene = 0;
        return 0;
    }
    m_pSunGob->SetPosition(Vector(4000.0f, 4500.0f, 7000.0f));
    m_pSunGob->AttachToScene(m_pScene);
    m_pScene->SetFog(m_sunFogOn);
    projectionalpha = 0.05f;

    // Night fog and ambient colors.
    m_vNightFogColor.x = static_cast<float>(m_moonFogColor & 0xff) / 255.0f;
    m_vNightFogColor.y = static_cast<float>((m_moonFogColor >> 8) & 0xff) / 255.0f;
    m_vNightFogColor.z = static_cast<float>((m_moonFogColor >> 16) & 0xff) / 255.0f;
    m_vMoonAmbient.x = static_cast<float>(m_moonAmbientColor & 0xff) / 255.0f;
    m_vMoonAmbient.y = static_cast<float>((m_moonAmbientColor >> 8) & 0xff) / 255.0f;
    m_vMoonAmbient.z = static_cast<float>((m_moonAmbientColor >> 16) & 0xff) / 255.0f;
    m_vMoonDiffuse.x = static_cast<float>(m_moonDiffuseColor & 0xff) / 255.0f;
    m_vMoonDiffuse.y = static_cast<float>((m_moonDiffuseColor >> 8) & 0xff) / 255.0f;
    m_vMoonDiffuse.z = static_cast<float>((m_moonDiffuseColor >> 16) & 0xff) / 255.0f;

    // Day fog and ambient colors.
    m_vDayFogColor.x = static_cast<float>(m_nFogColor & 0xff) / 255.0f;
    m_vDayFogColor.y = static_cast<float>((m_nFogColor >> 8) & 0xff) / 255.0f;
    m_vDayFogColor.z = static_cast<float>((m_nFogColor >> 16) & 0xff) / 255.0f;
    m_vSunAmbient.x = static_cast<float>(m_sunAmbientColor & 0xff) / 255.0f;
    m_vSunAmbient.y = static_cast<float>((m_sunAmbientColor >> 8) & 0xff) / 255.0f;
    m_vSunAmbient.z = static_cast<float>((m_sunAmbientColor >> 16) & 0xff) / 255.0f;
    m_vSunDiffuse.x = static_cast<float>(m_sunDiffuseColor & 0xff) / 255.0f;
    m_vSunDiffuse.y = static_cast<float>((m_sunDiffuseColor >> 8) & 0xff) / 255.0f;
    m_vSunDiffuse.z = static_cast<float>((m_sunDiffuseColor >> 16) & 0xff) / 255.0f;

    if (m_isNight)
        SetAsNight();
    else
        SetAsDay();

    m_vAmbientColor.x = static_cast<float>(m_dynAmbientColor & 0xff) / 255.0f;
    m_vAmbientColor.y = static_cast<float>((m_dynAmbientColor >> 8) & 0xff) / 255.0f;
    m_vAmbientColor.z = static_cast<float>((m_dynAmbientColor >> 16) & 0xff) / 255.0f;
    m_pScene->SetAmbient(m_vAmbientColor);
    m_pScene->FinishSceneGeometry();
    m_pScene->ComputeStaticLighting();
    pCamera->AttachToScene(m_pScene);
    SetWind(m_windPower);

    pModule->SetTimeOfDayState(nModState, 0);
    pModule->m_fTimeOfDay = static_cast<float>(nModTimeMs) / 1000.0f;
    pModule->m_nCalendarYear = nModCalendarYear;
    pModule->m_nCalendarMonth = nModCalendarMonth;
    pModule->m_nCalendarDay = nModCalendarDay;
    pModule->m_nCalendarHour = nModCalendarHour;
    pModule->m_nDawnHour = bModEc;
    pModule->m_nDuskHour = bModEd;

    UpdateSoundObjectsTimeOfDay();
    m_pAmbientSound->UpdateTimeOfDay();

    SetHideFadeGeometryMode(
        g_pAppManager->m_pClientExoApp->GetClientOptions()->m_nHideFadeGeometryMode);

    if (g_pAppManager->m_pClientExoApp->GetPlayerCreature() != 0)
        g_pAppManager->m_pClientExoApp->GetPlayerCreature()->RefreshVisualEffects(0);

    for (int nObject = 0; nObject < m_objectIdList.m_count; nObject++) {
        CSWCCreature* pCre = g_pAppManager->m_pClientExoApp->GetCreatureByGameObjectID(
            m_objectIdList.m_pArray[nObject]);
        if (pCre != 0)
            pCre->UpdateAreaId();
    }
    return 1;
}

CSWCArea::CSWCArea()
    : CSWArea()
    , CGameObject(OBJECT_TYPE_AREA, OBJECT_INVALID)
    , m_vMoonAmbient(0.0f, 0.0f, 0.0f)
    , m_vMoonDiffuse(0.0f, 0.0f, 0.0f)
    , m_vNightFogColor(0.0f, 0.0f, 0.0f)
    , m_vSunAmbient(0.0f, 0.0f, 0.0f)
    , m_vSunDiffuse(0.0f, 0.0f, 0.0f)
    , m_vDayFogColor(0.0f, 0.0f, 0.0f)
    , m_vAmbientColor(0.0f, 0.0f, 0.0f)
{
    m_areaName = "";
    m_pScene = 0;
    m_pSunGob = 0;
    for (unsigned char i = 0; i < 6; i++) {
        m_apWeatherGobs[i] = 0;
    }
    CSWArea::InitializeStaticObjects();
    m_pLightningGob = 0;
    m_vMoonAmbient = Vector();
    m_vMoonDiffuse = Vector();
    m_vNightFogColor = Vector();
    m_vSunAmbient = Vector();
    m_vSunDiffuse = Vector();
    m_vDayFogColor = Vector();
    m_v2iDawnDusk.x = 0;
    m_v2iDawnDusk.y = 0;
    m_isNight = 0;
    m_vAmbientColor = Vector();
    m_bDayNightTransitioning = 0;
    m_bDayNightSwitchPending = 1;
    m_pAmbientSound = new CSWCAmbientSound(this);
    m_fLightningDelay = 0.0f;
    m_fLightningFlashTime = 0.0f;
    m_fReserved1 = 0.0f;
    m_weatherTransitionTime = 0;
    m_nCurrentWeather = WEATHER_CLEAR;
    m_weatherType = WEATHER_CLEAR;
    m_vWeatherPercentWindTimer = CSWCAreaVector2(0.0f, 0.0f);
    unsigned int nDay, nTime;
    CWorldTimer* pTimer = g_pAppManager->m_pClientExoApp->GetWorldTimer();
    pTimer->GetWorldTime(&nDay, &nTime);
    m_nLastUpdateDay = nDay;
    m_nLastUpdateTime = nTime;
    m_nReserved1 = 0;
    m_bShadowLightsChanged = 0;
    m_bIsDark = 0;
    m_pReserved1 = 0;
    m_nReserved2 = 0xffff;
    m_nReserved3 = 0xff;
    m_nReserved4 = 0;
    m_nRooms = 0;
    m_paRooms = 0;
    m_pMiniGame = 0;
    m_nOldestCorpse = 0;
    m_nNextCorpse = 1;
    m_pServerArea = 0;
}
CSWCArea::~CSWCArea()
{
#if !KOTOR1
    for (int i = 0; i < m_toBeDeletedEmitters.m_count; i++) {
        CAurObject* pObject = m_toBeDeletedEmitters.m_pData[i];
        if (pObject != 0) {
            pObject->AttachToScene(0);
            delete pObject;
            m_toBeDeletedEmitters.m_pData[i] = 0;
        }
    }
#endif
    UnloadArea();
    delete m_pAmbientSound;
    m_pAmbientSound = 0;
    delete[] m_paRooms;
    m_paRooms = 0;
    delete m_pMiniGame;
    if (m_pServerArea != 0) {
        m_pServerArea->DetachFromClientArea();
        m_pServerArea = 0;
    }
}

// The debug-console command handlers are file-scope free functions with global binding, taking the
// argument string and returning a "Success" or "Failure" string.
//
// The sethighlight* handlers are stubs. Their tunables are debug-only, so only the reply is left.

const char* sethighlightamplitude(char* pszArgs) {
    K2_UNUSED(pszArgs);
    return "Success";
}

const char* sethighlightfrequency(char* pszArgs) {
    K2_UNUSED(pszArgs);
    return "Success";
}

const char* sethighlightsize(char* pszArgs) {
    K2_UNUSED(pszArgs);
    return "Success";
}

const char* sethighlightintensity(char* pszArgs) {
    K2_UNUSED(pszArgs);
    return "Success";
}

// Per-room ambient sound callback registered by LoadArea; the user-data pointer is the behaviour.
void PlayRoomSoundEvent(CAurObject* pObject, char* pszEvent, void* pUserData) {
    K2_UNUSED(pObject); K2_UNUSED(pszEvent);
    if (pUserData != 0)
        static_cast<CSWBehaviorAttachSound*>(pUserData)->PlaySoundA();
}

// setweatherdensity <weather> <density> <unused>: parses three ints, ignores the third and passes
// the first two to the area's virtual SetWeather. The guards return "Success" rather than the
// "Failure" of daytonight/nighttoday.
const char* setweatherdensity(char* pszArgs) {
    int nWeather;
    int nDensity;
    int nUnused;
    if (sscanf(pszArgs, "%i %i %i", &nWeather, &nDensity, &nUnused) != 3)
        return "Failure";

    if (g_pAppManager == 0 || g_pAppManager->m_pClientExoApp == 0
        || g_pAppManager->m_pClientExoApp->GetModule() == 0)
        return "Success";

    CSWCArea* pArea = g_pAppManager->m_pClientExoApp->GetModule()->m_pArea;
    if (pArea == 0)
        return "Success";

    pArea->SetWeather(static_cast<unsigned char>(nWeather), static_cast<float>(nDensity));
    return "Success";
}

// daytonight <seconds>: forces the area into the dusk transition and restarts the module clock with
// a new hour length.
const char* daytonight(char* pszArgs) {
    if (g_pAppManager == 0 || g_pAppManager->m_pClientExoApp == 0
        || g_pAppManager->m_pClientExoApp->GetModule() == 0
        || g_pAppManager->m_pClientExoApp->GetModule()->m_pArea == 0)
        return "Failure";

    g_pAppManager->m_pClientExoApp->GetModule()->m_pArea->SetAsDusk();
    CSWCModule* pModule = g_pAppManager->m_pClientExoApp->GetModule();
    pModule->m_fHourLengthSec = static_cast<float>(atof(pszArgs));
    g_pAppManager->m_pClientExoApp->GetModule()->m_fTimeOfDay = 0.0f;
    return "Success";
}

// nighttoday <seconds>: forces the area into the dawn transition and restarts the module clock with
// a new hour length.
const char* nighttoday(char* pszArgs) {
    if (g_pAppManager == 0 || g_pAppManager->m_pClientExoApp == 0
        || g_pAppManager->m_pClientExoApp->GetModule() == 0
        || g_pAppManager->m_pClientExoApp->GetModule()->m_pArea == 0)
        return "Failure";

    g_pAppManager->m_pClientExoApp->GetModule()->m_pArea->SetAsDawn();
    CSWCModule* pModule = g_pAppManager->m_pClientExoApp->GetModule();
    pModule->m_fHourLengthSec = static_cast<float>(atof(pszArgs));
    g_pAppManager->m_pClientExoApp->GetModule()->m_fTimeOfDay = 0.0f;
    return "Success";
}
