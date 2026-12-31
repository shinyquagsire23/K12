// Client input for CClientExoAppInternal, covering the per-frame input dispatch, the drive and walk
// steps, and the mouse, cursor and hit-check handling.

#include "k2stdint.h"
#include "port/aslpaths.h"
#ifdef K2_FIX_ENGINE_BUGS
#include <cinttypes>
#endif
#include "port/Mac/MacMain.h"
#include <math.h>
#include <string>
#include "CExoArrayListImpl.h"
#include "swminigame.h"
#include "serverexoappinternal.h"
#include "exoinputinternal.h"
#include "swguiexamine.h"
#include "swguipazaak.h"
#include "swplayercontrol.h"
#include "AURORA/aurbehavior.h"
#include "nwcitem.h"
#include "nwcvisualeffect.h"
#include "nwccreaturestats.h"
#include "nwcdoor.h"
#include "nwctrigger.h"
#include "nwsplaceable.h"
#include "aurscene.h"
#include "swmgtrackfollower.h"
#include <algorithm>
#include "swguifade.h"
#include "appmanager.h"
#include "guiingame.h"
#include "swguimaininterfacepc2.h"
#include "clientexoapp.h"
#include "swgui.h"
#include "exotlktable.h"
#include "exolocstringinternal.h"
#include "ClientExoAppInternal.h"
#include "clientoptions.h"
#include "worldtimer.h"
#include "AURORA/aurmodel.h"
#include "gameobjectarray.h"
#include "exoinput.h"
#include "nwscriptconst.h"
#include "serveranimation.h"
#include "strref.h"

void* g_pGroundRing;
int g_bShiftActionState;
#if !KOTOR1
unsigned char g_gameMenuCancelledActivateInGameGuiButton;
#endif
bool g_bFreeLook;
void* g_pDialogIconModel;
// The mouse-over highlight colours; HiliteAreaObjects spells its own.
Vector g_vCreatureEnemyHighlight(1.0f, 0.1f, 0.1f);
Vector g_vCreatureFriendHighlight(0.3f, 1.0f, 0.3f);
Vector g_vCreatureNeutralHighlight(0.4f, 0.4f, 1.0f);
Vector g_vItemHighlight(0.3f, 1.0f, 1.0f);
Vector g_vDoorHighlight(0.3f, 1.0f, 1.0f);

extern char* g_asMouseCursorNames[];

// The hit check's material bit for trigger geometry.
enum { HITMATERIAL_TRIGGER = 0x40000000 };

// A model's sub-object id for the whole body.
enum { MODEL_PART_BODY = 0xff };

// DriveControl's move bits. The low two are the move: walk forward, walk back, or both to run.
enum {
    DRIVE_WALK = 0x1,
    DRIVE_BACK = 0x2,
    DRIVE_RUN = DRIVE_WALK | DRIVE_BACK,
    DRIVE_STRAFE_LEFT = 0x4,
    DRIVE_STRAFE_RIGHT = 0x8,
    DRIVE_TURN_LEFT = 0x10,
    DRIVE_TURN_RIGHT = 0x20,
};

// The ids of the target-action menu's entries (CSWGuiInterfaceAction::m_nActionId), whose low 28
// bits pick the mouse cursor.
enum {
    INTERFACE_ACTION_USE_OBJECT = 1001,
    INTERFACE_ACTION_DIALOG = 1002,
    INTERFACE_ACTION_ATTACK = 1003,
    INTERFACE_ACTION_OPEN_DOOR = 1010,
    INTERFACE_ACTION_DISABLE_MINE = 1012,
    INTERFACE_ACTION_BASH = 1013,
    INTERFACE_ACTION_USE_PLACEABLE = 1015,
    INTERFACE_ACTION_RECOVER_MINE = 1026,
    INTERFACE_ACTION_NONE = 1028,
    INTERFACE_ACTION_ID_MASK = 0x0fffffff,
};

extern int   g_bShowIndicator;

int g_bMouseCameraRotateToggle;
int g_bMouseCameraRotateToggleIos;

namespace MSG_Mac { void CaptureMouse(bool bCapture); }
#ifdef K2_UI_XBOX
extern "C" int k2shim_touch_click(void);
#endif
#ifdef K2_HOST_BUILD
extern "C" int k2host_move_keys_held(void);
#endif

#include "port/libcbase.h"
#include "port/crtapi.h"
#if !KOTOR1
static void CameraPosMessage(char* buf, int, const char* fmt, ...);
#endif

struct HWND__;
extern int HandleWMKeyDownMessage(HWND__* hWnd, unsigned long long wParam, int64_t lParam);
extern int HandleWMCharMessage(unsigned short wParam);

int g_bLeftMouseDown;
extern float g_inputDisabledTime;
#if !KOTOR1
float g_inputDisabledTime;
#endif
float g_fMouseSensitivity = 20.0f;
extern float CameraLookUp;
extern float CameraLookDown;
#if KOTOR1 || defined(K2_UI_TOUCH)
static volatile float s_iosCtrlAxisScale = 115.0f;
#endif
#if KOTOR1
static volatile float s_fSwoopIosScale = 20.0f;
#endif
static volatile float s_iosType1Scaler;
#if KOTOR1 || defined(K2_UI_TOUCH)
static volatile float s_iosType2Scaler;
#endif
#if KOTOR1
static bool s_bMouseDragged;
static int s_nLButtonDownX;
__attribute__((visibility("hidden"))) int g_nMouseDragThreshold = 25;
#endif
static void* s_minigameAreaId;
#if KOTOR1
extern int auto_run_active;
extern unsigned char IosActionMenuUp;
int GetMiniGamePlayingType();
extern float ios_gamepad_analog0X;
#ifdef _MSC_VER   // the UCRT's sprintf_s stays the MSVC STL's
#define sprintf_s k1_input_sprintf_s
#endif
#if !defined(K2_NO_FORTIFY)
static void sprintf_s(char* buf, uint64_t n, const char* fmt, ...);
#endif
#endif
bool IsCursorCurrentlyVisible();
float GetIosControl(bool b, float f1, float f2);
float GetIosControl(bool b, float f1, float f2, bool b2);
void IosTemporaryDisableInteraction(int b);
void ClearIosControl(bool b);

extern unsigned char g_gameMenuCancelledActivateInGameGuiButton;
int g_nHSMode;
static long long g_lLastLButtonSnapshot;

extern Quaternion YawPitchRoll(float, float, float);

// Rotates a vector by a quaternion, with an early-out for the identity rotations.
static inline __attribute__((always_inline)) Vector RotateByQuaternion(const Vector& v, const Quaternion& q)
{
    if (quaternionidentityoptimization && (q.w == 1.0f || q.w == -1.0f))
        return v;
    float fXX = q.x * q.x;
    float fYY = q.y * q.y;
    float fZZ = q.z * q.z;
    float fXY = q.y * q.x;
    float fXZ = q.z * q.x;
    float fWX = q.x * q.w;
    float fYZ = q.z * q.y;
    float fWY = q.y * q.w;
    float fWZ = q.z * q.w;
    return Vector((1.0f - (fZZ + fYY) * 2.0f) * v.x + ((fXY - fWZ) * 2.0f) * v.y + ((fWY + fXZ) * 2.0f) * v.z,
                  ((fWZ + fXY) * 2.0f) * v.x + (1.0f - (fZZ + fXX) * 2.0f) * v.y + ((fYZ - fWX) * 2.0f) * v.z,
                  ((fXZ - fWY) * 2.0f) * v.x + ((fYZ + fWX) * 2.0f) * v.y + (1.0f - (fYY + fXX) * 2.0f) * v.z);
}

// True when the in-game GUI is up, has a main interface panel and no modal panel is stacked.
bool AllowMouseLookToggle()
{
    if (!g_pGuiMan->PanelExists(g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface))
        return false;
    return g_pGuiMan->m_modalPanels.m_count == 0;
}

// Latches the mouse-look flag, then hands the mouse grab to the platform layer. A negative
// nMode follows the client's invert-mouse-look option; a non-negative one is used literally
// (0 = grab off, 1 = grab on).
void EnableMouseCameraRotateToggle(bool bEnable, int nMode)
{
    g_bMouseCameraRotateToggle = bEnable;

    if (nMode < 0)
        MSG_Mac::CaptureMouse(g_pAppManager->m_pClientExoApp->GetClientOptions()->m_bGameplay1 ? !bEnable : bEnable);
    else
        MSG_Mac::CaptureMouse(nMode != 0);
}

void EnableMouseCameraRotateToggle(bool bEnable)
{
    EnableMouseCameraRotateToggle(bEnable, -1);
}

// Resolves a hit-check result into the object that was hit and returns its type. Bare geometry
// (kind 1) has no object and reports the world's tile type; an item reaches its object through
// its CSWCObject base, so it is tested separately from the type threshold below it.
int GetGameobjectHit(CHitInfo& hit, CSWCObject** ppObject)
{
    *ppObject = 0;

    int nResult = 0;
    if (hit.m_nHitType == 1) {
        nResult = GAME_OBJECT_TYPE_TILE;
    } else if (hit.m_nHitType == 2 && hit.m_hitObject.m_pObject != 0) {
        int nType = hit.m_hitObject.m_pObject->GetExternalDataType();
        if (nType == GAME_OBJECT_TYPE_ITEM) {
            CSWCItem* pItem = static_cast<CSWCItem*>(hit.m_hitObject.m_pObject->GetExternalData());
            *ppObject = static_cast<CSWCObject*>(pItem);
            nResult = GAME_OBJECT_TYPE_ITEM;
        } else if (nType > CGameObject::OBJECT_TYPE_AREA) {
            *ppObject = static_cast<CSWCObject*>(hit.m_hitObject.m_pObject->GetExternalData());
            nResult = nType;
        }
    }
    return nResult;
}

#if KOTOR1
template <class T> static inline const T& min(const T& a, const T& b) { return a < b ? a : b; }
template <class T> static inline const T& max(const T& a, const T& b) { return a > b ? a : b; }
#endif

// Runs the per-frame input dispatch: input-capture playback, per-event GUI dispatch, the mouse-over
// hit check, and the player and driving camera control.
#if KOTOR1 || defined(K2_UI_TOUCH)
// One axis of the touch stick at the turret's scale.
static inline __attribute__((always_inline)) float GetTurretIosControl(bool bVertical)
{
#if KOTOR1
    return GetIosControl(bVertical, s_iosCtrlAxisScale, s_iosType2Scaler);
#else
    return GetIosControl(bVertical, s_iosCtrlAxisScale, s_iosType2Scaler, false);
#endif
}
#endif

void CClientExoAppInternal::ProcessInput(float fDelta)
{
#if !KOTOR1  // K1 has no free-look latch or input lock-out timer
    // Consume the free-look latch before the pause gates.
    if (g_bFreeLook) {
        g_bFreeLook = 0;
        HandleInputEvent(INPUTEVENT_PAD_FREELOOK, INPUTKEY_DOWN);
    }
#endif
#if KOTOR1
    int i;
#endif
    int bInputHandled = 0;
#if KOTOR1
    int nEvents;
#endif
    CExoString sInput;
#if !KOTOR1
    if (g_inputDisabledTime > 0.0f) {
        g_inputDisabledTime -= fDelta;
        return;
    }
#endif
    if (m_bInputDisabled)
        return;

    int bMouseCameraRotate = g_bMouseCameraRotateToggle;
    if (g_pAppManager->m_pClientExoApp->GetClientOptions()->m_bGameplay1 && m_inputClass != INPUTCLASS_GUI &&
        m_inputClass != INPUTCLASS_DIALOG)
        bMouseCameraRotate = !bMouseCameraRotate;

    // A recorded event stream replaces live input.
    if (g_pAppManager->m_pClientExoApp->GetCaptureEventPlayBack()) {
        PlayBackInputEvents();
        return;
    }

    // Per-frame mouse delta comes from the pause timer, not the world timer.
    float fMouseTime = static_cast<float>(static_cast<int>(m_pPauseTimer->GetSnapshotTimeDifference())) / 1000000.0f;
    g_pExoInput->UpdateMouseDelta(fMouseTime);

#if !KOTOR1  // K1 has no 107PER gate
    // A dialog outside the "107PER" module walks the events even while the input is inactive, and
    // holds the mini-game's controls.
    int bPeragusDialog = 0;
    if (g_pAppManager->m_pClientExoApp->GetModule() != 0 &&
        CExoString(g_pAppManager->m_pClientExoApp->GetModule()->m_sModuleDisplayName).CompareNoCase("107PER") &&
        m_inputClass == INPUTCLASS_DIALOG)
        bPeragusDialog = 1;
#endif

#if KOTOR1
    if (g_pExoInput->GetActive()) {
#else
    if (g_pExoInput->GetActive() || bPeragusDialog) {
#endif
#if !KOTOR1
        int i;
        int nEvents;
#endif
        CExoArrayList<CExoInputEvent> aEvents = g_pExoInput->GetEvents(nEvents, m_inputClass);

        // Rolling ring of the last ten action ids. A frame keeps only its first sticky action,
        // and a stick-release action moves just after the last stick-push that follows it.
        if (m_pInGameGui->m_swGuiToggleState == CGuiInGame::SWGUI_STATE_SHOWN ||
            m_inputClass == INPUTCLASS_GUI || m_inputClass == INPUTCLASS_DIALOG) {
            int bWasDown = 0;
            for (i = 0; i < nEvents; i++) {
                if (aEvents[i].m_nValue) {
                    if (m_actionKeyCount < 10) {
                        m_actionKeyQueue[m_actionKeyCount++] = aEvents[i].m_pEvent->m_nId;
                    } else {
                        for (int j = 0; j < 9; j++)
                            m_actionKeyQueue[j] = m_actionKeyQueue[j + 1];
                        m_actionKeyQueue[9] = aEvents[i].m_pEvent->m_nId;
                    }
                    // Ids a frame acts on only once: keep the first of them in a frame and drop
                    // the rest.
                    switch (aEvents[i].m_pEvent->m_nId) {
                    case INPUTEVENT_PAD_FREELOOK:
                    case INPUTEVENT_PAD_PAUSE:
                    case INPUTEVENT_PAD_PARTY_ACTIVE:
                    case INPUTEVENT_PAD_MENU:
                    case INPUTEVENT_GUI_A:
                    case INPUTEVENT_GUI_B:
                    case INPUTEVENT_GUI_X:
                    case INPUTEVENT_GUI_Y:
                    case INPUTEVENT_GUI_BLACK:
                    case INPUTEVENT_GUI_WHITE:
                    case INPUTEVENT_GUI_START:
                    case INPUTEVENT_GUI_BACK:
                    case INPUTEVENT_GUI_LEFT_SHOULDER:
                    case INPUTEVENT_GUI_RIGHT_SHOULDER:
                        if (bWasDown) {
                            aEvents.DelIndex(i);
                            i--;
                            nEvents--;
                            break;
                        }
                        bWasDown = 1;
                        // Fall through.
                    default:
#if KOTOR1  // K1 also reorders the arrow keys' up and down
                        if (aEvents[i].m_pEvent->m_nId == INPUTEVENT_GUI_DPAD_UP ||
                            aEvents[i].m_pEvent->m_nId == INPUTEVENT_GUI_DPAD_DOWN ||
                            aEvents[i].m_pEvent->m_nId == INPUTEVENT_GUI_KEY_UP ||
                            aEvents[i].m_pEvent->m_nId == INPUTEVENT_GUI_KEY_DOWN) {
#else
                        if (aEvents[i].m_pEvent->m_nId == INPUTEVENT_GUI_DPAD_UP ||
                            aEvents[i].m_pEvent->m_nId == INPUTEVENT_GUI_DPAD_DOWN) {
#endif
                            int nInsert = -1;
                            for (int j = i + 1; j < nEvents; j++) {
                                if (aEvents[j].m_nValue) {
                                    if (aEvents[j].m_pEvent->m_nId == INPUTEVENT_GUI_DPAD_LEFT ||
                                        aEvents[j].m_pEvent->m_nId == INPUTEVENT_GUI_DPAD_RIGHT)
                                        nInsert = j + 1;
                                }
                            }
                            if (nInsert != -1) {
                                if (nInsert >= aEvents.m_count)
                                    aEvents.Add(aEvents[i]);
                                else
                                    aEvents.Insert(aEvents[i], nInsert);
                                aEvents.DelIndex(i);
                            }
                        }
                        break;
                    }
                }
            }
        }

        // Per-event playback and GUI dispatch.
        for (i = 0; i < nEvents; i++) {
            int nEvent, nValue;
            int bGuiEvent, bGameEvent;
            if (g_pAppManager->m_pClientExoApp->GetCaptureEvents() &&
                g_pAppManager->m_pClientExoApp->GetCaptureEventFile() != 0)
                g_pExoInput->WriteEventToFile(
                    static_cast<unsigned long>(static_cast<uint64_ll_t>(g_pAppManager->m_pClientExoApp->GetWorldTimer()->GetSnapshotTime()) / 1000), i,
                    static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile()));

            nEvent = aEvents[i].m_pEvent->m_nId;
            nValue = aEvents[i].m_nValue;
#if !KOTOR1
            CGuiInGame* pGuiInGame = g_pAppManager->m_pClientExoApp->GetInGameGui();
            K2_UNUSED(pGuiInGame);
#endif
            // The action-bar, menu, panel and quick-key ids go to the GUI, and on an open panel the
            // keyboard's dialog keys too.
            bGuiEvent = 0;
            bGameEvent = 0;
            if (nEvent >= INPUTEVENT_GUI_A && nEvent < INPUTEVENT_MOUSE_X)
                bGuiEvent = 1;
            else {
                if (g_pAppManager->m_pClientExoApp->GetInGameGui()->m_swGuiToggleState != CGuiInGame::SWGUI_STATE_SHOWN &&
#if KOTOR1
                    ((nEvent >= INPUTEVENT_KEY_ESCAPE && nEvent <= INPUTEVENT_KEY_CAPSLOCK) ||
#else
                    ((nEvent >= INPUTEVENT_KEY_ESCAPE && nEvent <= INPUTEVENT_KEY_NUMPAD_ENTER) ||
#endif
                     nEvent == INPUTEVENT_CHANGE_CHARACTER || nEvent == INPUTEVENT_GUI ||
                     nEvent == INPUTEVENT_PREV_MENU || nEvent == INPUTEVENT_NEXT_MENU ||
                     (nEvent >= INPUTEVENT_DIALOG_1 && nEvent <= INPUTEVENT_DIALOG_9)))
                    bGuiEvent = 1;
            }
            if (bGuiEvent && nValue)
                bGameEvent = 1;
            if (bGameEvent && m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK &&
                !g_pAppManager->m_pClientExoApp->GetInGameGui()->m_bControllerPauseActive) {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
            } else if (bGuiEvent) {
                if (m_pInGameGui->m_swGuiToggleState == CGuiInGame::SWGUI_STATE_SHOWN ||
                    m_inputClass == INPUTCLASS_GUI || m_inputClass == INPUTCLASS_DIALOG)
                    m_pSWGuiManager->HandleInputEvent(nEvent, nValue);
            } else
                bInputHandled = HandleInputEvent(nEvent, nValue);

#if KOTOR1  // K1 moves the GUI cursor even when it is hidden
            if ((!bMouseCameraRotate || m_inputClass == INPUTCLASS_GUI) &&
                m_inputClass != INPUTCLASS_FREELOOK) {
#else
            if (IsCursorCurrentlyVisible() && (!bMouseCameraRotate || m_inputClass == INPUTCLASS_GUI) &&
                m_inputClass != INPUTCLASS_FREELOOK) {
#endif
                bInputHandled = 0;
                m_pSWGuiManager->HandleMouseMove(m_restoreMouseX, m_restoreMouseY);
            } else if (bInputHandled && g_pGuiMan != 0)
                g_pGuiMan->ResetToolTipTimer();
        }

        // Mouse-over and hit-check resolution. A missing module, the mouse-cam toggle or a missing
        // camera resets the target.
        if (GetModule() != 0 && GetModule()->m_pCamera != 0 && !bMouseCameraRotate) {
            char nTargetControl = 0;
            if (m_pSWGuiManager->m_pMouseOverControl != 0)
                nTargetControl = m_pInGameGui->m_pMainInterface->m_targetActionMenu.IsTargetActionMenuControl(
                    m_pSWGuiManager->m_pMouseOverControl);

            // An active target-action menu pre-empts the ray-cast.
            if (nTargetControl) {
                if (nTargetControl == 1) {
                    // The cursor is on the target's action menu, so keep the mouse-over on the
                    // last target.
                    HandleMouseOver(m_lastTarget, Vector(0.0f, 0.0f, 0.0f), 1);
                } else {
                    // Any other menu state clears the mouse-over object.
                    HandleMouseOver(OBJECT_INVALID, Vector(0.0f, 0.0f, 0.0f), 0);
                }
                // Both arms keep the last target as the HUD's mouse-over id.
                m_pInGameGui->m_pMainInterface->m_mouseOverTargetId = m_lastTarget;
            } else {
                // The full hit check covers the ignore list, the ray-cast, the per-type gates and
                // the mouse-over target.
                CHitInfo hitInfo(0, ~HITMATERIAL_TRIGGER, 0);
                hitInfo.m_bIncludeEffects = 1;
                Vector vHitPosition;
                int nScreenY = g_pGuiMan->m_nScreenHeight - g_pGuiMan->m_currentMousePos.y;
                int nMouseX = g_pGuiMan->m_currentMousePos.x;
                EmptyHitcheckIgnoreList();
                AddObjectToHitcheckIgnoreList(m_playerCreatureId);
                CSWCObject* pHitObject = 0;
                int bRetry = 1;
                while (bRetry) {
                    bRetry = 0;
                    SetHitcheckIgnoreList(&hitInfo.m_ignoreList);
                    GetModule()->m_pCamera->HitCheck(nMouseX, nScreenY, &vHitPosition, &hitInfo);
                    if (hitInfo.m_hitObject.m_pObject != 0 &&
                        hitInfo.m_hitObject.m_pObject->GetExternalData() != 0) {
                        // The type comes from the hit object, not from its external data.
                        int nType = hitInfo.m_hitObject.m_pObject->GetExternalDataType();
                        switch (nType) {
                        case GAME_OBJECT_TYPE_CREATURE:
                            pHitObject = static_cast<CGameObject*>(hitInfo.m_hitObject.m_pObject->GetExternalData())->AsSWCObject();
                            break;
                        case GAME_OBJECT_TYPE_PLACEABLE:
                            pHitObject = static_cast<CGameObject*>(hitInfo.m_hitObject.m_pObject->GetExternalData())->AsSWCObject();
                            if (pHitObject != 0 && pHitObject->AsSWCPlaceable() != 0) {
                                CSWCPlaceable* pPlaceable = pHitObject->AsSWCPlaceable();
                                CSWSPlaceable* pServerPlaceable = pPlaceable->GetServerPlaceable();
                                if (pServerPlaceable == 0)
                                    pHitObject = 0;
                                else if (!pPlaceable->m_bIgnoreHitcheck || pServerPlaceable->m_bStatic) {
                                    int bIgnore = 0;
                                    g_pRules->m_p2DArrays->m_pPlaceables->GetINTEntry(
                                        pPlaceable->m_nAppearanceType,
                                        CTwoDimArrays::COL2DA_PLACEABLES_IGNORESTATICHITCHECK, &bIgnore);
                                    if (bIgnore) {
                                        bRetry = 1;
                                        AddObjectToHitcheckIgnoreList(pPlaceable->m_objectId);
                                    }
                                    pHitObject = 0;
                                }
                            }
                            break;
                        case GAME_OBJECT_TYPE_DOOR:
                            pHitObject = static_cast<CGameObject*>(hitInfo.m_hitObject.m_pObject->GetExternalData())->AsSWCObject();
                            if (pHitObject != 0 && pHitObject->AsSWCDoor() != 0 &&
                                (pHitObject->AsSWCDoor()->m_bStatic || pHitObject->AsSWCDoor()->GetIsOpen()))
                                pHitObject = 0;
                            break;
                        case GAME_OBJECT_TYPE_ITEM:  // the item's CSWCObject base
                            pHitObject = static_cast<CSWCItem*>(hitInfo.m_hitObject.m_pObject->GetExternalData())->AsSWCObject();
                            break;
                        case GAME_OBJECT_TYPE_TRIGGER:
                            pHitObject = static_cast<CGameObject*>(hitInfo.m_hitObject.m_pObject->GetExternalData())->AsSWCObject();
                            if (pHitObject != 0 && pHitObject->AsSWCTrigger() != 0 &&
                                pHitObject->AsSWCTrigger()->m_bIsTrap &&
                                pHitObject->AsSWCTrigger()->GetCurrentAnimation() != SERVER_ANIMATION_MINE_VISIBLE)
                                pHitObject = 0;
                            break;
                        }
                        // A creature leashes to the object it points at. With no leash it is rejected only
                        // as a corpse, which is also where a dead or 0-HP party member lands.
                        if (pHitObject != 0 && pHitObject->AsSWCCreature() != 0) {
                            if (pHitObject->AsSWCCreature()->m_oidBodyBag != OBJECT_INVALID) {
                                // An id that is not an object keeps the leash.
                                CGameObject* pParent =
                                    g_pAppManager->m_pClientExoApp->GetGameObject(pHitObject->AsSWCCreature()->m_oidBodyBag);
                                if (pParent != 0 && pParent->AsSWCObject() != 0)
                                    pHitObject = pParent->AsSWCObject();
                            } else if (pHitObject->AsSWCCreature() != 0 &&
                                       (pHitObject->AsSWCCreature()->GetServerCreature() == 0 ||
                                        pHitObject->AsSWCCreature()->GetServerCreature()->GetDead() ||
                                        pHitObject->AsSWCCreature()->GetServerCreature()->GetDeadTemp())) {
                                if (GetModule()->m_pArea->GetIsObjectCorpse(pHitObject->AsSWCCreature()->m_objectId))
                                    pHitObject = 0;
                            }
                        }
                        // An equipped item leashes to its holder.
                        if (pHitObject != 0 && pHitObject->AsSWCItem() != 0) {
                            CSWCCreature* pEquippedBy = pHitObject->AsSWCItem()->GetEquippedBy();
                            if (pEquippedBy != 0)
                                pHitObject = pEquippedBy->AsSWCObject();
                        }
                    }
                }
                if (pHitObject != 0 && GetPlayerCreature() != 0) {
                    Vector vCamera = GetModule()->m_pCamera->GetPosition();
                    Vector vPlayer;
                    if (GetPlayerCreature() != 0)
                        vPlayer = GetPlayerCreature()->m_position;
                    else if (m_pParty != 0 && m_pParty->GetCharacter(0) != 0)
                        vPlayer = m_pParty->GetCharacter(0)->m_position;
                    Vector vObject = pHitObject->AsSWCObject()->m_position;
                    Vector vToPlayer = vPlayer - vCamera;
                    Vector vToObject = vObject - vCamera;
                    Vector vDelta = vObject - vPlayer;
                    vToPlayer.z = 0.0f;
                    vToObject.z = 0.0f;
                    vDelta.z = 0.0f;
                    float fDeltaSquared = dot(vDelta, vDelta);
#if KOTOR1  // K1 asks and ignores the answer: 30 m for everything
                    pHitObject->IsHostile();
                    float fRange = 30.0f;
#else
                    float fRange = pHitObject->IsHostile() ? 30.0f : 10.0f;
#endif
                    int bTooFar = fDeltaSquared > fRange * fRange;
                    // Out of range or under a GUI control, the HUD target is cleared but the leash
                    // still gets the mouse-over.
                    if (dot(vToPlayer, vToObject) >= 0.0f && !bTooFar) {
                        if (m_pSWGuiManager->m_pMouseOverControl != 0) {
                            CSWGuiMainInterface* pMainInterface = m_pInGameGui->m_pMainInterface;
                            pMainInterface->m_mouseOverTargetId = OBJECT_INVALID;
                        } else {
                            CSWGuiMainInterface* pMainInterface = m_pInGameGui->m_pMainInterface;
                            pMainInterface->m_mouseOverTargetId = pHitObject->m_objectId;
                        }
                    } else {
                        CSWGuiMainInterface* pMainInterface = m_pInGameGui->m_pMainInterface;
                        pMainInterface->m_mouseOverTargetId = OBJECT_INVALID;
                    }
                    HandleMouseOver(pHitObject->m_objectId, vHitPosition, 0);
                } else if (GetModule()->GetMiniGame() || GetPlayerCreature() == 0) {
                    // A mini-game is live, or there is no player, so reset the mouse-over.
                    HandleMouseOver(OBJECT_INVALID, vHitPosition, 0);
                    m_pInGameGui->m_pMainInterface->m_mouseOverTargetId = OBJECT_INVALID;
                } else {
                    // Scan the per-frame visible-object table for the best candidate.
                    Vector vScreen;
                    int nY = g_pGuiMan->m_currentMousePos.y;
                    int nX = g_pGuiMan->m_currentMousePos.x;
                    Vector vMouse(static_cast<float>(nX), static_cast<float>(nY), 0.0f);
                    float fNearest = 3.402823466e+38f;
                    CSWCObject* pNearest = 0;
                    CSWCCreature* pPlayer = GetPlayerCreature();
                    for (i = 0; i < m_visibleTable.m_count; i++) {
                        CGameObject* pObject = GetGameObject(m_visibleTable[i].m_objectId);
                        if (pObject != 0 && pObject->AsSWCObject() != 0) {
                            if (m_visibleTable[i].m_canSee == CNearestStruct::CANSEE_UNKNOWN)
                                m_visibleTable[i].m_canSee = pPlayer->CanSee(pObject->AsSWCObject());
                            if (m_visibleTable[i].m_canSee) {
                                pObject->AsSWCObject()->GetReticlePoint(vScreen);
                                Vector vOffset = vScreen - vMouse;
                                float fDistance = dot(vOffset, vOffset);
                                Vector vCamera = GetModule()->m_pCamera->GetPosition();
                                Vector vPlayer = pPlayer->m_position;
                                Vector vObject = pObject->AsSWCObject()->m_position;
                                Vector vToPlayer = vPlayer - vCamera;
                                Vector vToObject = vObject - vCamera;
                                Vector vDelta = vObject - vPlayer;
                                vToPlayer.z = 0.0f;
                                vToObject.z = 0.0f;
                                vDelta.z = 0.0f;
                                float fDeltaSquared = dot(vDelta, vDelta);
#if KOTOR1
                                pObject->AsSWCObject()->IsHostile();
                                float fRange = 30.0f;
#else
                                float fRange = pObject->AsSWCObject()->IsHostile() ? 30.0f : 10.0f;
#endif
                                int bTooFar = fDeltaSquared > fRange * fRange;
                                int bInFront = dot(vToPlayer, vToObject) >= 0.0f;
                                if (fDistance <= pObject->AsSWCObject()->GetStickyMouseThreshhold() &&
                                    fDistance < fNearest && bInFront && !bTooFar) {
                                    pNearest = pObject->AsSWCObject();
                                    fNearest = fDistance;
                                }
                            }
                        }
                    }
                    unsigned long oidSticky;
                    K2_UNUSED(oidSticky);
                    if (pNearest != 0 && pNearest->m_objectId == m_lastTarget) {
                        if (g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->m_personalActions[0].m_count <= 0 ||
                            g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->m_personalActions[0].m_pArray == 0)
                            m_pInGameGui->m_pMainInterface->m_mouseOverTargetId = OBJECT_INVALID;
                        else
                            m_pInGameGui->m_pMainInterface->m_mouseOverTargetId = m_pSWGuiManager->m_pMouseOverControl != 0 ? OBJECT_INVALID : pNearest->m_objectId;
                    } else if (m_pSWGuiManager->m_pMouseOverControl != 0) {
                        CSWGuiMainInterface* pMainInterface = m_pInGameGui->m_pMainInterface;
                        pMainInterface->m_mouseOverTargetId = OBJECT_INVALID;
                    } else {
                        CSWGuiMainInterface* pMainInterface = m_pInGameGui->m_pMainInterface;
                        pMainInterface->m_mouseOverTargetId = pNearest != 0 ? pNearest->m_objectId : OBJECT_INVALID;
                    }
                    unsigned long oidNearest = pNearest != 0 ? pNearest->m_objectId : OBJECT_INVALID;
                    HandleMouseOver(oidNearest, vHitPosition, 0);
                }
            }
        } else if (m_pInGameGui != 0 && m_pInGameGui->m_pMainInterface != 0) {
            HandleMouseOver(OBJECT_INVALID, Vector(0.0f, 0.0f, 0.0f), 0);
            m_pInGameGui->m_pMainInterface->m_mouseOverTargetId = OBJECT_INVALID;
        }
    }

    // Clear the hover and focus state of the control that was under the cursor, and of its
    // selectable parent.
    if (bMouseCameraRotate) {
        CSWGuiControl* pControl = m_pSWGuiManager->m_pMouseOverControl;
        if (pControl != 0) {
            CSWGuiControl* pParent = pControl->GetSelectableParent();
            pControl->HandleMouseOver(0);
            pControl->HandleFocusChange(0);
            if (pParent != 0) {
                pParent->HandleMouseOver(0);
                pParent->HandleFocusChange(0);
            }
            m_pSWGuiManager->m_pMouseOverControl = 0;
        }
    }

    // Log the player position to the capture log with a control-frame marker.
    CExoString sCapture;
    g_pAppManager->m_pClientExoApp->GetPlayerCreature();
    if (g_pAppManager->m_pClientExoApp->GetCaptureEventFile() != 0) {
        Vector vPosition;
        CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetPlayerCreature();
        if (pPlayer != 0) {
            vPosition = pPlayer->m_position;
            sCapture.Format(const_cast<char*>("%d %c %f %f %f\n"),
                            static_cast<unsigned int>(static_cast<uint64_ll_t>(g_pAppManager->m_pClientExoApp->GetWorldTimer()->GetSnapshotTime()) / 1000),
                            'X', vPosition.x, vPosition.y, vPosition.z);
            static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile())->Write(sCapture);
        }
    }

    // Player control and camera look, in the driving and non-driving variants.
    CSWCCreature* pCharacter = g_pAppManager->m_pClientExoApp->GetSWParty()->GetCharacter(0);
#ifdef K2_HOST_BUILD
    if (k2host_move_keys_held()) {
        static char s_szLast[160];
        char szWhy[160];
        snprintf(szWhy, sizeof szWhy, "dead %d, control %s, enabled %d, input class %d, area not ready %d, camera %d",
                 GetControlledCharacterDead(), m_pPlayerControl ? "yes" : "none",
                 m_pPlayerControl ? m_pPlayerControl->m_bEnabled : -1, m_inputClass, m_bAreaNotReadyToDisplay,
                 static_cast<int>(g_pAppManager->m_pClientExoApp->GetClientOptions()->m_nCameraMode));
        if (strcmp(szWhy, s_szLast) != 0) {
            fprintf(stderr, "k2: move keys: %s\n", szWhy);
            strcpy(s_szLast, szWhy);
        }
    }
#endif
    float fUpDown, fLeftRight;
    float fTilt, fTurn;
    CSWCameraNavigate* pNavigate;
    CSWCameraOnAStick* pCamera;
    CSWSCreature* pServer;
    int bCommandable;
    if (!GetControlledCharacterDead() && m_pPlayerControl != 0) {
        if (m_pPlayerControl->m_bEnabled && m_inputClass == INPUTCLASS_GAME && !m_bAreaNotReadyToDisplay &&
            g_pAppManager->m_pClientExoApp->GetClientOptions()->m_nCameraMode != CClientOptions::CAMERA_MODE_NAVIGATE) {
            fUpDown = g_pExoInput->PollInput(INPUTEVENT_PAD_MOVE_Y, INPUTCLASS_GAME);
            fLeftRight = g_pExoInput->PollInput(INPUTEVENT_PAD_MOVE_X, INPUTCLASS_GAME);
#if KOTOR1
            // K1: stick or keys, the touch stick, and the walk key; no mouse-look tilt.
            if (fUpDown == 0.0f && fLeftRight == 0.0f) {
                fLeftRight = min(1.0f, max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ACTION_LEFT_RIGHT, INPUTCLASS_GAME)));
                fUpDown = min(1.0f, max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ACTION_UP_DOWN, INPUTCLASS_GAME)));
            }
            // With both buttons held, walk forward unless the stick already pushes forward.
            int bRotate = g_bMouseCameraRotateToggle;
            if (g_pAppManager->m_pClientExoApp->GetClientOptions()->m_bGameplay1)
                bRotate = !bRotate;
            if (bRotate && g_bLeftMouseDown && fUpDown <= 0.0f)
                fUpDown = -1.0f;
            float fSensitivity = static_cast<float>(g_pAppManager->m_pClientExoApp->GetClientOptions()->m_nMouseSensitivity);
            float fIos = GetIosControl(true, (fSensitivity / 100.0f) * -110.0f + 150.0f, 0.3f - (fSensitivity / 100.0f) * 0.3f);
            IosTemporaryDisableInteraction(0);
            if (m_pModule != 0 && m_pModule->m_pArea != 0) {
                void* pArea = static_cast<void*>(m_pModule->m_pArea);
                if (s_minigameAreaId != pArea) {
                    s_minigameAreaId = pArea;
                    ClearIosControl(true);
                }
            }
#ifndef K2_UI_TOUCH
            // pc and xbox UIs: the keyboard's forward/back axis (or both mouse buttons) drives
            // both ways, forward negative; the stick only when they are idle.
            if (fUpDown == 0.0f)
#else
            if (fUpDown <= 0.0f)
#endif
                fUpDown = fIos;
            if (ios_gamepad_analog0X != 0.0f)
                fLeftRight += ios_gamepad_analog0X;
#ifdef K2_FIX_ENGINE_BUGS
            // A global fade holds the player still, as K2 does.
            if (g_pAppManager->m_pClientExoApp->GetInGameGui()->GetGlobalFadeActive()) {
                fUpDown = 0.0f;
                fLeftRight = 0.0f;
            }
#endif
#else
            float fPadTurn = g_pExoInput->PollInput(INPUTEVENT_PAD_CAMERA_TURN, INPUTCLASS_GAME);
            K2_UNUSED(fPadTurn);
            if (fUpDown == 0.0f && fLeftRight == 0.0f) {
                fLeftRight = std::min(1.0f, std::max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ACTION_LEFT_RIGHT, INPUTCLASS_GAME)));
                fUpDown = std::min(1.0f, std::max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ACTION_UP_DOWN, INPUTCLASS_GAME)));
            }
#ifdef K2_UI_TOUCH
            // The virtual stick replaces the forward axis on the touch port.
            float fSensitivity = static_cast<float>(g_pAppManager->m_pClientExoApp->GetClientOptions()->m_nMouseSensitivity);
            float fIos = GetIosControl(true, (fSensitivity / 100.0f) * -110.0f + 150.0f, 0.3f - (fSensitivity / 100.0f) * 0.3f);
            fUpDown = fIos;
#endif
            IosTemporaryDisableInteraction(0);
            if (m_pModule != 0 && m_pModule->m_pArea != 0) {
                void* pArea = static_cast<void*>(m_pModule->m_pArea);
                if (s_minigameAreaId != pArea) {
                    s_minigameAreaId = pArea;
                    ClearIosControl(true);
                }
            }
            int bFade = g_pAppManager->m_pClientExoApp->GetInGameGui()->GetGlobalFadeActive();
            if (bFade) {
                fUpDown = 0.0f;
                fLeftRight = 0.0f;
            }
#ifndef K2_UI_TOUCH
            // pc and xbox UIs: the PC's camera-rotate latch (the right button), not the port's
            // left-press touch-drag one.
            int bRotate = g_bMouseCameraRotateToggle;
#else
            int bRotate = g_bMouseCameraRotateToggleIos;
#endif
            if (g_pAppManager->m_pClientExoApp->GetClientOptions()->m_bGameplay1)
                bRotate = !bRotate;
#ifdef K2_FIX_ENGINE_BUGS
            // The look limits ease back 3 degrees a frame at 60 fps, at any frame rate.
            const float fLookLimitStep =
                3.0f * 60.0f * (static_cast<float>(static_cast<int>(m_pPauseTimer->GetSnapshotTimeDifference())) / 1000000.0f);
#else
            const float fLookLimitStep = 3.0f;
#endif
            float fMouseX, fMouseY;
            g_pExoInput->GetMouseDelta(&fMouseX, &fMouseY);
            if (IsJoystickConnected() ||
                (bRotate && !g_bLeftMouseDown &&
                 (fMouseY > 0.05f || fMouseY < -0.05f || CameraLookUp > 0.0f) &&
                 (fMouseX < 0.05f || -0.05f < fMouseX))) {  // (sic) always true; the intent was probably && here (a mostly-vertical drag)
                // Camera look takes its pitch and yaw directly from the FL_LOOKUP/FL_LOOKDOWN 2DA.
                pCamera = static_cast<CSWCameraOnAStick*>(
                    g_pAppManager->m_pClientExoApp->GetModule()->m_pCamera->GetBehavior(BEHAVIOR_CAMERA_ON_A_STICK));
                if (pCamera != 0) {
                    C2DA* pCameraStyle = g_pRules->m_p2DArrays->m_pCameraStyle;
                    pCameraStyle->GetFLOATEntry(0, "FL_LOOKUP", &CameraLookUp);
                    pCameraStyle->GetFLOATEntry(0, "FL_LOOKDOWN", &CameraLookDown);
                    pCamera->m_fSavedTiltSpeed = pCamera->m_fTiltSpeed;
                    pCamera->m_fTiltSpeed = 300.0f;
                }
            } else {
                // Tilt decays CameraLookUp/CameraLookDown toward the camera 2DA's tilt bounds.
                float fTiltUp, fTiltDown, fTiltSpeed;
                C2DA* pCameraStyle = g_pRules->m_p2DArrays->m_pCameraStyle;
                pCameraStyle->GetFLOATEntry(0, "TILTUP", &fTiltUp);
                pCameraStyle->GetFLOATEntry(0, "TILTDOWN", &fTiltDown);
                pCameraStyle->GetFLOATEntry(0, "TILTSPEED", &fTiltSpeed);
                CSWCameraOnAStick* pCamera = static_cast<CSWCameraOnAStick*>(
                    g_pAppManager->m_pClientExoApp->GetModule()->m_pCamera->GetBehavior(BEHAVIOR_CAMERA_ON_A_STICK));
                if (CameraLookUp > fTiltUp) {
                    CameraLookUp -= fLookLimitStep;
                    if (CameraLookUp < fTiltUp)
                        CameraLookUp = fTiltUp;
                } else if (pCamera != 0)
                    pCamera->m_fTiltSpeed = pCamera->m_fSavedTiltSpeed;
                if (CameraLookDown > fTiltDown) {
                    CameraLookDown -= fLookLimitStep;
                    if (CameraLookDown < fTiltDown)
                        CameraLookDown = fTiltDown;
                } else if (pCamera != 0)
                    pCamera->m_fTiltSpeed = fTiltSpeed;
            }
#ifndef K2_UI_TOUCH
            // pc and xbox UIs: both buttons held walk forward unless the keys already push back,
            // and the look tilt eases back to level.
            if (bRotate && g_bLeftMouseDown && fUpDown <= 0.0f) {
                CSWCameraOnAStick* pCamera = static_cast<CSWCameraOnAStick*>(
                    g_pAppManager->m_pClientExoApp->GetModule()->m_pCamera->GetBehavior(BEHAVIOR_CAMERA_ON_A_STICK));
                if (CameraLookUp > 0.0f) {
                    CameraLookUp -= fLookLimitStep;
                    if (CameraLookUp < 0.0f)
                        CameraLookUp = 0.0f;
                } else if (pCamera != 0)
                    pCamera->m_fTiltSpeed = pCamera->m_fSavedTiltSpeed;
                if (CameraLookDown > 0.0f) {
                    CameraLookDown -= fLookLimitStep;
                    if (CameraLookDown < 0.0f)
                        CameraLookDown = 0.0f;
                } else if (pCamera != 0)
                    pCamera->m_fTiltSpeed = pCamera->m_fSavedTiltSpeed;
                fUpDown = -1.0f;
            }
#endif
#endif
            if (g_pExoInput->PollInput(INPUTEVENT_WALK_MODIFY, INPUTCLASS_GAME) != 0.0f)
                m_pPlayerControl->SetPlayerWalking(1);
            else
                m_pPlayerControl->SetPlayerWalking(0);

            if (pCharacter != 0 && pCharacter->IsDriveAnimationBlocked() == 1) {
                if ((pCharacter->m_nStateFlags & 1) && !m_pClientOptions->m_bGameplay5) {
                    fUpDown = 0.0f;
                    fLeftRight = 0.0f;
                }
#if KOTOR1
                if (fUpDown == 0.0f && fLeftRight == 0.0f)
                    m_fDriveInterruptDelay = -1.0f;
                // K1: a zero or stale timer restarts at 0.3 s; when it runs out the move goes
                // through, and a slow walk re-arms it for 0.1 s.
#ifdef K2_FIX_ENGINE_BUGS
                // The 0.3 s delay starts on a fresh press only; once it has run out the keys
                // drive every frame, as K2 does.
                else if (m_fDriveInterruptDelay == -1.0f || m_fDriveInterruptDelay == 0.0f)
                    m_fDriveInterruptDelay = 0.3f;
                if (m_fDriveInterruptDelay != -1.0f) {
#else
                else if (m_fDriveInterruptDelay <= 0.0f)
                    m_fDriveInterruptDelay = 0.3f;
                if (m_fDriveInterruptDelay > 0.0f) {
#endif
                    m_fDriveInterruptDelay -= fDelta;
#ifdef K2_FIX_ENGINE_BUGS
                    if (m_fDriveInterruptDelay < -0.5f)
                        m_fDriveInterruptDelay = -0.5f;
#endif
                    pServer = pCharacter->GetServerCreature();
                    bCommandable = 1;
                    if (pServer != 0)
                        bCommandable = pServer->m_bCommandable;
                    if (m_fDriveInterruptDelay <= 0.0f) {
                        if (bCommandable) {
                            if (m_pPlayerControl->GetCurSpeed() > 0.25f) {
                                pCharacter->ClearAllActions();
                                pCharacter->AbortFireForgetAnimation(0);
                                pCharacter->SetLockOrientationToObject(OBJECT_INVALID, 0);
                                pCharacter->SetEngagedState(0);
                                pCamera = static_cast<CSWCameraOnAStick*>(
                                    g_pAppManager->m_pClientExoApp->GetModule()->m_pCamera->GetBehavior(BEHAVIOR_CAMERA_ON_A_STICK));
                                if (pCamera != 0)
                                    pCamera->ClearCombatCamera();
                                pCharacter->SetWayPoints(0, 0);
                            }
#ifndef K2_FIX_ENGINE_BUGS
                            else
                                m_fDriveInterruptDelay = 0.1f;
#endif
                        }
                    } else {
                        fUpDown = 0.0f;
                        fLeftRight = 0.0f;
                    }
                }
#else
                if (fUpDown != 0.0f || fLeftRight != 0.0f) {
                    if (m_fDriveInterruptDelay < 0.0f)
                        m_fDriveInterruptDelay = 0.3f;
                } else
                    m_fDriveInterruptDelay = -1.0f;
                if (m_fDriveInterruptDelay >= 0.0f) {
                    m_fDriveInterruptDelay -= fDelta;
                    pServer = pCharacter->GetServerCreature();
                    bCommandable = 1;
                    if (pServer != 0)
                        bCommandable = pServer->m_bCommandable;
                    if (m_fDriveInterruptDelay <= 0.0f) {
                        m_fDriveInterruptDelay = 0.0f;
                        if (bCommandable) {
                            if (m_pPlayerControl->GetCurSpeed() > 0.25f) {
                                m_fDriveInterruptDelay = -1.0f;
                                pCharacter->ClearAllActions();
                                pCharacter->AbortFireForgetAnimation(0);
                                pCharacter->SetLockOrientationToObject(OBJECT_INVALID, 0);
                                pCharacter->SetEngagedState(0);
                                pCamera = static_cast<CSWCameraOnAStick*>(
                                    g_pAppManager->m_pClientExoApp->GetModule()->m_pCamera->GetBehavior(BEHAVIOR_CAMERA_ON_A_STICK));
                                if (pCamera != 0)
                                    pCamera->ClearCombatCamera();
                                pCharacter->SetWayPoints(0, 0);
                            }
                        } else
                            m_fDriveInterruptDelay = -1.0f;
                    } else {
                        fUpDown = 0.0f;
                        fLeftRight = 0.0f;
                    }
                }
#endif
            }
            if (pCharacter != 0) {
                // Party-member running-shoe combat message, the strref picked by move speed.
                int nIndex = m_pParty->GetIndex(pCharacter->m_objectId);
                if (nIndex >= 0) {
                    CSWPartyMemberData* pMember = &m_pParty->m_members[nIndex];
                    if (pCharacter->m_nStateFlags & 1) {
                        if (m_pPlayerControl->GetCurSpeed() < 0.25f) {
                            if (pMember->m_nCombatMessageStrRef == STRREF_PLAYER_MOVING_CANCEL_COMBAT)
                                pMember->SetCombatMessage(STRREF_COMBAT_MODE_ENGAGED);
                        } else
                            pMember->SetCombatMessage(STRREF_PLAYER_MOVING_CANCEL_COMBAT);
                    }
                }
            }
            // Moving for half a second drops the last target.
            if (!m_combatMode && m_fEnemyAutoPauseTimer <= 0.0f && m_lastTarget != OBJECT_INVALID &&
                m_pPlayerControl->GetCurSpeed() >= 0.25f) {
                m_fCombatStreak += fDelta;
                if (m_fCombatStreak >= 0.5f) {
                    m_fCombatStreak = 0.0f;
                    m_lastTarget = OBJECT_INVALID;
                }
            } else
                m_fCombatStreak = 0.0f;
            m_pPlayerControl->UpDown(fUpDown);
            m_pPlayerControl->LeftRight(fLeftRight);
        } else {
            // When not driving, the navigate camera's pivot writes and the free-look tilt run, with
            // no player move.
            if (g_pAppManager->m_pClientExoApp->GetClientOptions()->m_nCameraMode == CClientOptions::CAMERA_MODE_NAVIGATE) {
                fUpDown = g_pExoInput->PollInput(INPUTEVENT_PAD_MOVE_Y, INPUTCLASS_GAME);
                fLeftRight = g_pExoInput->PollInput(INPUTEVENT_PAD_MOVE_X, INPUTCLASS_GAME);
                if (fUpDown == 0.0f && fLeftRight == 0.0f) {
                    fLeftRight = g_pExoInput->PollInput(INPUTEVENT_AXIS_ACTION_LEFT_RIGHT, INPUTCLASS_GAME);
                    fUpDown = g_pExoInput->PollInput(INPUTEVENT_AXIS_ACTION_UP_DOWN, INPUTCLASS_GAME);
                }
#if !KOTOR1  // K1's pivot camera ignores the fade
                int bFade = g_pAppManager->m_pClientExoApp->GetInGameGui()->GetGlobalFadeActive();
                if (bFade) {
                    fUpDown = 0.0f;
                    fLeftRight = 0.0f;
                }
#endif
                fTilt = g_pExoInput->PollInput(INPUTEVENT_PAD_CAMERA_TILT, INPUTCLASS_GAME);
                fTurn = g_pExoInput->PollInput(INPUTEVENT_PAD_CAMERA_TURN, INPUTCLASS_GAME);
                pNavigate = static_cast<CSWCameraNavigate*>(
                    g_pAppManager->m_pClientExoApp->GetModule()->m_pCamera->GetBehavior(BEHAVIOR_CURRENT));
                if (pNavigate != 0 && pNavigate->GetType() == BEHAVIOR_CAMERA_NAVIGATE) {
                    pNavigate->m_fSpeed = fUpDown * 10.0f;
                    pNavigate->m_fStrafe = fLeftRight * 10.0f;
                    pNavigate->m_fTilt = fTilt * -30.0f;
                    pNavigate->m_fTurn = fTurn * -60.0f;
                    pNavigate->m_fRoll = fUpDown * fTurn * -90.0f;
                }
            }
            if (g_pAppManager->m_pClientExoApp->GetClientOptions()->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK) {
                fUpDown = g_pExoInput->PollInput(INPUTEVENT_PAD_MOVE_Y, INPUTCLASS_GAME);
                fLeftRight = g_pExoInput->PollInput(INPUTEVENT_PAD_MOVE_X, INPUTCLASS_GAME);
                if (fUpDown == 0.0f && fLeftRight == 0.0f) {
                    fLeftRight = g_pExoInput->PollInput(INPUTEVENT_AXIS_ACTION_LEFT_RIGHT, INPUTCLASS_FREELOOK);
                    fUpDown = g_pExoInput->PollInput(INPUTEVENT_AXIS_ACTION_UP_DOWN, INPUTCLASS_FREELOOK);
                }
                if (fUpDown != 0.0f || fLeftRight != 0.0f)
                    g_pAppManager->m_pClientExoApp->GetModule()->AcclTiltCamera(fUpDown);
            }
#if KOTOR1
            auto_run_active = 0;
#endif
            m_pPlayerControl->UpDown(0.0f);
            m_pPlayerControl->LeftRight(0.0f);
        }
    }

    // Per-frame mini-game tick while not in normal player control.
    CSWMiniGame* pMiniGame;
    if (GetPlayerCreature() != 0) {
        m_pPlayerControl->Control(fDelta);
        if (m_pModule != 0 && m_pModule->m_pArea != 0 && m_pModule->m_pArea->m_pMiniGame != 0)
            m_pModule->m_pArea->m_pMiniGame->Control(fDelta);
#if KOTOR1
    } else if (m_pModule != 0 && m_pModule->m_pArea != 0 && m_pModule->m_pArea->m_pMiniGame != 0) {
#else
    } else if (m_pModule != 0 && m_pModule->m_pArea != 0 && m_pModule->m_pArea->m_pMiniGame != 0 &&
               !bPeragusDialog) {
#endif
        pMiniGame = m_pModule->m_pArea->m_pMiniGame;
        float fY, fX;
        switch (pMiniGame->m_type) {
#if KOTOR1
        case 2:
            fX = min(1.0f, max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ARROW_LEFT_RIGHT, INPUTCLASS_MINIGAME) +
                 g_pExoInput->PollInput(INPUTEVENT_AXIS_MG_LEFT_RIGHT, INPUTCLASS_MINIGAME)));
            fY = min(1.0f, max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ARROW_UP_DOWN, INPUTCLASS_MINIGAME) +
                 g_pExoInput->PollInput(INPUTEVENT_AXIS_MG_UP_DOWN, INPUTCLASS_MINIGAME)));
            if (g_pAppManager->m_pClientExoApp->GetClientOptions() != 0 &&
                g_pAppManager->m_pClientExoApp->GetClientOptions()->m_bGameplay3)
                fY = -fY;
            {
                Vector vAxis(fX, 0.0f, fY);
                pMiniGame->UpdateAxis(vAxis, fDelta);
            }
            // The touch stick replaces the mouse pair.
            g_pExoInput->PollInput(INPUTEVENT_MINIGAME_MOUSE_X, INPUTCLASS_MINIGAME);
            g_pExoInput->PollInput(INPUTEVENT_MINIGAME_MOUSE_Y, INPUTCLASS_MINIGAME);
            {
                float fIosX = GetTurretIosControl(false);
                fX = fIosX;
                float fIosY = GetTurretIosControl(true);
                fY = fIosY;
                if (g_pAppManager->m_pClientExoApp->GetClientOptions() != 0 &&
                    g_pAppManager->m_pClientExoApp->GetClientOptions()->m_bGameplay3)
                    fY = -fY;
                pMiniGame->UpdateMouse(fX, fY, fDelta);
                if (!GetPausedByCombat())
                    g_pExoInput->SetMousePos(m_pSWGuiManager->m_nScreenWidth / 2, m_pSWGuiManager->m_nScreenHeight / 2);
            }
            break;
        case 1:
            // K1 polls the turn keys and drops them: the swoop steers by the touch stick only.
            fX = min(1.0f, max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ARROW_LEFT_RIGHT, INPUTCLASS_MINIGAME) +
                 g_pExoInput->PollInput(INPUTEVENT_AXIS_MG_LEFT_RIGHT, INPUTCLASS_MINIGAME)));
            {
                float fIosX = GetIosControl(false, s_fSwoopIosScale, s_iosType1Scaler);
                fX = fIosX;
                Vector vAxis(fX, 0.0f, 0.0f);
                pMiniGame->UpdateAxis(vAxis, fDelta);
            }
            break;
#else
        case 2:
            {
                float fStickY, fStickX;
                g_pExoInput->GetJoystickNStick(0, &fStickX, &fStickY);
                if (g_pAppManager->m_pClientExoApp->GetClientOptions()->m_bGameplay3)
                    fStickY = -fStickY;
                pMiniGame->UpdateJoystick(fStickX, fStickY, fDelta);
            }
            fX = std::min(1.0f, std::max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ARROW_LEFT_RIGHT, INPUTCLASS_MINIGAME) +
                 g_pExoInput->PollInput(INPUTEVENT_AXIS_MG_LEFT_RIGHT, INPUTCLASS_MINIGAME)));
            fY = std::min(1.0f, std::max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ARROW_UP_DOWN, INPUTCLASS_MINIGAME) +
                 g_pExoInput->PollInput(INPUTEVENT_AXIS_MG_UP_DOWN, INPUTCLASS_MINIGAME)));
            if (g_pAppManager->m_pClientExoApp->GetClientOptions() != 0 &&
                g_pAppManager->m_pClientExoApp->GetClientOptions()->m_bGameplay3)
                fY = -fY;
            {
                Vector vAxis(fX, 0.0f, fY);
                pMiniGame->UpdateAxis(vAxis, fDelta);
            }
            fX = g_pExoInput->PollInput(INPUTEVENT_MINIGAME_MOUSE_X, INPUTCLASS_MINIGAME) / g_fMouseSensitivity;
            fY = -g_pExoInput->PollInput(INPUTEVENT_MINIGAME_MOUSE_Y, INPUTCLASS_MINIGAME) / g_fMouseSensitivity;
#ifdef K2_FIX_ENGINE_BUGS
            {
                // The mouse pair is the frame's travel; taken as its rate at 60 fps, the turret
                // turns as far for the same travel at any frame rate.
                const float fMouseRate = fDelta > 0.0f ? (1.0f / 60.0f) / fDelta : 1.0f;
                fX *= fMouseRate;
                fY *= fMouseRate;
            }
#endif
            fX = std::min(1.0f, std::max(-1.0f, fX));
            fY = std::min(1.0f, std::max(-1.0f, fY));
            {
#ifdef K2_UI_TOUCH
                // The virtual stick replaces the mouse pair on the touch port.
                float fIosX = GetTurretIosControl(false);
                fX = fIosX;
                float fIosY = GetTurretIosControl(true);
                fY = fIosY;
#endif
                if (g_pAppManager->m_pClientExoApp->GetClientOptions() != 0 &&
                    g_pAppManager->m_pClientExoApp->GetClientOptions()->m_bGameplay3)
                    fY = -fY;
                pMiniGame->UpdateMouse(fX, fY, fDelta);
                if (!GetPausedByCombat() && g_pAppManager->m_pClientExoApp->GetInputClass())
                    g_pExoInput->SetMousePos(m_pSWGuiManager->m_nScreenWidth / 2, m_pSWGuiManager->m_nScreenHeight / 2, true);
            }
            break;
        case 1:
            fX = 0.0f;
            fY = 0.0f;
            g_pExoInput->GetJoystickNStick(0, &fX, &fY);
            // The clamps are min(1, max(-1, x)), so a NaN reading is -1.
            fX = std::min(1.0f, std::max(-1.0f, fX));
            if (fX == 0.0f)
                fX = std::min(1.0f, std::max(-1.0f, g_pExoInput->PollInput(INPUTEVENT_AXIS_ARROW_LEFT_RIGHT, INPUTCLASS_MINIGAME) +
                 g_pExoInput->PollInput(INPUTEVENT_AXIS_MG_LEFT_RIGHT, INPUTCLASS_MINIGAME)));
            {
                float fWidthRatio = static_cast<float>(m_pSWGuiManager->m_nScreenWidth) / 1024.0f;
                static float s_minigameScale = fWidthRatio * 120.0f;
                fX = GetIosControl(false, s_minigameScale, s_iosType1Scaler, false) + fX;
                Vector vAxis(fX, 0.0f, 0.0f);
                pMiniGame->UpdateAxis(vAxis, fDelta);
            }
            if (!GetPausedByCombat() && g_pAppManager->m_pClientExoApp->GetInputClass())
                g_pExoInput->SetMousePos(m_pSWGuiManager->m_nScreenWidth / 2, m_pSWGuiManager->m_nScreenHeight / 2, true);
            break;
#endif
        }
        pMiniGame->Control(fDelta);
    }
}

// Dispatches a bound action id to its handler.
int CClientExoAppInternal::HandleInputEvent(int nAction, int nParam)
{
    int nResult = 0;
    switch (nAction)
    {
    // Mouse move, clamped to the screen.
    case INPUTEVENT_MOUSE_X:
        nResult = PerformXMouseMoveAction(nParam);
        break;
    case INPUTEVENT_MOUSE_Y:
        nResult = PerformYMouseMoveAction(nParam);
        break;

    // L button up/down, with the double-click camera restore.
    case INPUTEVENT_MOUSE_LEFT:
#if KOTOR1
        if (nParam != 0)
            PerformLButtonDownAction(nParam == -1);
        else
            PerformLButtonUpAction();
        break;
#else
    {
        long long nSnapshot = g_pAppManager->m_pClientExoApp->m_pInternal->m_pPauseTimer->GetSnapshotTime();
        if (nParam != 0)
        {
            g_lLastLButtonSnapshot = nSnapshot;
            PerformLButtonDownAction(nParam == -1);
        }
        else
        {
            if ((static_cast<uint64_ll_t>(nSnapshot - g_lLastLButtonSnapshot) >> 6) <= 3124)
                HandleInputEvent(INPUTEVENT_FREELOOK_STICK_X, 0x80);
            PerformLButtonUpAction();
#ifdef K2_UI_TOUCH
            // A lifted finger hovers nothing, so the GUI cursor parks at (0,0). With a mouse the
            // pointer is still over the control just clicked, and parking it sends that control a
            // mouse-out, which reverts a behaviour or stance box on the PC HUD the instant its
            // arrow cycles it. The (-1,-1) restore point goes too: the next frame's cursor reset
            // re-sends it as a HandleMouseMove.
            m_pSWGuiManager->HandleMouseMove(0, 0);
            m_restoreMouseX = -1;
            m_restoreMouseY = -1;
#elif defined(K2_UI_XBOX)
            // A tap arrives as the mouse, but a lifted finger hovers nothing: the cursor leaves the
            // screen and the pad's focus is the only highlight. A mouse or trackpad keeps its
            // pointer where it is.
            if (k2shim_touch_click()) {
                m_pSWGuiManager->HandleMouseMove(-1, -1);
                m_restoreMouseX = -1;
                m_restoreMouseY = -1;
            }
#endif
        }
        break;
    }
#endif

    // R button up/down, the rotate toggle and mouse grab.
    case INPUTEVENT_MOUSE_RIGHT:
#if !KOTOR1
        if (!AllowMouseLookToggle())
            break;
#endif
        if (nParam != 0)
            PerformRButtonDownAction();
        else
            PerformRButtonUpAction();
        break;

    // Mouse wheel.
    case INPUTEVENT_MOUSE_WHEEL:
        PerformZMouseMoveAction(nParam);
        break;

    // Change character, to the next living party member.
    case INPUTEVENT_PAD_CHANGE_CHARACTER:
    case INPUTEVENT_CHANGE_CHARACTER:
        if (nParam != 0)
        {
            if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
            {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
            }
            else
            {
                ChangeCharacterToNextLivingPartyMember(0, 1, 1);
                g_pAppManager->m_pClientExoApp->GetInGameGui()->ChangeCharacter();
            }
            g_pAppManager->m_pClientExoApp->GetSWGuiManager()->PlayGuiSound(GUISOUND_ACTION_MENU_USE);
        }
        break;

    // Solo-mode query.
    case INPUTEVENT_PAD_PARTY_ACTIVE:
    case INPUTEVENT_PARTY_ACTIVE:
        if (nParam != 0)
        {
            if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
            {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
            }
            else if (m_pInGameGui != 0 && m_pInGameGui->m_bInGameMenuShown == 0)
                m_pInGameGui->ShowSoloModeQuery(0);
        }
        break;

    // In-game menu toggle.
    case INPUTEVENT_PAD_MENU:
    case INPUTEVENT_GUI:
        if (nParam != 0)
        {
#if !KOTOR1
            m_pSWGuiManager->HandleInputEvent(nAction, nParam);
            if (g_gameMenuCancelledActivateInGameGuiButton != 0)
            {
                g_gameMenuCancelledActivateInGameGuiButton = 0;
                break;
            }
#endif
            int bRestoredCamera = 0;
            int bHandled = 0;
            if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
            {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
                bRestoredCamera = 1;
            }
            if (!GetControlledCharacterDead())
            {
                if (m_pInGameGui->m_nGlobalDialogState == 0 &&
                    g_pAppManager->m_pClientExoApp->GetSWParty() != 0 &&
                    g_pAppManager->m_pClientExoApp->GetSWParty()->GetPlayerCharacter() != 0)
                {
                    if (m_pInGameGui->m_swGuiToggleState == CGuiInGame::SWGUI_STATE_COVERED)
                    {
                        if (m_pInGameGui->HideSWInGameGui(0))
                        {
                            SetInputClass(INPUTCLASS_GAME, 1);
                            bHandled = 1;
                        }
                    }
                    else if (m_inputClass == INPUTCLASS_GAME &&
                             m_pInGameGui->ShowSWInGameGui(CGuiInGame::SCREEN_OPTIONS))
                    {
                        SetInputClass(INPUTCLASS_GUI, 1);
                        g_pAppManager->m_pClientExoApp->ShowTutorialWindow(7, OBJECT_INVALID, OBJECT_INVALID, 0);
                        bHandled = 1;
                    }
                }
            }
            else
            {
                bHandled = 1;
                if (m_nGameOverReason)
                    HurryDeathSequence();
                else
                {
                    CSWGuiMessageBox* pMessageBox = m_pInGameGui->m_pSoloModeQueryBox;
                    pMessageBox->SetAllowCancel(0);
                    pMessageBox->SetCallback(0, 0, 0);
                    pMessageBox->SetMessage(STRREF_START_MENU_UNCONSCIOUS);
                    m_pSWGuiManager->AddPanel(pMessageBox, 1, 1);
                }
            }
            if (!bHandled && !bRestoredCamera)
                m_pSWGuiManager->HandleInputEvent(INPUTEVENT_KEY_ESCAPE, 1);
        }
        break;

    // Screenshot.
    case INPUTEVENT_SCREENSHOT:
#if KOTOR1
        // K1 names the shot in this body: the first free KotOR%04i.tga, else KotOR%04i[a-z].tga.
        if (nParam != 0) {
            char szPath[1024];
            m_bScreenShotPending = 1;
            sprintf_s(m_sScreenShotFile, sizeof(m_sScreenShotFile), "KotOR%04i.tga", m_nScreenShotIndex);
            sprintf_s(szPath, sizeof(szPath), "{kApplicationSupportFolderType}\\%s", m_sScreenShotFile);
            FILE* pFile = _fopen("E:/Work/aspyr/KOTOR_Android/GooglePlay/app/src/main/cpp/src/game/clientcore/clientinput.cpp",
                                 "HandleInputEvent", 2275, szPath, "rb");
            char cSuffix = 'a';
            while (pFile != 0 && cSuffix <= 'z') {
                fclose(pFile);
                sprintf_s(m_sScreenShotFile, sizeof(m_sScreenShotFile), "KotOR%04i%c.tga", m_nScreenShotIndex, cSuffix++);
                sprintf_s(szPath, sizeof(szPath), "{kApplicationSupportFolderType}\\%s", m_sScreenShotFile);
                pFile = _fopen("E:/Work/aspyr/KOTOR_Android/GooglePlay/app/src/main/cpp/src/game/clientcore/clientinput.cpp",
                               "HandleInputEvent", 2283, szPath, "rb");
            }
            // Every lettered name is taken, so there is no shot, and the last handle is not closed.
            if (cSuffix > 'z')
                m_bScreenShotPending = 0;
            m_nScreenShotIndex++;
        }
#else
        if (nParam != 0)
            DoScreenShot();
#endif
        break;

    // Pause toggle and its escape variants.
    case INPUTEVENT_PAD_PAUSE:
    case INPUTEVENT_PAUSE:
    case INPUTEVENT_PAUSE_MINIGAME:
#if KOTOR1
        if (nParam != 0 && !IosAnyMainPanelUp())
#else
        if (nParam != 0)
#endif
        {
            if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
            {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
            }
            int bPaused = GetPausedByCombat();
            SetPausedByCombat(!bPaused, 4, 0);
            if (g_pAppManager->m_pClientExoApp->GetAutoPaused())
                g_pAppManager->m_pClientExoApp->SetAutoPaused(0, 0);
#if KOTOR1
            if (GetMiniGamePlayingType() != 0)
                Ios_minigamePaused = !bPaused;
#endif
            if (!bPaused && g_pAppManager->m_pClientExoApp->ShowTutorialWindow(6, OBJECT_INVALID, OBJECT_INVALID, 0))
                break;
            g_pAppManager->m_pClientExoApp->GetSWGuiManager()->PlayGuiSound(GUISOUND_ACTION_MENU_USE);
        }
        break;

    // Leave free look.
    case INPUTEVENT_FREELOOK_EXIT:
    case INPUTEVENT_FREELOOK_EXIT_ALT:
        if (nParam != 0 && m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
        {
            g_bShowIndicator = 1;
            GetModule()->RestoreCamera();
            SetInputClass(INPUTCLASS_GAME, 1);
        }
        break;

    // Free-look camera toggle.
    case INPUTEVENT_PAD_FREELOOK:
#if KOTOR1
    case INPUTEVENT_KEY_CAPSLOCK:
#else
    case INPUTEVENT_FREELOOK:
#endif
        if (GetPlayerCreature() != 0 && GetPlayerCreature()->m_bInCombat == 0 &&
            nParam != 0 && m_nGameOverReason == 0)
        {
            if (m_pClientOptions->m_nCameraMode != CClientOptions::CAMERA_MODE_FREE_LOOK &&
                GetPlayerCreature()->GetServerCreature() != 0 &&
                GetPlayerCreature()->GetServerCreature()->m_actionList.m_pInternal->m_pHead == 0 &&
                g_pAppManager->m_pClientExoApp->GetPausedByCombat() == 0)
            {
                g_bShowIndicator = 0;
                if (g_nHSMode != 1)
                {
                    GetModule()->SetFreeLookCamera(m_pParty->GetPlayerCharacter()->m_objectId);
                    SetInputClass(INPUTCLASS_FREELOOK, 1);
                }
                else
                {
                    GetModule()->SetNavigateCamera();
                    ++g_nHSMode;
                }
            }
            else if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
            {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
            }
        }
        break;

    // A move or camera key leaves free look.
    case INPUTEVENT_FREELOOK_STICK_X:
    case INPUTEVENT_FREELOOK_STICK_Y:
    case INPUTEVENT_FREELOOK_EXIT_KEY1:
    case INPUTEVENT_FREELOOK_EXIT_KEY2:
    case INPUTEVENT_FREELOOK_EXIT_KEY3:
    case INPUTEVENT_FREELOOK_EXIT_KEY4:
        if (nParam != 0 && m_nGameOverReason == 0 &&
            m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
        {
            g_bShowIndicator = 1;
            GetModule()->RestoreCamera();
            SetInputClass(INPUTCLASS_GAME, 1);
        }
        break;

    // Select the nearest object, inverted.
    case INPUTEVENT_PAD_SELECT_NEXT:
    case INPUTEVENT_SELECT_NEXT:
        if (nParam != 0)
        {
#if !KOTOR1
            if (g_pAppManager->m_pClientExoApp->GetInGameGui() != 0)
            {
                CSWGuiMainInterface* pMainInterface = g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface;
                if (pMainInterface != 0)
                    pMainInterface->m_bPartyItemUsePending = 0;
            }
#endif
            if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
            {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
            }
            else
            {
                SelectNearestObject(1, m_combatMode == 0 ? 0 : 2);
                if (m_combatMode != 0 && m_pClientOptions->m_bAutoPauseNewTarget)
                    SetAutoPaused(1, 8);
            }
        }
        break;

    // Select the nearest object.
    case INPUTEVENT_PAD_SELECT_PREV:
    case INPUTEVENT_SELECT_PREV:
        if (nParam != 0)
        {
#if !KOTOR1
            if (g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface != 0)
            {
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->m_bPartyItemUsePending = 0;
            }
#endif
            if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
            {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
            }
            else
            {
                SelectNearestObject(0, m_combatMode == 0 ? 0 : 2);
                if (m_combatMode != 0 && m_pClientOptions->m_bAutoPauseNewTarget)
                    SetAutoPaused(1, 8);
            }
        }
        break;

    // In-game panel keys.
    case INPUTEVENT_PANEL_EQUIP:
    case INPUTEVENT_PANEL_INVENTORY:
    case INPUTEVENT_PANEL_CHARACTER:
    case INPUTEVENT_PANEL_ABILITIES:
    case INPUTEVENT_PANEL_MESSAGES:
    case INPUTEVENT_PANEL_JOURNAL:
    case INPUTEVENT_PANEL_MAP:
    case INPUTEVENT_PANEL_OPTIONS:
        if (nParam != 0)
        {
            if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
            {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
            }
            if (!GetControlledCharacterDead())
            {
                if (m_pInGameGui->m_nGlobalDialogState == 0 && m_pSWGuiManager->m_modalPanels.m_count == 0)
                {
                    int nScreen = nAction - INPUTEVENT_PANEL_EQUIP;
                    if (m_pInGameGui->m_swGuiToggleState == CGuiInGame::SWGUI_STATE_COVERED)
                    {
                        if (m_pInGameGui->m_lastGuiPanel == nScreen)
                        {
                            if (m_pInGameGui->HideSWInGameGui(0))
                                SetInputClass(INPUTCLASS_GAME, 1);
                        }
                        else
                            m_pInGameGui->SwitchToSWInGameGui(nScreen);
                    }
                    else if (m_pInGameGui->ShowSWInGameGui(nScreen))
                        SetInputClass(INPUTCLASS_GUI, 1);
                }
            }
            else if (m_nGameOverReason)
                HurryDeathSequence();
        }
        break;

    // Up and down in the main interface.
    case INPUTEVENT_MOVE_FORWARD:
        if (m_pInGameGui != 0 && m_pInGameGui->m_swGuiToggleState == CGuiInGame::SWGUI_STATE_SHOWN && m_pInGameGui->m_pMainInterface != 0)
            m_pInGameGui->m_pMainInterface->HandleInputEvent(INPUTEVENT_GUI_KEY_UP, nParam);
        break;
    case INPUTEVENT_MOVE_BACK:
        if (m_pInGameGui != 0 && m_pInGameGui->m_swGuiToggleState == CGuiInGame::SWGUI_STATE_SHOWN && m_pInGameGui->m_pMainInterface != 0)
            m_pInGameGui->m_pMainInterface->HandleInputEvent(INPUTEVENT_GUI_KEY_DOWN, nParam);
        break;

    // Quick save.
    case INPUTEVENT_QUICKSAVE:
        if (nParam != 0)
        {
            g_pExoInput->ClearEvents();
            g_pAppManager->m_pClientExoApp->ResetDriveAcceleration();
            DoQuickSave();
            g_pExoInput->CoolDownEvent(INPUTEVENT_QUICKLOAD, 1000);
        }
        break;

    // Quick load.
    case INPUTEVENT_QUICKLOAD:
        if (nParam != 0 && g_pAppManager->m_pLoadGameErrorInfo->m_flag == 0)
        {
            g_pExoInput->ClearEvents();
            g_bLeftMouseDown = 0;
#if KOTOR1
            g_bMouseCameraRotateToggle = 0;
#else
            EnableMouseCameraRotateToggle(false);
#endif
            g_pAppManager->m_pClientExoApp->ResetDriveAcceleration();
            g_pAppManager->m_pClientExoApp->GetInGameGui()->DoQuickLoad();
        }
        break;

    // Party stealth toggle.
    case INPUTEVENT_STEALTH:
        if (nParam != 0 && g_pAppManager->m_pClientExoApp->GetPlayerCreature()->IsStealthCapable())
            m_pParty->GetPlayerCharacter()->PartyMenuStealth(0, 0);
        break;

    // Pause toggle, the mirror of the pause case above.
    case INPUTEVENT_PAUSE_ALT:
        if (nParam != 0)
        {
            if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
            {
                g_bShowIndicator = 1;
                GetModule()->RestoreCamera();
                SetInputClass(INPUTCLASS_GAME, 1);
            }
            int bPaused = GetPausedByCombat();
            SetPausedByCombat(!bPaused, 4, 0);
            if (g_pAppManager->m_pClientExoApp->GetAutoPaused())
                g_pAppManager->m_pClientExoApp->SetAutoPaused(0, 0);
            if (!bPaused && g_pAppManager->m_pClientExoApp->ShowTutorialWindow(6, OBJECT_INVALID, OBJECT_INVALID, 0))
                break;
            g_pAppManager->m_pClientExoApp->GetSWGuiManager()->PlayGuiSound(GUISOUND_ACTION_MENU_USE);
        }
        break;

    // Flourish weapons.
    case INPUTEVENT_FLOURISH:
        if (nParam != 0)
            g_pAppManager->m_pClientExoApp->PlayerFlourishWeapons();
        break;

#if !KOTOR1
    // Swap weapons.
    case INPUTEVENT_SWITCH_WEAPONS:
        if (nParam != 0)
            g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->OnSwapWeaponsPressed(0);
        break;
#endif

    // Fire, or the brake in a swoop race.
#if !KOTOR1
    case INPUTEVENT_MINIGAME_MOUSE_RIGHT:
#endif
    case INPUTEVENT_MG_SHOOT:
        if (nParam != 0 && m_pModule != 0 && m_pModule->m_pArea != 0 && !GetPausedByCombat())
        {
            CSWMiniGame* pMiniGame = m_pModule->m_pArea->m_pMiniGame;
            if (pMiniGame != 0 && pMiniGame->m_pPlayer != 0)
#if KOTOR1
                static_cast<CSWMiniPlayer*>(pMiniGame->m_pPlayer)->Fire();
#else
            {
                if (pMiniGame->m_type == 2)
                    static_cast<CSWMiniPlayer*>(pMiniGame->m_pPlayer)->Fire();
                else
                    pMiniGame->m_pPlayer->OnBrake(0);
            }
#endif
        }
        break;

    // Fire, or accelerate in a swoop race.
#if !KOTOR1
    case INPUTEVENT_MINIGAME_ACCELERATE:
#endif
    case INPUTEVENT_MINIGAME_MOUSE_LEFT:
        if (nParam != 0 && m_pModule != 0 && m_pModule->m_pArea != 0 && !GetPausedByCombat())
        {
            CSWMiniGame* pMiniGame = m_pModule->m_pArea->m_pMiniGame;
            if (pMiniGame != 0 && pMiniGame->m_pPlayer != 0)
#if KOTOR1
                static_cast<CSWMiniPlayer*>(pMiniGame->m_pPlayer)->Fire();
#else
            {
                if (pMiniGame->m_type == 2)
                    static_cast<CSWMiniPlayer*>(pMiniGame->m_pPlayer)->Fire();
                else
                    pMiniGame->m_pPlayer->OnAccelerate(0);
            }
#endif
        }
        break;

    // Rotate-camera press and release, with the mouse-grab follow-through.
    case INPUTEVENT_LEFT_LOOKABOUT:
    case INPUTEVENT_RIGHT_LOOKABOUT:
#if KOTOR1
        if (m_pInGameGui == 0 || m_pInGameGui->m_bInGameMenuShown == 0)
            g_bMouseCameraRotateToggle = nParam;
#else
        if (AllowMouseLookToggle())
            EnableMouseCameraRotateToggle(nParam != 0);
#endif
        break;

    // Shift-action state latch.
    case INPUTEVENT_ALTERNATE_ACTIONS:
    case INPUTEVENT_ALTERNATE_ACTIONS2:
        g_bShiftActionState = nParam;
        break;

    // Tooltip instant mode.
    case INPUTEVENT_TOOLTIPS:
        if (nParam != 0)
            SetToolTipInstantMode(1);
        else
            SetToolTipInstantMode(0);
        break;

    // Personal-action menu.
    case INPUTEVENT_PERSONAL_POWER_ACTION:
        if (nParam != 0)
        {
            if (g_bShiftActionState)
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->SelectNextPersonalAction(0);
            else
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->DoPersonalAction(0, 1);
        }
        break;
    case INPUTEVENT_PERSONAL_MEDICAL_ACTION:
        if (nParam != 0)
        {
            if (g_bShiftActionState)
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->SelectNextPersonalAction(1);
            else
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->DoPersonalAction(1, 1);
        }
        break;
    case INPUTEVENT_PERSONAL_MINES_ACTION:
        if (nParam != 0)
        {
            if (g_bShiftActionState)
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->SelectNextPersonalAction(3);
            else
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->DoPersonalAction(3, 1);
        }
        break;
    case INPUTEVENT_PERSONAL_OTHER_ACTION:
        if (nParam != 0)
        {
            if (g_bShiftActionState)
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->SelectNextPersonalAction(2);
            else
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->DoPersonalAction(2, 1);
        }
        break;

    // Target-action menu.
    case INPUTEVENT_TARGET_LEFT_ACTION:
        if (nParam != 0)
        {
            if (g_bShiftActionState)
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->m_targetActionMenu.SelectNextAction(0);
            else
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->DoTargetAction(0, 1);
        }
        break;
    case INPUTEVENT_TARGET_MIDDLE_ACTION:
        if (nParam != 0)
        {
            if (g_bShiftActionState)
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->m_targetActionMenu.SelectNextAction(1);
            else
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->DoTargetAction(1, 1);
        }
        break;
    case INPUTEVENT_TARGET_RIGHT_ACTION:
        if (nParam != 0)
        {
            if (g_bShiftActionState)
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->m_targetActionMenu.SelectNextAction(2);
            else
                g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->DoTargetAction(2, 1);
        }
        break;

    // Execute the queued default action.
    case INPUTEVENT_DEFAULT_ACTION:
#if KOTOR1
        if (nParam != 0 && !IosActionMenuUp && m_lastTarget != OBJECT_INVALID)
#else
        if (nParam != 0 && m_lastTarget != OBJECT_INVALID)
#endif
        {
            GetDefaultActions();
            if (m_actions.m_count > 0)
            {
                CSWGuiInterfaceAction* pAction = m_actions.m_pArray;
                if (pAction != 0)
                {
                    CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetSWParty()->GetPlayerCharacter();
                    CGameObject* pGameObject = g_pAppManager->m_pClientExoApp->GetGameObject(pAction->m_nObjectId);
                    if (pGameObject != 0)
                    {
                        CSWCObject* pObject = pGameObject->AsSWCObject();
                        if (pObject != 0)
                            (static_cast<CSWCCreature*>(pObject)->*pAction->m_pfnAction)(pAction->m_nActionId, pPlayer);
                    }
                }
            }
        }
        break;

    // Leave combat, or quit swoop.
    case INPUTEVENT_CANCEL_COMBAT:
        if (nParam != 0)
        {
#if !KOTOR1
            CSWMiniGame* pMiniGame = static_cast<CSWMiniGame*>(g_pAppManager->m_pClientExoApp->GetMiniGame());
            if (pMiniGame != 0 && g_pAppManager->m_pClientExoApp->GetPausedByCombat())
            {
                if (pMiniGame->m_type == 1)
                {
                    g_pAppManager->m_pServerExoApp->GetGlobalVariableTable()->SetValueBoolean(CExoString("GBL_QUIT_SWOOP"), 1);
                    g_pAppManager->m_pClientExoApp->SetPausedByCombat(0, 4, 0);
                    g_pAppManager->m_pClientExoApp->SetAutoPaused(0, 0);
                }
            }
            else
#endif
            if (g_pAppManager->m_pClientExoApp->GetCombatMode())
            {
                CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetSWParty()->GetPlayerCharacter();
                if (pPlayer != 0)
                {
                    pPlayer->SetCombatMode(0);
                    static_cast<CSWCObject*>(pPlayer)->ClearAllActions();
                }
            }
        }
        break;

    // Clear one queued action.
    case INPUTEVENT_ACTION_MENU_REMOVE_QUEUED:
        if (nParam != 0 && m_pInGameGui != 0 && m_pInGameGui->m_pMainInterface != 0)
            m_pInGameGui->m_pMainInterface->ClearOneAction();
        break;

    // Accept, forwarded to the open GUI.
    case INPUTEVENT_KEY_RETURN:
        if (nParam != 0 && m_inputClass == INPUTCLASS_GUI)
            m_pSWGuiManager->HandleInputEvent(nAction, nParam);
        break;

    // Queue the active action.
    case INPUTEVENT_ACTION_MENU_QUEUE:
        if (nParam != 0 && m_pInGameGui != 0 && m_pInGameGui->m_pMainInterface != 0)
            m_pInGameGui->m_pMainInterface->QueueActiveAction();
        break;

    // Clear one queued action.
    case INPUTEVENT_CLEAR_ONE_ACTION:
        if (nParam != 0 && m_pInGameGui != 0 && m_pInGameGui->m_pMainInterface != 0)
            m_pInGameGui->m_pMainInterface->ClearOneAction();
        break;
    }
    return nResult;
}

// Replays a recorded input capture, one record at a time.
void CClientExoAppInternal::PlayBackInputEvents()
{
#if KOTOR1
    // K1's input playback is an empty stub.
#else
    if (m_playbackEvents.m_pInternal->m_pHead == 0) {
        m_captureEventPlayBack = 0;
        m_pWorldTimer->SetFixedSnapshotRate(0, 30);
    } else {
        int bContinue = 1;
        while (m_playbackEvents.m_pInternal->m_pHead != 0 && bContinue == 1) {
            CPlayBackEventNode* pEvt = m_playbackEvents.GetAtPos(m_playbackEvents.m_pInternal->m_pHead);
            long long lTime = static_cast<long long>(pEvt->m_nTime);
            uint64_ll_t nSnap = static_cast<uint64_ll_t>(
                g_pAppManager->m_pClientExoApp->GetWorldTimer()->GetSnapshotTime());
            if (nSnap / 1000 <= static_cast<uint64_ll_t>(lTime)) {
                bContinue = 0;
            } else {
                pEvt = m_playbackEvents.RemoveHead();
                if (pEvt->m_type == 'K') {
                    HandleWMKeyDownMessage(0, static_cast<unsigned long long>(pEvt->m_wmParam), 0);
                }
                if (pEvt->m_type == 'C') {
                    HandleWMCharMessage(pEvt->m_wmParam);
                }
                if (pEvt->m_type == 'L') {
                    g_pAppManager->m_pClientExoApp->GetNetLayer()->SetUpPlayBackConnection();
                }
                if (pEvt->m_type == 'M') {
                    HandleMessage(pEvt->m_nMsgA, pEvt->m_pMsgData, pEvt->m_nMsgB, pEvt->m_nMsgC);
                    if (pEvt->m_pMsgData)
                        delete pEvt->m_pMsgData;
                }
                if (pEvt->m_type == 'I') {
                    HandleInputEvent(pEvt->m_nCX, pEvt->m_nCY);
                }
                if (pEvt->m_type == 'Z') {
                    m_moveTypeMode = 1;
                    HandleInputEvent(pEvt->m_nCX, pEvt->m_nCY);
                }
                if (pEvt->m_type == 'V') {
                    CAurCamera* pCam = GetModule()->m_pCamera;
                    char aBuf[64];
                    CameraPosMessage(aBuf, 0, "dist %f", static_cast<double>(pEvt->m_fA));
                    pCam->BehaviorMessage(aBuf);
                    CameraPosMessage(aBuf, 0, "pitch %f", static_cast<double>(pEvt->m_fB));
                    pCam->BehaviorMessage(aBuf);
                    CameraPosMessage(aBuf, 0, "yaw %f", static_cast<double>(pEvt->m_fC));
                    pCam->BehaviorMessage(aBuf);
                }
                if (pEvt->m_type == 'Y') {
                    Vector vPos;
                    vPos.x = pEvt->m_fA;
                    vPos.y = pEvt->m_fB;
                    vPos.z = pEvt->m_fC;
                    unsigned long long nOid = pEvt->m_oid;
                    CGameObject* pObj;   // deliberately not zero-initialised: an uninitialised out-parameter is passed in
                    if (g_pAppManager->m_pClientExoApp->GetGameObjectArray()->GetGameObject(nOid, &pObj) ==
                        CGameObjectArray::SUCCESS) {
                        if (pObj->AsSWCCreature()) {
                            pObj->AsSWCCreature()->SetPosition(vPos);
                            pObj->AsSWCCreature()->m_desiredPosition = vPos;
                        }
                    }
                }
                delete pEvt;
            }
        }
    }
#endif
}

// Switches the input class, reverting to the previous class when a mini-game class cannot find
// a live mini-game.
void CClientExoAppInternal::SetInputClass(int nClass, int nFlag)
{
    if (m_inputClass != nClass) {
        int nOldClass = m_inputClass;
        m_inputClass = nClass;
        g_pExoInput->ClearEvents();

        switch (nClass) {
        case INPUTCLASS_GAME: {
            if (m_sceneCreatureId != OBJECT_INVALID) {
                CServerExoApp* pServer = g_pAppManager->m_pServerExoApp;
                if (CSWSCreature* pCreature = pServer->GetPlayerCreature()) {
                    SetPlayerCreature(g_pAppManager->m_pClientExoApp
                                          ->ServerToClientObjectId(pCreature->m_objectId));
                    m_sceneCreatureId = OBJECT_INVALID;
                    AttachPlayerGameObjectToArea();
                }
            }
            if (m_pModule != 0 && m_pModule->m_pCamera != 0) {
                Vector vLook(0.0f, 0.0f, 0.0f);
                if (CSWCCreature* pPlayer = GetPlayerCreature()) {
                    pPlayer = GetPlayerCreature();
                    vLook = pPlayer->m_orientation;
                }
                CSWCameraOnAStick* pStick =
                    static_cast<CSWCameraOnAStick*>(m_pModule->m_pCamera->GetBehavior(BEHAVIOR_CAMERA_ON_A_STICK));
                if (pStick != 0) {
                    pStick->m_nReserved5 = 0;
                    pStick->m_vPlayerFacing = vLook;
                }
            }
            if (CSWCCreature* pPlayer = GetPlayerCreature()) {
                pPlayer = GetPlayerCreature();
                pPlayer->SwitchMode(CSWCCreature::MODE_SWDRIVE);
            }
            if (m_pPlayerControl != 0)
                m_pPlayerControl->SetEnabled(1);
            ShowMouse(MOUSEHIDE_MINIGAME);
            m_pInGameGui->SetSWGuiStatus(CGuiInGame::SWGUI_UNCOVER, 1);
            m_pInGameGui->m_bInGameMenuShown = 0;
            break;
        }
        case INPUTCLASS_DIALOG:
            IndicateObject(0, 0);
            break;
        case INPUTCLASS_GUI:
            if (m_pInGameGui != 0 && m_pInGameGui->m_swGuiToggleState == CGuiInGame::SWGUI_STATE_SHOWN) {
                if (nFlag != 0)
                    m_pInGameGui->SetSWGuiStatus(CGuiInGame::SWGUI_COVER, 1);
                ShowMouse(MOUSEHIDE_MINIGAME);
            }
            m_pInGameGui->m_bInGameMenuShown = 1;
            break;
        case INPUTCLASS_MINIGAME: {
            CSWMiniGame* pMini = 0;
            if (m_pModule != 0 && m_pModule->m_pArea != 0)
                pMini = m_pModule->m_pArea->m_pMiniGame;
            if (pMini == 0) {
                SetInputClass(nOldClass, 1);
                break;
            }
                IndicateObject(0, 0);
                HideMouse(MOUSEHIDE_MINIGAME);
                if (m_pInGameGui) m_pInGameGui->SetSWGuiStatus(CGuiInGame::SWGUI_TOGGLE_OFF, 0);
                pMini->SetCamera(m_pModule->m_pCamera);
                pMini->Go();
            break;
        }
        }
    }
}

// Picks the cursor to show for the object under the mouse.
int NearestObjectCompare(void* pObjectId, CNearestStruct nearest);

void CClientExoAppInternal::HandleMouseOver(unsigned long long nObjectID, const Vector& rPos, int bPick)
{
    m_mouseOverPos = rPos;
    m_objectMouseOver = nObjectID;

    // When the in-game GUI is capturing the mouse (text entry, the target-action menu, the
    // free-look camera), show the plain arrow and get out.
    if (m_pInGameGui != 0 &&
        (m_pInGameGui->m_bInGameMenuShown != 0 || m_pInGameGui->m_nGlobalDialogState == 1 ||
         m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK))
    {
        SetMouseCursor(MOUSECURSOR_DEFAULT, 0, 0);
        return;
    }

    CSWGuiControl* pMouseOverControl = g_pGuiMan->m_pMouseOverControl;

    if (bPick != 0 ||
        (nObjectID != OBJECT_INVALID && m_lastTarget != OBJECT_INVALID &&
         nObjectID != g_pAppManager->m_pClientExoApp->GetPlayerCreatureId() &&
         pMouseOverControl == 0 && m_lastTarget == m_objectMouseOver))
    {
        int nCursor = MOUSECURSOR_DEFAULT;
        CSWGuiInterfaceAction* pAction = 0;
        GetDefaultActions();
        int bMultipleActions = 0;
        if (m_actions.m_count > 0)
        {
            pAction = m_actions.m_pArray;
            bMultipleActions = m_actions.m_count > 1;
        }
        int bMouseDown = g_bLeftMouseDown;
        if (m_objectMouseOver != OBJECT_INVALID &&
            m_objectMouseOver != m_pInGameGui->m_pMainInterface->m_targetId)
        {
            SetMouseCursor(MOUSECURSOR_SELECT, 0, 0);
            return;
        }
        if (pAction != 0)
        {
            nCursor = ActionIconToMouseCursor(pAction->m_nActionId, bMultipleActions);
        }
        SetMouseCursor(nCursor, 0, bMouseDown);
    }
    else
    {
        if (m_objectMouseOver != OBJECT_INVALID &&
            m_visibleTable.IndexOf(reinterpret_cast<void*>(m_objectMouseOver), NearestObjectCompare) != -1 &&
            pMouseOverControl == 0)
        {
            SetMouseCursor(MOUSECURSOR_SELECT, 0, 0);
            return;
        }
        SetMouseCursor(MOUSECURSOR_DEFAULT, 0, g_pExoInput->GetLastSetMouseDownState());
    }
}

// Handles the per-frame drive (vehicle and swoop) input, turning the held movement keys and the
// current animation into a drive-control packet, a waypoint walk, a turn in place or a strafe.
void CClientExoAppInternal::UpdateDriveMode()
{
    Vector vFacing;
    CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetPlayerCreature();
#ifdef K2_HOST_BUILD
    if (pPlayer != 0) {
        static int s_nLastWhy = -1;
        int bKeys = m_keyboardModalFlags[0] || m_keyboardModalFlags[1] || m_keyboardModalFlags[2] ||
                     m_keyboardModalFlags[3] || m_keyboardModalFlags[4] || m_keyboardModalFlags[5] ||
                     m_keyboardModalFlags[6];
        int nWhy = !bKeys ? -1 : (pPlayer->m_nAIStateFlags & 2) == 0 ? 1
                 : pPlayer->m_bCommandable == 0 ? 2 : 0;
        if (nWhy >= 0 && nWhy != s_nLastWhy)
            fprintf(stderr, "k2: drive keys %s (0x404 %#x, 0x4dc %d, ai state %d)\n",
                    nWhy == 1 ? "ignored: 0x404 bit 2 clear" : nWhy == 2 ? "ignored: 0x4dc clear" : "sent",
                    static_cast<unsigned int>(static_cast<unsigned char>(pPlayer->m_nAIStateFlags)), static_cast<int>(pPlayer->m_bCommandable),
                    static_cast<int>(pPlayer->m_nAIStateAction));
        if (nWhy >= 0) s_nLastWhy = nWhy;
    }
#endif
    if (pPlayer == 0 || (pPlayer->m_nAIStateFlags & 2) == 0 || pPlayer->m_bCommandable == 0)
        return;

    long long nNow = g_pAppManager->m_pClientExoApp->m_pInternal->m_pPauseTimer->GetSnapshotTime();

    int bDrive = 0;
    if (m_bForceDriveUpdate != 0) {
        bDrive = 1;
    } else if (m_keyboardModalFlags[0] || m_keyboardModalFlags[1] || m_keyboardModalFlags[2] ||
               m_keyboardModalFlags[3] || m_keyboardModalFlags[4] || m_keyboardModalFlags[5] ||
               m_keyboardModalFlags[6]) {
        if (static_cast<unsigned int>(nNow) - static_cast<unsigned int>(m_drivingTimerReset) > 499999)
            bDrive = 1;
        else if (static_cast<unsigned int>(nNow) - static_cast<unsigned int>(m_nLastDriveTime) < 250000)
            return;
    }
    if (bDrive != 0)
        m_drivingTimerReset = nNow;

    unsigned char nOrigMode = m_moveTypeMode;
    m_moveTypeMode = 2;

    unsigned char nMoveBits;
    unsigned char nTag;
    if (m_keyboardModalFlags[0] == 0 && m_keyboardModalFlags[1] == 0 && m_keyboardModalFlags[2] == 0 &&
        m_keyboardModalFlags[5] == 0 && m_keyboardModalFlags[6] == 0)
        goto turn_in_place;

    if (m_keyboardModalFlags[1] != 0) {
        CSWCCreature* pOther = GetPlayerCreature();
        unsigned short nOtherFlags = pOther->m_nActivityFlags;
#if KOTOR1
        if (pPlayer->m_bMovementSpeedLimited == 0 && (nOtherFlags & 1) == 0 && (nOtherFlags & 2) == 0)
            nMoveBits = DRIVE_RUN;
        else
            nMoveBits = DRIVE_WALK;
#else
        if (pPlayer->m_bMovementSpeedLimited == 0 &&
            !((nOtherFlags & 1) != 0 && pPlayer->m_pStats->HasFeat(FEAT_STEALTH_RUN) == 0) &&
            (nOtherFlags & 2) == 0)
            nMoveBits = DRIVE_RUN;
        else
            nMoveBits = DRIVE_WALK;
#endif
    } else if (m_keyboardModalFlags[0] != 0) {
        nMoveBits = (m_pClientOptions->m_bAlwaysRun != 0) ? DRIVE_RUN : DRIVE_WALK;
    } else {
        nMoveBits = (m_keyboardModalFlags[2] != 0) ? DRIVE_BACK : 0;
    }

    if (m_keyboardModalFlags[5] != m_keyboardModalFlags[6]) {
        if (m_keyboardModalFlags[5] != 0)
            nMoveBits |= DRIVE_STRAFE_LEFT;
        else if (m_keyboardModalFlags[6] != 0)
            nMoveBits |= DRIVE_STRAFE_RIGHT;
    }

    if (m_keyboardModalFlags[3] != m_keyboardModalFlags[4]) {
        if (m_keyboardModalFlags[3] != 0)
            nMoveBits |= DRIVE_TURN_LEFT;
        else if (m_keyboardModalFlags[4] != 0)
            nMoveBits |= DRIVE_TURN_RIGHT;
    }
    if (nMoveBits == 0)
        goto exit_restore;

    nTag = pPlayer->m_commandTag + 1;
    pPlayer->m_commandTag = nTag;

    if (pPlayer->m_nAIStateAction == 2) {
        if (m_keyboardModalFlags[1] != 0 || m_keyboardModalFlags[0] != 0) {
            if (static_cast<uint64_ll_t>(nNow) - m_nDriveKeyPressTime <= 49) {
                Vector vTarget;
                Vector vDir = -pPlayer->m_orientation;
                vDir = normalize(vDir) * 0.5f;
                vTarget = pPlayer->m_position - vDir;
                pPlayer->ComputeZValue(pPlayer->m_pArea, &vTarget, pPlayer->m_position.z, 0);
                m_pSWCMessage->SendPlayerToServerInput_WalkToWayPoint(
                    pPlayer->m_pArea->m_objectId, vTarget.x, vTarget.y, vTarget.z,
                    nTag, 0, 0, 0, OBJECT_INVALID);
                goto apply_tag;
            }
        } else if (m_keyboardModalFlags[2] != 0) {
            CSWCCreature* pTarget =
                g_pAppManager->m_pClientExoApp->GetCreatureByGameObjectID(pPlayer->m_oidCombatTarget);
            if (pTarget != 0) {
                float dx = pTarget->m_position.x - pPlayer->m_position.x;
                float dy = pTarget->m_position.y - pPlayer->m_position.y;
                float dz = pTarget->m_position.z - pPlayer->m_position.z;
                if (dx * dx + dy * dy + dz * dz <= 4.0f) {
                    Vector vTarget;
                    Vector vDir = pPlayer->m_orientation;
                    vDir = normalize(vDir) * 0.5f;
                    vTarget = pPlayer->m_position - vDir;
                    pPlayer->ComputeZValue(pPlayer->m_pArea, &vTarget, pPlayer->m_position.z, 0);
                    m_pSWCMessage->SendPlayerToServerInput_WalkToWayPoint(
                        pPlayer->m_pArea->m_objectId, vTarget.x, vTarget.y, vTarget.z,
                        nTag, 0, 0, 0, OBJECT_INVALID);
                    goto apply_tag;
                }
            }
        } else if (m_keyboardModalFlags[5] != m_keyboardModalFlags[6]) {
            Vector vTarget;
            Vector vDir;
            if (m_keyboardModalFlags[5] != 0)
                vDir = Vector(-pPlayer->m_orientation.y, pPlayer->m_orientation.x, pPlayer->m_orientation.z);
            else if (m_keyboardModalFlags[6] != 0)
                vDir = Vector(pPlayer->m_orientation.y, -pPlayer->m_orientation.x, pPlayer->m_orientation.z);
            vDir = normalize(vDir) * 0.5f;
            vTarget = vDir + pPlayer->m_position;
            pPlayer->ComputeZValue(pPlayer->m_pArea, &vTarget, pPlayer->m_position.z, 0);
            m_pSWCMessage->SendPlayerToServerInput_WalkToWayPoint(
                pPlayer->m_pArea->m_objectId, vTarget.x, vTarget.y, vTarget.z,
                nTag, 0, 0, 0, OBJECT_INVALID);
            goto apply_tag;
        }
    }

    if (bDrive == 1) {
        vFacing = pPlayer->m_orientation;
        double dFacing = atan2(static_cast<double>(vFacing.y), static_cast<double>(vFacing.x)) * 57.295776f;
        if (dFacing < 0.0)
            dFacing = dFacing + 360.0;
        unsigned short nHeading = static_cast<unsigned short>(static_cast<int>(dFacing * 10.0));
        m_pSWCMessage->SendPlayerToServerInput_DriveControl(pPlayer->m_position,
                                                            nHeading,
                                                            nTag, static_cast<unsigned char>(nMoveBits));
        double dAngle = static_cast<double>(static_cast<int>(nHeading)) / 10.0 * 0.017453292f;
        vFacing.x = static_cast<float>(cos(dAngle));
        vFacing.y = static_cast<float>(sin(dAngle));
        vFacing.z = 0.0f;
        vFacing.Normalize();
        pPlayer->SetOrientation(vFacing);
        pPlayer->SetDesiredWalkOrientation(vFacing);
        pPlayer->SetDesiredStationaryOrientation(vFacing);
    }
    DrivePlayer(static_cast<unsigned char>(nMoveBits));
apply_tag:
    pPlayer->m_appliedCommandTag = nTag;
    goto exit_restore;

turn_in_place:
    if ((static_cast<CSWCObject*>(pPlayer)->GetCurrentAnimation() == SERVER_ANIMATION_PAUSE ||
         static_cast<CSWCObject*>(pPlayer)->GetCurrentAnimation() == SERVER_ANIMATION_READY ||
         static_cast<CSWCObject*>(pPlayer)->GetCurrentAnimation() == SERVER_ANIMATION_TURN1 ||
         static_cast<CSWCObject*>(pPlayer)->GetCurrentAnimation() == SERVER_ANIMATION_TURN1_BACKWARD ||
         static_cast<CSWCObject*>(pPlayer)->GetCurrentAnimation() == SERVER_ANIMATION_TURN2 ||
         static_cast<CSWCObject*>(pPlayer)->GetCurrentAnimation() == SERVER_ANIMATION_TURN2_BACKWARD)) {
        if (m_keyboardModalFlags[3] != 0 && m_keyboardModalFlags[4] == 0) {
            vFacing = RotateByQuaternion(pPlayer->m_orientation, YawPitchRoll(30.0f, 0.0f, 0.0f));
            vFacing.Normalize();
            pPlayer->SetDesiredWalkOrientation(vFacing);
            pPlayer->SetDesiredStationaryOrientation(vFacing);
            m_pSWCMessage->SendPlayerToServerInput_TurnOnSpot(vFacing);
        } else if (m_keyboardModalFlags[3] == 0 && m_keyboardModalFlags[4] != 0) {
            vFacing = RotateByQuaternion(pPlayer->m_orientation, YawPitchRoll(-30.0f, 0.0f, 0.0f));
            vFacing.Normalize();
            pPlayer->SetDesiredWalkOrientation(vFacing);
            pPlayer->SetDesiredStationaryOrientation(vFacing);
            m_pSWCMessage->SendPlayerToServerInput_TurnOnSpot(vFacing);
        }
    }

exit_restore:
    m_moveTypeMode = nOrigMode;
    m_nLastDriveTime = g_pAppManager->m_pClientExoApp->m_pInternal->m_pPauseTimer->GetSnapshotTime();
    m_bForceDriveUpdate = 0;
}

// Turns the drive move bits and the player's facing into a walk vector and animation.
bool CClientExoAppInternal::DrivePlayer(unsigned char nMoveBits)
{
    CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetPlayerCreature();
    if (pPlayer == 0 || (pPlayer->m_nAIStateFlags & 2) == 0)
        return false;

    Vector vMove;
    unsigned short nAnimation;
    float fSpeed;
    unsigned char bWalkToPoint;

    if ((nMoveBits & DRIVE_STRAFE_LEFT) != 0) {
        nAnimation = SERVER_ANIMATION_STRAFE_LEFT;
        vMove += Vector(-pPlayer->GetOrientation().y, pPlayer->GetOrientation().x, 0.0f);
        fSpeed = 0.8f;
    } else if ((nMoveBits & DRIVE_STRAFE_RIGHT) != 0) {
        nAnimation = SERVER_ANIMATION_STRAFE_RIGHT;
        vMove += Vector(pPlayer->GetOrientation().y, -pPlayer->GetOrientation().x, 0.0f);
        fSpeed = 0.8f;
    } else {
        nAnimation = SERVER_ANIMATION_WALK;
        fSpeed = 0.0f;
    }

    if ((nMoveBits & DRIVE_RUN) == DRIVE_RUN) {
        vMove += pPlayer->GetOrientation();
        if ((nMoveBits & DRIVE_STRAFE_LEFT) != 0)
            nAnimation = SERVER_ANIMATION_RUN_STRAFE_LEFT;
        else if ((nMoveBits & DRIVE_STRAFE_RIGHT) != 0)
            nAnimation = SERVER_ANIMATION_RUN_STRAFE_RIGHT;
        else
            nAnimation = SERVER_ANIMATION_RUN;
        fSpeed = (pPlayer->m_fRunRate * 400.0f) / 1000000.0f;
        bWalkToPoint = 1;
    } else if ((nMoveBits & DRIVE_WALK) != 0) {
        vMove += pPlayer->GetOrientation();
        if ((nMoveBits & DRIVE_STRAFE_LEFT) != 0)
            nAnimation = SERVER_ANIMATION_WALK_STRAFE_LEFT;
        else if ((nMoveBits & DRIVE_STRAFE_RIGHT) != 0)
            nAnimation = SERVER_ANIMATION_WALK_STRAFE_RIGHT;
        else
            nAnimation = SERVER_ANIMATION_WALK;
        fSpeed = (pPlayer->m_fWalkRate * 400.0f) / 1000000.0f;
        bWalkToPoint = 0;
    } else {
        bWalkToPoint = 0;
        if ((nMoveBits & DRIVE_BACK) != 0) {
            vMove -= pPlayer->GetOrientation();
            nAnimation = SERVER_ANIMATION_WALK_BACKWARD;
            fSpeed = (pPlayer->m_fWalkRate * 400.0f) / 1000000.0f;
        }
    }

    if ((nMoveBits & DRIVE_TURN_LEFT) != 0) {
        Quaternion q = YawPitchRoll(30.0f, 0.0f, 0.0f);
        vMove = RotateByQuaternion(vMove, q);
        Vector vOriented = RotateByQuaternion(pPlayer->GetOrientation(), q);
        pPlayer->SetDesiredWalkOrientation(vOriented);
    } else if ((nMoveBits & DRIVE_TURN_RIGHT) != 0) {
        Quaternion q = YawPitchRoll(-30.0f, 0.0f, 0.0f);
        vMove = RotateByQuaternion(vMove, q);
        Vector vOriented = RotateByQuaternion(pPlayer->GetOrientation(), q);
        pPlayer->SetDesiredWalkOrientation(vOriented);
    }

    vMove.Normalize();
    vMove *= fSpeed;
    Vector vFinal = vMove + pPlayer->m_desiredPosition;
    pPlayer->ClientSideWalkCommand(vFinal, bWalkToPoint, m_moveTypeMode);
    pPlayer->SetAnimation(nAnimation, 0, 0);
    return true;
}

// Reads a recorded input capture back from the capture file.
void CClientExoAppInternal::ReadPlayBackInputEvents()
{
    char          szLine[80];
    int           nStart;
    unsigned char cType;
    int           nTime;
#if !KOTOR1  // K1's frame keeps the WM code below the floats
#ifdef K2_FIX_ENGINE_BUGS
    int           nWm;
#else
    unsigned short nWm;
#endif
#endif
    int           nCX, nCY;
    int           nMsgA, nMsgC;
    unsigned int  nSize;
    uint64_t      nOid;
    float         fA, fB, fC;
#if KOTOR1
    int           nWm;
#endif
    CExoFile*     pFile;
    int           bMsgStarted = 0;
    int           bEol;

    // The header line is read through its terminating newline; EOF aborts before any parse.
    char* pch = szLine;
    bEol = 0;
    while (!bEol) {
        pFile = static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile());
        if (pFile->Read(pch, 1, 1) == 0)
            goto Exit;
        bEol = *pch++ == '\n';
    }

    // The first token of the header is the recording start time; every later time is a delta
    // from it.
#if KOTOR1 || defined(K2_FIX_ENGINE_BUGS)
    static_cast<void>(sscanf(&szLine[7], "%d", &nStart));
#else
    // The original passes cType as a second, unused argument.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4474)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
#endif
    static_cast<void>(sscanf(&szLine[7], "%d", &nStart, &cType));
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif
#endif

    while (true) {
        // Read the per-record prefix through its second space, then parse it.
        int nSpaces = 0;
        pch = szLine;
        while (nSpaces < 2) {
            pFile = static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile());
            if (pFile->Read(pch, 1, 1) == 0)
                goto Exit;
            if (*pch == ' ')
                nSpaces++;
            pch++;
        }
        static_cast<void>(sscanf(szLine, "%d %c", &nTime, &cType));

        // Generic records are tags K, C, I and Z only.
        if (cType == 'K' || cType == 'C' || cType == 'I' || cType == 'Z') {
            pch = szLine;
            bEol = 0;
            while (!bEol) {
                pFile = static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile());
                if (pFile->Read(pch, 1, 1) == 0)
                    goto Exit;
                bEol = *pch++ == '\n';
            }

            CPlayBackEventNode* pEvt = new CPlayBackEventNode;
            pEvt->m_nTime = nTime - nStart;
            pEvt->m_type = cType;
            if (cType == 'K' || cType == 'C') {   // a WM code follows
#if KOTOR1 || defined(K2_FIX_ENGINE_BUGS)
                static_cast<void>(sscanf(szLine, "%d", &nWm));
#else
                // sic: "%d" stores four bytes into the two-byte nWm.
                static_cast<void>(sscanf(szLine, "%d", reinterpret_cast<int*>(&nWm)));
#endif
                pEvt->m_wmParam = static_cast<unsigned short>(nWm);
            }
            if (cType == 'Z' || cType == 'I') {   // move-to and input coords
                static_cast<void>(sscanf(szLine, "%d %d", &nCX, &nCY));
                pEvt->m_nCX = nCX;
                pEvt->m_nCY = nCY;
            }
            m_playbackEvents.AddTail(pEvt);
        }

        if (cType == 'M') {
            // The first message of a capture inserts an 'L' link record first.
            if (!bMsgStarted) {
                CPlayBackEventNode* pLink = new CPlayBackEventNode;
                pLink->m_nTime = nTime - nStart;
                pLink->m_type = 'L';
                m_playbackEvents.AddTail(pLink);
                bMsgStarted = 1;
            }
            // Read through the third space, counting embedded newlines: a message may span lines.
            int nIdx = 0;
            unsigned int nSpaces3 = 0;
            unsigned int nNewlines = 0;
            while (nSpaces3 < 3) {
                pFile = static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile());
                if (pFile->Read(&szLine[nIdx], 1, 1) == 0)
                    goto Exit;
                unsigned char c = szLine[nIdx];
                nIdx++;
                if (c == '\n')
                    nNewlines++;
                if (c == ' ')
                    nSpaces3++;
            }

#if KOTOR1 && !defined(K2_FIX_ENGINE_BUGS)
            // K1 scans the 32-bit size with "%ld", which stores 64 bits at its address.
            static_cast<void>(sscanf(szLine, "%d %d %ld ", &nMsgA, &nMsgC, reinterpret_cast<int64_t*>(&nSize)));
#elif defined(K2_FIX_ENGINE_BUGS)
            static_cast<void>(sscanf(szLine, "%d %d %" SCNu32 " ", &nMsgA, &nMsgC, &nSize));
#else
            static_cast<void>(sscanf(szLine, "%d %d %d ", &nMsgA, &nMsgC, &nSize));
#endif
            unsigned char* pData = new unsigned char[nSize];
            pFile = static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile());
            if (pFile->Read(pData, nSize, 1) != nSize)
                goto Exit;
            // With no newline in the scan, swallow the rest of the single-line message.
            while (nNewlines == 0) {
                pFile = static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile());
                if (pFile->Read(&szLine[nIdx], 1, 1) == 0)
                    goto Exit;
                nNewlines = szLine[nIdx] == '\n';
                nIdx++;
            }
            CPlayBackEventNode* pEvt = new CPlayBackEventNode;
            pEvt->m_nTime = nTime - nStart;
            pEvt->m_type = cType;
            pEvt->m_nMsgB = nSize;
            pEvt->m_nMsgC = nMsgC;
            pEvt->m_nMsgA = nMsgA;
            pEvt->m_pMsgData = pData;
            m_playbackEvents.AddTail(pEvt);
        }

        if (cType == 'V') {
            pch = szLine;
            bEol = 0;
            while (!bEol) {
                pFile = static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile());
                if (pFile->Read(pch, 1, 1) == 0)
                    goto Exit;
                bEol = *pch++ == '\n';
            }
            CPlayBackEventNode* pEvt = new CPlayBackEventNode;
            pEvt->m_nTime = nTime - nStart;
            pEvt->m_type = cType;
            static_cast<void>(sscanf(szLine, "%f %f %f", &fA, &fB, &fC));
            pEvt->m_fA = fA;
            pEvt->m_fB = fB;
            pEvt->m_fC = fC;
            m_playbackEvents.AddTail(pEvt);
        }

        if (cType == 'Y') {
            pch = szLine;
            bEol = 0;
            while (!bEol) {
                pFile = static_cast<CExoFile*>(g_pAppManager->m_pClientExoApp->GetCaptureEventFile());
                if (pFile->Read(pch, 1, 1) == 0)
                    goto Exit;
                bEol = *pch++ == '\n';
            }
            CPlayBackEventNode* pEvt = new CPlayBackEventNode;
            pEvt->m_nTime = nTime - nStart;
            pEvt->m_type = cType;
#ifdef K2_FIX_ENGINE_BUGS
            static_cast<void>(sscanf(szLine, "%" SCNx64 " %f %f %f", &nOid, &fA, &fB, &fC));
#elif KOTOR1
            static_cast<void>(sscanf(szLine, "%lx %f %f %f", &nOid, &fA, &fB, &fC));
#else
            // %x stores 32 bits: the id's high half keeps whatever the slot held.
            static_cast<void>(sscanf(szLine, "%x %f %f %f", reinterpret_cast<unsigned int*>(&nOid), &fA, &fB, &fC));
#endif
            pEvt->m_fA = fA;
            pEvt->m_fB = fB;
            pEvt->m_fC = fC;
            pEvt->m_oid = nOid;
            m_playbackEvents.AddTail(pEvt);
        }
    }

Exit:
    ;
}

// Formats a camera-state message for CAurCamera::BehaviorMessage.
#if !KOTOR1
static void CameraPosMessage(char* buf, int, const char* fmt, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    __vsprintf_chk(buf, 0, 64, fmt, ap);
    __builtin_va_end(ap);
}
#endif

#if KOTOR1
// The X of the last press: past the threshold the press is a drag, not a click.
static inline int GetMouseDownX()
{
    return s_nLButtonDownX;
}

static inline void SetMouseDownX(int nX)
{
    s_nLButtonDownX = nX;
}
#endif

int CClientExoAppInternal::PerformXMouseMoveAction(int nX)
{
#if KOTOR1
    if (abs(GetMouseDownX() - m_restoreMouseX) > g_nMouseDragThreshold)
        s_bMouseDragged = true;
#endif
    if (m_restoreMouseX == nX)
        return 0;
    int nBound = g_nScreenWidth - 1;
    int nClamped = nX < 0 ? 0 : nX;
#if KOTOR1
    m_restoreMouseX = nClamped < nBound ? nClamped : nBound;
#else
    m_restoreMouseX = nBound < nClamped ? nBound : nClamped;
#endif
    return 1;
}

int CClientExoAppInternal::PerformYMouseMoveAction(int nY)
{
#if KOTOR1
    // K1 tests the X distance here too.
    if (abs(GetMouseDownX() - m_restoreMouseX) > g_nMouseDragThreshold)
        s_bMouseDragged = true;
#endif
    int nHeight = g_nScreenHeight;
    int nT = nHeight - nY - 1;
    if (m_restoreMouseY == nT)
        return 0;
    int nClamped = nT < 0 ? 0 : nT;
    int nBound = nHeight - 1;
#if KOTOR1
    m_restoreMouseY = nClamped < nBound ? nClamped : nBound;
#else
    m_restoreMouseY = nBound < nClamped ? nBound : nClamped;
#endif
    return 1;
}

void CClientExoAppInternal::PerformLButtonDownAction(int a)
{
#if KOTOR1
    SetMouseDownX(m_restoreMouseX);
    s_bMouseDragged = false;
#endif
    g_bMouseCameraRotateToggleIos = (m_pSWGuiManager->m_modalPanels.m_count == 0);
    g_bLeftMouseDown = 1;
    if (g_pExoInput)
        g_pExoInput->RefreshMouseCursor(1);
    if (m_pSWGuiManager)
        m_pSWGuiManager->SetSoftwareMouseCursor(m_pSWGuiManager->m_nSoftwareMouseCursor,
                                                (m_pSWGuiManager->m_nMouseStateFlags >> 2) & 1, 1);
    int nToggle = g_bMouseCameraRotateToggle;
    CClientOptions* pOptions = g_pAppManager->m_pClientExoApp->GetClientOptions();
    const volatile int& rInputClass = m_inputClass;
    if (pOptions->m_bGameplay1 != 0 && (rInputClass & ~1) != INPUTCLASS_GUI)
        nToggle = (nToggle == 0);   // the gamepad path overrides the toggle
    if (nToggle) {
        if ((rInputClass & ~1) != INPUTCLASS_GUI)
            return;
    } else if (rInputClass == INPUTCLASS_FREELOOK) {
        return;
    }
    if (a == 0)
        m_lastClickedOnTarget = m_lastTarget;
    m_pSWGuiManager->HandleLMouseDown(a);
}

void CClientExoAppInternal::PerformLButtonUpAction()
{
    g_bMouseCameraRotateToggleIos = 0;
    g_bLeftMouseDown = 0;
    if (g_pExoInput)
        g_pExoInput->RefreshMouseCursor(0);
    if (m_pSWGuiManager)
        m_pSWGuiManager->SetSoftwareMouseCursor(m_pSWGuiManager->m_nSoftwareMouseCursor,
                                                (m_pSWGuiManager->m_nMouseStateFlags >> 2) & 1, 0);
    int nToggle = g_bMouseCameraRotateToggle;
    CClientOptions* pOptions = g_pAppManager->m_pClientExoApp->GetClientOptions();
    const volatile int& rInputClass = m_inputClass;
    if (pOptions->m_bGameplay1 != 0 && (rInputClass & ~1) != INPUTCLASS_GUI)
        nToggle = (nToggle == 0);
    if (nToggle) {
        if ((rInputClass & ~1) != INPUTCLASS_GUI)
            return;
    } else if (rInputClass == INPUTCLASS_FREELOOK) {
        return;
    }
    K2_ASSUME(m_pSWGuiManager != 0);   // non-null for the whole input lifetime
    CSWGuiControl* pControl = m_pSWGuiManager->m_pMouseOverControl;
    if (pControl != 0 &&
        m_pInGameGui->m_pMainInterface->m_targetActionMenu.IsTargetActionMenuControl(pControl) == 1) {
        if (g_pAppManager->m_pServerExoApp == 0)
            return;
#if KOTOR1
        if (s_bMouseDragged)
            return;
#endif
        HandleMouseClickInWorld();
        return;
    }
    if (g_pGuiMan->HandleLMouseUp() != 0)
        return;
    if (g_pAppManager->m_pServerExoApp == 0)
        return;
#if KOTOR1
    if (s_bMouseDragged)
        return;
#endif
    HandleMouseClickInWorld();
}

void CClientExoAppInternal::PerformRButtonDownAction()
{
#if KOTOR1
    g_bMouseCameraRotateToggle = 1;
#else
    EnableMouseCameraRotateToggle(true);
#endif
    g_pGuiMan->HandleRMouseDown();
}

void CClientExoAppInternal::PerformRButtonUpAction()
{
#if KOTOR1
    g_bMouseCameraRotateToggle = 0;
#else
    EnableMouseCameraRotateToggle(false);
#endif
    g_pGuiMan->HandleRMouseUp();
}

#if KOTOR1
#if !defined(K2_NO_FORTIFY)
static void sprintf_s(char* buf, uint64_t n, const char* fmt, ...)
{
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    __vsprintf_chk(buf, 0, n, fmt, ap);
    __builtin_va_end(ap);
}
#endif
#endif

void CClientExoAppInternal::PerformMButtonDownAction()
{
}

void CClientExoAppInternal::PerformMButtonUpAction()
{
}

void CClientExoAppInternal::PerformZMouseMoveAction(int zDelta)
{
    g_pGuiMan->HandleZMouse(zDelta);
}

// Builds the radial action menu for the current mouse-over target.
void CClientExoAppInternal::GetDefaultActions()
{
    int i;
    CSWCCreature* pPlayerChar =
        g_pAppManager->m_pClientExoApp->GetSWParty()->GetPlayerCharacter();
    CSWSCreature* pPlayerServer = pPlayerChar ? pPlayerChar->GetServerCreature() : 0;

    unsigned long long nTargetId =
        g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->m_targetId;
    CGameObject* pTarget = g_pAppManager->m_pClientExoApp->GetGameObject(nTargetId);
    if (pPlayerChar == 0)
        return;

    if (pPlayerServer != 0 && pPlayerServer->GetDead() == 0)
        pPlayerServer->GetDeadTemp();

    if (pTarget == 0)
        return;
    CSWCObject* pObj = pTarget->AsSWCObject();
    if (pObj == 0)
        return;

    int nType = pPlayerChar->GetInterfaceTargetType(pObj);

    for (i = 0; i < m_actions.m_count; i++)
        m_actions[i].Clear();
    m_actions.SetSize(0);

    switch (nType) {
    case CSWCCreature::INTERFACE_TARGET_NONE: {
        // With no typeable target, a single inert entry keeps the ring rendering, with the callback
        // pair zeroed.
        m_actions.SetSize(1);
        K2_ASSUME(m_actions.m_pArray != 0);   // SetSize(1) allocated it
        m_actions[0].m_sName =
            g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_NO_ACTION);
        m_actions[0].m_pfnAction = 0;
        m_actions[0].m_nObjectId = OBJECT_INVALID;
        m_actions[0].m_nActionId = INTERFACE_ACTION_NONE;
        m_actions[0].m_resRef = const_cast<char*>("i_noaction");
        break;
    }
    case CSWCCreature::INTERFACE_TARGET_OPENABLE:
    case CSWCCreature::INTERFACE_TARGET_NONHOSTILE: {
        // A non-hostile creature, door or placeable gets the target-action menu.
        if (pObj->AsSWCCreature() != 0) {
#if KOTOR1  // K1 has no server-creature or talk-suppressing faction gate
            {
#else
            CSWCCreature* pTalkTo = pObj->AsSWCCreature();
            CSWSCreature* pTalkServer = pTalkTo->GetServerCreature();
            if (pTalkServer != 0 && pTalkServer->m_bConfused == 0) {
#endif
                m_actions.SetSize(1);
                K2_ASSUME(m_actions.m_pArray != 0);   // SetSize allocated it
                m_actions[0].m_sName =
                    g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_DIALOG);
                m_actions[0].m_pfnAction = &CSWCCreature::ActionInitiateDialog;
                m_actions[0].m_nObjectId = pObj->m_objectId;
                m_actions[0].m_nActionId = INTERFACE_ACTION_DIALOG;
                m_actions[0].m_resRef = const_cast<char*>("i_dialog");
            }
        }

        if (pObj->AsSWCPlaceable() != 0) {
            CSWSPlaceable* pServerPlaceable = pObj->AsSWCPlaceable()->GetServerPlaceable();
            int nAreaMenuDisabled = pObj->AsSWCPlaceable()->m_pArea->GetServerArea()->m_nPlayerRestrictMode;
            CExoString sName;
            int nEntry = 0;
            CSWCPlaceable* pPlaceable;
            if (pServerPlaceable != 0 && pServerPlaceable->m_bHasInventory != 0) {
                // An inventory placeable gets the "open/search" action from the placeables.2da
                // UseSearch row, then bash. A party member who is dead greys the entry, so dead
                // members cannot interact.
                if (pObj->AsSWCPlaceable()->m_bIgnoreHitcheck != 0) {
                    m_actions.SetSize(1);
                    K2_ASSUME(m_actions.m_pArray != 0);   // SetSize allocated it
#if KOTOR1  // K1 always says "Open"
                    m_actions[0].m_sName =
                        g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_OPEN);
#else
                    unsigned int nStrRef = STRREF_OPEN;
                    int nUseSearchRow;
                    int nOK;
                    C2DA* pTable = g_pRules->m_p2DArrays->m_pPlaceables;
                    nOK = pTable->GetINTEntry(pObj->AsSWCPlaceable()->m_nAppearanceType,
                                              CExoString("UseSearch"), &nUseSearchRow);
                    if (nOK) {
                        if (nUseSearchRow)
                            nStrRef = STRREF_SEARCH;
                    } else if (pServerPlaceable->m_bIsBodyBag) {
                        nStrRef = STRREF_SEARCH;
                    }
                    m_actions[0].m_sName = g_pAppManager->m_pClientExoApp->GetGUIString(nStrRef);
#endif
                    m_actions[0].m_nActionId = INTERFACE_ACTION_USE_PLACEABLE;
                    m_actions[0].m_pfnAction =
                        reinterpret_cast<void (CSWCCreature::*)(unsigned int, CSWCCreature*)>(&CSWCPlaceable::UsePlaceable);
                    m_actions[0].m_nObjectId = pObj->m_objectId;
                    m_actions[0].m_resRef = const_cast<char*>("i_openplace");

                    unsigned long long nPlayerId =
                        g_pAppManager->m_pServerExoApp->GetPlayerCreatureId();
                    CSWSPlayer* pPlayer =
                        g_pAppManager->m_pServerExoApp->GetClientObjectByObjectId(nPlayerId);
                    unsigned long long nClientId =
                        g_pAppManager->m_pClientExoApp->ServerToClientObjectId(pPlayer->m_gameObjectId);
                    CGameObject* pObject;
                    pObject = g_pAppManager->m_pClientExoApp->GetGameObject(nClientId);
                    if (pObject != 0 && pObject->AsSWCCreature() != 0) {
                        CSWCCreature* pPlayerCreature;
#if !KOTOR1
                        CSWSCreature* pServerCreature;
#endif
                        if ((pPlayerCreature = static_cast<CSWCCreature*>(pObject->AsSWCCreature()),
                             pPlayerChar->m_objectId != nClientId) &&
                            pPlayerCreature->m_bInParty != 0 &&
                            pPlayerCreature->GetServerCreature() != 0 &&
#if KOTOR1  // K1 tests GetDeadTemp()
                            pPlayerCreature->GetServerCreature()->GetDeadTemp() != 0) {
#else
                            (pServerCreature = pPlayerCreature->GetServerCreature(),
                             pServerCreature->GetDeadTemp() != 0)) {
#endif
                            if (pObj->AsSWCPlaceable()->GetServerPlaceable() != 0 &&
                                pObj->AsSWCPlaceable()->GetServerPlaceable()->m_bPartyInteract == 0) {
                                m_actions[0].m_bEnabled = 0;
                                m_actions[0].m_nDisabledReason = CSWGuiInterfaceAction::REASON_PARTY_MEMBER_DEAD;
                            }
                        }
                    }
                    nEntry = 1;
                }
                if (pObj->AsSWCPlaceable()->m_bPlot == 0 && nAreaMenuDisabled == 0 &&
                    pObj->AsSWCPlaceable()->m_bLocked != 0) {
                    m_actions.SetSize(nEntry + 1);
                    K2_ASSUME(m_actions.m_pArray != 0);   // SetSize allocated it
                    m_actions[nEntry].m_sName =
                        g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_BASH);
                    m_actions[nEntry].m_nActionId = INTERFACE_ACTION_BASH;
                    m_actions[nEntry].m_pfnAction =
                        reinterpret_cast<void (CSWCCreature::*)(unsigned int, CSWCCreature*)>(&CSWCPlaceable::BashPlaceable);
                    m_actions[nEntry].m_nObjectId = pObj->m_objectId;
                    m_actions[nEntry].m_resRef = const_cast<char*>("i_attack");

                    unsigned long long nPlayerId =
                        g_pAppManager->m_pServerExoApp->GetPlayerCreatureId();
                    CSWSPlayer* pPlayer =
                        g_pAppManager->m_pServerExoApp->GetClientObjectByObjectId(nPlayerId);
                    unsigned long long nClientId =
                        g_pAppManager->m_pClientExoApp->ServerToClientObjectId(pPlayer->m_gameObjectId);
                    CGameObject* pObject;
                    pObject = g_pAppManager->m_pClientExoApp->GetGameObject(nClientId);
                    if (pObject != 0 && pObject->AsSWCCreature() != 0) {
                        CSWCCreature* pPlayerCreature;
#if !KOTOR1
                        CSWSCreature* pServerCreature;
#endif
                        if ((pPlayerCreature = static_cast<CSWCCreature*>(pObject->AsSWCCreature()),
                             pPlayerChar->m_objectId != nClientId) &&
                            pPlayerCreature->m_bInParty != 0 &&
                            pPlayerCreature->GetServerCreature() != 0 &&
#if KOTOR1  // K1 tests GetDeadTemp()
                            pPlayerCreature->GetServerCreature()->GetDeadTemp() != 0) {
#else
                            (pServerCreature = pPlayerCreature->GetServerCreature(),
                             pServerCreature->GetDeadTemp() != 0)) {
#endif
                            if (pObj->AsSWCPlaceable()->GetServerPlaceable() != 0 &&
                                pObj->AsSWCPlaceable()->GetServerPlaceable()->m_bPartyInteract == 0) {
                                m_actions[nEntry].m_bEnabled = 0;
                                m_actions[nEntry].m_nDisabledReason = CSWGuiInterfaceAction::REASON_PARTY_MEMBER_DEAD;
                            }
                        }
                    }
                }
            } else {
                // An inventoryless placeable gets UsePlaceable when the server placeable is not
                // locked or ignored, then a bash entry at the resulting index.
                pPlaceable = pObj->AsSWCPlaceable();
                if (pPlaceable->m_bIgnoreHitcheck != 0 && pServerPlaceable != 0 &&
                    pServerPlaceable->m_corpse.m_bIsCorpse == 0) {
                    m_actions.SetSize(1);
                    K2_ASSUME(m_actions.m_pArray != 0);   // SetSize allocated it
                    m_actions[0].m_sName =
                        g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_USE);
                    m_actions[0].m_nActionId = INTERFACE_ACTION_USE_PLACEABLE;
                    m_actions[0].m_pfnAction =
                        reinterpret_cast<void (CSWCCreature::*)(unsigned int, CSWCCreature*)>(&CSWCPlaceable::UsePlaceable);
                    m_actions[0].m_nObjectId = pObj->m_objectId;
                    m_actions[0].m_resRef = const_cast<char*>("i_useplace");
                    nEntry = 1;
                }
                if (pObj->AsSWCPlaceable()->m_bPlot == 0 && nAreaMenuDisabled == 0) {
                    m_actions.SetSize(nEntry + 1);
                    K2_ASSUME(m_actions.m_pArray != 0);   // SetSize allocated it
                    m_actions[nEntry].m_sName =
                        g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_BASH);
                    m_actions[nEntry].m_nActionId = INTERFACE_ACTION_BASH;
                    m_actions[nEntry].m_pfnAction =
                        reinterpret_cast<void (CSWCCreature::*)(unsigned int, CSWCCreature*)>(&CSWCPlaceable::BashPlaceable);
                    m_actions[nEntry].m_nObjectId = pObj->m_objectId;
                    m_actions[nEntry].m_resRef = const_cast<char*>("i_attack");
                }
            }
            break;
        }

        if (pObj->AsSWCDoor() == 0)
            break;
        pObj->AsSWCDoor()->GetServerDoor();
        int nDoorAreaMenuDisabled = pObj->m_pArea->GetServerArea()->m_nPlayerRestrictMode;
        CExoString sName;
        CSWCDoor* pDoor = pObj->AsSWCDoor();
        if (!pDoor->GetIsOpen() && pObj->AsSWCDoor()->m_bStatic == 0) {
            m_actions.SetSize(1);
            K2_ASSUME(m_actions.m_pArray != 0);   // SetSize allocated it
            m_actions[0].m_sName =
                g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_OPEN);
            m_actions[0].m_nActionId = INTERFACE_ACTION_OPEN_DOOR;
            m_actions[0].m_pfnAction =
                reinterpret_cast<void (CSWCCreature::*)(unsigned int, CSWCCreature*)>(&CSWCDoor::ToggleDoorState);
            m_actions[0].m_nObjectId = pObj->m_objectId;
            m_actions[0].m_resRef = const_cast<char*>("i_opendoor");

            if (pObj->AsSWCDoor()->m_bPlot == 0 && nDoorAreaMenuDisabled == 0 &&
                pObj->AsSWCDoor()->m_bLocked != 0) {
                m_actions.SetSize(2);
                K2_ASSUME(m_actions.m_pArray != 0);   // SetSize allocated it
                m_actions[1].m_sName =
                    g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_BASH);
                m_actions[1].m_nActionId = INTERFACE_ACTION_BASH;
                m_actions[1].m_pfnAction =
                    reinterpret_cast<void (CSWCCreature::*)(unsigned int, CSWCCreature*)>(&CSWCDoor::MenuActionBash);
                m_actions[1].m_nObjectId = pObj->m_objectId;
                m_actions[1].m_resRef = const_cast<char*>("i_attack");
            }
        }
        break;
    }
    case CSWCCreature::INTERFACE_TARGET_TRIGGER: {
        // For a trigger, disable the armed mine when the player can use the recover skill, then
        // always offer to recover it.
        if (pObj->AsSWCTrigger() == 0)
            break;
        int nCount = 0;
        if (pPlayerChar->m_pStats->GetCanUseSkill(SKILL_DEMOLITIONS)) {
            if (pObj->AsSWCTrigger()->IsHostile()) {
                m_actions.SetSize(1);
                K2_ASSUME(m_actions.m_pArray != 0);   // SetSize allocated it
                m_actions[0].m_sName =
                    g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_ACTION_DISABLE_MINE);
                m_actions[0].m_pfnAction =
                    reinterpret_cast<void (CSWCCreature::*)(unsigned int, CSWCCreature*)>(&CSWCTrigger::ActionMenuDisableMine);
                m_actions[0].m_nObjectId = pObj->m_objectId;
                m_actions[0].m_nActionId = INTERFACE_ACTION_DISABLE_MINE;
                m_actions[0].m_resRef = const_cast<char*>("i_disablemine");
                nCount = 1;
            }
        }
        if (pPlayerChar->m_pStats->GetCanUseSkill(SKILL_DEMOLITIONS)) {
            m_actions.SetSize(nCount + 1);
            K2_ASSUME(m_actions.m_pArray != 0);   // SetSize allocated it
            m_actions[nCount].m_sName =
                g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_RECOVER_MINE);
            m_actions[nCount].m_pfnAction =
                reinterpret_cast<void (CSWCCreature::*)(unsigned int, CSWCCreature*)>(&CSWCTrigger::ActionMenuRecoverMine);
            m_actions[nCount].m_nObjectId = pObj->m_objectId;
            m_actions[nCount].m_nActionId = INTERFACE_ACTION_RECOVER_MINE;
            m_actions[nCount].m_resRef = const_cast<char*>("i_recovermine");
        }
        break;
    }
    case CSWCCreature::INTERFACE_TARGET_HOSTILE: {
        // Attack a hostile creature in a non-menu-disabled area.
        if (pObj->AsSWCCreature() == 0)
            break;
        CSWCCreature* pEnemy = pObj->AsSWCCreature();
        CSWSCreature* pEnemyServer = pEnemy->GetServerCreature();
        if (pEnemyServer == 0)
            break;
        if (static_cast<CSWSArea*>(pEnemyServer->GetArea())->m_nPlayerRestrictMode != 0)
            break;
        m_actions.SetSize(1);
        K2_ASSUME(m_actions.m_pArray != 0);   // SetSize(1) allocated it
        m_actions[0].m_sName =
            g_pAppManager->m_pClientExoApp->GetGUIString(STRREF_ATTACK);
        m_actions[0].m_pfnAction = &CSWCCreature::ActionMenuAttack;
        m_actions[0].m_nObjectId = pObj->m_objectId;
        m_actions[0].m_nActionId = INTERFACE_ACTION_ATTACK;
        m_actions[0].m_resRef = const_cast<char*>("i_attack");
        break;
    }
    }
}

void CClientExoAppInternal::ResetDrivingTimers(float speed)
{
    long long snapshot = g_pAppManager->m_pClientExoApp->m_pInternal->m_pPauseTimer->GetSnapshotTime();
    int nScaled = static_cast<int>(static_cast<double>(speed) * 500000.0);
    m_drivingTimerReset = snapshot - static_cast<long long>(500000 - nScaled);
}

// False only while the current combat target is a creature within 1.5 m of the destination.
static inline int IsOutOfCombatRange(CSWCCreature* pPlayer, Vector& vTarget)
{
    CGameObject* pObj;
    CGameObjectArray* pArr = g_pAppManager->m_pClientExoApp->GetGameObjectArray();
    if (pArr->GetGameObject(pPlayer->m_oidCombatTarget, &pObj) == CGameObjectArray::SUCCESS && pObj->AsSWCCreature())
    {
        Vector vDiff = vTarget - pPlayer->m_position;
        return !(vDiff.x * vDiff.x + vDiff.y * vDiff.y + vDiff.z * vDiff.z < 2.25f);
    }
    return 1;
}

// Walks the player to a point after a line-of-sight test.
bool CClientExoAppInternal::WalkPlayerToPoint(float x, float y, float z, int a, unsigned long long id, int b)
{
    CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetPlayerCreature();
    if (!pPlayer)
        return false;

    Vector vTarget(x, y, z);
    m_bShowWalkToRingVFX = b;

    // The ring effect on the destination; it is loaded on first use.
    if (m_bShowWalkToRingVFX)
    {
        if (m_pWalkToRingVFX == NULL)
        {
            CSWCVisualEffect* pVfx = new CSWCVisualEffect(1);
            m_pWalkToRingVFX = pVfx;
            CResRef res("gui_walkto");
            if (pVfx->LoadModel(res, MODEL_PART_BODY, 8) != 0)
            {
                Gob* pGob = m_pWalkToRingVFX->GetModel(MODEL_PART_BODY, 1);
                pGob->EnableForceAnimations();
                pVfx = m_pWalkToRingVFX;
                pVfx->m_bImpactOnly = 1;
                pVfx->m_bDeleteWhenFinished = 0;
                pVfx->m_bDetachWhenFinished = 1;
                pVfx->m_bNoFinishDelay = 1;
                pVfx->SetAnimateWhilePaused(1);
                m_pWalkToRingVFX->SetPosition(vTarget);
                m_pWalkToRingVFX->SetAnimation(1);
                if (m_moveTypeMode == 1)
                {
                    m_pWalkToRingVFX->AttachToScene(NULL);
                }
                else if (m_pModule && m_pModule->m_pArea && m_pModule->m_pArea->m_pScene)
                {
                    m_pWalkToRingVFX->AttachToScene(m_pModule->m_pArea->m_pScene);
                }
            }
        }
        else
        {
            m_pWalkToRingVFX->Reset();
            m_pWalkToRingVFX->SetPosition(vTarget);
            m_pWalkToRingVFX->SetAnimation(1);
            if (m_moveTypeMode == 1)
            {
                m_pWalkToRingVFX->AttachToScene(NULL);
            }
            else if (m_pModule && m_pModule->m_pArea && m_pModule->m_pArea->m_pScene)
            {
                m_pWalkToRingVFX->AttachToScene(m_pModule->m_pArea->m_pScene);
            }
        }
    }

    Vector vDelta = m_vLastMovePoint - vTarget;
    bool bMoved = !(vDelta.x * vDelta.x + vDelta.y * vDelta.y < 0.01f);
    if (static_cast<int>(g_pExoBase->m_pTimers->GetLowResolutionTimer()) - m_nLastMoveTimer <= 1000 && !bMoved)
        return true;

    float fHitFraction;
    if (m_moveTypeMode != 1)
    {
        CSWCCreatureAppearance* pAppearance = pPlayer->m_pCreatureAppearance;
        float fSpace = pAppearance->m_fPersonalSpace;
        fHitFraction = fSpace;
        Vector from(x - fSpace, y - fSpace, z);
        Vector to = Vector(x, y, z) + Vector(0.01f, 0.01f, 0.0f);
        // The test uses the raw int; the bool is only what gets returned.
        int nLineOfSight = pPlayer->m_pArea->TestDirectLine(
            pPlayer->m_objectId, from, to, fHitFraction, pAppearance->GetHeight(), 1, NULL);
        bool bLineOfSight = (nLineOfSight != 0);
        if (nLineOfSight == 0)
            return bLineOfSight;
    }

    CSWCModule* pMod = GetModule();
    unsigned long long uObjId = pMod->m_pArea->m_objectId;
    unsigned char uTag = ++pPlayer->m_commandTag;
    int nRingDist = 1;
    if (pPlayer->m_nAIStateAction == 2)
        nRingDist = IsOutOfCombatRange(pPlayer, vTarget);

    unsigned short nFlags404 = pPlayer->m_nAIStateFlags;
    int bLocal = (nFlags404 & 2) ? nRingDist : 0;
    if (g_pAppManager->m_pClientExoApp->GetCaptureEventPlayBack() == 1 || g_pAppManager->m_pClientExoApp->GetCaptureEvents() == 1)
        bLocal = 0;
#if KOTOR1
    if ((pPlayer->m_nActivityFlags & 1) == 0)  // K1: no stealth-run exemption
#else
    if ((pPlayer->m_nActivityFlags & 1) == 0 || pPlayer->m_pStats->HasFeat(FEAT_STEALTH_RUN))
#endif
        a = 1;

    int nWalkBusy = 0;
    if (bLocal)
        nWalkBusy = (pPlayer->ClientSideWalkCommand(vTarget, static_cast<unsigned char>(a), static_cast<unsigned char>(m_moveTypeMode)) == 1);
    if ((m_pClientOptions->m_nCameraMode == 2 || m_pClientOptions->m_nCameraMode == 0))
    {
        if (GetModule())
        {
            CSWCModule* pCamModule = GetModule();
            pCamModule->m_nCameraSide = 0;
        }
    }
    if (m_pModule)
    {
        m_pModule->m_bCameraTurned = 1;
        m_pModule->m_bCameraZoomed = 1;
    }
    m_pSWCMessage->SendPlayerToServerInput_WalkToWayPoint(uObjId, vTarget.x, vTarget.y, vTarget.z,
                                                          uTag, a, nWalkBusy, static_cast<unsigned char>(m_moveTypeMode), id);
    m_nLastMoveTimer = static_cast<int>(g_pExoBase->m_pTimers->GetLowResolutionTimer());
    int nLastBusy = m_nLastMoveBusy;
    if (nWalkBusy == 0 && nLastBusy == 1)
    {
        Vector vDelta2 = m_vLastMovePoint - vTarget;
        if (vDelta2.x * vDelta2.x + vDelta2.y * vDelta2.y < 25.0f)
        {
            nWalkBusy = 1;
        }
        else
        {
            unsigned short nAnim = pPlayer->GetCurrentAnimation();
            nWalkBusy = (pPlayer->AnimationStationary(nAnim) == 0);
        }
    }
    m_nLastMoveBusy = nWalkBusy;
    m_vLastMovePoint = Vector(vTarget.x, vTarget.y, vTarget.z);
    pPlayer->m_appliedCommandTag = uTag;
    return true;
}

// Shows the mouse cursor once the hide mask reaches zero.
void CClientExoAppInternal::ShowMouse(int bClear)
{
    m_mouseHideMask &= ~bClear;
    if (m_mouseHideMask != 0)
        return;
    if (bClear & (MOUSEHIDE_REINIT_AURORA | MOUSEHIDE_MOVIE | MOUSEHIDE_LOAD_SCREEN))
        m_fMouseShowTimer = 0.5f;
    if (bClear & (MOUSEHIDE_DIALOG_CUTSCENE | MOUSEHIDE_MOUSE_MODE)) {
        m_fMouseShowTimer = -1.0f;
    } else if (!(m_fMouseShowTimer <= 0.0f)) {   // an unsigned "greater than", not a signed one
        return;
    }
    g_pExoInput->ShowMouse();
    if (m_pSWGuiManager != 0 && m_pClientOptions->m_bHardwareMouseCursor == 0)
        m_pSWGuiManager->ShowSoftwareMouse();
    g_pExoInput->RefreshMouseCursor(g_bLeftMouseDown);
}

void CClientExoAppInternal::HideMouse(int bHide)
{
    m_mouseHideMask |= bHide;
    if (m_mouseHideMask == 0)
        return;
    if (g_pExoInput != 0)
        g_pExoInput->HideMouse();
    if (m_pSWGuiManager != 0)
        m_pSWGuiManager->HideSoftwareMouse();
}

// Switches the input-control policy object in m_pPlayerControl; -1 cycles the type.
int CClientExoAppInternal::ChangeControlType(int nType)
{
    if (nType != m_controlType)
    {
        if (nType == -1)
            nType = (m_controlType > 0) ? 0 : m_controlType + 1;
        m_controlType = nType;
        // Destroyed through the base, whose destructor is not virtual (both subclasses add only
        // trivially destructible members).
        delete m_pPlayerControl;
        if (m_controlType == 0) {
            m_pPlayerControl = new CSWPlayerControlDriving(m_playerCreatureId, GetModule()->m_pCamera);
        } else if (m_controlType == 1) {
            m_pPlayerControl = new CSWPlayerControlCamRelative(m_playerCreatureId, GetModule()->m_pCamera);
        }
        m_pPlayerControl->SetEnabled(1);
    }
    return m_controlType;
}

void CClientExoAppInternal::DisableInput()
{
    m_bInputDisabled = 1;
}

void CClientExoAppInternal::EnableInput()
{
    m_bInputDisabled = 0;
}

int CClientExoAppInternal::DismissInGameGUI()
{
    int nShown = static_cast<int>(m_pInGameGui->HideSWInGameGui(0));
    if (nShown == 0)
        return 0;
    SetInputClass(INPUTCLASS_GAME, 1);
    return 1;
}

// Handles a click in the world: the radial action menu, or the queued default action.
void CClientExoAppInternal::HandleMouseClickInWorld()
{
    if (g_pAppManager->m_pClientExoApp->GetInGameGui()->m_nGlobalDialogState != 0)
        return;
    if (m_pInGameGui->m_bInGameMenuShown != 0)
        return;
    if (m_pClientOptions->m_nCameraMode == CClientOptions::CAMERA_MODE_FREE_LOOK)
        return;

    // The click lands on an open radial action only when the down coordinates still chain
    // (clicked target == last target == mouse-over object); every other path refreshes the menus
    // instead.
    if (m_lastClickedOnTarget == OBJECT_INVALID || m_lastTarget != m_objectMouseOver ||
        m_lastClickedOnTarget != m_lastTarget) {
        if (m_objectMouseOver != OBJECT_INVALID)
            SetLastTarget(m_objectMouseOver, 0);
        if (g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface != 0)
            g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pMainInterface->PopulateMenus(1);
        return;
    }
    {
        m_lastClickedOnTarget = OBJECT_INVALID;
        if (m_actions.m_count < 1)
            return;
        CSWGuiInterfaceAction* pAction = m_actions.m_pArray;
        if (pAction == 0)
            return;
        CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetSWParty()->GetPlayerCharacter();
        CGameObject* pGameObject = g_pAppManager->m_pClientExoApp->GetGameObject(pAction->m_nObjectId);
        if (pGameObject == 0)
            return;
        CSWCObject* pClickObject = pGameObject->AsSWCObject();
        if (pClickObject == 0)
            return;
        m_pSWGuiManager->PlayGuiSound(GUISOUND_ACTION_MENU_USE);
        CSWCCreature* pClick = static_cast<CSWCCreature*>(pClickObject);
        (pClick->*pAction->m_pfnAction)(pAction->m_nActionId, pPlayer);
        return;
    }
}

void CClientExoAppInternal::SetMouseCursor(int nCursorId, int yPos, int bButtonDown)
{
    if (g_pExoInput != 0)
        nCursorId = g_pExoInput->SetMouseCursor(nCursorId, yPos, bButtonDown);
    if (m_pSWGuiManager != 0)
        m_pSWGuiManager->SetSoftwareMouseCursor(nCursorId, yPos, bButtonDown);
}

// Comparison predicate for the visible-object scan: matches the wanted object id.
int NearestObjectCompare(void* pObjectId, CNearestStruct nearest)
{
    return nearest.m_objectId == reinterpret_cast<unsigned long long>(pObjectId);
}

int CClientExoAppInternal::ActionIconToMouseCursor(int nAction, int b)
{
    K2_UNUSED(b);
    int r;
    switch (nAction & INTERFACE_ACTION_ID_MASK) {
    case INTERFACE_ACTION_ATTACK: r = MOUSECURSOR_ATTACK; break;
    case INTERFACE_ACTION_DIALOG: r = MOUSECURSOR_TALK; break;
    case INTERFACE_ACTION_OPEN_DOOR: r = MOUSECURSOR_DOOR; break;
    case INTERFACE_ACTION_DISABLE_MINE: r = MOUSECURSOR_DISABLE_MINE; break;
    case INTERFACE_ACTION_BASH: r = MOUSECURSOR_BASH; break;
    case INTERFACE_ACTION_USE_PLACEABLE: r = MOUSECURSOR_USE; break;
    case INTERFACE_ACTION_RECOVER_MINE: r = MOUSECURSOR_RECOVER_MINE; break;
    case INTERFACE_ACTION_USE_OBJECT: r = MOUSECURSOR_USE; break;
    default: r = MOUSECURSOR_INVALID; break;
    }
    return r;
}

CResRef CClientExoAppInternal::ActionIconToCursorResref(int nAction, int b)
{
    return CResRef(g_asMouseCursorNames[ActionIconToMouseCursor(nAction, b)]);
}
