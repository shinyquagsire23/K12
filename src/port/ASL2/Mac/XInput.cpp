// The ASL2 XInput shim: the Win32 XInput API over SDL's game controllers and haptics. The library is
// linked whole, but no engine code calls it in this build.
//
#include <string.h>
#include <atomic>
#include <mutex>
#include "k2stdint.h"
#include "port/aslpaths.h"
#include "port/sdlapi.h"
#include "port/win32const.h"

// The SDL2 surface only this file uses.
struct _SDL_GameController;
typedef _SDL_GameController SDL_GameController;
struct _SDL_Haptic;
typedef _SDL_Haptic SDL_Haptic;

struct SDL_HapticLeftRight {
    unsigned short type;
    unsigned int   length;
    unsigned short large_magnitude;
    unsigned short small_magnitude;
};
union SDL_HapticEffect {
    unsigned short      type;
    SDL_HapticLeftRight leftright;
    void*               align;
    unsigned char       padding[sizeof(void*) == 8 ? 72 : 68];
};

enum {
    SDL_HAPTIC_LEFTRIGHT = 0x4,

    SDL_CONTROLLERDEVICEADDED   = 0x653,
    SDL_CONTROLLERDEVICEREMOVED = 0x654,

    SDL_CONTROLLER_BUTTON_A             = 0,
    SDL_CONTROLLER_BUTTON_B             = 1,
    SDL_CONTROLLER_BUTTON_X             = 2,
    SDL_CONTROLLER_BUTTON_Y             = 3,
    SDL_CONTROLLER_BUTTON_BACK          = 4,
    SDL_CONTROLLER_BUTTON_START         = 6,
    SDL_CONTROLLER_BUTTON_LEFTSTICK     = 7,
    SDL_CONTROLLER_BUTTON_RIGHTSTICK    = 8,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER  = 9,
    SDL_CONTROLLER_BUTTON_RIGHTSHOULDER = 10,
    SDL_CONTROLLER_BUTTON_DPAD_UP       = 11,
    SDL_CONTROLLER_BUTTON_DPAD_DOWN     = 12,
    SDL_CONTROLLER_BUTTON_DPAD_LEFT     = 13,
    SDL_CONTROLLER_BUTTON_DPAD_RIGHT    = 14,

    SDL_CONTROLLER_AXIS_LEFTX        = 0,
    SDL_CONTROLLER_AXIS_LEFTY        = 1,
    SDL_CONTROLLER_AXIS_RIGHTX       = 2,
    SDL_CONTROLLER_AXIS_RIGHTY       = 3,
    SDL_CONTROLLER_AXIS_TRIGGERLEFT  = 4,
    SDL_CONTROLLER_AXIS_TRIGGERRIGHT = 5,
};
static const unsigned int SDL_HAPTIC_INFINITY = 0xFFFFFFFFu;

extern "C" {
SDL_GameController* SDL_GameControllerOpen(int nIndex);
void                SDL_GameControllerClose(SDL_GameController* pController);
int                 SDL_GameControllerGetAttached(SDL_GameController* pController);
SDL_Joystick*       SDL_GameControllerGetJoystick(SDL_GameController* pController);
unsigned char       SDL_GameControllerGetButton(SDL_GameController* pController, int nButton);
short               SDL_GameControllerGetAxis(SDL_GameController* pController, int nAxis);

SDL_Haptic* SDL_HapticOpenFromJoystick(SDL_Joystick* pJoystick);
void        SDL_HapticClose(SDL_Haptic* pHaptic);
int         SDL_HapticNewEffect(SDL_Haptic* pHaptic, SDL_HapticEffect* pEffect);
int         SDL_HapticUpdateEffect(SDL_Haptic* pHaptic, int nEffect, SDL_HapticEffect* pEffect);
int         SDL_HapticRunEffect(SDL_Haptic* pHaptic, int nEffect, unsigned int nIterations);
int         SDL_HapticStopEffect(SDL_Haptic* pHaptic, int nEffect);
int         SDL_HapticRumbleInit(SDL_Haptic* pHaptic);
int         SDL_HapticRumblePlay(SDL_Haptic* pHaptic, float fStrength, unsigned int nLength);
int         SDL_HapticRumbleStop(SDL_Haptic* pHaptic);
}

// Win32's XInput records and codes.
enum {
    ERROR_EMPTY = 4306,

    XUSER_MAX_COUNT = 4,

    XINPUT_GAMEPAD_DPAD_UP        = 0x0001,
    XINPUT_GAMEPAD_DPAD_DOWN      = 0x0002,
    XINPUT_GAMEPAD_DPAD_LEFT      = 0x0004,
    XINPUT_GAMEPAD_DPAD_RIGHT     = 0x0008,
    XINPUT_GAMEPAD_START          = 0x0010,
    XINPUT_GAMEPAD_BACK           = 0x0020,
    XINPUT_GAMEPAD_LEFT_THUMB     = 0x0040,
    XINPUT_GAMEPAD_RIGHT_THUMB    = 0x0080,
    XINPUT_GAMEPAD_LEFT_SHOULDER  = 0x0100,
    XINPUT_GAMEPAD_RIGHT_SHOULDER = 0x0200,
    XINPUT_GAMEPAD_A              = 0x1000,
    XINPUT_GAMEPAD_B              = 0x2000,
    XINPUT_GAMEPAD_X              = 0x4000,
    XINPUT_GAMEPAD_Y              = 0x8000,

    XINPUT_DEVTYPE_GAMEPAD    = 1,
    XINPUT_DEVSUBTYPE_GAMEPAD = 1,

    BATTERY_TYPE_WIRED = 1,
    BATTERY_LEVEL_FULL = 3,
};

struct XINPUT_GAMEPAD {
    unsigned short wButtons;
    unsigned char  bLeftTrigger;
    unsigned char  bRightTrigger;
    short          sThumbLX;
    short          sThumbLY;
    short          sThumbRX;
    short          sThumbRY;
};
struct XINPUT_STATE {
    unsigned int   dwPacketNumber;
    XINPUT_GAMEPAD Gamepad;
};
struct XINPUT_VIBRATION {
    unsigned short wLeftMotorSpeed;
    unsigned short wRightMotorSpeed;
};
struct XINPUT_CAPABILITIES {
    unsigned char    Type;
    unsigned char    SubType;
    unsigned short   Flags;
    XINPUT_GAMEPAD   Gamepad;
    XINPUT_VIBRATION Vibration;
};
struct XINPUT_BATTERY_INFORMATION {
    unsigned char BatteryType;
    unsigned char BatteryLevel;
};
struct XINPUT_KEYSTROKE;

// The Win32 device id. Its first field is the `unsigned long` of the original, so it is 24 bytes wide
// on arm64 and 16 on armv7.
struct _GUID {
    uint64_t Data1;
    unsigned short Data2;
    unsigned short Data3;
    unsigned char Data4[8];
};
extern _GUID GUID_NULL;

namespace ASL {
namespace XInput {

// One player's controller.
struct ControllerSlot {
    SDL_GameController* m_pController;
    SDL_Haptic*         m_pHaptic;
    int                 m_nEffectId;   // negative selects the simple rumble calls
    float               m_fStrength;   // the last simple rumble, replayed by XInputEnable
};

static std::mutex m_Lock;
bool bControllerPluggedX;
static ControllerSlot m_aSlots[XUSER_MAX_COUNT];
static std::atomic<bool> m_bEnabled(true);
static unsigned int m_nPacketNumber;

// Whether one of the slots already holds the joystick behind PCONTROLLER.
static bool IsOpen(SDL_GameController* pController)
{
    for (int i = 0; i < XUSER_MAX_COUNT; i++) {
        if (m_aSlots[i].m_pController != 0 &&
            SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(m_aSlots[i].m_pController)) ==
                SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pController)))
            return true;
    }
    return false;
}

// Drops the controllers that were unplugged and opens the new ones into the free slots.
static void RefreshControllers()
{
    std::lock_guard<std::mutex> lock(m_Lock);
    for (int i = 0; i < XUSER_MAX_COUNT; i++) {
        if (m_aSlots[i].m_pController != 0 && !SDL_GameControllerGetAttached(m_aSlots[i].m_pController)) {
            SDL_HapticClose(m_aSlots[i].m_pHaptic);
            m_aSlots[i].m_pHaptic = 0;
            SDL_GameControllerClose(m_aSlots[i].m_pController);
            m_aSlots[i].m_pController = 0;
        }
    }

    int nJoysticks = SDL_NumJoysticks();
    for (int nJoystick = 0; nJoystick < nJoysticks; nJoystick++) {
        int nSlot = 0;
        while (nSlot < XUSER_MAX_COUNT && m_aSlots[nSlot].m_pController != 0)
            nSlot++;
        if (nSlot == XUSER_MAX_COUNT)
            break;

        SDL_GameController* pController = SDL_GameControllerOpen(nJoystick);
        if (pController == 0)
            continue;

        if (IsOpen(pController)) {
            SDL_GameControllerClose(pController);
            continue;
        }

        m_aSlots[nSlot].m_pController = pController;
        m_aSlots[nSlot].m_pHaptic = SDL_HapticOpenFromJoystick(SDL_GameControllerGetJoystick(pController));
        if (m_aSlots[nSlot].m_pHaptic != 0) {
            SDL_HapticEffect effect;
            effect.leftright.type = SDL_HAPTIC_LEFTRIGHT;
            effect.leftright.length = SDL_HAPTIC_INFINITY;
            effect.leftright.small_magnitude = 0;
            effect.leftright.large_magnitude = 0;
            m_aSlots[nSlot].m_nEffectId = SDL_HapticNewEffect(m_aSlots[nSlot].m_pHaptic, &effect);
            if (m_aSlots[nSlot].m_nEffectId <= -1)
                SDL_HapticRumbleInit(m_aSlots[nSlot].m_pHaptic);
            else if (m_bEnabled)
                SDL_HapticRunEffect(m_aSlots[nSlot].m_pHaptic, m_aSlots[nSlot].m_nEffectId, 1);
        }
        bControllerPluggedX = true;
    }
}

void Init()
{
    RefreshControllers();
}

void Quit()
{
    std::lock_guard<std::mutex> lock(m_Lock);
    for (int i = 0; i < XUSER_MAX_COUNT; i++) {
        if (m_aSlots[i].m_pHaptic != 0) {
            SDL_HapticClose(m_aSlots[i].m_pHaptic);
            m_aSlots[i].m_pHaptic = 0;
        }
        if (m_aSlots[i].m_pController != 0) {
            SDL_GameControllerClose(m_aSlots[i].m_pController);
            m_aSlots[i].m_pController = 0;
        }
    }
}

void ProcessEvent(const SDL_Event& event)
{
    switch (event.type) {
    case SDL_CONTROLLERDEVICEADDED:
    case SDL_CONTROLLERDEVICEREMOVED:
        RefreshControllers();
        break;
    }
}

} // namespace XInput
} // namespace ASL

using namespace ASL::XInput;

// The port has no audio devices to name: every string and count comes back empty.
extern "C" unsigned int XInputGetAudioDeviceIds(unsigned int nUser, wchar_t* pszRenderId, unsigned int* pnRenderCount,
                                                wchar_t* pszCaptureId, unsigned int* pnCaptureCount)
{
    std::lock_guard<std::mutex> lock(m_Lock);
    if (m_aSlots[nUser].m_pController == 0)
        return ERROR_DEVICE_NOT_CONNECTED;
    if (pszRenderId != 0)
        *pszRenderId = 0;
    if (pnRenderCount != 0)
        *pnRenderCount = 0;
    if (pszCaptureId != 0)
        *pszCaptureId = 0;
    if (pnCaptureCount != 0)
        *pnCaptureCount = 0;
    return 0;
}

// Every controller reports a full wired battery.
extern "C" unsigned int XInputGetBatteryInformation(unsigned int nUser, unsigned char nDevType,
                                                    XINPUT_BATTERY_INFORMATION* pInformation)
{
    K2_UNUSED(nDevType);
    std::lock_guard<std::mutex> lock(m_Lock);
    if (m_aSlots[nUser].m_pController == 0)
        return ERROR_DEVICE_NOT_CONNECTED;
    if (pInformation != 0) {
        pInformation->BatteryType = BATTERY_TYPE_WIRED;
        pInformation->BatteryLevel = BATTERY_LEVEL_FULL;
    }
    return 0;
}

unsigned int XInputGetDSoundAudioDeviceGuids(unsigned int nUser, _GUID* pRenderGuid, _GUID* pCaptureGuid)
{
    std::lock_guard<std::mutex> lock(m_Lock);
    if (m_aSlots[nUser].m_pController == 0)
        return ERROR_DEVICE_NOT_CONNECTED;
    if (pRenderGuid != 0)
        *pRenderGuid = GUID_NULL;
    if (pCaptureGuid != 0)
        *pCaptureGuid = GUID_NULL;
    return 0;
}

extern "C" unsigned int XInputGetKeystroke(unsigned int nUser, unsigned int nReserved, XINPUT_KEYSTROKE* pKeystroke)
{
    K2_UNUSED(nReserved); K2_UNUSED(pKeystroke);
    std::lock_guard<std::mutex> lock(m_Lock);
    if (m_aSlots[nUser].m_pController == 0)
        return ERROR_DEVICE_NOT_CONNECTED;
    return ERROR_EMPTY;
}

// Unlike its siblings this one does not take the lock.
extern "C" unsigned int XInputGetState(unsigned int nUser, XINPUT_STATE* pState)
{
    ControllerSlot& slot = m_aSlots[nUser];
    if (slot.m_pController == 0)
        return ERROR_DEVICE_NOT_CONNECTED;
    if (!m_bEnabled) {
        *pState = XINPUT_STATE();
        return 0;
    }

    pState->dwPacketNumber = ++m_nPacketNumber;
    unsigned short wButtons = 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_A) ? XINPUT_GAMEPAD_A : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_B) ? XINPUT_GAMEPAD_B : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_X) ? XINPUT_GAMEPAD_X : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_Y) ? XINPUT_GAMEPAD_Y : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_BACK) ? XINPUT_GAMEPAD_BACK : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_START) ? XINPUT_GAMEPAD_START : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_LEFTSTICK) ? XINPUT_GAMEPAD_LEFT_THUMB : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_RIGHTSTICK) ? XINPUT_GAMEPAD_RIGHT_THUMB : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) ? XINPUT_GAMEPAD_LEFT_SHOULDER : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) ? XINPUT_GAMEPAD_RIGHT_SHOULDER : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_DPAD_UP) ? XINPUT_GAMEPAD_DPAD_UP : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_DPAD_DOWN) ? XINPUT_GAMEPAD_DPAD_DOWN : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_DPAD_LEFT) ? XINPUT_GAMEPAD_DPAD_LEFT : 0;
    wButtons |= SDL_GameControllerGetButton(slot.m_pController, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) ? XINPUT_GAMEPAD_DPAD_RIGHT : 0;
    pState->Gamepad.wButtons = wButtons;
    pState->Gamepad.bLeftTrigger = static_cast<unsigned char>(
        SDL_GameControllerGetAxis(slot.m_pController, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.0 * 255.0);
    pState->Gamepad.bRightTrigger = static_cast<unsigned char>(
        SDL_GameControllerGetAxis(slot.m_pController, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / 32767.0 * 255.0);
    pState->Gamepad.sThumbLX = SDL_GameControllerGetAxis(slot.m_pController, SDL_CONTROLLER_AXIS_LEFTX);
    // SDL's Y axes grow downwards, XInput's upwards.
    pState->Gamepad.sThumbLY = static_cast<short>(std::max(std::min(
        -SDL_GameControllerGetAxis(slot.m_pController, SDL_CONTROLLER_AXIS_LEFTY), 32767), -32768));
    pState->Gamepad.sThumbRX = SDL_GameControllerGetAxis(slot.m_pController, SDL_CONTROLLER_AXIS_RIGHTX);
    pState->Gamepad.sThumbRY = static_cast<short>(std::max(std::min(
        -SDL_GameControllerGetAxis(slot.m_pController, SDL_CONTROLLER_AXIS_RIGHTY), 32767), -32768));
    return 0;
}

// Drives the left / right motor effect, or the simple rumble (from the right motor's speed alone) on a
// device that has no such effect.
// Plays the slot's simple rumble, or stops it while the reports are paused.
static void UpdateRumble(ControllerSlot& slot)
{
    if (m_bEnabled)
        SDL_HapticRumblePlay(slot.m_pHaptic, slot.m_fStrength, SDL_HAPTIC_INFINITY);
    else
        SDL_HapticRumbleStop(slot.m_pHaptic);
}

extern "C" unsigned int XInputSetState(unsigned int nUser, const XINPUT_VIBRATION* pVibration)
{
    std::lock_guard<std::mutex> lock(m_Lock);
    if (m_aSlots[nUser].m_pController == 0)
        return ERROR_DEVICE_NOT_CONNECTED;
    if (m_aSlots[nUser].m_pHaptic != 0) {
        if (m_aSlots[nUser].m_nEffectId >= 0) {
            SDL_HapticEffect effect;
            effect.leftright.type = SDL_HAPTIC_LEFTRIGHT;
            effect.leftright.length = SDL_HAPTIC_INFINITY;
            effect.leftright.large_magnitude = pVibration->wLeftMotorSpeed;
            effect.leftright.small_magnitude = pVibration->wRightMotorSpeed;
            SDL_HapticUpdateEffect(m_aSlots[nUser].m_pHaptic, m_aSlots[nUser].m_nEffectId, &effect);
        } else {
            m_aSlots[nUser].m_fStrength = static_cast<float>(pVibration->wRightMotorSpeed / 65535.0);
            UpdateRumble(m_aSlots[nUser]);
        }
    }
    return 0;
}

// Every controller is a gamepad with all of its controls.
extern "C" unsigned int XInputGetCapabilities(unsigned int nUser, unsigned int nFlags, XINPUT_CAPABILITIES* pCapabilities)
{
    K2_UNUSED(nFlags);
    std::lock_guard<std::mutex> lock(m_Lock);
    if (m_aSlots[nUser].m_pController == 0)
        return ERROR_DEVICE_NOT_CONNECTED;
    pCapabilities->Type = XINPUT_DEVTYPE_GAMEPAD;
    pCapabilities->SubType = XINPUT_DEVSUBTYPE_GAMEPAD;
    pCapabilities->Flags = 0;
    memset(&pCapabilities->Gamepad, 0xFF, sizeof(pCapabilities->Gamepad));
    memset(&pCapabilities->Vibration, 0xFF, sizeof(pCapabilities->Vibration));
    return 0;
}

// Pauses or resumes the reports and the motors of every controller.
extern "C" void XInputEnable(int bEnable)
{
    bool bNew = bEnable != 0;
    if (m_bEnabled.exchange(bNew) == bNew)
        return;
    std::lock_guard<std::mutex> lock(m_Lock);
    for (int i = 0; i < XUSER_MAX_COUNT; i++) {
        if (m_aSlots[i].m_pHaptic != 0) {
            if (m_aSlots[i].m_nEffectId >= 0) {
                if (m_bEnabled)
                    SDL_HapticRunEffect(m_aSlots[i].m_pHaptic, m_aSlots[i].m_nEffectId, 1);
                else
                    SDL_HapticStopEffect(m_aSlots[i].m_pHaptic, m_aSlots[i].m_nEffectId);
            } else {
                if (m_bEnabled)
                    SDL_HapticRumblePlay(m_aSlots[i].m_pHaptic, m_aSlots[i].m_fStrength, SDL_HAPTIC_INFINITY);
                else
                    SDL_HapticRumbleStop(m_aSlots[i].m_pHaptic);
            }
        }
    }
}
