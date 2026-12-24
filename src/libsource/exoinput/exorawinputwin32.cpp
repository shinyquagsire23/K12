// The per-port DirectInput-emulation device driver creates the keyboard, mouse and joystick
// devices, acquires and releases them, and turns their snapshots into input events.

#include "k2stdint.h"
#include <string.h>
#include "exorawinputinternal.h"

#include "exoinputinternal.h"
#include "exobase.h"
#include <stddef.h>

// The DirectInput 8 API values this driver passes and tests (dinput.h's names).
enum DirectInputResult : unsigned int {
    E_PENDING = 0x8000000A,
    DIERR_NOTBUFFERED = 0x80040207,
    DIERR_NOTACQUIRED = 0x8007000C,
    DIERR_NOTINITIALIZED = 0x80070015,
    DIERR_INPUTLOST = 0x8007001E,
    DIERR_INVALIDPARAM = 0x80070057,
};
enum {
    DI_OK = 0,
    DI_BUFFEROVERFLOW = 1,
    DIRECTINPUT_VERSION_8 = 0x0800,
    DIRECTINPUT_VERSION_3 = 0x0300,
    // SetCooperativeLevel flags.
    DISCL_NONEXCLUSIVE = 0x2,
    DISCL_FOREGROUND = 0x4,
    DISCL_BACKGROUND = 0x8,
    // Property ids, and how a property header names its object.
    DIPROP_BUFFERSIZE = 1,
    DIPROP_KEYNAME = 20,
    DIPH_DEVICE = 0,
    DIPH_BYOFFSET = 1,
    // EnumDevices: game controllers, attached ones only; GetCapabilities' attached flag.
    DI8DEVCLASS_GAMECTRL = 4,
    DIEDFL_ATTACHEDONLY = 1,
    DIDC_ATTACHED = 1,
    // Device-state sizes: the keyboard's key array, a DIJOYSTATE2, a DIDEVICEOBJECTDATA (four DWORDs and a
    // pointer-width UINT_PTR: the record CExoInputKeyEvent mirrors).
    KEYBOARD_STATE_SIZE = 256,
    DIJOYSTATE2_SIZE = 272,
    DIDEVICEOBJECTDATA_SIZE = sizeof(CExoInputKeyEvent),
    MAX_PATH = 260,
};

// dinput.h's DIJOYSTATE2, the record GetDeviceState fills (DIJOYSTATE2_SIZE bytes).
struct DIJOYSTATE2 {
    int lX, lY, lZ, lRx, lRy, lRz;
    int rglSlider[2];
    unsigned int rgdwPOV[4];
    unsigned char rgbButtons[128];
    int lVX, lVY, lVZ, lVRx, lVRy, lVRz;
    int rglVSlider[2];
    int lAX, lAY, lAZ, lARx, lARy, lARz;
    int rglASlider[2];
    int lFX, lFY, lFZ, lFRx, lFRy, lFRz;
    int rglFSlider[2];
};
static_assert(sizeof(DIJOYSTATE2) == DIJOYSTATE2_SIZE, "DIJOYSTATE2 layout");

// The records a device buffer holds, which is also the DIPROP_BUFFERSIZE the devices are given.
enum { kDeviceBufferEntries = 256 };
// The sequence number stamped on a key event the port injects.
enum { kInjectedKeySequence = 282 };
// override/custom.txt's names for the keys DirectInput names poorly.
enum { CUSTOMSTRING_SPACEBAR = 14, CUSTOMSTRING_ESCAPE = 15, CUSTOMSTRING_CAPS_LOCK = 16 };
// A key name's buffer.
enum { kKeyNameChars = 80 };
// The joystick state words (offset / 4) GetLastState reads: X, Y, RX, RY, the sliders and POV 0.
enum {
    kLastStateWords = (1 << (DIJOFS_X / 4)) | (1 << (DIJOFS_Y / 4)) | (1 << (DIJOFS_RX / 4)) |
                      (1 << (DIJOFS_RY / 4)) | (1 << (DIJOFS_SLIDER0 / 4)) |
                      (1 << (DIJOFS_SLIDER1 / 4)) | (1 << (DIJOFS_POV0 / 4)),
};
// dinput.h's hat and slider offsets: the sizeof makes them size_t.
#define DIJOFS_POV(n) (DIJOFS_POV0 + (n) * sizeof(unsigned int))
#define DIJOFS_SLIDER(n) (DIJOFS_SLIDER0 + (n) * sizeof(int))

bool s_isDeviceValid[6];

int CExoRawInputInternal::GetPortBinding()
{
    return 0;
}

int CExoRawInputInternal::GetControlThreshold(unsigned int)
{
    return 0;
}

int CExoRawInputInternal::SetAutoCalInfo(unsigned int)
{
    return 0;
}

int CExoRawInputInternal::GetMainDeviceLost()
{
    return 0;
}

int CExoRawInputInternal::GetAutoCalInfo()
{
    return 0;
}

int CExoRawInputInternal::SetPortBinding(unsigned int)
{
    return 0;
}

void CExoRawInputInternal::ClearJoystickBuffer(int)
{
}

void CExoRawInputInternal::ClearMouseBuffer()
{
}

#if !KOTOR1
CExoJoystickState* CExoRawInputInternal::GetJoystickState()
{
    return m_pJoystickState;
}
#endif

CExoRawInputInternal::~CExoRawInputInternal()
{
#if KOTOR1

#else
    ShutDownDirectInput();
#endif
}

    // Enters text-entry mode by dropping the exclusive grab so the OS can deliver keystrokes.
void CExoRawInputInternal::KeyboardModeOn()
{
#if KOTOR1
    m_nKeyboardMode = 1;
#else
    m_nKeyboardMode = 1;
    if (m_pKeyboardDevice != 0) {
        m_pKeyboardDevice->Unacquire();
    }
#endif
}

    // Returns to gameplay by re-acquiring for exclusive capture.
void CExoRawInputInternal::KeyboardModeOff()
{
#if KOTOR1
    m_nKeyboardMode = 0;
#else
    m_nKeyboardMode = 0;
    if (m_pKeyboardDevice != 0) {
        m_pKeyboardDevice->Acquire();
    }
#endif
}

void CExoRawInputInternal::ShutDownDirectInputMouse()
{
#if KOTOR1
#else
    if (m_pMouseDevice != 0) {
        m_pMouseDevice->Unacquire();
        m_pMouseDevice->Release();
        m_pMouseDevice = 0;
    }
#endif
}

struct DIPropDwordLocal {
    unsigned int dwSize;
    unsigned int dwHeaderSize;
    unsigned int dwObj;
    unsigned int dwHow;
    unsigned int dwData;
};

int CExoRawInputInternal::InitializeDirectInputMouse()
{
#if KOTOR1
    return 1;
#else
    DIPropDwordLocal prop;

    if (m_pDirectInput->CreateDevice(&GUID_SysMouse, &m_pMouseDevice, 0) != DI_OK) {
        ShutDownDirectInput();
        return 0;
    }
    if (m_pMouseDevice->SetDataFormat(&c_dfDIMouse) != DI_OK) {
        ShutDownDirectInput();
        return 0;
    }
    if (m_pMouseDevice->SetCooperativeLevel(g_hRenderWnd, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND) != DI_OK) {
        ShutDownDirectInput();
        return 0;
    }
    prop.dwObj = 0;
    prop.dwHow = DIPH_DEVICE;
    prop.dwSize = sizeof(prop);
    prop.dwHeaderSize = offsetof(DIPropDwordLocal, dwData);
    prop.dwData = kDeviceBufferEntries;
    if (m_pMouseDevice->SetProperty(DIPROP_BUFFERSIZE, &prop) != DI_OK) {
        ShutDownDirectInput();
        return 0;
    }
    if (m_pMouseDevice->Acquire() != DI_OK)
        ShutDownDirectInput();
    return 1;
#endif
}

void CExoRawInputInternal::ShutDownDirectInput() noexcept
{
    int i;
#if KOTOR1
#else
    if (m_pDirectInput != 0) {
        if (m_pKeyboardDevice != 0) {
            m_pKeyboardDevice->Unacquire();
            m_pKeyboardDevice->Release();
            m_pKeyboardDevice = 0;
        }
        ShutDownDirectInputMouse();
        for (i = 0; i < m_nNumJoysticks; i++) {
            if (m_paJoystickDevices[i] != 0) {
                m_paJoystickDevices[i]->Unacquire();
                m_paJoystickDevices[i]->Release();
                m_paJoystickDevices[i] = 0;
            }
        }
        if (m_pJoystickState != 0) {
            operator delete[](m_pJoystickState);
            m_pJoystickState = 0;
        }

        delete[] m_pLastJoystickState;
        if (m_paJoystickDevices != 0) {
            operator delete[](m_paJoystickDevices);
            m_paJoystickDevices = 0;
        }
        m_pDirectInput->Release();
        m_pDirectInput = 0;
    }
#endif
}

    // Per-axis usable range, indexed by the field's byte offset divided by four.
float CExoRawInputInternal::GetMinUseable(unsigned int deviceClass, unsigned int fieldOffset)
{
#if KOTOR1
    K2_UNUSED(deviceClass); K2_UNUSED(fieldOffset);
    return 0.0f;
#else
    if (deviceClass != static_cast<unsigned int>(CExoInput::INPUTDEVICE_KEYBOARD) &&
        deviceClass != static_cast<unsigned int>(CExoInput::INPUTDEVICE_MOUSE)) {
        switch ((fieldOffset >> 2) | (fieldOffset << 30)) {
            case 0: return -32768.0f;
            case 1: return -32768.0f;
            case 2: return 0.0f;
            case 3: return 0.0f;
            case 4: return 0.0f;
            case 5: return 0.0f;
            case 6: return -32768.0f;
            case 7: return -32768.0f;
        }
    }
    return 0.0f;
#endif
}

float CExoRawInputInternal::GetMaxUseable(unsigned int deviceClass, unsigned int fieldOffset)
{
#if KOTOR1
    K2_UNUSED(deviceClass); K2_UNUSED(fieldOffset);
    return 0.0f;
#else
    if (deviceClass != static_cast<unsigned int>(CExoInput::INPUTDEVICE_KEYBOARD) &&
        deviceClass != static_cast<unsigned int>(CExoInput::INPUTDEVICE_MOUSE)) {
        switch ((fieldOffset >> 2) | (fieldOffset << 30)) {
            case 0: return 32767.0f;
            case 1: return 32767.0f;
            case 2: return 0.0f;
            case 3: return 0.0f;
            case 4: return 0.0f;
            case 5: return 0.0f;
            case 6: return 32767.0f;
            case 7: return 32767.0f;
        }
    }
    return 0.0f;
#endif
}

#if !KOTOR1
// Whether a control offset is one of the nCount offsets from nFirst on.
inline int IsInOffsetRange(unsigned int fieldOffset, unsigned int nFirst, unsigned int nCount)
{
    return fieldOffset >= nFirst && fieldOffset < nFirst + nCount;
}
#endif

int CExoRawInputInternal::IsDigital(unsigned int deviceClass, unsigned int fieldOffset)
{
#if KOTOR1
    K2_UNUSED(deviceClass); K2_UNUSED(fieldOffset);
    return 1;
#else
    int bDigital = 0;
    if (deviceClass == static_cast<unsigned int>(CExoInput::INPUTDEVICE_KEYBOARD)) {
        bDigital = 1;
    }
    else if (deviceClass == static_cast<unsigned int>(CExoInput::INPUTDEVICE_MOUSE)) {
        if ((fieldOffset & ~3u) == DIMOFS_BUTTON0)
            bDigital = 1;
        else if (fieldOffset < 9)
            bDigital = 1;
    }
    else if (CExoInput::INPUTDEVICE_JOYSTICKSTART <= static_cast<int>(deviceClass)) {
        if (fieldOffset == DIJOFS_POV0)
            bDigital = 1;
        else if (!(fieldOffset < DIJOFS_BUTTON0 || fieldOffset >= DIJOFS_BUTTON_END))
            bDigital = 1;
        else if (IsInOffsetRange(fieldOffset, POVCODE_UP, POVCODE_COUNT))
            bDigital = 1;
        else if (fieldOffset == DIJOFS_RZ)
            bDigital = 1;
    }
    return bDigital;
#endif
}

int CExoRawInputInternal::GetLastState(unsigned int deviceClass, unsigned int fieldOffset)
{
#if KOTOR1
    K2_UNUSED(deviceClass); K2_UNUSED(fieldOffset);
    return 0;
#else
    if (deviceClass < 6) {
        if (deviceClass == static_cast<unsigned int>(CExoInput::INPUTDEVICE_KEYBOARD))
            return 1;
        if (deviceClass == static_cast<unsigned int>(CExoInput::INPUTDEVICE_MOUSE))
            return 1;
        if (static_cast<int>(deviceClass) >= CExoInput::INPUTDEVICE_JOYSTICKSTART) {
            if ((fieldOffset >= DIJOFS_BUTTON0 && fieldOffset < DIJOFS_BUTTON_END) ||
                fieldOffset == DIJOFS_POV(0) ||
                (fieldOffset != DIJOFS_X &&
                 fieldOffset != DIJOFS_Y &&
                 fieldOffset != DIJOFS_RX &&
                 fieldOffset != DIJOFS_RY &&
                 fieldOffset != DIJOFS_SLIDER(0) &&
                 fieldOffset != DIJOFS_SLIDER(1) &&
                 fieldOffset != DIJOFS_POV(0)))
                return 0;
            CExoJoystickState* p = m_pLastJoystickState + (deviceClass - 2);
            switch (fieldOffset) {
            case DIJOFS_X:
                return p->m_lX;
            case DIJOFS_Y:
                return p->m_lY;
            case DIJOFS_SLIDER(0):
                return p->m_lSlider0;
            case DIJOFS_SLIDER(1):
                return p->m_lRz;
            case DIJOFS_RX:
                return p->m_lRx;
            case DIJOFS_RY:
                return p->m_lRy;
            }
        }
    }
    return 0;
#endif
}

int CExoRawInputInternal::GetKeyboardState(CExoKeyboardState& state)
{
#if KOTOR1

    if (m_pKeyboardDevice == 0) {
        return 0;
    }
    if (m_bActive == 0) {
        return 0;
    }
    if (m_nKeyboardMode == 0) {
        return 0;
    }
    state.m_nKeyStates = 0;
    return 1;
#else
    if (m_pKeyboardDevice == 0) {
        return 0;
    }
    if (m_bActive == 0) {
        return 0;
    }
    if (m_nKeyboardMode != 0) {
        state.m_nKeyStates = 0;
        goto trueRet;
    }
    {
        int64_t result = m_pKeyboardDevice->GetDeviceState(KEYBOARD_STATE_SIZE, &state);
        if (result == DI_OK) {
            goto trueRet;
        }
        if (result == DIERR_INPUTLOST) {
            int64_t r = m_pKeyboardDevice->Acquire();
            return r == DI_OK;
        }
    }
    return 0;
trueRet:
    return 1;
#endif
}

#if KOTOR1
extern int mouseDeltaX;
extern int mouseDeltaY;
extern int Ios_accumulatedDeltaX;
extern int Ios_accumulatedDeltaY;
#endif

#if KOTOR1

    // Drain an eighth of the accumulator, rounded away from zero, without crossing zero.
void ModifyAccumulatedDelta(int& nAccum, int& nDelta)
{
    if (nAccum > 0) {
        nDelta = (nAccum + 7) / 8;
        int n = nAccum - nDelta;
        nAccum = n > 0 ? n : 0;
    } else if (nAccum < 0) {
        nDelta = (nAccum - 7) / 8;
        int n = nAccum - nDelta;
        nAccum = n < 0 ? n : 0;
    } else {
        nDelta = 0;
    }
}

#endif
int CExoRawInputInternal::GetMouseState(CExoMouseState& state)
{
#if KOTOR1 && !defined(K2_UI_TOUCH)

    state.m_dx = mouseDeltaX;
    state.m_dy = mouseDeltaY;
    mouseDeltaX = 0;
    mouseDeltaY = 0;
    return m_bActive != 0;
#elif KOTOR1

    Ios_accumulatedDeltaX += mouseDeltaX;
    Ios_accumulatedDeltaY += mouseDeltaY;
    if (Ios_accumulatedDeltaX > 0) {
        int d = (Ios_accumulatedDeltaX + 7) / 8;
        state.m_dx = d;
        Ios_accumulatedDeltaX -= d;
        if (Ios_accumulatedDeltaX < 0) Ios_accumulatedDeltaX = 0;
    } else if (Ios_accumulatedDeltaX < 0) {
        int d = (Ios_accumulatedDeltaX - 7) / 8;
        state.m_dx = d;
        Ios_accumulatedDeltaX -= d;
        if (Ios_accumulatedDeltaX > 0) Ios_accumulatedDeltaX = 0;
    } else {
        state.m_dx = 0;
    }
    if (Ios_accumulatedDeltaY > 0) {
        int d = (Ios_accumulatedDeltaY + 7) / 8;
        state.m_dy = d;
        Ios_accumulatedDeltaY -= d;
        if (Ios_accumulatedDeltaY < 0) Ios_accumulatedDeltaY = 0;
    } else if (Ios_accumulatedDeltaY < 0) {
        int d = (Ios_accumulatedDeltaY - 7) / 8;
        state.m_dy = d;
        Ios_accumulatedDeltaY -= d;
        if (Ios_accumulatedDeltaY > 0) Ios_accumulatedDeltaY = 0;
    } else {
        state.m_dy = 0;
    }
    mouseDeltaX = 0;
    mouseDeltaY = 0;
    return m_bActive != 0;
#else
    if (m_pMouseDevice == 0) {
        InitializeDirectInputMouse();
        if (m_pMouseDevice == 0) {
            return 0;
        }
    }
    if (m_bActive == 0) {
        return 0;
    }
    int64_t result = m_pMouseDevice->GetDeviceState(sizeof(state), &state);
    if (result == DI_OK) {
        return 1;
    }
    if (result == DIERR_INPUTLOST || result == DIERR_NOTACQUIRED) {
        int64_t r = m_pMouseDevice->Acquire();
        return r == DI_OK;
    }
    return 0;
#endif
}

extern int Ios_escPress;
extern int Ios_spacePress;
extern int Ios_forfeitPress;

int CExoRawInputInternal::GetMouseBuffer(CExoDeviceBuffer& buffer)
{
#if KOTOR1
    if (m_pMouseDevice == 0) {
        if (buffer.m_pEntries != 0) {
            operator delete[](buffer.m_pEntries);
            buffer.m_pEntries = 0;
        }
        buffer.m_nCount = 0;
    }
    return 0;
#else

    if (m_pMouseDevice == 0) {
        if (buffer.m_pEntries != 0) {
            operator delete[](buffer.m_pEntries);
            buffer.m_pEntries = 0;
        }
        buffer.m_nCount = 0;
        return 0;
    }
    if (m_bActive == 0) {
        return 0;
    }
    if (buffer.m_pEntries != 0) {
        operator delete[](buffer.m_pEntries);
        buffer.m_pEntries = 0;
    }
    buffer.m_nCount = 0;
    buffer.m_pEntries = static_cast<CExoInputKeyEvent*>(operator new[](kDeviceBufferEntries * DIDEVICEOBJECTDATA_SIZE));
    memset(buffer.m_pEntries, 0, kDeviceBufferEntries);  // idiom-exempt: orig-engine partial clear (0x100 BYTES of the CExoInputKeyEvent[0x100] buffer -- the DI buffer element-count constant reused as a byte count, so no sizeof honestly names it; size pinned by byte-match)
    unsigned int count = kDeviceBufferEntries;
    int64_t result = m_pMouseDevice->GetDeviceData(DIDEVICEOBJECTDATA_SIZE, buffer.m_pEntries, &count, 0);
    switch (result) {
    case DIERR_INPUTLOST: {
        int64_t r = m_pMouseDevice->Acquire();
        return r == DI_OK;
    }
    case DI_OK:
        buffer.m_nCount = count;
        return 1;
    case DI_BUFFEROVERFLOW:
        return 1;
    case DIERR_NOTACQUIRED:
        m_pMouseDevice->Acquire();
        return 1;
    // The known failures keep their own arm rather than sharing default's: the image still tests each.
    case DIERR_NOTBUFFERED:
    case DIERR_NOTINITIALIZED:
    case DIERR_INVALIDPARAM:
        return 0;
    default:
        return 0;
    }
#endif
}

#if KOTOR1 && defined(K2_UI_PC)
extern "C" int k1pc_key_drain(unsigned char* pDik, unsigned char* pData, int nMax);
#endif
int CExoRawInputInternal::GetKeyboardBuffer(CExoDeviceBuffer& buffer)
{
#if KOTOR1
#ifdef K2_UI_PC

    {
        unsigned char aDik[kDeviceBufferEntries];
        unsigned char aData[kDeviceBufferEntries];
        int nKeys = k1pc_key_drain(aDik, aData, kDeviceBufferEntries);
        if (nKeys > 0 && m_bActive != 0) {
            static int s_nSequence;
            buffer.m_nCount = nKeys;
            delete[] buffer.m_pEntries;
            CExoInputKeyEvent* pKeys = new CExoInputKeyEvent[kDeviceBufferEntries];
            buffer.m_pEntries = pKeys;
            for (int i = 0; i < nKeys; i++) {
                pKeys[i].m_nKeyCode = aDik[i];
                pKeys[i].m_nValue = aData[i];
                pKeys[i].m_nTimeStamp = 0;
                pKeys[i].m_nSequence = ++s_nSequence;
                pKeys[i].m_nAppData = 0;
            }
            return 1;
        }
    }
#endif

    if (m_bActive == 0) {
        return 0;
    }
    if (!Ios_escPress) {
        return 0;
    }
    Ios_escPress = 0;
    buffer.m_nCount = 1;
    delete[] buffer.m_pEntries;
    CExoInputKeyEvent* pEntries = new CExoInputKeyEvent[kDeviceBufferEntries];
    buffer.m_pEntries = pEntries;
    pEntries->m_nAppData = 0;
    pEntries->m_nKeyCode = DIK_ESCAPE;
    pEntries->m_nValue = INPUTKEY_DOWN;
    pEntries->m_nTimeStamp = 0;
    pEntries->m_nSequence = kInjectedKeySequence;
    return 1;
#else

    if (Ios_escPress || Ios_spacePress || Ios_forfeitPress) {
        CExoInputKeyEvent* pOld = buffer.m_pEntries;
        buffer.m_nCount = 1;
        delete[] pOld;
        CExoInputKeyEvent* pEntries = new CExoInputKeyEvent[kDeviceBufferEntries];
        buffer.m_pEntries = pEntries;
        if (Ios_escPress) {
            pEntries->m_nKeyCode = DIK_ESCAPE;
            Ios_escPress = 0;
        } else if (Ios_spacePress) {
            pEntries->m_nKeyCode = DIK_SPACE;
            Ios_spacePress = 0;
        } else if (Ios_forfeitPress) {
            pEntries->m_nKeyCode = DIK_F;
            Ios_forfeitPress = 0;
        }
        pEntries->m_nAppData = 0;
        pEntries->m_nSequence = kInjectedKeySequence;
        pEntries->m_nValue = INPUTKEY_DOWN;
        pEntries->m_nTimeStamp = 0;
        return 1;
    }

    if (m_pKeyboardDevice == 0) {
        return 0;
    }
    if (m_bActive == 0) {
        return 0;
    }
    if (buffer.m_pEntries != 0) {
        operator delete[](buffer.m_pEntries);
        buffer.m_pEntries = 0;
    }
    buffer.m_nCount = 0;
    if (m_nKeyboardMode != 0) {
        return 1;
    }
    buffer.m_pEntries = static_cast<CExoInputKeyEvent*>(operator new[](kDeviceBufferEntries * DIDEVICEOBJECTDATA_SIZE));
    memset(buffer.m_pEntries, 0, kDeviceBufferEntries);  // idiom-exempt: orig-engine partial clear (0x100 BYTES of the CExoInputKeyEvent[0x100] buffer -- the DI buffer element-count constant reused as a byte count, so no sizeof honestly names it; size pinned by byte-match)
    unsigned int count = kDeviceBufferEntries;
    int64_t result = m_pKeyboardDevice->GetDeviceData(DIDEVICEOBJECTDATA_SIZE, buffer.m_pEntries, &count, 0);
    switch (result) {
    case DIERR_INPUTLOST: {
        int64_t r = m_pKeyboardDevice->Acquire();
        return r == DI_OK;
    }
    case DI_OK:
        buffer.m_nCount = count;
        return 1;
    case DI_BUFFEROVERFLOW:
        return 1;
    case DIERR_NOTACQUIRED:
        m_pKeyboardDevice->Acquire();
        return 1;
    // The known failures keep their own arm rather than sharing default's: the image still tests each.
    case DIERR_NOTBUFFERED:
    case DIERR_NOTINITIALIZED:
    case DIERR_INVALIDPARAM:
        return 0;
    default:
        return 0;
    }
#endif
}

#include "port/libcbase.h"
#include "port/libcstring.h"
#include "port/libcstdlib.h"

struct DIDEVICEINSTANCEA {
    unsigned int   dwSize;
    GUID           guidInstance;
    GUID           guidProduct;
    unsigned int   dwDevType;
    char           tszInstanceName[MAX_PATH];
    signed char    tszProductName[MAX_PATH];
    GUID           guidFFDriver;
    unsigned short wUsagePage;
    unsigned short wUsage;
};

    // Acquires or releases every live device, then marks the port active. Coming out of keyboard
    // mode the keyboard is polled once to see whether it was lost and re-acquired if so.
void CExoRawInputInternal::SetActive(int active)
{
#if KOTOR1
    if (m_bActive != active) {
        m_bActive = active;
    }
#else

    if (m_bActive == active) {
        return;
    }

    if (m_pKeyboardDevice != 0) {
        IDirectInputDeviceA* pDevice = m_pKeyboardDevice;
        if (active == 1) {
            if (m_nKeyboardMode == 0) {
                pDevice->Acquire();
            }
        } else {
            pDevice->Unacquire();
        }
    }

    if (m_pMouseDevice != 0) {
        IDirectInputDeviceA* pDevice = m_pMouseDevice;
        if (active == 1) {
            pDevice->Acquire();
        } else {
            pDevice->Unacquire();
        }
    }

    for (int i = 0; i < m_nNumJoysticks; i++) {
        IDirectInputDeviceA** arr = m_paJoystickDevices;
        if (arr == 0) {
            continue;
        }
        IDirectInputDeviceA* pDevice = arr[i];
        if (pDevice == 0) {
            continue;
        }
        if (active == 1) {
            pDevice->Acquire();
        } else {
            pDevice->Unacquire();
        }
    }

    m_bActive = active;
    if (active != 0)
        ClearKeyboardBuffer();
#endif
}

void CExoRawInputInternal::ClearKeyboardBuffer()
{
#if KOTOR1
#else
    if (m_nKeyboardMode == 0 && m_pKeyboardDevice != 0 && m_bActive != 0)
    {
        unsigned int count;
        int64_t result = DIERR_INPUTLOST;
        while (result == DIERR_INPUTLOST)
        {
            count = static_cast<unsigned int>(-1);
            result = m_pKeyboardDevice->GetDeviceData(DIDEVICEOBJECTDATA_SIZE, 0, &count, 0);
            if (result == DIERR_INPUTLOST)
            {
                result = m_pKeyboardDevice->Acquire();
                if (result != DI_OK)
                    return;
            }
            else if (result == DIERR_NOTACQUIRED)
            {
                result = m_pKeyboardDevice->Acquire();
            }
            else
                return;
        }
    }
#endif
}

#if !KOTOR1
void CExoRawInputInternal::CheckControllerType(int deviceIndex)
{

    DIDEVICEINSTANCEA info;
    info.dwSize = sizeof(info);
    m_nControllerTypeLo = 0;
    m_bIsDualShockLike = 0;
    IDirectInputDeviceA* pDevice = m_paJoystickDevices[deviceIndex];
    int64_t result = pDevice->GetDeviceInfo(&info);
    if (result != DI_OK) {
        return;
    }
    info.tszProductName[sizeof(info.tszProductName) - 1] = 0;
    for (unsigned int i = 0; i < sizeof(info.tszProductName); i++) {
        info.tszProductName[i] = static_cast<signed char>(tolower(info.tszProductName[i]));
    }
    char* name = reinterpret_cast<char*>(info.tszProductName);
    if (strstr(name, "ps3") || strstr(name, "ps4") || strstr(name, "playstation") || strstr(name, "dualshock")) {
        m_bIsDualShockLike = 1;
    }
    puts(name);
}
#endif

struct DIDevCapsLocal {
    unsigned int dwSize;
    unsigned int dwFlags;
    unsigned int dwDevType;
    unsigned int dwAxes;
    unsigned int dwButtons;
    unsigned int dwPOVs;
    unsigned int dwFFSamplePeriod;
    unsigned int dwFFMinTimeResolution;
    unsigned int dwFirmwareRevision;
    unsigned int dwHardwareRevision;
    unsigned int dwFFDriverVersion;
};

#if !KOTOR1
static int g_nNumJoysticksFound = 0;
#endif

#if !KOTOR1

// EnumDevices callbacks; the context is the port being enumerated into. The first only counts
// attached devices, to size the arrays; the second fills them.
int CountJoysticksExt(const DIDEVICEINSTANCEA* pInstance, void* pContext)
{
    K2_UNUSED(pInstance);
    static_cast<CExoRawInputInternal*>(pContext)->m_nNumJoysticks++;
    return 1;
}
#endif

#if !KOTOR1

int InitJoysticksExt(const DIDEVICEINSTANCEA* pInstance, void* pContext)
{
    static_cast<CExoRawInputInternal*>(pContext)->InitJoysticks(pInstance);
    return 1;
}
#endif

void CExoRawInputInternal::InitJoysticks(const DIDEVICEINSTANCEA* pInstance)
{
#if KOTOR1
    K2_UNUSED(pInstance);
#else

    IDirectInputDeviceA* pTempDevice;
    DIDevCapsLocal caps;
    int64_t result = m_pDirectInput->CreateDevice(&pInstance->guidInstance, &pTempDevice, 0);
    if (result != DI_OK) {
        return;
    }

    result = pTempDevice->QueryInterface(&IID_IDirectInputDevice8A, reinterpret_cast<void**>(&m_paJoystickDevices[g_nNumJoysticksFound]));
    pTempDevice->Release();
    if (result != DI_OK) {
        return;
    }

    caps.dwSize = sizeof(caps);
    IDirectInputDeviceA* pDevice = m_paJoystickDevices[g_nNumJoysticksFound];
    pDevice->GetCapabilities(&caps);
    if ((caps.dwFlags & DIDC_ATTACHED) != 0) {
        g_nNumJoysticksFound++;
        return;
    }
    IDirectInputDeviceA* pDevice2 = m_paJoystickDevices[g_nNumJoysticksFound];
    pDevice2->Release();
    m_paJoystickDevices[g_nNumJoysticksFound] = 0;
#endif
}

#include "swguiingame.h"

struct DIPropStringLocal {
    unsigned int  dwSize;
    unsigned int  dwHeaderSize;
    unsigned int  dwObj;
    unsigned int  dwHow;
    unsigned char wsz[MAX_PATH * 4];  // WCHAR[MAX_PATH], 4-byte wide characters
};

#if KOTOR1 && defined(K2_HOST_BUILD)
extern "C" int k2host_key_name(unsigned int nDik, char* pszOut, int nOut);   // shim_dinput.cpp
#endif

CExoString CExoRawInputInternal::GetDisplayCharacterDirectInputValue(unsigned int key)
{
#if KOTOR1
#ifdef K2_HOST_BUILD
    // K1 never opens a DirectInput keyboard (Android had none); the host names the key itself.
    char szName[kKeyNameChars];
    if (k2host_key_name(key, szName, static_cast<int>(sizeof szName)))
        return CExoString(szName);
#else
    K2_UNUSED(key);
#endif
    return CExoString("N/A");
#else

    DIPropStringLocal prop;
    prop.dwSize = sizeof(prop);
    prop.dwHeaderSize = offsetof(DIPropStringLocal, wsz);
    prop.dwObj = key;
    prop.dwHow = DIPH_BYOFFSET;
    int64_t result = m_pKeyboardDevice->GetProperty(DIPROP_KEYNAME, &prop);

    // The space arm first gives the image's compare order; the success path nested under `result >= 0`
    // gives its `cmp #0; bmi` sign test (an early `return` on `result < 0` compiles to `cmp #-1; ble`).
    const char* pResult;
    if (key == DIK_SPACE) {
        pResult = GetLocalizedCustomString(CUSTOMSTRING_SPACEBAR);
        if (pResult != 0)
            return CExoString(pResult);
    } else if (key == DIK_ESCAPE) {
        pResult = GetLocalizedCustomString(CUSTOMSTRING_ESCAPE);
        if (pResult != 0)
            return CExoString(pResult);
    } else if (key == DIK_CAPITAL) {
        pResult = GetLocalizedCustomString(CUSTOMSTRING_CAPS_LOCK);
        if (pResult != 0)
            return CExoString(pResult);
    }
    if (result >= 0) {
        char buf[kKeyNameChars];
        memset(buf, 0, sizeof(buf));
        g_pExoBase->WcsToMbs(buf, reinterpret_cast<const K2WChar*>(prop.wsz), kKeyNameChars - 1);  // raw-offset: the DIPROPSTRING wide-string bytes
        return CExoString(buf);
    }
    return CExoString("N/A");
#endif
}

#if !KOTOR1

    // Runs two enumeration passes, counting the attached controllers into m_nNumJoysticks so the
    // device and state arrays can be sized, then filling them. A device that fails to open is not
    // counted.
void CExoRawInputInternal::ReinitJoysticks()
{
    int i;

    m_nNumJoysticks = 0;
    m_pDirectInput->EnumDevices(DI8DEVCLASS_GAMECTRL, reinterpret_cast<void*>(CountJoysticksExt), this, DIEDFL_ATTACHEDONLY);

    m_paJoystickDevices = 0;
    m_pJoystickState = 0;
    m_pLastJoystickState = 0;

    if (m_nNumJoysticks != 0) {
        m_paJoystickDevices = new IDirectInputDeviceA*[m_nNumJoysticks];
    }
    for (i = 0; i < m_nNumJoysticks; i++) {
        m_paJoystickDevices[i] = 0;
    }
    delete[] m_pJoystickState;
    delete[] m_pLastJoystickState;

    if (m_nNumJoysticks != 0) {
        m_pJoystickState = new CExoJoystickState[m_nNumJoysticks];
        m_pLastJoystickState = new CExoJoystickState[m_nNumJoysticks];
    }

    g_nNumJoysticksFound = 0;
    m_pDirectInput->EnumDevices(DI8DEVCLASS_GAMECTRL, reinterpret_cast<void*>(InitJoysticksExt), this, DIEDFL_ATTACHEDONLY);
    m_nNumJoysticks = g_nNumJoysticksFound;

    for (i = 0; i < m_nNumJoysticks; i++) {
        IDirectInputDeviceA* pDevice = m_paJoystickDevices[i];
        if (pDevice != 0) {
            int64_t result = pDevice->SetDataFormat(&c_dfDIJoystick2);
            if (result != DI_OK) {
                pDevice = m_paJoystickDevices[i];
                pDevice->Release();
                m_paJoystickDevices[i] = 0;
            }
        }
        if (m_paJoystickDevices[i] == 0) {
            continue;
        }
        CheckControllerType(i);
        if (m_paJoystickDevices[i] == 0) {
            continue;
        }
        memset(&m_pJoystickState[i], 0, offsetof(CExoJoystickState, m_nLastUpdateMs));
        memset(&m_pLastJoystickState[i], 0, offsetof(CExoJoystickState, m_nLastUpdateMs));
        m_pJoystickState[i].m_nLastUpdateMs = static_cast<unsigned int>(g_pExoBase->m_pTimers->GetHighResolutionTimer() / 1000);
        m_pLastJoystickState[i].m_nLastUpdateMs = static_cast<unsigned int>(g_pExoBase->m_pTimers->GetHighResolutionTimer() / 1000);
        m_pJoystickState[i].m_axisBoundLo = -32768;
        m_pJoystickState[i].m_axisBoundHi = 32767;
        m_pLastJoystickState[i].m_axisBoundLo = -32768;
        m_pLastJoystickState[i].m_axisBoundHi = 32767;
        m_pJoystickState[i].m_axisBound2Lo = -32768;
        m_pJoystickState[i].m_axisBound2Hi = 32767;
        m_pLastJoystickState[i].m_axisBound2Lo = -32768;
        m_pLastJoystickState[i].m_axisBound2Hi = 32767;
    }
}
#endif

extern "C" int64_t DirectInput8Create(HINSTANCE__* hinst, unsigned int dwVersion, const void* riidltf, void** ppvOut, void* punkOuter);

#if KOTOR1

CExoRawInputInternal::CExoRawInputInternal(void* hInst, void* hWnd)
{
    K2_UNUSED(hInst); K2_UNUSED(hWnd);
    m_pDirectInput = 0;
    m_pKeyboardDevice = 0;
    m_bInitialized = 0;
    m_bActive = 0;
    m_nKeyboardMode = 0;
    m_pMouseDevice = 0;
    m_bRumbleEnabled = 1;
    m_bRumblePaused = 0;
    m_nReserved1 = 0;
    m_nNumJoysticks = 1;
    m_paJoystickDevices = 0;
    m_pJoystickState = 0;
    m_pLastJoystickState = 0;
    m_bInitialized = 1;
}
#else

CExoRawInputInternal::CExoRawInputInternal(HINSTANCE__* hInst, HWND__* hWnd)
{

    m_nControllerTypeLo = 0;
    m_bIsDualShockLike = 0;
    m_pDirectInput = 0;
    m_pKeyboardDevice = 0;
    m_bInitialized = 0;
    m_bActive = 0;
    m_nKeyboardMode = 0;
    m_bRumbleEnabled = 1;
    m_bRumblePaused = 0;
    m_pMouseDevice = 0;
    m_nReserved1 = 0;

    int64_t result = DirectInput8Create(hInst, DIRECTINPUT_VERSION_8, &IID_IDirectInput8A, reinterpret_cast<void**>(&m_pDirectInput), 0);
    if (result != DI_OK) {
        result = DirectInput8Create(hInst, DIRECTINPUT_VERSION_3, &IID_IDirectInput8A, reinterpret_cast<void**>(&m_pDirectInput), 0);
        if (result != DI_OK) { ShutDownDirectInput(); return; }
    }

    result = m_pDirectInput->CreateDevice(&GUID_SysKeyboard, &m_pKeyboardDevice, 0);
    if (result != DI_OK) { ShutDownDirectInput(); return; }

    result = m_pKeyboardDevice->SetDataFormat(&c_dfDIKeyboard);
    if (result != DI_OK) { ShutDownDirectInput(); return; }

    result = m_pKeyboardDevice->SetCooperativeLevel(hWnd, DISCL_NONEXCLUSIVE | DISCL_FOREGROUND);
    if (result != DI_OK) { ShutDownDirectInput(); return; }

    {
        DIPropDwordLocal prop;
        prop.dwSize = sizeof(prop);
        prop.dwHeaderSize = offsetof(DIPropDwordLocal, dwData);
        prop.dwObj = 0;
        prop.dwHow = DIPH_DEVICE;
        prop.dwData = kDeviceBufferEntries;
        result = m_pKeyboardDevice->SetProperty(DIPROP_BUFFERSIZE, &prop);
    }
    if (result != DI_OK) { ShutDownDirectInput(); return; }

    m_nNumJoysticks = 0;
    m_pDirectInput->EnumDevices(DI8DEVCLASS_GAMECTRL, reinterpret_cast<void*>(CountJoysticksExt), this, DIEDFL_ATTACHEDONLY);

    m_paJoystickDevices = 0;
    m_pJoystickState = 0;
    m_pLastJoystickState = 0;

    if (m_nNumJoysticks != 0) {
        m_paJoystickDevices = new IDirectInputDeviceA*[m_nNumJoysticks];
    }
    for (int i = 0; i < m_nNumJoysticks; i++) {
        m_paJoystickDevices[i] = 0;
    }
    if (m_nNumJoysticks != 0) {
        m_pJoystickState = new CExoJoystickState[m_nNumJoysticks];
        m_pLastJoystickState = new CExoJoystickState[m_nNumJoysticks];
    }

    g_nNumJoysticksFound = 0;
    m_pDirectInput->EnumDevices(DI8DEVCLASS_GAMECTRL, reinterpret_cast<void*>(InitJoysticksExt), this, DIEDFL_ATTACHEDONLY);
    m_nNumJoysticks = g_nNumJoysticksFound;

    for (int i = 0; i < m_nNumJoysticks; i++) {
        IDirectInputDeviceA* pDevice = m_paJoystickDevices[i];
        if (pDevice != 0) {
            int64_t r = pDevice->SetDataFormat(&c_dfDIJoystick2);
            if (r != DI_OK) {
                pDevice = m_paJoystickDevices[i];
                pDevice->Release();
                m_paJoystickDevices[i] = 0;
            }
        }
        if (m_paJoystickDevices[i] == 0) {
            continue;
        }
        pDevice = m_paJoystickDevices[i];
        int64_t r2 = pDevice->SetCooperativeLevel(hWnd, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND);
        if (r2 != 0) {
            pDevice = m_paJoystickDevices[i];
            pDevice->Release();
            m_paJoystickDevices[i] = 0;
        }

        CheckControllerType(i);
        if (m_paJoystickDevices[i] == 0) {
            continue;
        }
        memset(&m_pJoystickState[i], 0, offsetof(CExoJoystickState, m_nLastUpdateMs));
        memset(&m_pLastJoystickState[i], 0, offsetof(CExoJoystickState, m_nLastUpdateMs));
        m_pJoystickState[i].m_nLastUpdateMs = static_cast<unsigned int>(g_pExoBase->m_pTimers->GetHighResolutionTimer() / 1000);
        m_pLastJoystickState[i].m_nLastUpdateMs = static_cast<unsigned int>(g_pExoBase->m_pTimers->GetHighResolutionTimer() / 1000);
        m_pJoystickState[i].m_axisBoundLo = -32768;
        m_pJoystickState[i].m_axisBoundHi = 32767;
        m_pLastJoystickState[i].m_axisBoundLo = -32768;
        m_pLastJoystickState[i].m_axisBoundHi = 32767;
        m_pJoystickState[i].m_axisBound2Lo = -32768;
        m_pJoystickState[i].m_axisBound2Hi = 32767;
        m_pLastJoystickState[i].m_axisBound2Lo = -32768;
        m_pLastJoystickState[i].m_axisBound2Hi = 32767;
    }
    m_bInitialized = 1;

}
#endif


extern float ios_gamepad_analog0X;
extern float ios_gamepad_analog0Y;
extern float ios_gamepad_analog1X;
extern float ios_gamepad_analog1Y;

#if !KOTOR1
static int g_nLeftTriggerHeld = 0;
static int g_nRightTriggerHeld = 0;
#endif

    // Turns the joystick snapshot into input events: the 32 digital buttons, the four POV hats
    // (raw value plus a per-direction decode), the analog sticks with their deadzone clamp, and the
    // two trigger axes.
int CExoRawInputInternal::GetJoystickBuffer(int deviceIndex, CExoDeviceBuffer& buffer)
{
#if KOTOR1
    K2_UNUSED(deviceIndex); K2_UNUSED(buffer);
    return 1;
#else
    DIJOYSTATE2 joyState;

    if (buffer.m_pEntries != 0) {
        operator delete[](buffer.m_pEntries);
        buffer.m_pEntries = 0;
    }
    buffer.m_nCount = 0;
    buffer.m_pEntries = static_cast<CExoInputKeyEvent*>(operator new[](kDeviceBufferEntries * DIDEVICEOBJECTDATA_SIZE));
    memset(buffer.m_pEntries, 0, kDeviceBufferEntries);  // idiom-exempt: orig-engine partial clear (0x100 BYTES of the CExoInputKeyEvent[0x100] buffer -- the DI buffer element-count constant reused as a byte count, so no sizeof honestly names it; size pinned by byte-match)

    if (m_paJoystickDevices == 0)
        return 0;
    if (m_paJoystickDevices[deviceIndex] == 0 || m_pJoystickState == 0 || m_pLastJoystickState == 0)
        return 0;
    m_paJoystickDevices[deviceIndex]->Poll();
    int64_t result = m_paJoystickDevices[deviceIndex]->GetDeviceState(DIJOYSTATE2_SIZE, &joyState);
    if (result != DI_OK) {
        s_isDeviceValid[deviceIndex] = 0;
        switch (result) {
        case DIERR_INPUTLOST:
            if (m_paJoystickDevices[deviceIndex]->Acquire() != DI_OK) {
                m_nNumJoysticks = 0;
                return 0;
            }
            break;
        case DIERR_NOTACQUIRED:
            m_paJoystickDevices[deviceIndex]->Acquire();
            m_nNumJoysticks = 0;
            return 0;
        // The three known failures keep their own arm rather than sharing default's: both
        // images still test each of them.
        case E_PENDING:
            m_nNumJoysticks = 0;
            return 0;
        case DIERR_NOTINITIALIZED:
        case DIERR_INVALIDPARAM:
            m_nNumJoysticks = 0;
            return 0;
        default:
            m_nNumJoysticks = 0;
            return 0;
        }
    } else {
        m_nNumJoysticks = 1;
        s_isDeviceValid[deviceIndex] = 1;
        CExoJoystickState* pState = &m_pJoystickState[deviceIndex];
        const int nPovWord = DIJOFS_POV0 / sizeof(unsigned int);
        unsigned int* pOldWords = reinterpret_cast<unsigned int*>(pState);
        DIJOYSTATE2* pOldState = reinterpret_cast<DIJOYSTATE2*>(pState);
        int* pLastUpdateMs = &pState->m_nLastUpdateMs;
        unsigned int nTime = static_cast<unsigned int>(g_pExoBase->m_pTimers->GetHighResolutionTimer() / 1000);

        for (int i = 0; i != 32; i++) {
            if ((joyState.rgbButtons[i] ^ pOldState->rgbButtons[i]) & 0x80) {
                CExoInputKeyEvent* pEntries = buffer.m_pEntries;
                pEntries[buffer.m_nCount].m_nKeyCode = DIJOFS_BUTTON0 + i;
                pEntries[buffer.m_nCount].m_nValue = joyState.rgbButtons[i] >> 7;
                pEntries[buffer.m_nCount].m_nTimeStamp = 0;
                pEntries[buffer.m_nCount].m_nSequence = 0;
                buffer.m_nCount++;
            }
        }

        for (int i = 0; i < 4; i++) {
            if (joyState.rgdwPOV[i] != pOldState->rgdwPOV[i]) {
                CExoInputKeyEvent* pEntries = buffer.m_pEntries;
                pEntries[buffer.m_nCount].m_nKeyCode = DIJOFS_POV0 + i;
                pEntries[buffer.m_nCount].m_nValue = (joyState.rgdwPOV[i] & 0xffff) == 0xffff ? -1 : joyState.rgdwPOV[i] / 100;
                pEntries[buffer.m_nCount].m_nTimeStamp = 0;
                pEntries[buffer.m_nCount].m_nSequence = 0;
                buffer.m_nCount++;
            }
        }

        unsigned short nOldHats = 0;
        unsigned short nNewHats = 0;
        for (int j = 0; j != 4; j++) {
            if (joyState.rgdwPOV[j] != pOldWords[nPovWord + j]) {
                if (static_cast<unsigned short>(joyState.rgdwPOV[j]) != 0xffff) {
                    unsigned int nAngle = joyState.rgdwPOV[j] / 100;
                    if (nAngle == 0 || nAngle == 45 || nAngle == 315)
                        nNewHats |= 1 << j;
                    if (nAngle == 45 || nAngle == 90 || nAngle == 135)
                        nNewHats |= 1 << (j + 1);
                    if (nAngle == 135 || nAngle == 180 || nAngle == 225)
                        nNewHats |= 1 << (j + 2);
                    if (nAngle == 225 || nAngle == 270 || nAngle == 315)
                        nNewHats |= 1 << (j + 3);
                }
                if (static_cast<unsigned short>(pOldWords[nPovWord + j]) != 0xffff) {
                    unsigned int nAngle = pOldWords[nPovWord + j] / 100;
                    if (nAngle == 0 || nAngle == 45 || nAngle == 315)
                        nOldHats |= 1 << (4 * j);
                    if (nAngle == 45 || nAngle == 90 || nAngle == 135)
                        nOldHats |= 1 << (4 * j + 1);
                    if (nAngle == 135 || nAngle == 180 || nAngle == 225)
                        nOldHats |= 1 << (4 * j + 2);
                    if (nAngle == 225 || nAngle == 270 || nAngle == 315)
                        nOldHats |= 1 << (4 * j + 3);
                }
            }
        }

        for (int k = 0, nHat = 0; k != 4; k++, nHat++) {
            if (joyState.rgdwPOV[k] != pOldWords[nPovWord + k]) {
                if ((nNewHats & (1 << (4 * k))) != (nOldHats & (1 << (4 * k)))) {
                    CExoInputKeyEvent* pEntries = buffer.m_pEntries;
                    pEntries[buffer.m_nCount].m_nKeyCode = nHat + POVCODE_UP;
                    pEntries[buffer.m_nCount].m_nValue = (nNewHats & (1 << (4 * k))) != 0;
                    pEntries[buffer.m_nCount].m_nTimeStamp = 0;
                    pEntries[buffer.m_nCount].m_nSequence = 0;
                    buffer.m_nCount++;
                }
                if ((nNewHats & (1 << (4 * k + 1))) != (nOldHats & (1 << (4 * k + 1)))) {
                    CExoInputKeyEvent* pEntries = buffer.m_pEntries;
                    pEntries[buffer.m_nCount].m_nKeyCode = nHat + POVCODE_DOWN;
                    pEntries[buffer.m_nCount].m_nValue = (nNewHats & (1 << (4 * k + 1))) != 0;
                    pEntries[buffer.m_nCount].m_nTimeStamp = 0;
                    pEntries[buffer.m_nCount].m_nSequence = 0;
                    buffer.m_nCount++;
                }
                if ((nNewHats & (1 << (4 * k + 2))) != (nOldHats & (1 << (4 * k + 2)))) {
                    CExoInputKeyEvent* pEntries = buffer.m_pEntries;
                    pEntries[buffer.m_nCount].m_nKeyCode = nHat + POVCODE_RIGHT;
                    pEntries[buffer.m_nCount].m_nValue = (nNewHats & (1 << (4 * k + 2))) != 0;
                    pEntries[buffer.m_nCount].m_nTimeStamp = 0;
                    pEntries[buffer.m_nCount].m_nSequence = 0;
                    buffer.m_nCount++;
                }
                if ((nNewHats & (1 << (4 * k + 3))) != (nOldHats & (1 << (4 * k + 3)))) {
                    CExoInputKeyEvent* pEntries = buffer.m_pEntries;
                    pEntries[buffer.m_nCount].m_nKeyCode = nHat + POVCODE_LEFT;
                    pEntries[buffer.m_nCount].m_nValue = (nNewHats & (1 << (4 * k + 3))) != 0;
                    pEntries[buffer.m_nCount].m_nTimeStamp = 0;
                    pEntries[buffer.m_nCount].m_nSequence = 0;
                    buffer.m_nCount++;
                }
            }
        }

        float fHigh = static_cast<float>(pState->m_axisBoundHi) * 0.25f;
        float fLow = static_cast<float>(pState->m_axisBoundLo) * 0.25f;
        if (static_cast<float>(joyState.lX) < fHigh && static_cast<float>(joyState.lX) > fLow)
            joyState.lX = 0;
        {
            CExoInputKeyEvent* pEntries = buffer.m_pEntries;
            pEntries[buffer.m_nCount].m_nKeyCode = DIJOFS_X;
            pEntries[buffer.m_nCount].m_nValue = joyState.lX;
            pEntries[buffer.m_nCount].m_nTimeStamp = 0;
            pEntries[buffer.m_nCount].m_nSequence = 0;
            buffer.m_nCount++;
        }
        if (static_cast<float>(joyState.lY) < fHigh && static_cast<float>(joyState.lY) > fLow)
            joyState.lY = 0;
        {
            CExoInputKeyEvent* pEntries = buffer.m_pEntries;
            pEntries[buffer.m_nCount].m_nKeyCode = DIJOFS_Y;
            pEntries[buffer.m_nCount].m_nValue = joyState.lY;
            pEntries[buffer.m_nCount].m_nTimeStamp = 0;
            pEntries[buffer.m_nCount].m_nSequence = 0;
            buffer.m_nCount++;
        }
        if (static_cast<float>(joyState.lRx) < fHigh && static_cast<float>(joyState.lRx) > fLow)
            joyState.lRx = 0;
        {
            CExoInputKeyEvent* pEntries = buffer.m_pEntries;
            pEntries[buffer.m_nCount].m_nKeyCode = DIJOFS_RX;
            pEntries[buffer.m_nCount].m_nValue = joyState.lRx;
            pEntries[buffer.m_nCount].m_nTimeStamp = 0;
            pEntries[buffer.m_nCount].m_nSequence = 0;
            buffer.m_nCount++;
        }
        if (static_cast<float>(joyState.lRy) < fHigh && static_cast<float>(joyState.lRy) > fLow)
            joyState.lRy = 0;
        {
            CExoInputKeyEvent* pEntries = buffer.m_pEntries;
            pEntries[buffer.m_nCount].m_nKeyCode = DIJOFS_RY;
            pEntries[buffer.m_nCount].m_nValue = joyState.lRy;
            pEntries[buffer.m_nCount].m_nTimeStamp = 0;
            pEntries[buffer.m_nCount].m_nSequence = 0;
            buffer.m_nCount++;
        }
        ios_gamepad_analog0X = static_cast<float>(joyState.lX) / 32767.0f;
        ios_gamepad_analog0Y = static_cast<float>(joyState.lY) / 32767.0f;
        ios_gamepad_analog1X = static_cast<float>(joyState.lRx) / 32767.0f;
        ios_gamepad_analog1Y = static_cast<float>(joyState.lRy) / 32767.0f;
        joyState.lZ -= 300;
        if (joyState.lZ > 0) {
            if (g_nLeftTriggerHeld == 0) {
                CExoInputKeyEvent* pEntries = buffer.m_pEntries;
                pEntries[buffer.m_nCount].m_nKeyCode = DIJOFS_Z;
                pEntries[buffer.m_nCount].m_nValue = joyState.lZ;
                pEntries[buffer.m_nCount].m_nTimeStamp = 0;
                pEntries[buffer.m_nCount].m_nSequence = 0;
                buffer.m_nCount++;
                g_nLeftTriggerHeld = joyState.lZ;
            }
        } else {
            g_nLeftTriggerHeld = 0;
        }
        joyState.lRz -= 300;
        if (joyState.lRz > 0) {
            if (g_nRightTriggerHeld == 0) {
                CExoInputKeyEvent* pEntries = buffer.m_pEntries;
                pEntries[buffer.m_nCount].m_nKeyCode = DIJOFS_RZ;
                pEntries[buffer.m_nCount].m_nValue = joyState.lRz;
                pEntries[buffer.m_nCount].m_nTimeStamp = 0;
                pEntries[buffer.m_nCount].m_nSequence = 0;
                buffer.m_nCount++;
                g_nRightTriggerHeld = joyState.lRz;
            }
        } else {
            g_nRightTriggerHeld = 0;
        }
        memcpy(&m_pLastJoystickState[deviceIndex], &m_pJoystickState[deviceIndex], offsetof(CExoJoystickState, m_nLastUpdateMs));
        memcpy(&m_pJoystickState[deviceIndex], &joyState, offsetof(CExoJoystickState, m_nLastUpdateMs));
        *pLastUpdateMs = nTime;
    }
    return 1;
#endif
}

CExoDeviceBuffer::CExoDeviceBuffer()
{
    m_pEntries = 0;
    m_nCount = 0;
    __builtin_memset(m_aReserved1, 0, sizeof(m_aReserved1));
}

CExoDeviceBuffer::~CExoDeviceBuffer()
{
    if (m_pEntries) {
        delete[] m_pEntries;
        m_pEntries = 0;
    }
}
