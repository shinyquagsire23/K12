#include "k2stdint.h"
#include <string.h>
#include "pathfindinfo.h"
#include "appmanager.h"
#include "Quaternion.h"
#include "exostring.h"
#include "serverexoapp.h"
#include "nwsarea.h"
#include "nwsmodule.h"
#include "nwsobject.h"
#include "nwscreature.h"
#include "SWCollisionMesh.h"
#include "nwscript.h"
#include "math3d.h"

// The lowest reputation that is not hostile (0-10 hostile, 11-89 neutral, 90-100 friendly).
enum {
    REPUTATION_NEUTRAL_MIN = 11,
};

float fPlotAroundCreatureAditionalSpace = 0.200000003f;
int bRenderHexTest;
int nPlotPathAroundCreatureCount;

const int CPathfindInformation::PATH_POINT_STARTPOINTS = 1;
const int CPathfindInformation::PATH_POINT_GRIDSTART = 2;
const int CPathfindInformation::PATH_POINT_GRIDEND = 3;
const int CPathfindInformation::PATH_POINT_PATHFIND = 4;
const int CPathfindInformation::PATH_POINT_SMOOTH = 5;
const int CPathfindInformation::SMOOTHING_START = 0;
const int CPathfindInformation::SMOOTHING_STEP_1 = 1;
const int CPathfindInformation::SMOOTHING_STEP_2 = 2;
const int CPathfindInformation::SMOOTHING_STEP_3 = 3;
const int CPathfindInformation::SMOOTHING_STEP_4 = 4;

CPathfindInformation::CPathfindInformation()
{
    m_pBestGridPath = 0;
    m_oidIgnoredBlocker = OBJECT_INVALID;
    Initialize();
}

CPathfindInformation::~CPathfindInformation()
{
    Shutdown();
}

// Seeds every field.
void CPathfindInformation::Initialize()
{
    m_bClientSidePath = 0;
    m_fPersonalSpace = 0.6f;
    m_fCrePersonalSpace = 0.6f;
    m_fCameraSpace = 0.6f;
    m_fHeight = 0.5f;
    m_nPathType = 0;
    m_nReserved1 = 0;
    m_bGoalWithinReach = 0;
    m_oidCreature = OBJECT_INVALID;
    m_oidGoalObject = OBJECT_INVALID;
    m_nReserved2 = 0;
    m_savedGoal.m_vPoint = Vector(0.0f, 0.0f, 0.0f);
    m_bReturnClosestResult = 0;
    m_oidSavedGoalArea = 0;
    m_bNewPathRequested = 0;
    m_goal.m_vPoint = Vector(0.0f, 0.0f, 0.0f);
    m_goal.m_fRange = 0.0f;
    m_nStepTolerance = 0;
    m_oidGoalArea = 0;
    m_vStartPoint = Vector(0.0f, 0.0f, 0.0f);
    m_oidStartArea = 0;
    m_bPointsReversed = 0;
    m_bPlotFinished = 1;
    m_nWayPointFloats = 0;
    m_paWayPoints = 0;
    m_nRawWayPointFloats = 0;
    m_paRawWayPoints = 0;
    m_nWayPointCursor = 0;
    m_bInterAreaPathFound = 0;
    m_bKeepInterAreaRoute = 0;
    m_nInterAreaCount = 0;
    m_paInterAreaIds = 0;
    m_paInterAreaTransitionIds = 0;
    m_nTraversedTransitions = 0;
    m_paTraversedTransitions = 0;
    m_nInterTileCount = 0;
    m_paInterTileA = 0;
    m_paInterTileB = 0;
    m_nReserved3 = 0;
    m_paInterTileC = 0;
    m_paInterTileD = 0;
    m_nReserved4 = 0;
    m_nReserved5 = 0;
    m_nReserved6 = 0;
    m_nFValueCount = 0;
    m_pFValueA = 0;
    m_pFValueB = 0;
    m_paFValueSuccessors = 0;
    m_pReserved1 = 0;
    m_nClientPathId = 0;
    m_nPathCutCount = 0;
    m_bPathCut = 0;
    m_nPathCutWaypointsLeft = 0;
    m_vPathCutPosition = Vector(0.0f, 0.0f, 0.0f);
    m_vPathCutOrientation = Vector(1.0f, 0.0f, 0.0f);
    m_fGridSearchRadius = 700.0f;
    m_nGridStep = 0;
    m_pGridSavedTable = 0;
    m_vGridFrom = Vector(0.0f, 0.0f, 0.0f);
    m_vGridTo = Vector(0.0f, 0.0f, 0.0f);
    m_nBestGridLen = 0;
    if (m_pBestGridPath)
        delete[] m_pBestGridPath;
    m_pBestGridPath = 0;
    m_nBestGridDist = 700;
    m_fMinGap = 100000.0f;
    m_oidIgnoreDoor = OBJECT_INVALID;
    m_nSourcePathPoint = -1;
    m_nDestPathPoint = -1;
    m_pPathPointList = 0;
    m_nPathPointCount = 0;
    m_pPathPointTable = 0;
    m_fCurrentRadius = 0.0f;
    m_nBestPathPointLen = 0;
    m_nPathState = 1;
    m_pGridPoints = 0;
    m_bGoalWithinReach = 0;
    m_bStraightLineOnly = 0;
    m_nReserved10 = 0;
    m_bIgnoreCrePath = 0;
    m_pSegFloatsA = 0;
    m_pSegFloatsB = 0;
    m_pSmoothResumeFloats = 0;
    m_bResendPath = 0;
    m_bCheckSightToTarget = 0;
    m_nAvoidSide = 0;
    m_oidPathTarget = OBJECT_INVALID;
    m_vPathTarget = Vector();
    m_oidFoundEnemy = OBJECT_INVALID;
    m_fDesiredOffset = 0.0f;
    m_nSmoothingFirstFloats = 0;
    m_paSmoothingFirstWayPoints = 0;
    m_nSmoothingSecondFloats = 0;
    m_nSmoothingThirdFloats = 0;
    m_paSmoothingSecondWayPoints = 0;
    m_paSmoothingThirdWayPoints = 0;
    m_oidTarget = OBJECT_INVALID;
    m_bForceMoveDeadline = 0;
    m_nForceMoveDeadlineDay = 0;
    m_nForceMoveDeadlineTimeOfDay = 0;
}

// Reset and scratch helpers; every caller reaches them through the header's declarations.

// Logging is compiled out of the release build; both parameters stay for the call sites.
void CPathfindInformation::HandlePathfindError(int nCode, char* pszReason)
{
    K2_UNUSED(nCode);
    K2_UNUSED(pszReason);
}

// Squared-distance cutoff for the grid search, scaled down by the creature's personal space.
void CPathfindInformation::ComputeStepTolerance()
{
    m_nStepTolerance = static_cast<int>(m_fPersonalSpace == 0.0f ? m_goal.m_fRange
                                              : m_goal.m_fRange / m_fPersonalSpace);
}

// Swaps the live goal (m_goal.m_vPoint/m_oidGoalArea) with the source (m_vStartPoint/m_oidStartArea).
void CPathfindInformation::FlipStartEndPoints()
{
    float x = m_goal.m_vPoint.x;
    m_goal.m_vPoint.x = m_vStartPoint.x;
    m_vStartPoint.x = x;
    float y = m_goal.m_vPoint.y;
    m_goal.m_vPoint.y = m_vStartPoint.y;
    m_vStartPoint.y = y;
    float z = m_goal.m_vPoint.z;
    m_goal.m_vPoint.z = m_vStartPoint.z;
    m_vStartPoint.z = z;
    unsigned long long oid = m_oidGoalArea;
    m_oidGoalArea = m_oidStartArea;
    m_oidStartArea = oid;
}

// Swaps the saved goal (m_savedGoal.m_vPoint/m_oidSavedGoalArea) with the live one (m_goal.m_vPoint/m_oidGoalArea).
void CPathfindInformation::FlipTempEndPoints()
{
    unsigned long long nSavedArea = m_oidSavedGoalArea;
    float a0;
    float a1;
    float a2;
    float a3;
    float b0;
    float b1;
    float b2;
    float b3;
    b3 = m_goal.m_fRange;
    b2 = m_goal.m_vPoint.z;
    b1 = m_goal.m_vPoint.y;
    b0 = m_goal.m_vPoint.x;
    a3 = m_savedGoal.m_fRange;
    a2 = m_savedGoal.m_vPoint.z;
    a1 = m_savedGoal.m_vPoint.y;
    a0 = m_savedGoal.m_vPoint.x;
    unsigned long long nLiveArea = m_oidGoalArea;
    m_goal.m_vPoint.x = a0;
    m_goal.m_vPoint.y = a1;
    m_goal.m_vPoint.z = a2;
    m_goal.m_fRange = a3;
    m_savedGoal.m_vPoint.x = b0;
    m_savedGoal.m_vPoint.y = b1;
    m_savedGoal.m_vPoint.z = b2;
    m_savedGoal.m_fRange = b3;
    m_oidGoalArea = nSavedArea;
    m_oidSavedGoalArea = nLiveArea;
}

// Drops the cross-plot transition history and re-arms the search.
void CPathfindInformation::ResetInterAreaSearchData()
{
    if (m_paTraversedTransitions)
        delete[] m_paTraversedTransitions;
    m_nPathType = 0;
    m_bPlotFinished = 1;
    m_nReserved1 = 0;
    m_nTraversedTransitions = 0;
    m_bPointsReversed = 0;
    m_bReturnClosestResult = 0;
    m_paTraversedTransitions = 0;
    ResetInterAreaPathSearchData();
}

void CPathfindInformation::ResetGridSearchData()
{
    m_fGridSearchRadius = 700.0f;
    m_nGridStep = 0;
    m_vGridFrom = Vector(0.0f, 0.0f, 0.0f);
    m_vGridTo = Vector(0.0f, 0.0f, 0.0f);
    m_nBestGridLen = 0;
    delete[] m_pBestGridPath;
    m_pBestGridPath = 0;
    m_nBestGridDist = 700;
    m_fMinGap = 100000.0f;
}

void CPathfindInformation::ResetWayPointData()
{
    delete[] m_paWayPoints;
    delete[] m_paRawWayPoints;
    m_nWayPointFloats = 0;
    m_paWayPoints = 0;
    m_nRawWayPointFloats = 0;
    m_paRawWayPoints = 0;
    m_nWayPointCursor = 0;
    m_bPathCut = 0;
    m_nPathCutWaypointsLeft = 0;
    m_vPathCutPosition = Vector(0.0f, 0.0f, 0.0f);
    m_vPathCutOrientation = Vector(1.0f, 0.0f, 0.0f);
}

void CPathfindInformation::ResetAtEndOfPath()
{
    m_bGoalWithinReach = 0;
    m_oidStartArea = 0;
    m_nReserved2 = 0;
    m_savedGoal.m_vPoint = Vector(0.0f, 0.0f, 0.0f);
    m_oidSavedGoalArea = 0;
    m_bNewPathRequested = 0;
    m_goal.m_vPoint = Vector(0.0f, 0.0f, 0.0f);
    m_goal.m_fRange = 0.0f;
    m_oidGoalArea = 0;
    m_vStartPoint = Vector(0.0f, 0.0f, 0.0f);
    ResetInterAreaSearchData();
}

CPathfindInfoIntraTileSuccessors::CPathfindInfoIntraTileSuccessors()
    : m_nReserved1(0)
    , m_nReserved2(0)
    , m_nReserved3(0)
    , m_nReserved4(0)
    , m_nReserved5(0)
    , m_nReserved6(0)
{
}

void CPathfindInformation::ResetPathPointSearchData()
{
    m_nBestPathPointLen = 0;
    m_vCurrentFrom = Vector(0.0f, 0.0f, 0.0f);
    m_vCurrentTo = Vector(0.0f, 0.0f, 0.0f);
    m_fCurrentRadius = 0.0f;
    if (m_pGridPoints)
        delete[] m_pGridPoints;
    m_pGridPoints = 0;
    m_fSearchRadius = 700.0f;
    m_fMinGap = 3.402823466e+38f;   // FLT_MAX
}

void CPathfindInformation::ResetIntraTileSearchData()
{
    if (m_paFValueSuccessors)
        DeleteFirstTileFValueAlternatives();
    m_nReserved4 = 0;
    m_nReserved5 = 0;
    m_nReserved6 = 0;
    if (m_pReserved1)
        delete[] m_pReserved1;
    m_pReserved1 = 0;
}

void CPathfindInformation::ResetInterTileSearchData()
{
    if (m_paInterTileA) delete[] m_paInterTileA;
    if (m_paInterTileB) delete[] m_paInterTileB;
    if (m_paInterTileC) delete[] m_paInterTileC;
    if (m_paInterTileD) delete[] m_paInterTileD;
    m_nInterTileCount = 0;
    m_paInterTileA = 0;
    m_paInterTileB = 0;
    m_nReserved3 = 0;
    m_paInterTileC = 0;
    m_paInterTileD = 0;
    ResetIntraTileSearchData();
}

void CPathfindInformation::DeleteFirstTileFValueAlternatives()
{
    if (!m_paFValueSuccessors)
        return;
    for (int i = 0; i < m_nFValueCount; i++) {
        if (m_paFValueSuccessors[i]) {
            delete[] m_paFValueSuccessors[i];
            m_paFValueSuccessors[i] = 0;
        }
    }
    if (m_pFValueA) {
        delete[] m_pFValueA;
        m_pFValueA = 0;
    }
    if (m_pFValueB) {
        delete[] m_pFValueB;
        m_pFValueB = 0;
    }
    m_nFValueCount = 0;
    delete[] m_paFValueSuccessors;
    m_paFValueSuccessors = 0;
}

void CPathfindInformation::GetFirstTileFValueAlternatives(int nIndex, int* pnValueA, int* pnValueB,
                                                          CPathfindInfoIntraTileSuccessors** ppSuccessor)
{
    *pnValueA = m_pFValueA[nIndex];
    *pnValueB = m_pFValueB[nIndex];
    *ppSuccessor = m_paFValueSuccessors[nIndex];
}

void CPathfindInformation::SetFirstTileFValueAlternatives(int nIndex, int nValueA, int nValueB,
                                                          CPathfindInfoIntraTileSuccessors* pSuccessor)
{
    m_pFValueA[nIndex] = nValueA;
    m_pFValueB[nIndex] = nValueB;
    m_paFValueSuccessors[nIndex] = pSuccessor;
}

void CPathfindInformation::CreateFirstTileFValueAlternatives(int nCount)
{
    if (m_paFValueSuccessors)
        DeleteFirstTileFValueAlternatives();
    m_paFValueSuccessors = new CPathfindInfoIntraTileSuccessors*[nCount];
    for (int i = 0; i < nCount; i++)
        m_paFValueSuccessors[i] = 0;
    m_pFValueA = new int[nCount];
    m_pFValueB = new int[nCount];
    m_nFValueCount = nCount;
}

void CPathfindInformation::ResetInterAreaPathSearchData()
{
    if (m_paInterAreaIds)
        delete[] m_paInterAreaIds;
    if (m_paInterAreaTransitionIds)
        delete[] m_paInterAreaTransitionIds;
    m_bInterAreaPathFound = 0;
    m_bKeepInterAreaRoute = 0;
    m_nInterAreaCount = 0;
    m_paInterAreaIds = 0;
    m_paInterAreaTransitionIds = 0;
    ResetGridSearchData();
    ResetWayPointData();
    ResetInterTileSearchData();
    ResetPathPointSearchData();
}

// Releases every owned pointer; the destructor calls this.
void CPathfindInformation::Shutdown() throw()
{
    if (m_paWayPoints)
        delete[] m_paWayPoints;
    if (m_paRawWayPoints)
        delete[] m_paRawWayPoints;
    if (m_paInterAreaIds)
        delete[] m_paInterAreaIds;
    if (m_paInterAreaTransitionIds)
        delete[] m_paInterAreaTransitionIds;
    if (m_paTraversedTransitions)
        delete[] m_paTraversedTransitions;
    if (m_paInterTileA)
        delete[] m_paInterTileA;
    if (m_paInterTileB)
        delete[] m_paInterTileB;
    if (m_paInterTileC)
        delete[] m_paInterTileC;
    if (m_paInterTileD)
        delete[] m_paInterTileD;
    if (m_paFValueSuccessors)
        DeleteFirstTileFValueAlternatives();
    if (m_pFValueA) {
        delete[] m_pFValueA;
        m_pFValueA = 0;
    }
    if (m_pFValueB) {
        delete[] m_pFValueB;
        m_pFValueB = 0;
    }
    if (m_pGridSavedTable) {
        ::operator delete(m_pGridSavedTable);
        m_pGridSavedTable = 0;
    }
    if (m_pSmoothResumeFloats) {
        delete[] m_pSmoothResumeFloats;
        m_pSmoothResumeFloats = 0;
    }
    SetPathPointStepsArray(0);
    SetSmoothingFirstWayPoints(0);
    SetSmoothingSecondWayPoints(0);
    SetSmoothingThirdWayPoints(0);
}

// The "walk around the creature standing in my way" solver, a short-lived stack object that models
// the blocker as a hexagon, finds the edges the current path enters and leaves through, and splices
// a detour along the perimeter.

#include "port/libcstring.h"

extern int   quaternionidentityoptimization;
extern int   bRenderHexTest;
extern float fPlotAroundCreatureAditionalSpace;
extern int   nPlotPathAroundCreatureCount;

const int   CAvoidCreature::AVOIDCREATURE_FAILED     = 0;
const int   CAvoidCreature::AVOIDCREATURE_SUCSESS    = 1;
const int   CAvoidCreature::AVOIDCREATURE_STARTINHEX = -1;
const int   CAvoidCreature::AVOIDCREATURE_ENDINHEX   = -2;
const float CAvoidCreature::LINEFACTOR               = 0.866025f;

// Rotates a vector by a quaternion.
static inline __attribute__((always_inline)) Vector operator*(const Quaternion& q, const Vector& v)
{
    if (quaternionidentityoptimization != 0 && (q.w == 1.0f || q.w == -1.0f))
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


int CAvoidCreature::FindEntryAndExit(CPathfindInformation* pPathInfo)
{
    int nTouching = 0;
    Vector vFrom;
    Vector vTo;
    if (pPathInfo == 0 || pPathInfo->m_paWayPoints == 0 || pPathInfo->m_nWayPointFloats == 0)
        return 0;
    float* pWayPoints = pPathInfo->m_paWayPoints;
    vFrom = Vector(pWayPoints[0], pWayPoints[1], 0.0f);
    for (int nPoint = 2; nPoint < pPathInfo->m_nWayPointFloats; nPoint += 2) {
        vTo = Vector(pWayPoints[nPoint], pWayPoints[nPoint + 1], 0.0f);
        Vector vHit;
        for (int nSide = 0; nSide < 6; ++nSide) {
            Vector vFromFirst = vFrom - m_vHexPoints[nSide];
            Vector vFromSecond = vFrom - m_vHexPoints[(nSide + 1) % 6];
            Vector vToFirst = vTo - m_vHexPoints[nSide];
            Vector vToSecond = vTo - m_vHexPoints[(nSide + 1) % 6];
            int bFromFirst = dot(vFromFirst, vFromFirst) < 0.001f;
            int bFromSecond = dot(vFromSecond, vFromSecond) < 0.001f;
            int bToFirst = dot(vToFirst, vToFirst) < 0.001f;
            int bToSecond = dot(vToSecond, vToSecond) < 0.001f;
            if (bFromFirst + bFromSecond + bToFirst + bToSecond >= 2) {
                if (nTouching == 0 && (bFromFirst || bFromSecond)) {
                    m_transitExit.m_nHexPoint = nSide;
                    m_transitExit.m_nPathSegment = nPoint / 2;
                    m_transitExit.m_vPoint = vFrom;
                    nTouching = 1;
                }
                if (bToFirst || bToSecond) {
                    m_transitExit.m_nHexPoint = nSide;
                    m_transitExit.m_nPathSegment = nPoint / 2;
                    m_transitExit.m_vPoint = vTo;
                    ++nTouching;
                }
            }
            if (!IntersectLineSegments2d(vFrom, vTo, m_vHexPoints[nSide],
                                        m_vHexPoints[(nSide + 1) % 6], vHit))
                continue;
            if (nTouching == 0) {
                m_transitExit.m_nHexPoint = nSide;
                m_transitExit.m_nPathSegment = nPoint / 2;
                m_transitExit.m_vPoint = vHit;
                nTouching = 1;
                break;
            } else if (nTouching >= 1) {
                m_transitEntry.m_nHexPoint = m_transitExit.m_nHexPoint;
                m_transitEntry.m_nPathSegment = m_transitExit.m_nPathSegment;
                m_transitEntry.m_vPoint = m_transitExit.m_vPoint;
                m_transitExit.m_nHexPoint = nSide;
                m_transitExit.m_nPathSegment = nPoint / 2;
                m_transitExit.m_vPoint = vHit;
                ++nTouching;
                break;
            }
        }
        vFrom = vTo;
    }
    int bFound;
    if (m_transitEntry.m_nHexPoint == -1 && m_transitExit.m_nHexPoint == -1) {
        bFound = 0;
    } else {
        if (m_transitEntry.m_nHexPoint == -1) {
#if KOTOR1
            Vector vPoint(pWayPoints[(0 < pPathInfo->m_nWayPointCursor - 2) ? (pPathInfo->m_nWayPointCursor - 2) : 0],
                          pWayPoints[(1 < pPathInfo->m_nWayPointCursor - 1) ? (pPathInfo->m_nWayPointCursor - 1) : 1], 0.0f);
            m_transitEntry.m_nHexPoint = GetClosestPointTo(vPoint);
            int nSegment = (pPathInfo->m_nWayPointCursor - 2) / 2;
            if (nSegment < 0) nSegment = 0;
            m_transitEntry.m_nPathSegment = nSegment;
#else  // K2 spells the start of the path out
            int nCurrent = pPathInfo->m_nWayPointCursor;
            float fX;
            int nY;
            if (nCurrent < 2) {
                fX = pWayPoints[0];
                nY = 1;
            } else {
                fX = pWayPoints[nCurrent - 2];
                nY = nCurrent - 1;
            }
            Vector vPoint(fX, pWayPoints[nY], 0.0f);
            m_transitEntry.m_nHexPoint = GetClosestPointTo(vPoint);
            m_transitEntry.m_nPathSegment = nCurrent < 4 ? 0 : (nCurrent - 2) / 2;
#endif
            m_transitEntry.m_vPoint = m_vHexPoints[m_transitEntry.m_nHexPoint];
            ++nTouching;
        }
        if (m_transitExit.m_nHexPoint == -1) {
            Vector vPoint(pWayPoints[pPathInfo->m_nWayPointFloats - 2],
                          pWayPoints[pPathInfo->m_nWayPointFloats - 1], 0.0f);
            m_transitExit.m_nHexPoint = GetClosestPointTo(vPoint);
            m_transitExit.m_nPathSegment = pPathInfo->m_nWayPointFloats / 2;
            m_transitExit.m_vPoint = m_vHexPoints[m_transitExit.m_nHexPoint];
            ++nTouching;
        }
        bFound = nTouching >= 2;
        equal(m_transitExit.m_vPoint, m_transitEntry.m_vPoint);
    }
    return bFound;
}

// Aims the path target at the blocker, warns it off when it is hostile, fits the hexagon around it,
// then tries both perimeters and keeps whichever walks clear of obstructions. Each trial is ranked
// 2 = not blocked, 1 = blocked by a creature, 0 = blocked with nothing found; the better rank wins
// and ties go to the first trial.
int CAvoidCreature::PlotPathAroundCreature(CSWSCreature* pSelf, CSWSCreature* pBlocker)
{
    Vector* pTrial1;
    Vector* pTrial2;
    nPlotPathAroundCreatureCount++;
    pSelf->m_pPathfindInfo->m_oidPathTarget = pBlocker->m_objectId;
    if (pBlocker->m_objectId == OBJECT_INVALID) {
        pSelf->m_pPathfindInfo->m_vPathTarget = Vector();
    }
    pSelf->m_pPathfindInfo->m_vPathTarget = pBlocker->m_position;
    unsigned long long oidAvoid1 = OBJECT_INVALID;
    unsigned long long oidAvoid2 = OBJECT_INVALID;
    int nPoints1 = 0;
    int nPoints2 = 0;
    CExoString sScript("k_def_pathfail01");
    if (pBlocker->GetReputation(pSelf->m_objectId, 0) < REPUTATION_NEUTRAL_MIN) {
        pSelf->m_pPathfindInfo->SetFoundEnemy(pBlocker->m_objectId);
        g_pVirtualMachine->RunScript(&sScript, pSelf->m_objectId, pSelf->m_objectId != OBJECT_INVALID);
        if (pSelf->m_bCommandable != 0) return AVOIDCREATURE_FAILED;
    }
    float fSpace = pBlocker->m_pPathfindInfo->m_fCrePersonalSpace +
                   pSelf->m_pPathfindInfo->m_fCrePersonalSpace + fPlotAroundCreatureAditionalSpace;
    ComputeHexPoints(pBlocker->m_position, pSelf->m_orientation, fSpace);
    float* pWayPoints = pSelf->m_pPathfindInfo->m_paWayPoints;
    IsPointInHex(Vector(pWayPoints[0], pWayPoints[1], 0.0f));
    if (IsPointInHex(Vector(pWayPoints[pSelf->m_pPathfindInfo->m_nWayPointFloats - 2],
                            pWayPoints[pSelf->m_pPathfindInfo->m_nWayPointFloats - 1], 0.0f)) != 0)
        return AVOIDCREATURE_ENDINHEX;
    if (FindEntryAndExit(pSelf->m_pPathfindInfo) == 0) return AVOIDCREATURE_FAILED;
    int bBlocked1;
    int bBlocked2;

    Vector vToEntry = m_transitEntry.m_vPoint - pSelf->m_position;  // sic: computed and never used
    K2_UNUSED(vToEntry);
    pTrial1 = FindPath(nPoints1);
    bBlocked1 = IsPathClear(pSelf->m_objectId, pTrial1, nPoints1, oidAvoid1) == 0;
    m_nSide = (m_nSide == 0);
    pTrial2 = FindPath(nPoints2);
    bBlocked2 = IsPathClear(pSelf->m_objectId, pTrial2, nPoints2, oidAvoid2) == 0;
    int nClass1 = 0;
    int nClass2 = 0;
    if (!bBlocked1) nClass1 = 2;
    if (bBlocked1 && oidAvoid1 != OBJECT_INVALID) nClass1 = 1;
    if (bBlocked1 && oidAvoid1 == OBJECT_INVALID) nClass1 = 0;
    if (!bBlocked2) nClass2 = 2;
    if (bBlocked2 && oidAvoid2 != OBJECT_INVALID) nClass2 = 1;
    if (bBlocked2 && oidAvoid2 == OBJECT_INVALID) nClass2 = 0;
    int nPick = 0;
    if (nClass1 >= nClass2) {
        if (nClass1 > 0) nPick = 1;
    } else if (nClass2 > 0) {
        nPick = 2;
    }
    int nResult = 0;
    if (nPick == 0) {
        pSelf->m_pPathfindInfo->m_oidFoundEnemy = OBJECT_INVALID;
        g_pVirtualMachine->RunScript(&sScript, pSelf->m_objectId, pSelf->m_objectId != OBJECT_INVALID);
    } else if (nPick == 1) {
        InsertPathSegmentBetween(m_transitEntry.m_nPathSegment, m_transitExit.m_nPathSegment, pTrial1,
                                 nPoints1, pSelf->m_pPathfindInfo);
        if (pSelf->m_pPathfindInfo->m_nWayPointCursor > m_transitEntry.m_nPathSegment * 2) {
            int nCursor = m_transitEntry.m_nPathSegment * 2;
#if KOTOR1
            if (nCursor < 0) nCursor = 0;
#else
            if (m_transitEntry.m_nPathSegment < 0) nCursor = 0;
#endif
            pSelf->m_pPathfindInfo->m_nWayPointCursor = nCursor;
        }
        if (oidAvoid1 != OBJECT_INVALID) {
            CSWSCreature* pOther =
                g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(oidAvoid1);
            if (pOther != 0 && pOther->GetReputation(pSelf->m_objectId, 0) < REPUTATION_NEUTRAL_MIN) {
                pSelf->m_pPathfindInfo->m_oidFoundEnemy = oidAvoid1;
                g_pVirtualMachine->RunScript(&sScript, pSelf->m_objectId,
                                             pSelf->m_objectId != OBJECT_INVALID);
            }
        }
        nResult = AVOIDCREATURE_SUCSESS;
    } else if (nPick == 2) {
        InsertPathSegmentBetween(m_transitEntry.m_nPathSegment, m_transitExit.m_nPathSegment, pTrial2,
                                 nPoints2, pSelf->m_pPathfindInfo);
        if (pSelf->m_pPathfindInfo->m_nWayPointCursor > m_transitEntry.m_nPathSegment * 2) {
            int nCursor = m_transitEntry.m_nPathSegment * 2;
#if KOTOR1
            if (nCursor < 0) nCursor = 0;
#else
            if (m_transitEntry.m_nPathSegment < 0) nCursor = 0;
#endif
            pSelf->m_pPathfindInfo->m_nWayPointCursor = nCursor;
        }
        if (oidAvoid2 != OBJECT_INVALID) {
            CSWSCreature* pOther =
                g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(oidAvoid2);
            if (pOther != 0 && pOther->GetReputation(pSelf->m_objectId, 0) < REPUTATION_NEUTRAL_MIN) {
                pSelf->m_pPathfindInfo->m_oidFoundEnemy = oidAvoid2;
                g_pVirtualMachine->RunScript(&sScript, pSelf->m_objectId,
                                             pSelf->m_objectId != OBJECT_INVALID);
            }
        }
        nResult = AVOIDCREATURE_SUCSESS;
    }
    delete[] pTrial1;
    delete[] pTrial2;
    return nResult;
}

// Fits the hexagon around a. The first corner is a + vStep with no height query; the remaining five
// walk the step vector round a further -60 degrees each and resolve their ground height.
void CAvoidCreature::ComputeHexPoints(const Vector& a, const Vector& b, float f)
{
    Reset();
    Vector vStep = normalize(-b);
    float fScale = f / LINEFACTOR;
    vStep *= fScale;
    Quaternion q(Vector(0.0f, 0.0f, 1.0f), -1.0471976f);

    Vector vPoint;
    vPoint = a + vStep;
    m_vHexPoints[0] = vPoint;

    vStep = q * vStep;
    vPoint = a + vStep;
    vPoint.z = g_pAppManager->m_pServerExoApp->ComputeHeight(
        static_cast<CSWSArea*>(g_pAppManager->m_pServerExoApp->GetModule()->GetArea())->m_resRef, vPoint, 1);
    m_vHexPoints[1] = vPoint;

    vStep = q * vStep;
    vPoint = a + vStep;
    vPoint.z = g_pAppManager->m_pServerExoApp->ComputeHeight(
        static_cast<CSWSArea*>(g_pAppManager->m_pServerExoApp->GetModule()->GetArea())->m_resRef, vPoint, 1);
    m_vHexPoints[2] = vPoint;

    vStep = q * vStep;
    vPoint = a + vStep;
    vPoint.z = g_pAppManager->m_pServerExoApp->ComputeHeight(
        static_cast<CSWSArea*>(g_pAppManager->m_pServerExoApp->GetModule()->GetArea())->m_resRef, vPoint, 1);
    m_vHexPoints[3] = vPoint;

    vStep = q * vStep;
    vPoint = a + vStep;
    vPoint.z = g_pAppManager->m_pServerExoApp->ComputeHeight(
        static_cast<CSWSArea*>(g_pAppManager->m_pServerExoApp->GetModule()->GetArea())->m_resRef, vPoint, 1);
    m_vHexPoints[4] = vPoint;

    vStep = q * vStep;
    vPoint = a + vStep;
    vPoint.z = g_pAppManager->m_pServerExoApp->ComputeHeight(
        static_cast<CSWSArea*>(g_pAppManager->m_pServerExoApp->GetModule()->GetArea())->m_resRef, vPoint, 1);
    m_vHexPoints[5] = vPoint;
}

// Walks the polyline one segment at a time; the first blocked segment wins.
int CAvoidCreature::IsPathClear(unsigned long long oid, Vector* pv, int n,
                                unsigned long long& oidOut)
{
    oidOut = OBJECT_INVALID;
    Vector vFrom = pv[0];
    Vector vTo;
    for (int i = 1; i < n; i++) {
        vTo = pv[i];
        if (SideClearOfObstructions(oid, vFrom, vTo, oidOut) == 0) return 0;
        vFrom = vTo;
    }
    return 1;
}

// A two-point path when entry and exit share a hex corner, otherwise the side-dependent perimeter
// walk. Returns the newly allocated point array.
Vector* CAvoidCreature::FindPath(int& n)
{
    if (m_transitEntry.m_nHexPoint == m_transitExit.m_nHexPoint) {
        Vector* pResult = new Vector[2];
        pResult[0] = m_transitEntry.m_vPoint;
        pResult[1] = m_transitExit.m_vPoint;
        n = 2;
        return pResult;
    }
    if (m_nSide != 0) return FindPath_Left(n);
    return FindPath_Right(n);
}

// Walks the hex perimeter downwards from the entry corner, wrapping a negative index to 5.
#if KOTOR1 && !defined(__arm__)  // K1 arm64 keeps it out of line; K1 armv7 inlines it into FindPath
__attribute__((noinline))
#endif
Vector* CAvoidCreature::FindPath_Left(int& n)
{
    Vector aPoints[10];
    n = 0;
    int nCorner = m_transitEntry.m_nHexPoint;
    aPoints[n++] = m_transitEntry.m_vPoint;
    aPoints[n++] = m_vHexPoints[nCorner];
    while (nCorner != (m_transitExit.m_nHexPoint + 1) % 6) {
        nCorner = (nCorner - 1) % 6;
        if (nCorner < 0) nCorner = 5;
        aPoints[n++] = m_vHexPoints[nCorner];
    }
    aPoints[n++] = m_transitExit.m_vPoint;
    Vector* pResult = new Vector[n];
    memcpy(pResult, aPoints, n * static_cast<int>(sizeof(Vector)));
    return pResult;
}

// The mirror of FindPath_Left, where the corner index steps up with `% 6` and never goes negative.
#if KOTOR1 && !defined(__arm__)  // K1 arm64 keeps it out of line; K1 armv7 inlines it into FindPath
__attribute__((noinline))
#endif
Vector* CAvoidCreature::FindPath_Right(int& n)
{
    Vector aPoints[10];
    n = 0;
    int nCorner = (m_transitEntry.m_nHexPoint + 1) % 6;
    aPoints[n++] = m_transitEntry.m_vPoint;
    aPoints[n++] = m_vHexPoints[nCorner];
    while (nCorner != m_transitExit.m_nHexPoint) {
        nCorner = (nCorner + 1) % 6;
        aPoints[n++] = m_vHexPoints[nCorner];
    }
    aPoints[n++] = m_transitExit.m_vPoint;
    Vector* pResult = new Vector[n];
    memcpy(pResult, aPoints, n * static_cast<int>(sizeof(Vector)));
    return pResult;
}

// Line-of-sight probe for one hex edge. Only the clipped and success codes are meaningful; the rest
// all map to 0.
int CAvoidCreature::SideClearOfObstructions(unsigned long long oid, const Vector& a,
                                            const Vector& b, unsigned long long& oidOut)
{
    oidOut = OBJECT_INVALID;
    CWalkHitInfo hitInfo;
    int nResult;
    CSWSCreature* pCreature = g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(oid);
    if (pCreature == 0) {
        nResult = -4;
    } else {
        nResult = g_pAppManager->m_pServerExoApp->TestDirectLine(
            oid,
            static_cast<CSWSArea*>(g_pAppManager->m_pServerExoApp->GetModule()->GetArea())->m_resRef, a, b,
            static_cast<float>(pCreature->m_pPathfindInfo->m_fPersonalSpace),
            pCreature->m_pPathfindInfo->m_fHeight, 1, &hitInfo);
    }
    if (bRenderHexTest != 0) {
        Vector vA = a;
        Vector vB = b;
        vA.z = g_pAppManager->m_pServerExoApp->ComputeHeight(
                   static_cast<CSWSArea*>(g_pAppManager->m_pServerExoApp->GetModule()->GetArea())->m_resRef,
                   vA, 0) +
               0.2f;
        vB.z = g_pAppManager->m_pServerExoApp->ComputeHeight(
            static_cast<CSWSArea*>(g_pAppManager->m_pServerExoApp->GetModule()->GetArea())->m_resRef, vB, 0);
    }
    switch (nResult) {
    case 1:
        break;
    case -2:
        nResult = 0;
        break;
    case -1:
        nResult = 0;
        break;
    case 0:
        nResult = 0;
        break;
    case -3:
        nResult = 0;
        oidOut = hitInfo.m_hitObjectId;
        break;
    default:
        nResult = 0;
        break;
    }
    return nResult;
}

// Six-corner nearest-point scan. -1 is the "nothing was ever closer than FLT_MAX" seed.
int CAvoidCreature::GetClosestPointTo(Vector& v)
{
    int i;
    float fMin = 3.4028235e+38f;
    int nBest = -1;
    for (i = 0; i < 6; i++) {
        float fX = m_vHexPoints[i].x - v.x;
        float fY = m_vHexPoints[i].y - v.y;
        float fZ = m_vHexPoints[i].z - v.z;
        float fDist = fX * fX + fY * fY + fZ * fZ;
        if (fDist < fMin) {
            fMin = fDist;
            nBest = i;
        }
    }
    return nBest;
}

// An outside-the-convex-polygon test, where for each edge the point must lie on the hexagon's
// winding side.
int CAvoidCreature::IsPointInHex(const Vector& v)
{
    for (int i = 0; i < 6; i++) {
        const Vector& a = m_vHexPoints[i];
        const Vector& b = m_vHexPoints[(i + 1) % 6];
        Vector vNormal =
            normalize(-cross(Vector(0.0f, 0.0f, 1.0f), Vector(b.x - a.x, b.y - a.y, b.z - a.z)));
        Vector vDelta = normalize(Vector(v.x - a.x, v.y - a.y, v.z - a.z));
        if (vNormal.x * vDelta.x + vNormal.y * vDelta.y + vNormal.z * vDelta.z < 0.0f) return 0;
    }
    return 1;
}

// Rebuilds the flat xy path as prefix [0, nStart) + the n new points + suffix [nEnd, old) and takes
// ownership of the old buffer. The new count is (nStart - nEnd) * 2 only when the two indices
// differ; the degenerate nStart == nEnd case drops a point instead of duplicating the seam.
int CAvoidCreature::InsertPathSegmentBetween(int nStart, int nEnd, Vector* pv, int n,
                                             CPathfindInformation* pPathInfo)
{
    float* pOld = pPathInfo->m_paWayPoints;
    int nOldCount = pPathInfo->m_nWayPointFloats;
    int i = 0;
    int nExtra;
    int nSame;
    if (nStart == nEnd) {
        nExtra = n * 2 - 2;
        nSame = 1;
    } else {
        nExtra = (nStart - nEnd + n) * 2;
        nSame = 0;
    }
    int nNewCount = nExtra + nOldCount;
    float* pNew = new float[nNewCount];
    int j;
    for (j = 0; j < nStart; j++) {
        pNew[i++] = pOld[j * 2];
        pNew[i++] = pOld[j * 2 + 1];
    }
    for (j = 0; j < n; j++) {
        pNew[i++] = pv[j].x;
        pNew[i++] = pv[j].y;
    }
    for (j = nEnd + nSame; j < nOldCount / 2; j++) {
        pNew[i++] = pOld[j * 2];
        pNew[i++] = pOld[j * 2 + 1];
    }
    pPathInfo->m_paWayPoints = 0;
    pPathInfo->m_nWayPointFloats = 0;
    delete[] pOld;
    pPathInfo->m_paWayPoints = pNew;
    pPathInfo->m_nWayPointFloats = nNewCount;
    return 1;
}

// The debug renderer is compiled out of the release build.
void CAvoidCreature::Render()
{
}
