#pragma once

class CExoString;
class CClientExoApp;
class CServerExoApp;
class CObjectTableManager;
struct CSWReentrantServerStats;

class CAppManager {
public:
    // The shared scratch buffer m_pLargeTempBuffer points at.
    enum {
        LARGE_TEMP_BUFFER_SIZE = 256 * 1024,
    };

    CAppManager();
    ~CAppManager();

    void AllocLargeTempBuffer();
    void FreeLargeTempBuffer();
    // The shared scratch buffer, allocated on first use.
    unsigned char* GetLargeTempBuffer()
    {
        if (m_pLargeTempBuffer == 0)
            AllocLargeTempBuffer();
        return m_pLargeTempBuffer;
    }
    CServerExoApp* GetServerExoApp() { return m_pServerExoApp; }
    CClientExoApp* GetClientExoApp() { return m_pClientExoApp; }
    CObjectTableManager* GetObjectTableManager(unsigned int type);
    void CreateServer(int flag);
    void DestroyServer();
    void TakeScreenShot(const CExoString& fileName);
    void DoSaveGameScreenShot(const CExoString& name);
    void ShowServerMem();

    unsigned char*       m_pLargeTempBuffer;
    CClientExoApp*       m_pClientExoApp;
    CServerExoApp*       m_pServerExoApp;
    CObjectTableManager* m_pObjectTableManager1;
    CObjectTableManager* m_pObjectTableManager2;
    CSWReentrantServerStats*  m_pLoadGameErrorInfo;
    int                  m_appId;
    // The pause state cached across a focus loss, so the window can be unpaused back to it.
    int                  m_nPauseStateOnDeactivate;
};

extern CAppManager* g_pAppManager;

#include "port/win32api.h"
extern void SetWindowTitle();
#if KOTOR1
extern void AurSaveGameSnapshot(char* path, int value, bool flag, bool bSquare);
#else
extern void AurSaveGameSnapshot(char* path, int value, bool flag);
#endif

// The save/load progress and error record the app manager and the server share.

#include "exostring.h"
#include "k2stdint.h"

struct CSWReentrantServerStats {
    // m_nStallEvent: the long operation the load bar is stalled on, as the StartStallEvent message
    // carries it to the client.
    enum StallEvent {
        STALL_EVENT_NONE        = 0,
        STALL_EVENT_LOAD_MODULE = 1,
        STALL_EVENT_SAVE_GAME   = 2,
        STALL_EVENT_LOAD_SAVE   = 3,
    };
#ifdef K2_FIX_ENGINE_BUGS
    // m_errorCode of a load refused for lack of disk space; the engine's own codes are 1, 4 and 5.
    enum { LOAD_ERROR_DISK_FULL = 6 };
#endif

    CSWReentrantServerStats() {
        m_flag = 0;
        m_nStallEvent = 0;
        m_loadBar.m_total = 0;
        m_loadBar.m_progress = 0;
        m_bStallFirstFrame = 0;
        m_bStallFinished = 0;
    }

    void StartStallEvent(unsigned int nEvent) {
        m_flag = 1;
        m_nStallEvent = nEvent;
        m_bStallFirstFrame = 1;
        m_errorCode = 0;
    }

    int          m_flag;
    int          m_nStallEvent;
    struct { int m_total; int m_progress; } m_loadBar;
    int          m_bStallFirstFrame;
    int          m_bStallFinished;
    CExoString   m_saveDirectory;
    CExoString   m_saveGameName;
    CExoString   m_sCopyDstPath;
    int          m_nResType;     // the resource type of the save being loaded (0xbc1, 0x809, ...)
    char         _pad4c[0x50-0x4c];
    unsigned int m_errorCode;
};
