#include "nwcprojectile.h"
#include "nwscriptconst.h"
#include "appmanager.h"
#include "clientexoapp.h"
#include "worldtimer.h"
#include "gameobjectarray.h"
#include "clientaimaster.h"
#include "nwsrules.h"
#include "nwspell.h"
#include "AURORA/aurmodel.h"
#include "nwcanimbase.h"
#include "nwcanimbaseprojectile.h"
#include "nwcplaceable.h"
#include "nwcdoor.h"
#include "nwcmodule.h"
#include "nwcarea.h"
#include "aurscene.h"
#include "aurcamera.h"
#include "nwcitem.h"
#include "nwitem.h"
#include "nwccreature.h"
#include "nwscreature.h"
#include "twodimarrays.h"
#include "twodimarray.h"
#include "exosound.h"
#include "swguiexamine.h"
#include <cstdio>
#include <cstdlib>
#include "serveranimation.h"
#include "soundprioritygroup.h"
#include "exostringinline.h"

#if KOTOR1  // K1: model files are SDL_RWops streams
struct SDL_RWops;
CAurObject* NewCAurObject(char* pszResRef, char* pszParam2, SDL_RWops* pFile, SDL_RWops* pAux);
#else
CAurObject* NewCAurObject(char* pszResRef, char* pszParam2, FILE* pFile, FILE* pAux);
#endif


const int CSWCProjectile::NUM_IMPACT_SOUNDS = 2;
const int CSWCProjectile::NUM_SHOT_SOUNDS = 2;


// Play3DOneShotSound's volume byte at full volume (0 keeps the sound's own).
enum {
    ONE_SHOT_VOLUME_FULL = 0xff,
};

// How close to arrival (in milliseconds) a parried or deflected bolt makes its target flinch.
enum {
    FLINCH_LEAD_MS = 111,
};

CSWCProjectile::CSWCProjectile()
    : CSWCObject(CGameObject::OBJECT_TYPE_PROJECTILE)
{
    unsigned int nDay, nTod;
    g_pAppManager->m_pClientExoApp->GetWorldTimer()->GetWorldTime(&nDay, &nTod);
    m_nLastAIUpdateDay = nDay;
    m_nLastAIUpdateTod = nTod;

    m_position = Vector(0.0f, 0.0f, 0.0f);
    m_desiredPosition = Vector(0.0f, 0.0f, 0.0f);
    m_bUpdateEnabled = 1;
    m_bFaceCameraOnArrival = 0;
    m_nProjectileType = 0;
    m_bFlightSoundStarted = 0;
    m_bArrived = 0;
    m_vAcceleration = Vector(0.0f, 0.0f, 0.0f);
    m_vVelocity = Vector(0.0f, 0.0f, 0.0f);
    m_bStickToTarget = 1;
    m_nImpactLingerMs = 1;
    m_pSoundSource = 0;
    m_desiredPosTimer = 0;
    m_desiredPosTimer2 = 0;

    g_pAppManager->m_pClientExoApp->GetGameObjectArray()->AddInternalObject(m_objectId, this, 0);
    g_pAppManager->m_pClientExoApp->GetClientAIMaster()->AddObject(this);

    m_nProjectileSpellId = 0;
    m_bSpawnCombatVisualOnImpact = 0;
    m_spawnCombatVisualId = 0;
    m_nImpactMode = 0;
    m_vPreviousPosition = Vector(0.0f, 0.0f, 0.0f);
    m_spawnCombatVisualParam = 0;
    m_bSpiralCounterClockwise = 0;
    m_nProjOrientation = 0;
    m_pCurrentBehavior = 0;
    m_pRootReference = 0;
    m_sTargetPart = "impact";
    m_bTargetFlinched = 0;
    m_nReserved1 = 0;
    m_pMuzzleFlash = 0;
    m_nDeflectFlightTime = 0;
    m_fShieldRadius = 0.0f;
    m_oidTarget = OBJECT_INVALID;
    m_sourceObjectId = OBJECT_INVALID;
}

CSWCProjectile::~CSWCProjectile()
{
    g_pAppManager->m_pClientExoApp->GetGameObjectArray()->Delete(m_objectId);
    ClearBehaviorList();
    UnloadModel();
}

void CSWCProjectile::ClearBehaviorList()
{
    while (m_behaviorList.m_pInternal->m_pHead != 0) {
        CProjectileBehavior* pBehavior = m_behaviorList.RemoveHead();
        if (pBehavior != 0)
            delete pBehavior;
    }
}

int CSWCProjectile::SetAnimation(unsigned short nAnim)
{
    if (m_pModel == 0)
        return 0;
    if (m_pModel->SetAnimation(nAnim, 1.0f, 0, 0.0f) == 0)
        return 0;
    m_currentAnimation = nAnim;
    return 1;
}

void CSWCProjectile::SetDesiredPositionTimer(int timer)
{
    m_desiredPosTimer = timer;
    m_desiredPosTimer2 = timer;
}

void CSWCProjectile::SetSpawnCombatVisualOnImpact(unsigned char bSpawn, int visualId, short param)
{
    m_bSpawnCombatVisualOnImpact = bSpawn;
    m_spawnCombatVisualId = visualId;
    m_spawnCombatVisualParam = param;
}

CSWCProjectile* CSWCProjectile::AsSWCProjectile() { return this; }


#if !KOTOR1  // K2's SetProjectileType calls this builder; K1's inlines it
__attribute__((noinline))
#endif
void CSWCProjectile::SetBehaviorListHoming()
{
    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_HOMING;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

#if !KOTOR1  // K2's SetProjectileType calls this builder; K1's inlines it
__attribute__((noinline))
#endif
void CSWCProjectile::SetBehaviorListBallistic()
{
    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

#if !KOTOR1  // K2's SetProjectileType calls this builder; K1's inlines it
__attribute__((noinline))
#endif
void CSWCProjectile::SetBehaviorListBurstUp()
{
    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_BURST_UP;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

#if !KOTOR1  // K2's SetProjectileType calls this builder; K1's inlines it
__attribute__((noinline))
#endif
void CSWCProjectile::SetBehaviorListBurst()
{
    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_BURST;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

#if !KOTOR1  // K2's SetProjectileType calls this builder; K1's inlines it
__attribute__((noinline))
#endif
void CSWCProjectile::SetBehaviorListAccelerating()
{
    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_ACCELERATING;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

#if !KOTOR1  // K2's SetProjectileType calls this builder; K1's inlines it
__attribute__((noinline))
#endif
void CSWCProjectile::SetBehaviorListLinkedBurstUp()
{
    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_LINKED_BURST;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

#if !KOTOR1  // K2's SetProjectileType calls this builder; K1's inlines it
__attribute__((noinline))
#endif
void CSWCProjectile::SetBehaviorListLinked()
{
    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_LINKED;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = Vector(0.0f, 0.0f, 0.0f);
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

void CSWCProjectile::SetBehaviorListBounce()
{
    CHitInfo hitInfo(0, ~CHitInfo::kMaterialTrigger, 0);
    Vector vHit;
    Vector avPoints[3];
    Vector vEnd;
    Vector vStart;
    Vector vDirection = m_desiredPosition - m_position;
    hitInfo.m_bSkipObjects = 1;
    CSWCArea* pArea = g_pAppManager->m_pClientExoApp->GetModule()->m_pArea;
    CAurScene* pScene = pArea->m_pScene;
    unsigned char nCount = 3;
    avPoints[2] = m_desiredPosition;
    unsigned int anTimers[3];
    unsigned int nTimer K2_UNSET;
    float fT1 = 0.25f;
    do {
        fT1 -= 0.05f;
        avPoints[1] = m_desiredPosition - fT1 * vDirection;
        anTimers[1] = static_cast<unsigned int>((1.0f - fT1) * static_cast<float>(m_desiredPosTimer2));
        vStart = avPoints[1];
        vEnd = avPoints[1];
        vStart.z = 1000.0f;
        vEnd.z = -1000.0f;
        if (pScene->HitCheck(vStart, vEnd, &vHit, &hitInfo))
            avPoints[1].z = vHit.z;
        else
            avPoints[1].z = (m_desiredPosition.z + m_position.z) * 0.5f;
        if (!(fT1 > 1e-5f))
            break;
    } while (avPoints[2].z - avPoints[1].z >= 1.0f);
    if (fT1 > 1e-5f) {
        float fT2 = 0.55f;
        do {
            fT2 -= 0.05f;
            avPoints[0] = m_desiredPosition - fT2 * vDirection;
            anTimers[0] = static_cast<unsigned int>((1.0f - fT2) * static_cast<float>(m_desiredPosTimer2));
            vStart = avPoints[0];
            vEnd = avPoints[0];
            vStart.z = 1000.0f;
            vEnd.z = -1000.0f;
            if (pScene->HitCheck(vStart, vEnd, &vHit, &hitInfo))
                avPoints[0].z = vHit.z;
            else
                avPoints[0].z = (m_desiredPosition.z + m_position.z) * 0.5f;
        } while (fT2 > fT1 && avPoints[1].z - avPoints[0].z >= 0.5f);
        Vector vSecond = avPoints[0] - avPoints[1];
        Vector vFirst = avPoints[1] - avPoints[2];
        if (dot(vSecond, vSecond) < dot(vFirst, vFirst))
            fT2 = fT1;
        nTimer = m_desiredPosTimer2;
        if (fT2 <= fT1) {
            nCount = 2;
            avPoints[0] = avPoints[1];
            avPoints[1] = m_desiredPosition;
        }
    } else {
        anTimers[1] = 0;
        nCount = 1;
        avPoints[0] = m_desiredPosition;
    }
    if (nCount == 1) {
        anTimers[0] = m_desiredPosTimer2;
    } else if (nCount == 3) {
        anTimers[2] = 2 * nTimer / 10;
        anTimers[1] = 3 * nTimer / 10;
        anTimers[0] = nTimer - anTimers[2] - anTimers[1];
    } else {
        anTimers[1] = 3 * nTimer / 10;
        anTimers[0] = nTimer - anTimers[1];
    }
    for (unsigned char i = 0; i < nCount; ++i) {
        CProjectileBehavior* pBehavior = new CProjectileBehavior;
        pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
        pBehavior->m_vStart = avPoints[i];
        pBehavior->m_vEnd = m_desiredPosition;
        pBehavior->m_nSpawnCount = 0;
        pBehavior->m_nTimer = anTimers[i];
        pBehavior->m_nHandoffTimer = 0;
        pBehavior->m_oidTarget = CGameObjectArray::INVALIDOBJID;
        pBehavior->m_nSubProjectileType = 0;
        pBehavior->m_fRate = -1.0f;
        m_behaviorList.AddTail(pBehavior);
    }
}

void CSWCProjectile::SetBehaviorListHighBallistic()
{
    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_HOMING;
    pBehavior->m_vStart = m_position;
    pBehavior->m_vStart.z += 30.0f;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2 >> 1;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = CGameObjectArray::INVALIDOBJID;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);

    pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_HIGH_ARC;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vStart.z += 30.0f;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = 0;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);

    pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_HOMING;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2 - (m_desiredPosTimer2 >> 1);
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

void CSWCProjectile::SetBehaviorListTest()
{
    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = m_desiredPosition;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = m_desiredPosTimer2 * 6 / 10;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);

    pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_BURST_UP;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = m_desiredPosition;
    pBehavior->m_nSpawnCount = 3;
    pBehavior->m_nTimer = m_desiredPosTimer2 * 6 / 10;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 9;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

#include "port/crtapi.h"
#include "port/libcbase.h"
#include "port/libcmath.h"
void CSWCProjectile::SetBehaviorListDoubleBallistic()
{
    Vector vHit;
    CHitInfo hitInfo(0, ~CHitInfo::kMaterialTrigger, 0);

    Vector vAim;
    if (m_oidTarget != CGameObjectArray::INVALIDOBJID &&
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) != 0)
        vAim = Vector(0.0f, 0.0f, 0.0f);
    else
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior;
    CAurScene* pScene = g_pAppManager->m_pClientExoApp->GetModule()->m_pArea->m_pScene;

    pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);

    hitInfo.m_bSkipObjects = 1;

    // The facing is read once, before rand; the sign test below reuses it.
    float fFaceX = m_orientation.x, fFaceY = m_orientation.y;
    float fAngle;
    float fSin, fCos;
    Vector vDir;
    Vector vScatter;
    float fSpeed;
    int nDuration;
    fAngle = atanf(fFaceY / fFaceX) +
             static_cast<float>(rand_wincompatible() % 1570) / 1000.0f + 0.7853982f;
    fAngle = fAngle > 2.3561945f ? 2.3561945f : fAngle;

    fSin = sinf(fAngle);
    fCos = cosf(fAngle);

    vDir = Vector(fCos, fSin, 0.0f);
    if (fFaceX > 0.0f)
        vDir = Vector(-fCos, -fSin, 0.0f);

    vScatter = Vector(vDir.x * 3.0f + m_desiredPosition.x, vDir.y * 3.0f + m_desiredPosition.y, 0.0f);
    if (pScene != 0) {
        Vector vFrom(vScatter.x, vScatter.y, 1000.0f);
        Vector vTo(vScatter.x, vScatter.y, -1000.0f);
        if (pScene->HitCheck(vFrom, vTo, &vHit, &hitInfo))
            vScatter.z = vHit.z;
    }

    fSpeed = magnitude(m_position - m_desiredPosition) / static_cast<unsigned int>(m_desiredPosTimer2) / 2.5f;
    nDuration = static_cast<int>(magnitude(m_desiredPosition - vScatter) / fSpeed);
    pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
    pBehavior->m_vStart = vScatter;
    pBehavior->m_vEnd = vScatter;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = nDuration;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = OBJECT_INVALID;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

void CSWCProjectile::SetBehaviorListTripleBallistic(int nCount)
{
    K2_UNUSED(nCount);
    CAurScene* pScene = g_pAppManager->m_pClientExoApp->GetModule()->m_pArea->m_pScene;
    int nId1 = -1;
    int nId2 = -1;
    int nId3 = -1;
    int nId4 = -1;
    Vector vHit;
    CHitInfo hitInfo(0, ~CHitInfo::kMaterialTrigger, 0);
    int bValid = 1;

    Vector vAim;
    if (m_oidTarget == CGameObjectArray::INVALIDOBJID) {
        vAim = m_desiredPosition;
    } else {
        CGameObject* pTarget = g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget);
        if (pTarget != 0)
            vAim = Vector();
        else
            vAim = m_desiredPosition;
    }

    Vector vPoint1 = 0.8f * (vAim - m_position) + m_position;
    int nDuration1 = static_cast<int>(static_cast<int64_t>(0.6f * static_cast<float>(m_desiredPosTimer2)));
    Vector vPoint2 = 0.9f * (vAim - m_position) + m_position;
    int nDuration2 = static_cast<int>(static_cast<int64_t>(0.2f * static_cast<float>(m_desiredPosTimer2)));
    Vector vPoint3 = 0.95f * (vAim - m_position) + m_position;
    int nDuration3 = static_cast<int>(static_cast<int64_t>(0.1f * static_cast<float>(m_desiredPosTimer2)));
    Vector vPoint4(vAim.x, vAim.y, vAim.z);

    if (pScene != 0)
    {
        Vector vRayEnd = vPoint1;
        Vector vRayStart = vPoint1;
        vRayStart.z = 1000.0f;
        vRayEnd.z = -1000.0f;
        hitInfo.m_bSkipObjects = 1;
        if (pScene->HitCheck(vRayStart, vRayEnd, &vHit, &hitInfo))
        {
            vPoint1.z = vHit.z;
            nId1 = hitInfo.m_nHitMaterialBit;
        }
        else
        {
            vPoint1.z = 0.0f;
            bValid = 0;
        }
        vRayEnd = vPoint2;
        vRayStart = vPoint2;
        vRayStart.z = 1000.0f;
        vRayEnd.z = -1000.0f;
        if (pScene->HitCheck(vRayStart, vRayEnd, &vHit, &hitInfo))
        {
            vPoint2.z = vHit.z;
            nId2 = hitInfo.m_nHitMaterialBit;
        }
        else
        {
            vPoint2.z = 0.0f;
            bValid = 0;
        }
        vRayEnd = vPoint3;
        vRayStart = vPoint3;
        vRayStart.z = 1000.0f;
        vRayEnd.z = -1000.0f;
        if (pScene->HitCheck(vRayStart, vRayEnd, &vHit, &hitInfo))
        {
            vPoint3.z = vHit.z;
            nId3 = hitInfo.m_nHitMaterialBit;
        }
        else
        {
            vPoint3.z = 0.0f;
            bValid = 0;
        }
        vRayEnd = vPoint4;
        vRayStart = vPoint4;
        vRayStart.z = 1000.0f;
        vRayEnd.z = -1000.0f;
        if (pScene->HitCheck(vRayStart, vRayEnd, &vHit, &hitInfo))
        {
            vPoint4.z = vHit.z;
            nId4 = hitInfo.m_nHitMaterialBit;
        }
        else
        {
            bValid = 0;
        }
    }
    else
    {
        bValid = 0;
    }

    CProjectileBehavior* pBehavior;
    if (bValid)
    {
        pBehavior = new CProjectileBehavior;
        pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
        pBehavior->m_vStart = vPoint1;
        pBehavior->m_vEnd = vPoint1;
        pBehavior->m_nSpawnCount = 0;
        pBehavior->m_nTimer = nDuration1;
        pBehavior->m_nHandoffTimer = 0;
        pBehavior->m_oidTarget = m_oidTarget;
        pBehavior->m_nSubProjectileType = 0;
        pBehavior->m_fRate = -1.0f;
        pBehavior->m_nGrenadeSoundRow = nId1;
        m_behaviorList.AddTail(pBehavior);

        magnitude(m_position - m_desiredPosition);
        magnitude(vPoint1 - vPoint2);

        pBehavior = new CProjectileBehavior;
        pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
        pBehavior->m_vStart = vPoint2;
        pBehavior->m_vEnd = vPoint2;
        pBehavior->m_nSpawnCount = 0;
        pBehavior->m_nTimer = nDuration2;
        pBehavior->m_nHandoffTimer = 0;
        pBehavior->m_oidTarget = OBJECT_INVALID;
        pBehavior->m_nSubProjectileType = 0;
        pBehavior->m_fRate = -1.0f;
        pBehavior->m_nGrenadeSoundRow = nId2;
        m_behaviorList.AddTail(pBehavior);

        magnitude(m_position - m_desiredPosition);
        magnitude(vPoint2 - vPoint3);

        pBehavior = new CProjectileBehavior;
        pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
        pBehavior->m_vStart = vPoint3;
        pBehavior->m_vEnd = vPoint3;
        pBehavior->m_nSpawnCount = 0;
        pBehavior->m_nTimer = nDuration3;
        pBehavior->m_nHandoffTimer = 0;
        pBehavior->m_oidTarget = OBJECT_INVALID;
        pBehavior->m_nSubProjectileType = 0;
        pBehavior->m_fRate = -1.0f;
        pBehavior->m_nGrenadeSoundRow = nId3;
        m_behaviorList.AddTail(pBehavior);

        magnitude(m_position - m_desiredPosition);
        magnitude(vPoint2 - vPoint3);

        pBehavior = new CProjectileBehavior;
        pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
        pBehavior->m_vStart = vPoint4;
        pBehavior->m_vEnd = vPoint4;
        pBehavior->m_nSpawnCount = 0;
        pBehavior->m_nTimer = nDuration3;
        pBehavior->m_nHandoffTimer = 0;
        pBehavior->m_oidTarget = OBJECT_INVALID;
        pBehavior->m_nSubProjectileType = 0;
        pBehavior->m_fRate = -1.0f;
        pBehavior->m_nGrenadeSoundRow = nId4;
        m_behaviorList.AddTail(pBehavior);
    }
    else
    {
        magnitude(m_position - m_desiredPosition);
        magnitude(m_position - vAim);

        pBehavior = new CProjectileBehavior;
        pBehavior->m_nKind = CProjectileBehavior::KIND_BALLISTIC;
        pBehavior->m_vStart = vAim;
        pBehavior->m_vEnd = vAim;
        pBehavior->m_nSpawnCount = 0;
        pBehavior->m_nTimer = m_desiredPosTimer2;
        pBehavior->m_nHandoffTimer = 0;
        pBehavior->m_oidTarget = OBJECT_INVALID;
        pBehavior->m_nSubProjectileType = 0;
        pBehavior->m_fRate = -1.0f;
        m_behaviorList.AddTail(pBehavior);
    }
}

void CSWCProjectile::SetBehaviorListParried()
{
    Vector vAim(0.0f, 0.0f, 0.0f);
    if (m_oidTarget == CGameObjectArray::INVALIDOBJID ||
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) == 0)
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior();
    pBehavior->m_nKind = CProjectileBehavior::KIND_HOMING;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_nSubProjectileType = 1;
    pBehavior->m_fRate = 0.0f;
    m_behaviorList.AddTail(pBehavior);

    pBehavior = new CProjectileBehavior();
    pBehavior->m_nKind = CProjectileBehavior::KIND_HOMING;
    pBehavior->m_oidTarget = OBJECT_INVALID;
    pBehavior->m_vStart = m_vImpactPosition;
    pBehavior->m_vEnd = m_vImpactPosition;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_nDeflectFlightTime;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_nSubProjectileType = 1;
    pBehavior->m_fRate = 0.0f;
    m_behaviorList.AddTail(pBehavior);
}

void CSWCProjectile::SetBehaviorListDeflected()
{
    Vector vAim(0.0f, 0.0f, 0.0f);
    if (m_oidTarget == CGameObjectArray::INVALIDOBJID ||
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) == 0)
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior();
    pBehavior->m_nKind = CProjectileBehavior::KIND_HOMING;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_nSubProjectileType = 1;
    pBehavior->m_fRate = 0.0f;
    m_behaviorList.AddTail(pBehavior);

    pBehavior = new CProjectileBehavior();
    pBehavior->m_nKind = CProjectileBehavior::KIND_HOMING;
    pBehavior->m_oidTarget = m_sourceObjectId;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_nSubProjectileType = 1;
    pBehavior->m_fRate = 0.0f;
    m_behaviorList.AddTail(pBehavior);
}

void CSWCProjectile::SetBehaviorListReflected()
{
    Vector vAim(0.0f, 0.0f, 0.0f);
    if (m_oidTarget == CGameObjectArray::INVALIDOBJID ||
        g_pAppManager->m_pClientExoApp->GetGameObject(m_oidTarget) == 0)
        vAim = m_desiredPosition;

    CProjectileBehavior* pBehavior = new CProjectileBehavior();
    pBehavior->m_nKind = CProjectileBehavior::KIND_HOMING;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_vStart = vAim;
    pBehavior->m_vEnd = vAim;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nSubProjectileType = 1;
    pBehavior->m_nTimer = m_desiredPosTimer2;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_fRate = m_fShieldRadius;
    m_behaviorList.AddTail(pBehavior);

    pBehavior = new CProjectileBehavior();
    pBehavior->m_nKind = CProjectileBehavior::KIND_HOMING;
    pBehavior->m_oidTarget = OBJECT_INVALID;
    pBehavior->m_vStart = m_vImpactPosition;
    pBehavior->m_vEnd = m_vImpactPosition;
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nSubProjectileType = 1;
    pBehavior->m_nTimer = m_nDeflectFlightTime;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_fRate = 0.0f;
    m_behaviorList.AddTail(pBehavior);
}

#include "port/crtapi.h"
void CSWCProjectile::SetBehaviorListSpiral()
{
    Vector vPitch;
    Vector vDelta = m_desiredPosition - m_position;
    m_bSpiralCounterClockwise = static_cast<unsigned char>(rand_wincompatible() % 2);
    if (m_bSpiralCounterClockwise != 0) {
        vPitch.x = -vDelta.y;
        vPitch.y = vDelta.x;
    } else {
        vPitch.x = vDelta.y;
        vPitch.y = -vDelta.x;
    }
    vPitch.z = 0.0f;
    if (vPitch.x * vPitch.x + vPitch.y * vPitch.y + vPitch.z * vPitch.z <= 1.0e-5f)
        vPitch = Vector(0.0f, 1.0f, 0.0f);
    vPitch = normalize(vPitch) * 2.0f;
    if (m_oidTarget == CGameObjectArray::INVALIDOBJID) {
        vPitch = vPitch + m_desiredPosition;
        vPitch.z = m_position.z;
    }

    CProjectileBehavior* pBehavior;
    if (m_desiredPosTimer2 - 2500 != 0) {
        pBehavior = new CProjectileBehavior;
        pBehavior->m_nKind = CProjectileBehavior::KIND_SPIRAL;
        pBehavior->m_vStart = vPitch;
        if (m_oidTarget == CGameObjectArray::INVALIDOBJID)
            pBehavior->m_vEnd = m_desiredPosition;
        else
            pBehavior->m_vEnd = Vector(0.0f, 0.0f, 0.0f);
        pBehavior->m_nSpawnCount = 0;
        pBehavior->m_nTimer = m_desiredPosTimer2 - 2500;
        pBehavior->m_nHandoffTimer = 0;
        pBehavior->m_oidTarget = m_oidTarget;
        pBehavior->m_nSubProjectileType = 0;
        pBehavior->m_fRate = 2.0f;
        m_behaviorList.AddTail(pBehavior);
    } else if (m_oidTarget == CGameObjectArray::INVALIDOBJID) {
        SetPosition(vPitch);
    } else {
        CGameObject* pTarget;
        if (g_pAppManager->m_pClientExoApp->GetGameObjectArray()->GetGameObject(
                m_oidTarget, &pTarget) == CGameObjectArray::SUCCESS) {
            Vector vPos = static_cast<CSWCObject*>(pTarget)->m_position + vPitch;
            vPos.z = m_position.z;
            SetPosition(vPos);
        }
    }

    pBehavior = new CProjectileBehavior;
    pBehavior->m_nKind = CProjectileBehavior::KIND_SPIRAL_TAIL;
    if (m_oidTarget == CGameObjectArray::INVALIDOBJID) {
        pBehavior->m_vStart = m_desiredPosition;
        pBehavior->m_vEnd = m_desiredPosition;
    } else {
        pBehavior->m_vStart = Vector(0.0f, 0.0f, 0.0f);
        pBehavior->m_vEnd = Vector(0.0f, 0.0f, 0.0f);
    }
    pBehavior->m_nSpawnCount = 0;
    pBehavior->m_nTimer = 2500;
    pBehavior->m_nHandoffTimer = 0;
    pBehavior->m_oidTarget = m_oidTarget;
    pBehavior->m_nSubProjectileType = 0;
    pBehavior->m_fRate = -1.0f;
    m_behaviorList.AddTail(pBehavior);
}

void CSWCProjectile::UnloadModel()
{
    if (m_pRootReference != 0) {
        m_pRootReference->AttachToObject(0, 0, 0);
        m_pRootReference->AttachToScene(0);
        delete m_pRootReference;
        m_pRootReference = 0;
    }

    if (m_pModel != 0) {
        delete m_pMuzzleFlash;
        m_pMuzzleFlash = 0;
        m_pModel->UnloadModel();
        delete m_pModel;
        m_pModel = 0;
    }
}

void CSWCProjectile::UnloadModel(unsigned char which)
{
    if (m_pRootReference != 0) {
        m_pRootReference->AttachToObject(0, 0, 0);
        m_pRootReference->AttachToScene(0);
        delete m_pRootReference;
        m_pRootReference = 0;
    }

    if (m_pModel != 0)
        m_pModel->UnloadModel(which);
}

void CSWCProjectile::SetProjectileSpellId(unsigned int spellId)
{
    CSWSpell* pSpell = g_pRules->GetSpell(spellId);
    if (spellId == SPELL_ID_COW || pSpell != 0) {
        m_nProjectileSpellId = spellId;
        if (spellId == SPELL_ID_COW) {
            m_impactSound = const_cast<char*>("c_cow_dead");
        } else {
            m_soundResRef = pSpell->m_projSoundResRef;
            m_impactSound = pSpell->m_projSoundResRef;
            m_bFaceCameraOnArrival = 0;
            m_nProjOrientation = pSpell->m_nProjOrientation;
        }
    }
}

int CSWCProjectile::LoadModel(const CResRef& r, unsigned char which, unsigned char b)
{
    K2_UNUSED(b);
    if (m_pModel == 0)
        m_pModel = new CSWCAnimBaseProjectile();

    if (!m_pModel->LoadModel(r, which))
        return 0;

    Gob* pModelObject = m_pModel->GetModel(which);
    pModelObject->SetExternalData(this);
    pModelObject->SetExternalDataType(CGameObject::OBJECT_TYPE_PROJECTILE);
    m_pModel->TurnOffShadows();
    return 1;
}

void CSWCProjectile::CreateMuzzleFlash(const CExoString& sModel, CAurObject* pAttachTo,
                                      const CExoString& sPart)
{
    if (sModel.IsEmpty() || pAttachTo == 0)
        return;

    m_pMuzzleFlash = NewCAurObject(sModel.CStr(), const_cast<char*>("muzzleflash"), 0, 0);
    m_pMuzzleFlash->AttachToObject(pAttachTo, sPart.CStr(), 3);
    m_pMuzzleFlash->PlayAnimation(const_cast<char*>("impact"), 1.0f, 1, 0.0f);
}

void CSWCProjectile::SetProjectileType(unsigned int nType)
{
    m_nProjectileType = nType;

    if (m_oidTarget != CGameObjectArray::INVALIDOBJID) {
        CGameObject* pTarget;
        if (g_pAppManager->m_pClientExoApp->GetGameObjectArray()->GetGameObject(
                m_oidTarget, &pTarget) == CGameObjectArray::SUCCESS) {
            CSWCObject* pTargetObject = static_cast<CSWCObject*>(pTarget);
            m_desiredPosition = pTargetObject->m_position;
        }
    }

    ClearBehaviorList();

    switch (nType) {
    case PROJECTILE_TYPE_HOMING: SetBehaviorListHoming(); break;
    case PROJECTILE_TYPE_BALLISTIC: SetBehaviorListBallistic(); break;
    case PROJECTILE_TYPE_HIGH_BALLISTIC: SetBehaviorListHighBallistic(); break;
    case PROJECTILE_TYPE_BURST_UP: SetBehaviorListBurstUp(); break;
    case PROJECTILE_TYPE_BURST: SetBehaviorListBurst(); break;
    case PROJECTILE_TYPE_ACCELERATING: SetBehaviorListAccelerating(); break;
    case PROJECTILE_TYPE_SPIRAL: SetBehaviorListSpiral(); break;
    case PROJECTILE_TYPE_LINKED: SetBehaviorListLinked(); break;
    case PROJECTILE_TYPE_BOUNCE: SetBehaviorListBounce(); break;
    case PROJECTILE_TYPE_LINKED_BURST_UP: SetBehaviorListLinkedBurstUp(); break;
    case PROJECTILE_TYPE_TEST: SetBehaviorListTest(); break;
    case PROJECTILE_TYPE_GRENADE: SetBehaviorListTripleBallistic(1); break;
    case PROJECTILE_TYPE_TRIPLE_BALLISTIC: SetBehaviorListTripleBallistic(0); break;
    case PROJECTILE_TYPE_DOUBLE_BALLISTIC: SetBehaviorListDoubleBallistic(); break;
    case PROJECTILE_TYPE_PARRIED: SetBehaviorListParried(); break;
    case PROJECTILE_TYPE_DEFLECTED: SetBehaviorListDeflected(); break;
    case PROJECTILE_TYPE_REFLECTED: SetBehaviorListReflected(); break;
    default: return;
    }

    m_pCurrentBehavior = m_behaviorList.RemoveHead();
    SetDesiredPositionTimer(m_pCurrentBehavior->m_nTimer);
    m_desiredPosition = m_pCurrentBehavior->m_vStart;
    SetProjectileVelAndAccel(m_orientation);
}

void CSWCProjectile::SetDesiredTargetObject(unsigned long long targetId, const CExoString& sPart)
{
    CGameObject* pTarget = g_pAppManager->m_pClientExoApp->GetGameObject(targetId);
    CSWCPlaceable* pPlaceable = 0;
    CSWCDoor* pDoor = 0;
    if (pTarget == 0) {
        m_oidTarget = CGameObjectArray::INVALIDOBJID;
    } else {
        pPlaceable = pTarget->AsSWCPlaceable();
        pDoor = pTarget->AsSWCDoor();
    }
    if (pPlaceable != 0) {
        m_sTargetPart = pPlaceable->m_sModelName + CExoString("_impact");
    } else if (pDoor != 0) {
        m_sTargetPart = pDoor->m_sModelName + CExoString("impc");
    } else if (sPart == "") {
        m_sTargetPart = const_cast<char*>("impact");
    } else {
        m_sTargetPart = sPart;
    }
    m_oidTarget = targetId;
}


void CSWCProjectile::SetProjectileVelAndAccel(const Vector& v)
{
    static int bWentLeft;
    float fAngle;
    float fRandomAngle;
    Vector vDir;
    Vector vSpread;
    Vector vAim;
    CGameObject* pLinkedTarget;
    if (m_pCurrentBehavior == 0)
        return;

    if (m_oidTarget != OBJECT_INVALID) {
        CGameObjectArray* pArray = g_pAppManager->m_pClientExoApp->GetGameObjectArray();
        CGameObject* pObject;
        uint64_t oidTarget = m_oidTarget;
        if (pArray->GetGameObject(oidTarget, &pObject) == CGameObjectArray::SUCCESS &&
            pObject->m_objectType > CGameObject::OBJECT_TYPE_AREA) {
            Vector vPart;
            Quaternion q;
            CSWCObject* pTarget = static_cast<CSWCObject*>(pObject);
            if (pTarget->GetModel(ANIM_MODEL_BODY, 1) != 0) {
                if (!pTarget->GetModel(ANIM_MODEL_BODY, 1)->GetPartPosition(m_sTargetPart.CStr(), &vPart, &q)) {
                    vPart = pTarget->m_position;
                    vPart.z += 1.25f;
                }
                vAim = vPart + m_pCurrentBehavior->m_vStart;
            } else {
                vAim = m_desiredPosition;
            }
        }
    } else {
        vAim = m_pCurrentBehavior->m_vStart;
    }

    vDir = vAim - m_position;
    if (dot(vDir, vDir) <= 1.0e-5f) {
        m_vVelocity = Vector();
        m_vAcceleration = Vector();
        return;
    }

    float fTime = static_cast<float>(m_desiredPosTimer) / 1000.0f;
    Vector vOrient = v;

    switch (m_pCurrentBehavior->m_nKind) {
    case CProjectileBehavior::KIND_SPIRAL:
        vOrient.z = 0.0f;
        m_vAcceleration = normalize(vOrient) * 7.5f;
        m_vVelocity = (2.0f / fTime) * vDir - m_vAcceleration;
        m_vAcceleration.x = (m_vAcceleration.x * m_vAcceleration.x - m_vVelocity.x * m_vVelocity.x) / (2.0f * vDir.x);
        m_vAcceleration.y = (m_vAcceleration.y * m_vAcceleration.y - m_vVelocity.y * m_vVelocity.y) / (2.0f * vDir.y);
        break;
    case CProjectileBehavior::KIND_BALLISTIC:
        m_vAcceleration = Vector(0.0f, 0.0f, -9.81f);
        break;
    case CProjectileBehavior::KIND_BURST_UP: {
        vOrient = normalize(vOrient);
        fAngle = acosf(vOrient.x);
        if (vOrient.y < 0.0f)
            fAngle = 6.2831855f - fAngle;
        fRandomAngle = static_cast<float>(rand_wincompatible() % 900) / 10.0f;
        fRandomAngle *= 0.017453292f;
        if (bWentLeft)
            fRandomAngle = fAngle - fRandomAngle;
        else
            fRandomAngle = fRandomAngle + fAngle;
        vSpread.x = cosf(fRandomAngle);
        vSpread.y = sinf(fRandomAngle);
        vSpread.z = static_cast<float>(rand_wincompatible() % 100) / 100.0f;
        bWentLeft = !bWentLeft;
        m_vVelocity = normalize(vSpread) * (static_cast<float>(rand_wincompatible() % (abs(static_cast<int>(logf(magnitude(vDir)) * 5.0f)) + 1)) + 3.0f);
        m_vAcceleration = (1.0f / (fTime * fTime)) * (2.0f * (vDir - fTime * m_vVelocity));
        break;
    }
    case CProjectileBehavior::KIND_BURST: {
        vOrient = normalize(vOrient);
        fAngle = acosf(vOrient.x);
        if (vOrient.y < 0.0f)
            fAngle = 6.2831855f - fAngle;
        fRandomAngle = static_cast<float>(rand_wincompatible() % 900) / 10.0f;
        fRandomAngle *= 0.017453292f;
        if (bWentLeft)
            fRandomAngle = fAngle - fRandomAngle;
        else
            fRandomAngle = fRandomAngle + fAngle;
        vSpread.x = cosf(fRandomAngle);
        vSpread.y = sinf(fRandomAngle);
        if (rand_wincompatible() % 2)
            vSpread.z = static_cast<float>(rand_wincompatible() % 100) / 100.0f;
        else
            vSpread.z = static_cast<float>(rand_wincompatible() % 50) / -100.0f;
        bWentLeft = !bWentLeft;
        m_vVelocity = normalize(vSpread) * (static_cast<float>(rand_wincompatible() % (abs(static_cast<int>(logf(magnitude(vDir)) * 5.0f)) + 1)) + 3.0f);
        m_vAcceleration = (1.0f / (fTime * fTime)) * (2.0f * (vDir - fTime * m_vVelocity));
        break;
    }
    case CProjectileBehavior::KIND_ACCELERATING:
        m_vVelocity = Vector();
        m_vAcceleration = (1.0f / (fTime * fTime)) * (2.0f * (vDir - fTime * m_vVelocity));
        break;
    case CProjectileBehavior::KIND_HOMING:
        m_vAcceleration = Vector();
        break;
    case CProjectileBehavior::KIND_SPIRAL_TAIL:
        m_vAcceleration = Vector();
        break;
    case CProjectileBehavior::KIND_UNK0D:
        m_vAcceleration = Vector();
        break;
    case CProjectileBehavior::KIND_LINKED: {
        m_vVelocity = Vector();
        m_vAcceleration = Vector();
        Gob* pModel = GetModel(ANIM_MODEL_BODY, 1);
        if (pModel != 0) {
            CGameObjectArray* pArray = g_pAppManager->m_pClientExoApp->GetGameObjectArray();
            if (pArray != 0) {
                if (pArray->GetGameObject(m_oidTarget, &pLinkedTarget) == CGameObjectArray::SUCCESS) {
                    Vector vPart;
                    Quaternion q;
                    CSWCObject* pTarget = static_cast<CSWCObject*>(pLinkedTarget);
                    if (pTarget->GetModel(ANIM_MODEL_BODY, 1) != 0) {
                        if (pTarget->GetModel(ANIM_MODEL_BODY, 1)->GetPartPosition(m_sTargetPart.CStr(), &vPart, &q))
                            pModel->ReattachReference(static_cast<CAurObject*>(pTarget->GetModel(ANIM_MODEL_BODY, 1)), m_sTargetPart.CStr());
                        else
                            pModel->ReattachReference(static_cast<CAurObject*>(pTarget->GetModel(ANIM_MODEL_BODY, 1)), const_cast<char*>("root"));
                    }
                } else {
                    m_pRootReference = NewCAurObject(const_cast<char*>("ref"), const_cast<char*>("dummytarget"), 0, 0);
                    if (m_pRootReference != 0) {
                        m_pRootReference->SetPosition(m_pCurrentBehavior->m_vStart);
                        pModel->ReattachReference(static_cast<CAurObject*>(m_pRootReference), const_cast<char*>("root"));
                    }
                }
            }
        }
        break;
    }
    case CProjectileBehavior::KIND_LINKED_BURST: {
        vOrient = normalize(vOrient);
        fAngle = acosf(vOrient.x);
        if (vOrient.y < 0.0f)
            fAngle = 6.2831855f - fAngle;
        fRandomAngle = static_cast<float>(rand_wincompatible() % 900) / 10.0f;
        fRandomAngle *= 0.017453292f;
        if (bWentLeft)
            fRandomAngle = fAngle - fRandomAngle;
        else
            fRandomAngle = fRandomAngle + fAngle;
        vSpread.x = cosf(fRandomAngle);
        vSpread.y = sinf(fRandomAngle);
        vSpread.z = static_cast<float>(rand_wincompatible() % 100) / 100.0f;
        bWentLeft = !bWentLeft;
        m_vVelocity = normalize(vSpread) * (static_cast<float>(rand_wincompatible() % (abs(static_cast<int>(logf(magnitude(vDir)) * 5.0f)) + 1)) + 3.0f);
        m_vAcceleration = (1.0f / (fTime * fTime)) * (2.0f * (vDir - fTime * m_vVelocity));
        m_pRootReference = NewCAurObject(const_cast<char*>("ref"), const_cast<char*>(""), 0, 0);
        if (m_pRootReference != 0) {
            Gob* pModel = GetModel(ANIM_MODEL_BODY, 1);
            Vector vPos;
            vPos = pModel->GetPosition();
            m_pRootReference->SetPosition(vPos);
            vPos.z += 0.01f;
            pModel->SetPosition(vPos);
            m_pRootReference->SetOrientation(pModel->GetOrientation());
            m_pRootReference->AttachToScene(pModel->GetScene());
            pModel->ReattachReference(m_pRootReference, const_cast<char*>("root"));
        }
        break;
    }
    default:
        m_vVelocity = Vector();
        m_vAcceleration = Vector();
        break;
    }
}

void CSWCProjectile::MoveProjectileToPosition()
{
    Vector vAim;

    if (m_pCurrentBehavior == 0) {
        m_bArrived = 1;
        return;
    }

    if (m_pCurrentBehavior->m_oidTarget == CGameObjectArray::INVALIDOBJID) {
        m_desiredPosition = m_pCurrentBehavior->m_vStart;
    } else {
        Quaternion q;
        CGameObject* pTargetObject;
        if (g_pAppManager->m_pClientExoApp->GetGameObjectArray()->GetGameObject(
                m_pCurrentBehavior->m_oidTarget, &pTargetObject) == CGameObjectArray::SUCCESS) {
            CSWCObject* pTarget = static_cast<CSWCObject*>(pTargetObject);
            if (pTarget->GetModel(ANIM_MODEL_BODY, 1) == 0) {
                vAim = m_desiredPosition;
            } else if (pTarget->GetModel(ANIM_MODEL_BODY, 1)->GetPartPosition(m_sTargetPart.CStr(), &vAim,
                                                                  &q) == 0) {
                unsigned char bImpactTarget = m_nImpactMode;
                vAim = pTarget->m_position;
                vAim.z += 1.25f;
                if ((bImpactTarget & ~1) == 2)
                    vAim += m_orientation * -0.5f;
            }
            m_pCurrentBehavior->m_vEnd = vAim;
            m_desiredPosition = vAim + m_pCurrentBehavior->m_vStart;
        } else {
            m_desiredPosition = m_pCurrentBehavior->m_vStart;
        }
    }

    if (m_nAIUpdateDeltaMs < m_desiredPosTimer) {
        unsigned int nDelta = m_desiredPosTimer - m_nAIUpdateDeltaMs;
        if (nDelta > static_cast<unsigned int>(m_pCurrentBehavior->m_nHandoffTimer)) {
            m_desiredPosTimer = nDelta;
            goto skipTick;
        }
    } else {
        m_nAIUpdateDeltaMs -= m_desiredPosTimer;
        m_desiredPosTimer = 0;
        SetPosition(m_desiredPosition);
    }

    if (!UpdateCurrentBehavior())
        return;
    m_desiredPosTimer -= m_nAIUpdateDeltaMs;

skipTick:
    if (m_pCurrentBehavior == 0)
        return;

    if (m_pCurrentBehavior->m_oidTarget == CGameObjectArray::INVALIDOBJID) {
        m_desiredPosition = m_pCurrentBehavior->m_vStart;
    } else {
        Quaternion q;
        CGameObject* pTargetObject;
        if (g_pAppManager->m_pClientExoApp->GetGameObjectArray()->GetGameObject(
                m_pCurrentBehavior->m_oidTarget, &pTargetObject) == CGameObjectArray::SUCCESS) {
            CSWCObject* pTarget = static_cast<CSWCObject*>(pTargetObject);
            if (pTarget->GetModel(ANIM_MODEL_BODY, 1) == 0) {
                vAim = m_desiredPosition;
            } else if (pTarget->GetModel(ANIM_MODEL_BODY, 1)->GetPartPosition(m_sTargetPart.CStr(), &vAim,
                                                                  &q) == 0) {
                unsigned char bImpactTarget = m_nImpactMode;
                vAim = pTarget->m_position;
                vAim.z += 1.25f;
                if ((bImpactTarget & ~1) == 2)
                    vAim += m_orientation * -0.5f;
            }
            m_pCurrentBehavior->m_vEnd = vAim;
            m_desiredPosition = vAim + m_pCurrentBehavior->m_vStart;
        }
        // Unlike the first aim block, a failed lookup leaves m_desiredPosition untouched.
    }

    float fGoalX = m_desiredPosition.x - m_position.x;
    float fGoalY = m_desiredPosition.y - m_position.y;
    float fGoalZ = m_desiredPosition.z - m_position.z;
    if (fGoalX * fGoalX + fGoalY * fGoalY + fGoalZ * fGoalZ <= 1.0e-5f) {
        SetPosition(m_desiredPosition);
        if (!(m_pCurrentBehavior->m_fRate >= 0.0f))
            return;
    } else {
        if (m_pCurrentBehavior->m_fRate >= 0.0f &&
            m_pCurrentBehavior->m_oidTarget != CGameObjectArray::INVALIDOBJID) {
            float fAimX = m_position.x - vAim.x;
            float fAimY = m_position.y - vAim.y;
            float fAimZ = m_position.z - vAim.z;
            float fRate = m_pCurrentBehavior->m_fRate;
            if (fAimX * fAimX + fAimY * fAimY + fAimZ * fAimZ <= fRate * fRate)
                goto tickBehavior;
        }

        m_vPreviousPosition = GetPosition();
        switch (m_pCurrentBehavior->m_nKind) {
        case CProjectileBehavior::KIND_LINKED:
            break;
        case CProjectileBehavior::KIND_HOMING:
            MoveProjectileAccelerating();
            break;
        case CProjectileBehavior::KIND_BALLISTIC:
            MoveProjectileAccelerating();
            break;
        case CProjectileBehavior::KIND_BURST_UP:
            MoveProjectileAccelerating();
            break;
        case CProjectileBehavior::KIND_ACCELERATING:
            MoveProjectileAccelerating();
            break;
        case CProjectileBehavior::KIND_BURST:
            MoveProjectileAccelerating();
            break;
        case CProjectileBehavior::KIND_SPIRAL:
            MoveProjectileAccelerating();
            break;
        case CProjectileBehavior::KIND_SPIRAL_TAIL:
            MoveProjectileSpiral();
            break;
        case CProjectileBehavior::KIND_LINKED_BURST:
            MoveProjectileAccelerating();
            break;
        case CProjectileBehavior::KIND_UNK0D:
            // The one kind that both accelerates and forces the model into THROW_BACK.
            MoveProjectileAccelerating();
            SetAnimation(CSWCAnimBaseProjectile::PROJECTILE_ANIMATION_THROW_BACK);
            break;
        // The four no-step ids take no step at all.
        case CProjectileBehavior::KIND_BOUNCE:
            break;
        case CProjectileBehavior::KIND_UNK08:
            break;
        case CProjectileBehavior::KIND_HIGH_ARC:
            break;
        default:
            break;
        }
        return;
    }

tickBehavior:
    // UpdateCurrentBehavior may pop the chain, so its timer debit is banked around it.
    int nTimer = m_desiredPosTimer;
    UpdateCurrentBehavior();
    m_desiredPosTimer += nTimer;
}

int CSWCProjectile::UpdateCurrentBehavior()
{
    unsigned char i;
    if (m_pCurrentBehavior != 0) {
        delete m_pCurrentBehavior;
        m_pCurrentBehavior = 0;
    }

    while (m_behaviorList.m_pInternal->m_pHead != 0) {
        m_pCurrentBehavior = static_cast<CProjectileBehavior*>(m_behaviorList.RemoveHead());
        if (m_pCurrentBehavior == 0)
            return 0;

        if (m_pCurrentBehavior->m_nKind == CProjectileBehavior::KIND_BALLISTIC &&
            m_pCurrentBehavior->m_nGrenadeSoundRow != -1) {
            C2DA* pGrenadeSound = g_pRules->m_p2DArrays->m_pGrenadeSound;
            CExoString sSound;
            if (pGrenadeSound->GetCExoStringEntry(m_pCurrentBehavior->m_nGrenadeSoundRow, "SOUND",
                                                  &sSound) != 0) {
                g_pExoSound->Play3DOneShotSound(CResRef(sSound), m_position, 0.0f, PRIORITY_GROUP_COMBAT, 0, ONE_SHOT_VOLUME_FULL,
                                                0.0f, 0.0f);
            }
        }

        if (m_pCurrentBehavior->m_nKind == CProjectileBehavior::KIND_HIGH_ARC) {
            SetAnimation(CSWCAnimBaseProjectile::PROJECTILE_ANIMATION_DEFAULT);
            (GetModel(ANIM_MODEL_BODY, 1))->CAurObject::AnimateExternal(1.0f);

            if (m_pCurrentBehavior->m_oidTarget != CGameObjectArray::INVALIDOBJID) {
                CGameObject* pObject;
                if (g_pAppManager->m_pClientExoApp->GetGameObjectArray()->GetGameObject(
                        m_pCurrentBehavior->m_oidTarget, &pObject) == CGameObjectArray::SUCCESS) {
                    CSWCObject* pTargetObject = static_cast<CSWCObject*>(pObject);
                    Vector v = {pTargetObject->m_position.x + m_pCurrentBehavior->m_vStart.x,
                                pTargetObject->m_position.y + m_pCurrentBehavior->m_vStart.y,
                                pTargetObject->m_position.z + m_pCurrentBehavior->m_vStart.z};
                    SetPosition(v);
                }
            } else {
                SetPosition(m_pCurrentBehavior->m_vStart);
            }

            (GetModel(ANIM_MODEL_BODY, 1))->CAurObject::AnimateExternal(1.0f);
            SetAnimation(CSWCAnimBaseProjectile::PROJECTILE_ANIMATION_TRAVEL);
        }

        for (i = 0; i < m_pCurrentBehavior->m_nSpawnCount; i++) {
            CSWSpell* pSpell = g_pRules->GetSpell(m_nProjectileSpellId);
            if (pSpell == 0)
                break;

            CSWCProjectile* pNew = new CSWCProjectile();
            pNew->SetProjectileSpellId(m_nProjectileSpellId);
            pNew->LoadModel(pSpell->m_projectileResRef, ANIM_MODEL_BODY, 0);

            CSWCModule* pModule = g_pAppManager->m_pClientExoApp->GetModule();
            if (pModule != 0 && pModule->m_pArea != 0)
                pNew->AttachToScene(pModule->m_pArea->m_pScene);

            pNew->SetPosition(m_position);
            pNew->SetOrientation(m_orientation);
            pNew->m_desiredPosTimer = m_pCurrentBehavior->m_nTimer;
            pNew->m_desiredPosTimer2 = m_pCurrentBehavior->m_nTimer;
            pNew->SetAnimation(GetCurrentAnimation());
            pNew->m_desiredPosition = m_pCurrentBehavior->m_vStart;
            pNew->SetDesiredTargetObject(m_oidTarget, CExoString(""));
            pNew->SetProjectileType(m_pCurrentBehavior->m_nSubProjectileType);
        }

        m_desiredPosTimer = m_pCurrentBehavior->m_nTimer;
        m_desiredPosTimer2 = m_pCurrentBehavior->m_nTimer;
        m_desiredPosition = m_pCurrentBehavior->m_vStart;
        SetProjectileVelAndAccel(m_orientation);

        if (m_nProjectileType == PROJECTILE_TYPE_DEFLECTED) {
            m_bTargetFlinched = 1;
            SetDesiredTargetObject(m_pCurrentBehavior->m_oidTarget, CExoString("impact"));
        } else if (m_nProjectileType == PROJECTILE_TYPE_REFLECTED) {
            if (m_pArea != 0)
                m_pArea->ApplyFireAndForgetVisualEffect(VFX_COM_SPARKS_PARRY_METAL, m_position);
        }

        if (m_pCurrentBehavior->m_nKind != CProjectileBehavior::KIND_HIGH_ARC &&
            m_nAIUpdateDeltaMs < m_desiredPosTimer)
            return 1;
    }

    return 0;
}

void CSWCProjectile::MoveProjectileAccelerating()
{
    Vector vDir;
    Vector vNew;
    vDir = m_desiredPosition - m_position;
    float fTime = static_cast<float>(m_desiredPosTimer) / 1000.0f;

    m_vVelocity = (1.0f / (2.0f * fTime)) * (2.0f * vDir - (fTime * fTime) * m_vAcceleration);

    vNew = m_position + (static_cast<float>(m_nAIUpdateDeltaMs) / 1000.0f) * m_vVelocity;

    Vector vStep = m_position - vNew;
    if (vStep.x * vStep.x + vStep.y * vStep.y + vStep.z * vStep.z >
        vDir.x * vDir.x + vDir.y * vDir.y + vDir.z * vDir.z)
        vNew = m_desiredPosition;

    if (m_nProjOrientation == 1)
        vDir = m_pCurrentBehavior->m_vEnd - vNew;
    else if (m_nProjOrientation == 2)
        vDir = vNew - m_position;

    if (m_nProjOrientation != 0 &&
        vDir.x * vDir.x + vDir.y * vDir.y + vDir.z * vDir.z > 1.0e-5f)
        SetOrientation(normalize(vDir));

    SetPosition(vNew);
}

void CSWCProjectile::MoveProjectileSpiral()
{
    Vector vDir;
    Vector vNew;
    Vector vFace;
    vDir = m_desiredPosition - m_position;
    float fTime = static_cast<float>(m_desiredPosTimer) / 1000.0f;

    if (m_bSpiralCounterClockwise != 0) {
        vFace.x = -vDir.y;
        vFace.y = vDir.x;
    } else {
        vFace.x = vDir.y;
        vFace.y = -vDir.x;
    }
    vFace.z = 0.0f;

    m_vVelocity = 7.5f * normalize(vFace) + (1.0f / fTime) * vDir;
    vNew = m_position + (static_cast<float>(m_nAIUpdateDeltaMs) / 1000.0f) * m_vVelocity;

    Vector vStep = m_position - vNew;
    if (vStep.x * vStep.x + vStep.y * vStep.y + vStep.z * vStep.z >
        vDir.x * vDir.x + vDir.y * vDir.y + vDir.z * vDir.z)
        vNew = m_desiredPosition;

    if (m_nProjOrientation == 1)
        vDir = m_pCurrentBehavior->m_vEnd - vNew;
    else if (m_nProjOrientation == 2)
        vDir = vNew - m_position;

    if (m_nProjOrientation != 0 &&
        vDir.x * vDir.x + vDir.y * vDir.y + vDir.z * vDir.z > 1.0e-5f)
        SetOrientation(normalize(vDir));

    SetPosition(vNew);
}

void CSWCProjectile::MoveProjectileToFinalVelocity()
{
    Vector vDir;
    Vector vNew;
    vDir = m_desiredPosition - m_position;
    float fTime = static_cast<float>(m_desiredPosTimer) / 1000.0f;

    m_vVelocity = (2.0f / fTime) * vDir - m_vAcceleration;

    vNew = m_position + (static_cast<float>(m_nAIUpdateDeltaMs) / 1000.0f) * m_vVelocity;

    Vector vStep = m_position - vNew;
    if (vStep.x * vStep.x + vStep.y * vStep.y + vStep.z * vStep.z >
        vDir.x * vDir.x + vDir.y * vDir.y + vDir.z * vDir.z)
        vNew = m_desiredPosition;

    if (m_nProjOrientation == 1)
        vDir = m_pCurrentBehavior->m_vEnd - vNew;
    else if (m_nProjOrientation == 2)
        vDir = vNew - m_position;

    if (m_nProjOrientation != 0 &&
        vDir.x * vDir.x + vDir.y * vDir.y + vDir.z * vDir.z > 1.0e-5f)
        SetOrientation(normalize(vDir));

    SetPosition(vNew);
}

void CSWCProjectile::AIUpdate()
{
    // Intentionally unused.
    CExoString sUnused;

    unsigned int nDay, nTod;
    unsigned int nElapsedDay, nElapsedTod;
    g_pAppManager->m_pClientExoApp->GetWorldTimer()->GetWorldTime(&nDay, &nTod);
    g_pAppManager->m_pClientExoApp->GetWorldTimer()->SubtractWorldTimes(
        nDay, nTod, m_nLastAIUpdateDay, m_nLastAIUpdateTod, &nElapsedDay, &nElapsedTod);
    m_nAIUpdateDeltaMs = nElapsedTod;

    // MoveProjectileToPosition consumes m_desiredPosTimer; on the arrived path bank and restore it.
    if (m_bArrived == 1) {
        unsigned int nTimer = m_desiredPosTimer;
        m_desiredPosTimer = 0;
        MoveProjectileToPosition();
        m_desiredPosTimer = nTimer;
    } else {
        MoveProjectileToPosition();
    }

    if (m_bUpdateEnabled == 1) {
        if (m_pSoundSource != 0)
            m_pSoundSource->SetPosition(m_position, 1.5f);

        if (m_bArrived == 1) {
            // Arrived.
            Quaternion qCamera =
                g_pAppManager->m_pClientExoApp->GetModule()->m_pCamera->GetOrientation();

            if (m_bFaceCameraOnArrival != 0) {
                SetOrientation(Vector(cosf((Yaw(qCamera) - 90.0f) * 0.017453292f),
                                      sinf((Yaw(qCamera) - 90.0f) * 0.017453292f), 0.0f));
            }

            if (m_nAIUpdateDeltaMs < m_desiredPosTimer)
                m_desiredPosTimer -= m_nAIUpdateDeltaMs;
            else
                m_desiredPosTimer = 0;

            if (m_desiredPosTimer == 0) {
                AttachToScene(0);
                if (m_pSoundSource != 0)
                    delete m_pSoundSource;
                delete this;
                return;
            }
        } else {
            // In flight.
            if (GetCurrentAnimation() == CSWCAnimBaseProjectile::PROJECTILE_ANIMATION_TRAVEL ||
                GetCurrentAnimation() == CSWCAnimBaseProjectile::PROJECTILE_ANIMATION_THROW_OUT ||
                GetCurrentAnimation() == CSWCAnimBaseProjectile::PROJECTILE_ANIMATION_THROW_BACK ||
                GetCurrentAnimation() == SERVER_ANIMATION_PAUSE) {
                if (m_bFlightSoundStarted == 0) {
                    if (m_pSoundSource != 0) {
                        delete m_pSoundSource;
                        m_pSoundSource = 0;
                    }
                    if (m_soundResRef.GetResRef()[0] != 0) {
                        m_pSoundSource = new CExoSoundSource(m_soundResRef);
                        m_pSoundSource->SetPriorityGroup(PRIORITY_GROUP_PROJECTILE);
                        m_pSoundSource->Set3D(1);
                        m_pSoundSource->SetLooping(1);
                        m_pSoundSource->SetPosition(m_position, 1.5f);
                        m_pSoundSource->Play();
                    }
                }

                // The target's "got shot" flinch, for the parried and deflected bolts only, while the
                // target is mid-animation, alive and (if a party member) still conscious.
                if (m_desiredPosTimer < FLINCH_LEAD_MS && m_nProjectileType >= PROJECTILE_TYPE_PARRIED &&
                    m_bTargetFlinched == 0) {
                    CSWCCreature* pCreature =
                        g_pAppManager->m_pClientExoApp->GetCreatureByGameObjectID(m_oidTarget);
                    if (pCreature != 0 &&
                        static_cast<CSWCObject*>(pCreature)
                                ->AnimationFireAndForget(
                                    static_cast<CSWCObject*>(pCreature)->GetCurrentAnimation()) == 0) {
                        CSWSCreature* pServer = pCreature->GetServerCreature();
                        if (pServer != 0 && pServer->GetDead() == 0 &&
                            pServer->GetDeadTemp() == 0 &&
                            (m_nProjectileType & ~1u) == PROJECTILE_TYPE_PARRIED) {
                            int nRoll = rand_wincompatible();
                            static_cast<CSWCObject*>(pCreature)->GetAnimationBase()
                                ->SetOverlayAnimation((nRoll & 1) ^ SERVER_ANIMATION_DEFLECT_2, 1);
                            m_bTargetFlinched = 1;
                        }
                    }
                }

                m_bFlightSoundStarted = 1;

                if (m_desiredPosTimer == 0) {
                    // The arrival tick starts the impact animation, impact sound and hit visuals.
                    SetAnimation(CSWCAnimBaseProjectile::PROJECTILE_ANIMATION_IMPACT);

                    m_bArrived = 1;

                    if (m_pSoundSource != 0) {
                        m_pSoundSource->Stop();
                        delete m_pSoundSource;
                        m_pSoundSource = 0;
                    }
                    if (m_impactSound.IsValid() == 1)
                        g_pExoSound->Play3DOneShotSound(m_impactSound, m_position, 0.0f, PRIORITY_GROUP_PROJECTILE, 0,
                                                        0, 0.0f, 0.0f);

                    if (m_bStickToTarget != 0) {
                        CGameObject* pObject;
                        if (g_pAppManager->m_pClientExoApp->GetGameObjectArray()->GetGameObject(
                                m_oidTarget, &pObject) == CGameObjectArray::SUCCESS) {
                            CSWCObject* pTargetObject = static_cast<CSWCObject*>(pObject);

                            Quaternion qPart;
                            Vector vPart;

                            CAurObject* pOtherModel = 0;
                            Gob* pModel;
                            if (m_nImpactMode == 2) {
                                CSWCItem* pItem =
                                    g_pAppManager->m_pClientExoApp->GetItemByGameObjectID(
                                        pTargetObject->AsSWCCreature()->GetEquippedItemID(CSWInventory::SLOT_LEFTWEAPON));
                                if (pItem != 0 &&
                                    g_pRules->GetBaseItem(pItem->m_baseItem)->m_weaponWieldType
                                        == CSWBaseItem::WEAPON_WIELD_NONE) {
                                    if (pTargetObject->m_bNoProjectileAttach == 0)
                                        pOtherModel = static_cast<CAurObject*>(pItem->GetModel(ANIM_MODEL_BODY, 1));
                                    else
                                        m_nImpactLingerMs = 0;
                                }
                            } else if (m_nImpactMode == 0) {
                                if (pTargetObject->GetAnimationBase() != 0) {
                                    if (pTargetObject->m_bNoProjectileAttach == 0)
                                        pOtherModel =
                                            static_cast<CAurObject*>(pTargetObject->GetModel(ANIM_MODEL_BODY, 1));
                                    else
                                        m_nImpactLingerMs = 0;
                                }
                            }

                            pModel = GetModel(ANIM_MODEL_BODY, 1);
                            int bAttached = 0;
                            if (pOtherModel != 0 && pModel != 0) {
                                if (m_nImpactMode != 2) {
                                    if (m_nImpactMode == 0) {
                                        pModel->AttachToObject(pOtherModel, m_sTargetPart.CStr(), 0);
                                        bAttached = 1;
                                    }
                                } else {
                                    CExoString sShieldName;
                                    sShieldName.Format(const_cast<char*>("imp_shield_%d"),
                                                       rand_wincompatible() % 2 + 1);
                                    pModel->AttachToObject(pOtherModel, sShieldName.CStr(), 0);
                                    bAttached = 1;
                                }

                                if (bAttached) {
                                    pModel->GetPartPosition(const_cast<char*>("root"), &vPart, &qPart);
                                    qPart = YawPitchRoll(Yaw(m_orientation), Pitch(m_orientation), 0.0f);
                                    pModel->SetPartPosition(const_cast<char*>("root"), vPart, qPart);
                                }
                            }

                            if (pTargetObject->AsSWCCreature() != 0 &&
                                m_bSpawnCombatVisualOnImpact != 0) {
                                Vector vImpact = m_position - m_vPreviousPosition;
                                CSWCCombatAttackData* pAttack = new CSWCCombatAttackData();
                                pAttack->m_nAttackResult = (m_spawnCombatVisualId != 0) ? 2 : 1;
                                pAttack->m_nTotalDamage = static_cast<unsigned short>(m_spawnCombatVisualParam);
                                pAttack->m_rangedAttackGroup.m_bRangedAttack = 1;
                                pTargetObject->AsSWCCreature()->SpawnHitVisuals(
                                    m_bSpawnCombatVisualOnImpact, pAttack, vImpact, m_sTargetPart);
                                delete pAttack;
                                m_bSpawnCombatVisualOnImpact = 0;
                            }
                        }
                        m_desiredPosTimer = m_nImpactLingerMs;
                    } else {
                        m_desiredPosTimer = 0;
                    }
                }
            }
        }
    }

    m_nLastAIUpdateDay = nDay;
    m_nLastAIUpdateTod = nTod;
}
