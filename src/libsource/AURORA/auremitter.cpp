#include "k2stdint.h"
#define PART_DTOR_DECLARED_ONLY  // ~Part is aurmodel.cpp's
#include "port/aslglapi.h"
#if KOTOR1
#define K1_AURORA_LIST
#endif
#include "auremitter.h"
#include "aurmaterial.h"
#include "AURORA/aurmodel.h"
#include "aurcamera.h"
#include "aurscene.h"
#include "aurglcore.h"
#include "Matrix.h"
#include "Vector.h"
#include "math3d.h"

float emitterfadeheight = 5.0f;
int EmitterBounceType = 1;

int totalparticles;

#if !KOTOR1
CAurCamera* g_pWeatherCamera;
#endif
int totalemitters;
float birth;
int renderemitterspheres;
int useoldlightninginterp;

void Detonate(CAurObject* pObject, char* pszName, void* pContext);

void SetEmitterTarget(CAurObject* pObject, char* pszName, void* pContext);

#include <string.h>
#include "port/libcmath.h"
#include "port/crtapi.h"

extern Camera* CurrentCamera;

#include <algorithm>

extern int totalemitters;

extern float birth;



PartEmitter::PartEmitter(MdlNode* pNode) : Part(pNode)
{
    m_fAlphaMid = 0.0f;
    m_fAlphaEnd = 0.0f;
    m_fAlphaStart = 0.0f;
    m_fPercentStart = 255.0f;
    m_fPercentMid = 255.0f;
    m_fPercentEnd = 255.0f;
    m_fRandomBirthRate = 0.0f;
    m_fSizeMid = 0.0f;
    m_fSizeMidY = 0.0f;
    m_fBirthRate = 0.0f;
    m_fBounceCoeff = 0.0f;
    m_fCombineTime = 0.0f;
    m_fDrag = 0.0f;
    m_fFPS = 0.0f;
    m_fFrameEnd = 0.0f;
    m_fFrameStart = 0.0f;
    m_fGrav = 0.0f;
    m_fLifeExp = 0.0f;
    m_fMass = 0.0f;
    m_fP2PBezier2 = 0.0f;
    m_fP2PBezier3 = 0.0f;
    m_fParticleRot = 0.0f;
    m_fRandVel = 0.0f;
    m_fSizeStart = 0.0f;
    m_fSizeEnd = 0.0f;
    m_fSizeStartY = 0.0f;
    m_fSizeEndY = 0.0f;
    m_fSpread = 0.0f;
    m_fThreshold = 0.0f;
    m_fVelocity = 0.0f;
    m_fXSize = 0.0f;
    m_fYSize = 0.0f;
    m_fBlurLength = 1.0f;
    m_fLightningDelay = 0.0f;
    m_fLightningRadius = 0.0f;
    m_fLightningScale = 0.0f;
    m_fLightningSubDiv = 0.0f;
    m_fLightningZigzag = 0.0f;
    m_fTargetSize = 0.0f;
    m_fControlPtRadius = 0.0f;
    m_fControlPtDelay = 0.0f;
    m_fTangentSpread = 0.0f;
    m_fTangentLength = 0.0f;
    m_fDelayTimer = 10000.0f;
    m_fControlPtTimer = 10000.0f;
    m_bDetonate = false;
    m_pParticleMaterial = 0;
    m_fRadius = 1.0f;
    m_fGravityAccel = 0.0f;
    m_pTileData = 0;
    m_spTarget = 0;
    m_spWindManager = 0;

    m_pHitInfo = new CHitInfo(1, CHitInfo::kMaterialAllButTrigger, 0);
    totalemitters++;

#if !KOTOR1  // K1 has no weather emitters
    m_bWeather = false;
#endif
}

// Sets an emitter up from its parsed node: the render-mode and blend names select the draw and
// blending modes, a point-to-point emitter registers its target callback, and the orientation
// basis is seeded from the part's world frame.
void PartEmitter::Initialize()
{
    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);

    if (!strcmp(pNode->m_szRender, "Normal"))
        m_nRenderMode = 1;
    else if (!strcmp(pNode->m_szRender, "Billboard_to_World_Z"))
        m_nRenderMode = 3;
    else if (!strcmp(pNode->m_szRender, "Billboard_to_Local_Z"))
        m_nRenderMode = 2;
    else if (!strcmp(pNode->m_szRender, "Linked"))
        m_nRenderMode = 4;
    else if (!strcmp(pNode->m_szRender, "Aligned_to_World_Z"))
        m_nRenderMode = 5;
    else if (!strcmp(pNode->m_szRender, "Aligned_to_Particle_Dir"))
        m_nRenderMode = 8;
    else if (!strcmp(pNode->m_szRender, "Motion_Blur"))
        m_nRenderMode = 9;

    m_bStarted = false;
    m_nGradientMode = 7;

    // A point-to-point emitter learns its target through this callback. The lifetime argument is
    // the callback's own, not the emitter's range. A node whose target is already selected keeps
    // its own range instead.
    if (pNode->IsPointToPoint()) {
        m_pTargetCallBack = m_pGob->RegisterCallBack(SetEmitterTarget, const_cast<char*>("_EmitterTarget"),
                                              this, 9999.0f, false);
        if (!pNode->IsPointToPointSel())
            m_fGravityAccel = m_fGrav;
    }

    if (!_stricmp(pNode->m_szBlend, "Normal"))
        m_nBlendMode = 0;
    else if (!_stricmp(pNode->m_szBlend, "PunchThrough"))
        m_nBlendMode = 1;
    else
        m_nBlendMode = _stricmp(pNode->m_szBlend, "Punch-Through") ? 2 : 1;

    m_pParticleMaterial = new Material();
    m_pParticleMaterial->LoadTextures(this);

    m_fDelayTimer = AsLightningEmitter() ? 10000.0f : 0.0f;
    m_fControlPtTimer = 10000.0f;

    m_fBirthTimer = 0.0f;
    m_vSpawnRemainder = Vector(0.0f, 0.0f, 0.0f);
    m_vPrevWorldPosition = m_vWorldPosition;
    m_qPrevWorldOrientation = m_qWorldOrientation;

    // The emitter's orientation basis, the three axes new particles are spread along.
    m_vWorldXDir = m_qWorldOrientation.xdir();
    m_vWorldYDir = m_qWorldOrientation.ydir();
    m_vWorldZDir = m_qWorldOrientation.zdir();
}

void PartEmitter::AnimateParticles(float fDeltaT)
{
    if (m_pGob != NULL && m_pGob->m_pTileData != NULL && m_pGob->m_pTileData->m_fFade < 1.0f)
        return;

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode->AsMdlNodeEmitter());

    Vector vTravel;
    if (pNode->IsInheritingLocal())
    {
        if (m_pGob != NULL && m_bStarted)
            vTravel = m_pGob->m_vPosition - m_vInheritPosition;
    }

    if (!m_bStarted)
    {
        GetWorld(m_vWorldPosition, m_qWorldOrientation);
        if (m_pGob != NULL)
        {
            if (pNode->IsInheritingPart() || pNode->IsInheritingLocal())
            {
                m_vInheritPosition = m_pGob->m_vPosition;
                m_qInheritOrientation = m_pGob->m_qOrientation;
            }
        }
        if (pNode->IsInheritingPart())
        {
            m_vInheritPosition = m_vWorldPosition;
            m_qInheritOrientation = m_qWorldOrientation;
        }

        if (m_spTarget.m_pObject != 0)
        {
            Vector vTarget = m_spTarget.m_pObject->GetPosition();
            Quaternion qHere;
            Vector vHere;
            GetWorld(vHere, qHere);
            m_fRadius = magnitude(m_spTarget.m_pObject->GetPosition() - vHere);

            LightningEmitter* pBolt = AsLightningEmitter();
            if (pBolt != NULL)
            {
                m_fBirthRate = m_fRadius * m_fLightningSubDiv + 2.0f;
                Vector vZ = m_qLocalOrientation.zdir();
                int nSeg = static_cast<int>(m_fRadius * m_fNumControlPts + 0.5f);

                pBolt->m_lControlPoints.SetSize(nSeg + 2);
                pBolt->m_lPrevPoints.SetSize(nSeg + 2);
                pBolt->m_lNextPoints.SetSize(nSeg + 2);
                pBolt->m_lControlTangents.SetSize(nSeg + 2);
                pBolt->m_lPrevTangents.SetSize(nSeg + 2);
                pBolt->m_lNextTangents.SetSize(nSeg + 2);

                Vector vDirection(0.0f, 0.0f, 0.0f);
                pBolt->m_lControlPoints[0] = pBolt->m_lNextPoints[0] = vHere;
                pBolt->m_lControlPoints[nSeg + 1] = pBolt->m_lNextPoints[nSeg + 1] = vTarget;

                pBolt->m_lControlTangents[0] = pBolt->m_lNextTangents[0] = vZ * m_fTangentLength;
                pBolt->m_lControlTangents[nSeg + 1] = pBolt->m_lNextTangents[nSeg + 1] =
                    normalize(m_spTarget.m_pObject->GetPosition() - vHere) * m_fTangentLength;

                // The bolt body is a cubic Bezier between the two ends, plus the curve's tangent in
                // the parallel direction list.
                for (int i = 1; i <= nSeg; i++)
                {
                    float fPosition = static_cast<float>(i) / (nSeg + 1);
                    if (fPosition > 1.0f)
                        fPosition = 1.0f;
                    float fRemaining = 1.0f - fPosition;
                    float fStartWeight = fRemaining * fRemaining * fRemaining;
                    float fControl1Weight = 3.0f * fPosition * fRemaining * fRemaining;
                    float fControl2Weight = 3.0f * fPosition * fPosition * fRemaining;
                    float fEndWeight = fPosition * fPosition * fPosition;
                    pBolt->m_lControlPoints[i] = pBolt->m_lNextPoints[i] =
                        vHere * fStartWeight +
                        (vHere + vZ * m_fTangentLength) * fControl1Weight +
                        (vTarget + m_spTarget.m_pObject->GetOrientation().zdir() * m_fTangentLength) *
                            fControl2Weight + vTarget * fEndWeight;

                    fStartWeight = -3.0f * fRemaining * fRemaining;
                    fControl1Weight = 3.0f * fRemaining * (1.0f - 3.0f * fPosition);
                    fControl2Weight = 3.0f * fPosition * (2.0f - 3.0f * fPosition);
                    fEndWeight = 3.0f * fPosition * fPosition;
                    vDirection = vHere * fStartWeight +
                        (vHere + vZ * m_fTangentLength) * fControl1Weight +
                        (vTarget + m_spTarget.m_pObject->GetOrientation().zdir() * m_fTangentLength) *
                            fControl2Weight + vTarget * fEndWeight;
                    vDirection.Normalize();
                    pBolt->m_lControlTangents[i] = pBolt->m_lNextTangents[i] =
                        vDirection * m_fTangentLength;
                }

                Vector vSpan = (m_spTarget.m_pObject->GetPosition() - vHere) / m_fRadius;
                pBolt->m_vJitterAxis = Vector(-vSpan.y, vSpan.z, -vSpan.x);

                pBolt->m_vBoltSpan = m_spTarget.m_pObject->GetPosition() - vHere;
                pBolt->m_vBoltOrigin = vHere;
            }
        }

        m_bStarted = true;
    }

    if (!pNode->IsInheritingLocal())
    {
        m_vPrevWorldPosition = m_vWorldPosition;
        m_qPrevWorldOrientation = m_qWorldOrientation;
    }
    if (pNode->IsInheritingLocal())
    {
        m_vPrevWorldPosition = vTravel + m_vWorldPosition;
        m_qPrevWorldOrientation = m_qWorldOrientation;
    }

    GetWorld(m_vWorldPosition, m_qWorldOrientation);

    m_vWorldXDir = m_qWorldOrientation.xdir();
    m_vWorldYDir = m_qWorldOrientation.ydir();
    m_vWorldZDir = m_qWorldOrientation.zdir();

    Update(fDeltaT);
}

// Quaternion rotation helpers.

extern int quaternionidentityoptimization;
extern int useoldlightninginterp;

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

void PartEmitter::moveParticle(Particle* pParticle, float fDeltaT, int nFlag)
{
    if (pParticle->m_bLanded)
        return;

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);

    Vector v;
    if (nFlag != 0)
    {
        // Rotate the particle's offset out of the previous frame and back into the current one,
        // both about the cached origin.
        v = (m_qWorldOrientation * -m_qPrevWorldOrientation) * (pParticle->m_vPosition - m_vPrevWorldPosition);
        v += m_vWorldPosition;
    }
    else
    {
        v = pParticle->m_vPosition;
    }

    pParticle->m_vPosition = v + pParticle->m_vSpreadVelocity * fDeltaT;
    pParticle->m_vSpreadVelocity.z += m_fMass * -9.81f * fDeltaT;

    m_pHitInfo->ClearOutput();

    // A bouncing emitter reflects the particle's velocity about the hit normal and damps it.
    if (pNode->IsBouncing()
        && currentscene->HitCheck(Vector(), pParticle->m_vPosition, &pParticle->m_vPosition,
                                  m_pHitInfo))
    {
        pParticle->m_vSpreadVelocity = (m_pHitInfo->m_vHitNormal * -2.0f * dot(m_pHitInfo->m_vHitNormal, pParticle->m_vSpreadVelocity) +
                                        pParticle->m_vSpreadVelocity) * m_fBounceCoeff;
    }
}

extern int EmitterBounceType;
extern CAurCamera* g_pWeatherCamera;

void PartEmitter::moveParticleStandard(float fDeltaT)
{
    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);

    // The two node toggles the loop needs, read once.
    int nInheriting = pNode->IsInheriting();
    bool bBouncing = pNode->m_nEmitterFlags & MdlNodeEmitter::kEmitterBouncing;

    // The frame-rate clamps are a fade step of 0.033 s of frame time held between 0.5 and 1,
    // and the frame-time-scaled speed ceiling the bounce test uses.

    // The wind sample, refreshed once per group of six particles.
    Vector vWind;

    float fMagnitude;

    for (int i = 0; i < m_lParticles.m_count; i++)
    {
        Particle* pParticle = m_lParticles[i];
        if (pParticle->m_bLanded)
            continue;

        Vector vPos;
        Vector v;
        vPos = pParticle->m_vPosition;
        if (nInheriting)
        {
            v = (m_qWorldOrientation * -m_qPrevWorldOrientation) * (pParticle->m_vPosition - m_vPrevWorldPosition);
            // The spread velocity turns with the emitter, so its particles follow the new
            // heading.
            pParticle->m_vSpreadVelocity = (m_qWorldOrientation * -m_qPrevWorldOrientation) * pParticle->m_vSpreadVelocity;
            v += m_vWorldPosition;
        }
        else
        {
            v = vPos;
        }

        // For local inherit, add the Gob's movement since the cached origin so the particle
        // keeps its offset from the emitter.
        if (pNode->IsInheritingLocal() && !pNode->IsInheriting() && m_pGob != NULL)
        {
            Vector vDelta = m_pGob->m_vPosition - m_vInheritPosition;
            v += vDelta;
            pParticle->m_vTrailPosition += vDelta;
        }
        // Part inherit applies the same drift, off the emitter's own previous frame origin.
        if (pNode->IsInheritingPart())
        {
            Vector vDelta = m_vWorldPosition - m_vInheritPosition;
            v += vDelta;
            pParticle->m_vTrailPosition += vDelta;
        }

        // The Euler step adds the offset direction, the particle's own spread velocity, and the
        // emitter's inherited velocity scaled by the particle's speed.
        pParticle->m_vPosition = v + pParticle->m_vSpreadVelocity * fDeltaT
                                   + pParticle->m_vVelocity * pParticle->m_fSpeed * fDeltaT;

        // Re-sample the scene's wind once per group of six particles, at the pre-step
        // position, then reuse it for the whole group.
        if (pNode->IsAffectedByWind())
        {
            if (m_lParticles.m_count < 50 || (i % 6) == 0)
                vWind = currentscene->GetWindVector(v, fDeltaT);
            pParticle->m_vPosition += vWind;
        }

        // Gravity on the vertical component alone, then the frame-rate-independent speed decay.
        pParticle->m_vSpreadVelocity.z = pParticle->m_vSpreadVelocity.z + m_fMass * -9.81f * fDeltaT;
        float fSpeed = pParticle->m_fSpeed * (1.0f - fDeltaT);
        pParticle->m_fSpeed = fSpeed < 0.0f ? -fSpeed : fSpeed;

        if (bBouncing)
        {
            m_pHitInfo->ClearOutput();
            // A chunky emitter must exclude its own particles' meshes from the probe, or the
            // particle would collide with itself.
            if (pNode->m_szChunkName[0] != 0)
            {
                m_pHitInfo->m_ignoreList.SetSize(0);
                CAurObject* pChunk = static_cast<ChunkyParticle*>(pParticle)->m_pAurObject;
                if (pChunk != NULL)
                    m_pHitInfo->m_ignoreList.Add(pChunk);
            }

            Vector vNewPos;
            vNewPos.z = pParticle->m_vPosition.z;
            vNewPos.y = pParticle->m_vPosition.y;
            vNewPos.x = pParticle->m_vPosition.x;
            if (currentscene->HitCheck(vPos, vNewPos, &pParticle->m_vPosition, m_pHitInfo) != 0)
            {
#ifdef K2_FIX_ENGINE_BUGS
                fMagnitude = 0.0f;
#endif

                // Bounce mode 2 reflects at the damping factor and re-derives the speed from
                // the result; mode 1 also scales the velocity down.
                if (EmitterBounceType == 1)
                {
                    if (m_fBounceCoeff == 0.0f)
                    {
                        // A fully-damped emitter just kills the particle's velocity, and a
                        // zero magnitude always re-orients below.
                        pParticle->m_vSpreadVelocity = Vector();
                        fMagnitude = 0.0f;
                    }
                    else
                    {
                        float fBounceScale = 0.033f / fDeltaT;
                        if (fBounceScale > 1.0f)
                            fBounceScale = 1.0f;
                        if (fBounceScale < 0.5f)
                            fBounceScale = 0.5f;
                        pParticle->m_vSpreadVelocity =
                            (m_pHitInfo->m_vHitNormal * -2.0f * dot(m_pHitInfo->m_vHitNormal, pParticle->m_vSpreadVelocity) +
                             pParticle->m_vSpreadVelocity) * 0.75f;
                        pParticle->m_vSpreadVelocity.z = pParticle->m_vSpreadVelocity.z * m_fBounceCoeff * fBounceScale;
                        fMagnitude = pParticle->m_vSpreadVelocity.x * pParticle->m_vSpreadVelocity.x
                                   + pParticle->m_vSpreadVelocity.y * pParticle->m_vSpreadVelocity.y
                                   + pParticle->m_vSpreadVelocity.z * pParticle->m_vSpreadVelocity.z;
                    }
                }
                else if (EmitterBounceType == 2)
                {
                    pParticle->m_vSpreadVelocity =
                        (m_pHitInfo->m_vHitNormal * -2.0f * dot(m_pHitInfo->m_vHitNormal, pParticle->m_vSpreadVelocity) +
                         pParticle->m_vSpreadVelocity) * m_fBounceCoeff;
                    fMagnitude = magnitude(pParticle->m_vSpreadVelocity);
                }

                if (EmitterBounceType == 1)
                {
                    if (fMagnitude < 0.5f)
                        goto reorient;
                }
                else if (acosf(m_pHitInfo->m_vHitNormal.x < 0 ? -m_pHitInfo->m_vHitNormal.x : m_pHitInfo->m_vHitNormal.x) > 0.7853982f
                         && acosf(m_pHitInfo->m_vHitNormal.y < 0 ? -m_pHitInfo->m_vHitNormal.y : m_pHitInfo->m_vHitNormal.y) > 0.7853982f
                         && fMagnitude < fDeltaT * 26.0f)
                {
                reorient:
                    pParticle->m_bLanded = true;
                    pParticle->m_qOrientation =
                        RotationArc(Vector(0.0f, 0.0f, 1.0f), m_pHitInfo->m_vHitNormal);
                    pParticle->m_vPosition += m_pHitInfo->m_vHitNormal * 0.02f;
                    pParticle->m_vDirection = m_pHitInfo->m_vHitNormal;
                    if (pNode->m_szChunkName[0] != 0)
                        pParticle->m_vPosition += m_pHitInfo->m_vHitNormal * m_fSizeStart;
                }
            }
        }

#if !KOTOR1  // K1 has no weather emitters
        // A weather emitter re-seats its particles into a wrapping grid around the current
        // weather camera, so the shower follows the camera across the map.
        if (m_bWeather && g_pWeatherCamera)
        {
            Vector vCamera = g_pWeatherCamera->GetPosition();
            static float halfWidth = 5.0f;
            static float halfHeight = 5.0f;
            static float width = halfWidth + halfWidth;
            static float height = halfHeight + halfHeight;
            Vector vOffset = pParticle->m_vPosition - vCamera;
            vOffset.x += halfWidth;
            vOffset.y += halfHeight;
            if (vOffset.x >= 0.0f)
                vOffset.x = fmodf(vOffset.x, width) - halfWidth;
            else
                vOffset.x = fmodf(vOffset.x, width) + halfWidth;
            if (vOffset.y >= 0.0f)
                vOffset.y = fmodf(vOffset.y, height) - halfHeight;
            else
                vOffset.y = fmodf(vOffset.y, height) + halfHeight;
            pParticle->m_vPosition = vCamera + vOffset;
        }
#endif
    }

    // Cache the reference pose the inherit arms read next frame.
    if (m_pGob != NULL && (pNode->m_nEmitterFlags & MdlNodeEmitter::kEmitterInheritingLocal))
    {
        m_vInheritPosition = m_pGob->m_vPosition;
        m_qInheritOrientation = m_pGob->m_qOrientation;
    }
    else if ((pNode->m_nEmitterFlags & MdlNodeEmitter::kEmitterInheritingPart))
    {
        m_vInheritPosition = m_vWorldPosition;
        m_qInheritOrientation = m_qWorldOrientation;
    }
}

void PartEmitter::moveParticleP2PBezier(float fDeltaT)
{
    Vector v;
    Vector vTarget;
    Vector vStep;

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
    int bInheriting = pNode->m_nEmitterFlags & MdlNodeEmitter::kEmitterInheriting;

    vTarget = m_spTarget.m_pObject->GetPosition();
    if (m_fTargetSize != 0.0f)
    {
        Vector vRandom;
        int nRandom = rand_wincompatible();
        if (nRandom & 1)
            vRandom.x = nRandom % static_cast<int>(m_fTargetSize * 50.0f) / 100.0f;
        else
            vRandom.x = -(nRandom % static_cast<int>(m_fTargetSize * 50.0f)) / 100.0f;
        nRandom = rand_wincompatible();
        if (nRandom & 1)
            vRandom.y = nRandom % static_cast<int>(m_fTargetSize * 50.0f) / 100.0f;
        else
            vRandom.y = -(nRandom % static_cast<int>(m_fTargetSize * 50.0f)) / 100.0f;
        nRandom = rand_wincompatible();
        if (nRandom & 1)
            vRandom.z = nRandom % static_cast<int>(m_fTargetSize * 50.0f) / 100.0f;
        else
            vRandom.z = -(nRandom % static_cast<int>(m_fTargetSize * 50.0f)) / 100.0f;
        vTarget += vRandom;
    }

    bool bBouncing = pNode->IsBouncing();

    for (int i = 0; i < m_lParticles.m_count; i++)
    {
        Particle* pParticle = m_lParticles[i];
        Vector vPos = pParticle->m_vPosition;
        if (bInheriting)
        {
            v = (m_qWorldOrientation * -m_qPrevWorldOrientation) * (pParticle->m_vPosition - m_vPrevWorldPosition);
            pParticle->m_vSpreadVelocity = (m_qWorldOrientation * -m_qPrevWorldOrientation) * pParticle->m_vSpreadVelocity;
            v += m_vWorldPosition;
        }
        else
        {
            v = pParticle->m_vPosition;
        }

        if (pNode->IsAffectedByWind())
            vStep = v + fDeltaT * pParticle->m_vSpreadVelocity + currentscene->GetWindVector(v, fDeltaT);
        else
            vStep = v + fDeltaT * pParticle->m_vSpreadVelocity;

        float fTime = pParticle->m_fAge / m_fLifeExp;
        if (fTime > 1.0f)
            fTime = 1.0f;
        float fStart = (1.0f - fTime) * ((1.0f - fTime) * (1.0f - fTime));
        float fControl1 = 3.0f * fTime * (1.0f - fTime) * (1.0f - fTime);
        float fControl2 = 3.0f * fTime * fTime * (1.0f - fTime);
        float fEnd = fTime * fTime * fTime;
        Vector vBezier = fStart * m_vWorldPosition +
            fControl1 * (m_vWorldPosition + m_fP2PBezier2 * m_vWorldZDir) +
            fControl2 * (vTarget + m_spTarget.m_pObject->GetOrientation().zdir() * m_fP2PBezier3) +
            fEnd * vTarget;
        float fBlend = powf(fEnd, m_fCombineTime);
        vStep = fBlend * vBezier + (1.0f - fBlend) * vStep;
        pParticle->m_vPosition = vStep + (pParticle->m_fSpeed * pParticle->m_vVelocity) * fDeltaT;
        pParticle->m_vSpreadVelocity.z += m_fMass * -9.81f * fDeltaT;
        pParticle->m_fSpeed = (1.0f - fDeltaT) * pParticle->m_fSpeed;
        if (pParticle->m_fSpeed < 0.0f)
            pParticle->m_fSpeed *= -1.0f;

        m_pHitInfo->ClearOutput();
        if (bBouncing)
        {
            v = pParticle->m_vPosition;
            if (pNode->m_szChunkName[0] != 0)
            {
                m_pHitInfo->m_ignoreList.SetSize(0);
                CAurObject* pChunk = static_cast<ChunkyParticle*>(pParticle)->m_pAurObject;
                if (pChunk != NULL)
                    m_pHitInfo->m_ignoreList.Add(pChunk);
                vStep = (pParticle->m_vPosition - vPos) * m_fSizeStart + pParticle->m_vPosition;
            }
            else
            {
                vStep = pParticle->m_vPosition;
            }

            if (currentscene->HitCheck(vPos, vStep, &pParticle->m_vPosition, m_pHitInfo) != 0)
            {
                pParticle->m_vSpreadVelocity =
                    ((-2.0f * m_pHitInfo->m_vHitNormal) * dot(m_pHitInfo->m_vHitNormal, pParticle->m_vSpreadVelocity) +
                     pParticle->m_vSpreadVelocity) * m_fBounceCoeff;
                pParticle->m_vPosition += m_pHitInfo->m_vHitNormal * 0.005f;
                if (pParticle->m_vSpreadVelocity.x * pParticle->m_vSpreadVelocity.x +
                    pParticle->m_vSpreadVelocity.y * pParticle->m_vSpreadVelocity.y +
                    pParticle->m_vSpreadVelocity.z * pParticle->m_vSpreadVelocity.z < 0.5f)
                {
                    pParticle->m_bLanded = true;
                    pParticle->m_qOrientation =
                        RotationArc(Vector(0.0f, 0.0f, 1.0f), m_pHitInfo->m_vHitNormal);
                    pParticle->m_vPosition += m_pHitInfo->m_vHitNormal * 0.02f;
                    pParticle->m_vDirection = m_pHitInfo->m_vHitNormal;
                }
                if (pNode->m_szChunkName[0] != 0)
                    pParticle->m_vPosition += m_fSizeStart * m_pHitInfo->m_vHitNormal;
            }
        }
    }
}

void PartEmitter::moveParticleP2PGrav(float fDeltaT)
{
    Vector v;
    Vector vTarget;
    Vector vStep;
    Vector vDelta;
    Vector vPush;

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
    bool bInheriting = pNode->IsInheriting();

    // The far end of the curve is the target's live position, jittered on each axis within the
    // emitter's wander range.
    vTarget = m_spTarget.m_pObject->GetPosition();
    if (m_fTargetSize != 0.0f)
    {
        Vector vRandom;
        int nRandom = rand_wincompatible();
        if (nRandom & 1)
            vRandom.x = nRandom % static_cast<int>(m_fTargetSize * 50.0f) / 100.0f;
        else
            vRandom.x = -(nRandom % static_cast<int>(m_fTargetSize * 50.0f)) / 100.0f;
        nRandom = rand_wincompatible();
        if (nRandom & 1)
            vRandom.y = nRandom % static_cast<int>(m_fTargetSize * 50.0f) / 100.0f;
        else
            vRandom.y = -(nRandom % static_cast<int>(m_fTargetSize * 50.0f)) / 100.0f;
        nRandom = rand_wincompatible();
        if (nRandom & 1)
            vRandom.z = nRandom % static_cast<int>(m_fTargetSize * 50.0f) / 100.0f;
        else
            vRandom.z = -(nRandom % static_cast<int>(m_fTargetSize * 50.0f)) / 100.0f;
        vTarget += vRandom;
    }

    bool bBouncing = pNode->IsBouncing();

    for (int i = 0; i < m_lParticles.m_count; i++)
    {
        Particle* pParticle = m_lParticles[i];
        Vector vPos = pParticle->m_vPosition;
        if (bInheriting)
        {
            v = (m_qWorldOrientation * -m_qPrevWorldOrientation) * (pParticle->m_vPosition - m_vPrevWorldPosition);
            pParticle->m_vSpreadVelocity = (m_qWorldOrientation * -m_qPrevWorldOrientation) * pParticle->m_vSpreadVelocity;
            v += m_vWorldPosition;
        }
        else
        {
            v = pParticle->m_vPosition;
        }

        // For Gob inherit, re-rotate the particle's offset between the cached and current Gob
        // orientations, then re-base it on the Gob's live position.
        if (pNode->IsInheritingLocal() && !pNode->IsInheriting() && m_pGob != NULL)
        {
            Vector vOffset = v - m_vInheritPosition;
            v = m_pGob->m_qOrientation * (-m_qInheritOrientation * vOffset);
            Vector vTranslation = m_pGob->m_vPosition - m_vInheritPosition;
            v += vTranslation;
            pParticle->m_vTrailPosition += vTranslation;
            v += m_vInheritPosition;
            pParticle->m_vSpreadVelocity =
                m_pGob->m_qOrientation * (-m_qInheritOrientation * pParticle->m_vSpreadVelocity);
        }

        // Part inherit does the same double rotation, taken off the emitter's own frame
        // origins, with the trail position re-expressed around the Gob.
        if (pNode->IsInheritingPart() && m_pGob != NULL)
        {
            Vector vOffset = v - m_vInheritPosition;
            v = m_pGob->m_qOrientation * (-m_qInheritOrientation * vOffset);
            Vector vTranslation = m_vWorldPosition - m_vInheritPosition;
            v += vTranslation;
            pParticle->m_vTrailPosition += vTranslation;
            pParticle->m_vTrailPosition = pParticle->m_vTrailPosition - m_pGob->m_vPosition;
            pParticle->m_vTrailPosition =
                m_pGob->m_qOrientation * (-m_qInheritOrientation * pParticle->m_vTrailPosition);
            pParticle->m_vTrailPosition = pParticle->m_vTrailPosition + m_pGob->m_vPosition;
            v += m_vInheritPosition;
            pParticle->m_vSpreadVelocity =
                m_pGob->m_qOrientation * (-m_qInheritOrientation * pParticle->m_vSpreadVelocity);
        }

        // The Euler step, then the wind sample, which is passed the pre-step position.
        vStep = v + fDeltaT * pParticle->m_vSpreadVelocity;
        if (pNode->IsAffectedByWind())
            vStep += currentscene->GetWindVector(v, fDeltaT);

        // The homing pull. A particle already inside the arrival radius ends here; its age is
        // set to the emitter lifetime and the call returns.
        vDelta = vTarget - v;
        float fDistSq = dot(vDelta, vDelta);
        float fThresholdSq = m_fThreshold * m_fThreshold;
        if (fDistSq <= fThresholdSq)
        {
            pParticle->m_fAge = m_fLifeExp;
            return;
        }

        // Damp the spread velocity, then accelerate along the unit line to the target: the
        // same push is added to the velocity outright and to the position by one more dt.
        pParticle->m_vSpreadVelocity = powf(m_fDrag, fDeltaT) * pParticle->m_vSpreadVelocity;
        vPush = normalize(vDelta) * m_fGrav * fDeltaT;
        vStep += vPush * fDeltaT;
        pParticle->m_vSpreadVelocity += vPush;

        // The travel direction is this frame's actual displacement, not the aim vector.
        vDelta = vStep - v;
        Vector& vDirection = pParticle->m_vDirection;
        if (!equal(vDelta, Vector()))
            vDirection = normalize(vDelta);

        // Arrival is re-tested against the segment the particle swept, and a near miss only
        // resets the age (it does not return).
        vDelta = segmentproject(v, vStep, vTarget);
        vDelta = vTarget - vDelta;
        if (dot(vDelta, vDelta) <= fThresholdSq)
            pParticle->m_fAge = m_fLifeExp;

        pParticle->m_vPosition = vStep + (pParticle->m_fSpeed * pParticle->m_vVelocity) * fDeltaT;

        // Gravity on the vertical velocity, then the frame-rate-independent speed decay.
        pParticle->m_vSpreadVelocity.z = pParticle->m_vSpreadVelocity.z + m_fMass * -9.81f * fDeltaT;
        pParticle->m_fSpeed = (1.0f - fDeltaT) * pParticle->m_fSpeed;
        if (pParticle->m_fSpeed < 0.0f)
            pParticle->m_fSpeed *= -1.0f;

        m_pHitInfo->ClearOutput();

        if (bBouncing)
        {
            v = pParticle->m_vPosition;
            if (pNode->m_szChunkName[0])
            {
                m_pHitInfo->m_ignoreList.SetSize(0);
                CAurObject* pChunk = static_cast<ChunkyParticle*>(pParticle)->m_pAurObject;
                if (pChunk)
                    m_pHitInfo->m_ignoreList.Add(pChunk);
                vStep = (pParticle->m_vPosition - vPos) * m_fSizeStart + pParticle->m_vPosition;
            }
            else
            {
                vStep = pParticle->m_vPosition;
            }

            if (currentscene->HitCheck(vPos, vStep, &pParticle->m_vPosition, m_pHitInfo))
            {
                pParticle->m_vSpreadVelocity =
                    ((-2.0f * m_pHitInfo->m_vHitNormal) * dot(m_pHitInfo->m_vHitNormal, pParticle->m_vSpreadVelocity) +
                     pParticle->m_vSpreadVelocity) * m_fBounceCoeff;
                pParticle->m_vPosition += m_pHitInfo->m_vHitNormal * 0.005f;
                if (pParticle->m_vSpreadVelocity.x * pParticle->m_vSpreadVelocity.x +
                    pParticle->m_vSpreadVelocity.y * pParticle->m_vSpreadVelocity.y +
                    pParticle->m_vSpreadVelocity.z * pParticle->m_vSpreadVelocity.z < 0.5f)
                {
                    pParticle->m_bLanded = true;
                    pParticle->m_qOrientation =
                        RotationArc(Vector(0.0f, 0.0f, 1.0f), m_pHitInfo->m_vHitNormal);
                    pParticle->m_vPosition += m_pHitInfo->m_vHitNormal * 0.02f;
                    vDirection = m_pHitInfo->m_vHitNormal;
                }
                if (pNode->m_szChunkName[0])
                    pParticle->m_vPosition += m_fSizeStart * m_pHitInfo->m_vHitNormal;
            }
        }
    }

    // Cache the Gob pose the inherit arms read next frame.
    if (m_pGob != NULL && (pNode->m_nEmitterFlags & MdlNodeEmitter::kEmitterInheritingLocal))
    {
        m_vInheritPosition = m_pGob->m_vPosition;
        m_qInheritOrientation = m_pGob->m_qOrientation;
    }
    else if (pNode->m_nEmitterFlags & MdlNodeEmitter::kEmitterInheritingPart)
    {
        m_vInheritPosition = m_vWorldPosition;
#ifdef K2_FIX_ENGINE_BUGS
        if (m_pGob != NULL)
#endif
            m_qInheritOrientation = m_pGob->m_qOrientation;
    }
}

#if !KOTOR1  // K1 has no memory report
void PartEmitter::printMemory()
{
    Part::printMemory();
    printf(
        " -> PartEmitter: %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, "
        "%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, "
        "%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, "
        "%d, %d, %d, %d, %d, %d, %d, %d, %d\n",
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_nBlendMode)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fAlphaEnd)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fAlphaStart)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fBirthRate)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fBounceCoeff)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fCombineTime)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fDrag)), static_cast<int>(K2_OFFSETOF(PartEmitter, m_fFPS)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fFrameEnd)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fFrameStart)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fGrav)), static_cast<int>(K2_OFFSETOF(PartEmitter, m_fLifeExp)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fMass)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fP2PBezier2)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fP2PBezier3)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fParticleRot)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fRandVel)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fSizeStart)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fSizeEnd)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fSizeStartY)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fSizeEndY)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fSpread)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fThreshold)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fVelocity)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fXSize)), static_cast<int>(K2_OFFSETOF(PartEmitter, m_fYSize)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fBlurLength)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fLightningDelay)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fLightningRadius)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fLightningScale)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fLightningSubDiv)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fLightningZigzag)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fBirthTimer)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fRadius)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fGravityAccel)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fAlphaMid)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fPercentStart)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fPercentMid)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fPercentEnd)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fSizeMid)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fSizeMidY)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fRandomBirthRate)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fDelayTimer)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fControlPtTimer)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fTargetSize)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fNumControlPts)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fControlPtRadius)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fControlPtDelay)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fTangentSpread)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_fTangentLength)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_nRenderMode)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, _pad130)), static_cast<int>(K2_OFFSETOF(PartEmitter, m_vColorMid)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_vWorldXDir)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_vWorldYDir)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_vWorldZDir)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_vSpawnRemainder)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_vInheritPosition)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_vWorldPosition)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_vPrevWorldPosition)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_vColorEnd)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_vColorStart)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_qInheritOrientation)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_qWorldOrientation)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_qPrevWorldOrientation)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_spWindManager)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_lParticles)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_lFreeParticles)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_pParticleMaterial)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_spTarget)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_pHitInfo)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_pTileData)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_pTargetCallBack)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_nGradientMode)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_bDetonate)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_bStarted)),
        static_cast<int>(K2_OFFSETOF(PartEmitter, m_bWeather)));
}
#endif // !KOTOR1

PartEmitter* PartEmitter::AsPartEmitter() { return this; }

LightningEmitter* PartEmitter::AsLightningEmitter() { return 0; }

PartEmitter::~PartEmitter()
{
    // Raw pointer member, so the hit record needs an explicit delete.
    delete m_pHitInfo;

    // Free every particle; the lists' own destructors free their arrays.
    for (int i = m_lParticles.m_count - 1; i >= 0; i--)
    {
        Particle* pParticle = m_lParticles.m_pData[i];
        m_lParticles.DelIndex(i);
        delete pParticle;
    }

    for (int i = m_lFreeParticles.m_count - 1; i >= 0; i--)
    {
        Particle* pParticle = m_lFreeParticles.m_pData[i];
        m_lFreeParticles.DelIndex(i);
        delete pParticle;
    }

    // Leave the scene's wind manager before the part goes away.
    if (m_spWindManager.m_pObject)
        m_spWindManager.m_pObject->DeregisterWindyEmitter(this);

    // The scene removes the part itself, not its Gob.
    if (m_pGob)
        Scene::RemoveFromSceneManager(this);

    delete m_pParticleMaterial;

    totalemitters--;
}

Part* MdlNodeEmitter::InternalCreateInstance(Gob* pGob)
{
    // The node's kind name picks the part class. Only "Explosion" does anything with the Gob,
    // registering the "Detonate" callback before the part is initialised.
    PartEmitter* pPart;
    if (strcmp(m_szUpdate, "Fountain") == 0)
        pPart = new FountainEmitter(this);
    else if (strcmp(m_szUpdate, "Explosion") == 0)
    {
        pPart = new ExplosionEmitter(this);
        if (pGob)
            pGob->RegisterCallBack(Detonate, const_cast<char*>("Detonate"), pPart, 9999.0f, false);
    }
    else if (strcmp(m_szUpdate, "Single") == 0)
        pPart = new SingleEmitter(this);
    else
        pPart = new LightningEmitter(this);

    pPart->m_pGob = pGob;
    pPart->Initialize();
    return pPart;
}

FountainEmitter::FountainEmitter(MdlNode* pNode) : PartEmitter(pNode) {}

ExplosionEmitter::ExplosionEmitter(MdlNode* pNode) : PartEmitter(pNode) {}

SingleEmitter::SingleEmitter(MdlNode* pNode) : PartEmitter(pNode) {}

LightningEmitter::LightningEmitter(MdlNode* pNode) : PartEmitter(pNode)
{
    m_fLightningScale = 0.0f;
    m_vJitterAxis.x = 0.0f;
    m_vJitterAxis.y = 0.0f;
    m_vJitterAxis.z = 0.0f;
    m_nActiveBranches = 0;
    m_bIsBranch = false;
}

LightningEmitter::~LightningEmitter()
{
    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode->AsMdlNodeEmitter());
    if (m_lBranches.m_count != 0)
    {
        for (int64_t i = 0; i < pNode->m_nNumBranches; i++)
        {
            if (m_lBranches.m_pData[i]->m_spTarget.m_pObject != NULL)
                delete m_lBranches.m_pData[i]->m_spTarget.m_pObject;
            delete m_lBranches.m_pData[i];
        }
    }
}

void SetEmitterTarget(CAurObject* pObject, char* pszEvent, void* pData);

void LightningEmitter::Initialize()
{
    PartEmitter::Initialize();
    m_fLifeExp = 1.0f;
    m_pTargetCallBack = m_pGob->RegisterCallBack(SetEmitterTarget, const_cast<char*>("_EmitterTarget"), this,
                                           9999.0f, false);
    m_nGradientMode = 6;

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode->AsMdlNodeEmitter());
    m_lBranches.SetSize(pNode->m_nNumBranches);
    m_lBranchStartIndices.SetSize(pNode->m_nNumBranches);

    for (int i = 0; i < pNode->m_nNumBranches; i++)
    {
        m_lBranches.m_pData[i] = new LightningEmitter(m_pNode);
        m_lBranches.m_pData[i]->InitializeBranch();
    }
}

void LightningEmitter::InitializeBranch()
{
    PartEmitter::Initialize();
    m_pNode->ControlDispatch(this, -1.0f, 0.0f, 1.0f);

    m_lControlPoints.SetSize(2);
    m_lPrevPoints.SetSize(2);
    m_lNextPoints.SetSize(2);
    m_lControlTangents.SetSize(2);
    m_lPrevTangents.SetSize(2);
    m_lNextTangents.SetSize(2);

    m_lBranches.SetSize(0);
    m_lBranchStartIndices.SetSize(0);

    m_bIsBranch = true;

    m_spTarget = static_cast<CAurObject*>(new Gob(const_cast<char*>("_AUR_lightningbranch")));  // idiom-exempt: Gob.h does not model the CAurObject base (Gob.cpp/Camera.h precedent)

    m_fXSize = 0.0f;
    m_fYSize = 0.0f;
    m_fTargetSize = 0.0f;
    m_fDelayTimer = m_fLightningDelay;
    m_fControlPtTimer = m_fControlPtDelay;
}

void LightningEmitter::UpdateBranches()
{
    int i;
    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode->AsMdlNodeEmitter());
    if (pNode->m_nNumBranches == 0)
        return;

    m_nActiveBranches = rand_wincompatible() % (pNode->m_nNumBranches + 1);

    for (i = 0; i < m_nActiveBranches; i++)
    {
        float fScale = static_cast<float>(rand_wincompatible() % 80) / 100.0f + 0.1f;

        m_lBranches[i]->m_fSizeStart = m_fSizeStart * fScale;
        m_lBranches[i]->m_fSizeMid = m_fSizeMid * fScale;
        m_lBranches[i]->m_fSizeEnd = m_fSizeEnd * fScale;
        m_lBranches[i]->m_fSizeStartY = m_fSizeStartY * fScale;
        m_lBranches[i]->m_fSizeMidY = m_fSizeMidY * fScale;
        m_lBranches[i]->m_fSizeEndY = m_fSizeEndY * fScale;

        m_lBranchStartIndices[i] = static_cast<int>(static_cast<float>(m_lParticles.m_count) * fScale);

        m_lBranches[i]->m_vWorldPosition = m_lBranches[i]->m_lControlPoints[0] =
            m_lParticles[m_lBranchStartIndices[i]]->m_vPosition;

        float fYaw = static_cast<float>(-(rand_wincompatible() % 45));
        float fRoll = static_cast<float>(rand_wincompatible() % 360);
        m_lBranches[i]->m_lControlTangents[0] =
            YawPitchRoll(fYaw, 0.0f, fRoll) * (m_fTangentLength * m_vJitterAxis);

        if (fScale > 0.5f)
        {
            m_lBranches[i]->m_spTarget.m_pObject->SetPosition(
                m_spTarget.m_pObject->GetPosition());
            m_lBranches[i]->m_lControlPoints[1] = m_spTarget.m_pObject->GetPosition();
            m_lBranches[i]->m_fTargetSize = m_fTargetSize;
            m_lBranches[i]->m_fBirthRate =
                m_fLightningSubDiv * magnitude(m_spTarget.m_pObject->GetPosition() - m_lParticles[m_lBranchStartIndices[i]]->m_vPosition) + 2.0f;
            m_lBranches[i]->m_lControlTangents[1] =
                m_lControlTangents[m_lControlTangents.m_count - 1];
        }
        else
        {
            Vector vSpan = m_lParticles[m_lParticles.m_count - 1]->m_vPosition -
                           m_lParticles[0]->m_vPosition;

            float fSeg = magnitude(vSpan) * 0.5f *
                         (static_cast<float>(rand_wincompatible() % 75) / 100.0f + 0.25f);
            if (fSeg != 0.0f)
            {
                Vector vAdj =
                    YawPitchRoll(0.0f, static_cast<float>(rand_wincompatible() % 360), 0.0f) * (m_vJitterAxis * fSeg);
                Vector vNew = m_lBranches[i]->m_lControlPoints[0] +
                              vSpan * (static_cast<float>(rand_wincompatible() % 25) / 100.0f + 0.25f) + vAdj;

                m_lBranches[i]->m_spTarget.m_pObject->SetPosition(vNew);
                m_lBranches[i]->m_fBirthRate =
                    m_fLightningSubDiv * magnitude(vNew - m_lParticles[m_lBranchStartIndices[i]]->m_vPosition) + 2.0f;
                m_lBranches[i]->m_lControlTangents[1] =
                    m_lBranches[i]->m_lControlTangents[0];
            }
            else
            {
                m_lBranches[i]->m_fBirthRate = 0.0f;
                m_lBranches[i]->m_spTarget.m_pObject->SetPosition(m_lParticles[m_lBranchStartIndices[i]]->m_vPosition);
            }

            m_lBranches[i]->m_fTargetSize = 0.0f;
            m_lBranches[i]->m_lControlPoints[1] =
                m_lBranches[i]->m_spTarget.m_pObject->GetPosition();

        // Both operands are the same element, so the expression self-subtracts.
            Vector vAxis;
            vAxis = normalize(m_lBranches[i]->m_lControlPoints[1] -
                              m_lBranches[i]->m_lControlPoints[1]);
            m_lBranches[i]->m_vJitterAxis = Vector(-vAxis.y, vAxis.z, -vAxis.x);
        }

        m_lBranches[i]->m_vBoltSpan =
            m_lBranches[i]->m_spTarget.m_pObject->GetPosition() -
            m_lBranches[i]->m_vWorldPosition;
        m_lBranches[i]->m_vBoltOrigin = m_lBranches[i]->m_vWorldPosition;
    }
}

void LightningEmitter::UpdateControlPoints()
{
    int j;
    int i;
    int nYawRange = static_cast<int>(m_fControlPtRadius * 100.0f);
    int nPitchRange = static_cast<int>(m_fTangentSpread * 100.0f);
    Vector vTarget = m_spTarget.m_pObject->GetPosition();

    // The segment count is the target distance at the emitter's own point density, rounded.
    int nSeg = static_cast<int>(magnitude(vTarget - m_vWorldPosition) * m_fNumControlPts + 0.5f);
    int nCount = nSeg + 2;

    // Only a changed point count rebuilds the ladder; otherwise the previous frame's geometry
    // stands and only the jitter and particle placement below are redone.
    if (nCount != m_lControlPoints.m_count)
    {
        if (nCount > m_lControlPoints.m_count)
        {
            Vector vLast = m_lControlPoints[m_lControlPoints.m_count - 1];
            m_lControlPoints.SetSize(nCount);
            m_lControlTangents.SetSize(nCount);
            m_lControlPoints[nSeg + 1].x = vLast.x;
            m_lControlPoints[nSeg + 1].y = vLast.y;
            m_lControlPoints[nSeg + 1].z = vLast.z;
            m_lPrevPoints.SetSize(nCount);
            m_lNextPoints.SetSize(nCount);
            m_lPrevTangents.SetSize(nCount);
            m_lNextTangents.SetSize(nCount);
        }
        else
        {
            m_lControlPoints[nSeg + 1] = m_lControlPoints[m_lControlPoints.m_count - 1];

            // Shrinking drops the six lists' last entries in place; SetSize would reallocate a
            // smaller buffer.
            while (nCount < m_lControlPoints.m_count) {
                m_lControlPoints.DelIndex(m_lControlPoints.m_count - 1);
                m_lPrevPoints.DelIndex(m_lPrevPoints.m_count - 1);
                m_lNextPoints.DelIndex(m_lNextPoints.m_count - 1);
                m_lControlTangents.DelIndex(m_lControlTangents.m_count - 1);
                m_lPrevTangents.DelIndex(m_lPrevTangents.m_count - 1);
                m_lNextTangents.DelIndex(m_lNextTangents.m_count - 1);
            }
        }

        // The two end directions are the emitter's world up-axis at the head and the direction to
        // the target at the tail. Both are scaled by the emitter's bolt radius.
        Vector vUp = m_qLocalOrientation.zdir();

        m_lControlTangents.m_pData[0] = vUp * m_fTangentLength;
        m_lControlTangents.m_pData[nSeg + 1] = normalize(vTarget - m_vWorldPosition) * m_fTangentLength;

        // The interior points and their tangents.
        Vector vDir;
        {
            for (i = 1; i < m_lControlPoints.m_count - 1; i++)
            {
                float fT = static_cast<float>(i) / static_cast<float>(m_lControlPoints.m_count - 1);
                if (fT > 1.0f)
                    fT = 1.0f;
                float fU = 1.0f - fT;
                float fW0 = fU * fU * fU;
                float fW1 = 3.0f * fT * fU * fU;
                float fW2 = 3.0f * fT * fT * fU;
                float fW3 = fT * fT * fT;

                m_lControlPoints[i] =
                    m_lControlPoints[0] * fW0
                  + (m_lControlPoints[0] + vUp * m_fTangentLength) * fW1
                  + (m_lControlPoints[m_lControlPoints.m_count - 1] +
                     m_spTarget.m_pObject->GetOrientation().zdir() * m_fTangentLength)
                    * fW2
                  + m_lControlPoints[m_lControlPoints.m_count - 1] * fW3;

                fW0 = -3.0f * fU * fU;
                fW1 = 3.0f * fU * (1.0f - 3.0f * fT);
                fW2 = 3.0f * fT * (2.0f - 3.0f * fT);
                fW3 = 3.0f * fT * fT;
                vDir =
                    m_lControlPoints[0] * fW0
                  + (m_lControlPoints[0] + vUp * m_fTangentLength) * fW1
                  + (m_lControlPoints[m_lControlPoints.m_count - 1] +
                     m_spTarget.m_pObject->GetOrientation().zdir() * m_fTangentLength)
                    * fW2
                  + m_lControlPoints[m_lControlPoints.m_count - 1] * fW3;
                vDir.Normalize();
                m_lControlTangents.m_pData[i] = vDir * m_fTangentLength;
            }
        }
    }

    for (i = 0; i < m_lControlPoints.m_count; i++)
    {
        m_lPrevPoints.m_pData[i] = m_lNextPoints.m_pData[i];
        m_lPrevTangents.m_pData[i] = m_lNextTangents.m_pData[i];

        if (i == 0 || i == m_lControlPoints.m_count - 1)
        {
            m_lNextPoints.m_pData[i] = m_lControlPoints[i];
            if (i == 0)
                m_lNextTangents.m_pData[i] = m_qWorldOrientation.zdir() * m_fTangentLength;
            else
                m_lNextTangents.m_pData[i] = normalize(m_spTarget.m_pObject->GetPosition() -
                                                   m_vWorldPosition) * m_fTangentLength;
            if (m_bIsBranch)
                m_lPrevPoints.m_pData[i] = m_lNextPoints.m_pData[i];
        }
        else
        {
            float fYaw;
            if (nYawRange != 0)
            {
                fYaw = static_cast<float>(rand_wincompatible() % nYawRange) * 0.01f;
                if (rand_wincompatible() & 1)
                    fYaw = -fYaw;
                m_lNextPoints.m_pData[i] =
                    YawPitchRoll(0.0f, static_cast<float>(rand_wincompatible() % 360), 0.0f) * (m_vJitterAxis * fYaw) +
                    m_lControlPoints[i];
            }
            else
            {
                m_lNextPoints.m_pData[i] = m_lControlPoints[i];
            }

            if (nPitchRange != 0)
            {
                fYaw = static_cast<float>(rand_wincompatible() % nPitchRange) * 0.01f;
                if (rand_wincompatible() & 1)
                    fYaw = -fYaw;
                float fPitch = static_cast<float>(rand_wincompatible() % nPitchRange) * 0.01f;
                if (rand_wincompatible() & 1)
                    fPitch = -fPitch;
                m_lNextTangents.m_pData[i] = YawPitchRoll(fYaw, fPitch, 0.0f) * m_lControlTangents.m_pData[i];
            }
            else
            {
                m_lNextTangents.m_pData[i] = m_lControlTangents.m_pData[i];
            }
            if (m_bIsBranch)
                m_lPrevPoints.m_pData[i] = m_lNextPoints.m_pData[i];
        }
    }

    // Place every particle along the polyline.
    j = 1;
    float fLo = 0.0f;
    float fHi = 1.0f / static_cast<float>(m_lPrevPoints.m_count - 1);

    for (i = 1; i < m_lParticles.m_count; i++)
    {
        float fT = static_cast<float>(i) / static_cast<float>(m_lParticles.m_count - 1);

        while (fT > fHi)
        {
            float fStep = 1.0f / static_cast<float>(m_lPrevPoints.m_count - 1);
            fLo = fHi;
            fHi += fStep;
            if (j + 1 >= m_lPrevPoints.m_count)
            {
                fLo -= fStep;
                fHi -= fStep;
                break;
            }
            j++;
        }

        float fLocal = (fT - fLo) / (fHi - fLo);
        if (fLocal > 1.0f)
            fLocal = 1.0f;
        float fInv = 1.0f - fLocal;

        float fFinalA = fInv * fInv * fInv;
        float fFinalB = 3.0f * fLocal * fInv * fInv;
        float fFinalC = 3.0f * fLocal * fLocal * fInv;
        float fFinalD = fLocal * fLocal * fLocal;
        m_lParticles.m_pData[i]->m_vPosition =
            m_lPrevPoints.m_pData[j - 1] * fFinalA
          + (m_lPrevPoints.m_pData[j - 1] + m_lPrevTangents.m_pData[j - 1]) * fFinalB
          + (m_lPrevPoints.m_pData[j] - m_lPrevTangents.m_pData[j]) * fFinalC
          + m_lPrevPoints.m_pData[j] * fFinalD;
    }
}

#if defined(K2_MOBILE_OPT) && !KOTOR1
static float& Max(float& fA, float& fB);
#endif
extern volatile float s_fLightningLimit __attribute__((visibility("hidden")));

void ConstrainBirthrateLightning(PartEmitter* pEmitter);
void LightningEmitter::Update(float fDeltaT)
{
    ConstrainBirthrateLightning(this);

    int nParticles = static_cast<int>(m_fBirthRate);
    Vector vDirection;
    Vector vPerpendicular;
    Vector vDistance;
    float fScale = 1.0f;
    bool bUpdateBranches = false;
    bool bRandomStart = false;
    bool bRandomEnd = false;
    int j;
    if (m_pGob)
        fScale = m_pGob->m_fObjectScale;
    m_fDelayTimer += fDeltaT;
    int nActive = m_lParticles.m_count;
    // With no birth this frame, or no watched target, retire every particle onto the free list.
    if (nParticles == 0 || !m_spTarget.m_pObject)
    {
        for (int i = nActive - 1; i >= 0; i--)
        {
            Particle* pParticle = m_lParticles[i];
            m_lParticles.DelIndex(i);
            m_lFreeParticles.Add(pParticle);
        }
    }
    else
    {
        // Grow to the birth count, reusing the free list, or trim down to it.
        while (nActive < nParticles)
        {
            Particle* pParticle;
            if (m_lFreeParticles.m_count > 0)
            {
                pParticle = m_lFreeParticles[m_lFreeParticles.m_count - 1];
                m_lFreeParticles.DelIndex(m_lFreeParticles.m_count - 1);
            }
            else
                pParticle = new Particle(this, fDeltaT);
            chkRandom(pParticle);
            m_lParticles.Add(pParticle);
            nActive++;
        }
        while (nActive > nParticles)
        {
            Particle* pParticle = m_lParticles[nActive - 1];
            m_lParticles.DelIndex(nActive - 1);
            m_lFreeParticles.Add(pParticle);
            nActive--;
        }
        // The fragment buffer holds one entry per live particle.
        if (m_lParticleOffsets.m_count < m_lParticles.m_count)
            m_lParticleOffsets.SetSize(m_lParticles.m_count);
        for (int i = 0; i < m_lParticles.m_count; i++)
        {
            Particle* pParticle = m_lParticles[i];
            // A particle whose age has reached its frame anchor restarts, clearing both age fields.
            if (pParticle->m_fAge == pParticle->m_fLastFrameAge)
            {
                pParticle->m_fAge = 0;
                pParticle->m_fLastFrameAge = 0;
                pParticle->m_fFrameTime = 0;
            }
            pParticle->m_fAge += fDeltaT;
            if (m_nRenderMode == 9)
            {
                float fBlend = (m_fBlurLength < fDeltaT ? m_fBlurLength : fDeltaT) / m_fBlurLength;
                pParticle->m_vTrailPosition = fBlend * pParticle->m_vPosition +
                    (1.0f - fBlend) * pParticle->m_vTrailPosition;
            }
        }
        // On the outer clock, rebuild the bolt or blend onto the ladder.
        m_fControlPtTimer += fDeltaT;
        MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode->AsMdlNodeEmitter());
        if (m_fControlPtTimer > m_fControlPtDelay)
        {
            m_fControlPtTimer = 0;
            m_lControlPoints[0] = m_vWorldPosition;
            m_lControlPoints[m_lControlPoints.m_count - 1] =
                m_spTarget.m_pObject->GetPosition();
            UpdateControlPoints();
            if (pNode->m_nNumBranches > 0 && !m_bIsBranch)
            {
                UpdateBranches();
                bUpdateBranches = true;
                for (j = 0; j < m_nActiveBranches; j++)
                    m_lBranches[j]->m_fControlPtTimer = m_fControlPtDelay;
            }
            m_fDelayTimer = (m_fLightningDelay + 0.01f);
        }
        else if (static_cast<MdlNodeEmitter*>(m_pNode->AsMdlNodeEmitter())->m_bControlPtSmoothing != 0 && !m_bIsBranch)
        {
            float fStart = 0.0f;
            float fBlend = 0.0f;
            if (m_fControlPtDelay != 0.0f)
                fBlend = (m_fControlPtTimer / m_fControlPtDelay);
            float fEnd = 1.0f / (m_lNextPoints.m_count - 1);
            int nPoint = 1;
            for (j = 1; j < m_lParticles.m_count - 1; j++)
            {
                float fPosition = static_cast<float>(j) / (m_lParticles.m_count - 1);
                while (fPosition > fEnd)
                {
                    fStart = fEnd;
                    fEnd = fStart + 1.0f / (m_lNextPoints.m_count - 1);
                    nPoint++;
                }
                float fTime = (fPosition - fStart) / (fEnd - fStart);
                if (fTime > 1.0f)
                    fTime = 1.0f;
                float fInverse = 1.0f - fTime;
                float fStartWeight = fInverse * fInverse * fInverse;
                float fStartControlWeight = 3.0f * fTime * fInverse * fInverse;
                float fEndControlWeight = 3.0f * fTime * fTime * fInverse;
                float fEndWeight = fTime * fTime * fTime;
                m_lParticles[j]->m_vPosition =
                    fStartWeight *
                        ((1.0f - fBlend) * m_lPrevPoints[nPoint - 1] + fBlend * m_lNextPoints[nPoint - 1]) +
                    fStartControlWeight *
                        (((1.0f - fBlend) * m_lPrevPoints[nPoint - 1] + fBlend * m_lNextPoints[nPoint - 1]) +
                         (1.0f - fBlend) * m_lPrevTangents[nPoint - 1] + fBlend * m_lNextTangents[nPoint - 1]) +
                    fEndControlWeight *
                        (((1.0f - fBlend) * m_lPrevPoints[nPoint] + fBlend * m_lNextPoints[nPoint]) -
                         ((1.0f - fBlend) * m_lPrevTangents[nPoint] + fBlend * m_lNextTangents[nPoint])) +
                    fEndWeight *
                        ((1.0f - fBlend) * m_lPrevPoints[nPoint] + fBlend * m_lNextPoints[nPoint]);
            }
        }
        // On the inner clock, re-seat both ends, jittered within their radii, then rotate the bolt.
        if (m_fDelayTimer > m_fLightningDelay)
        {
            Particle* pFirstParticle = m_lParticles[0];
            if (m_fXSize == 0.0f && m_fYSize == 0.0f)
                pFirstParticle->m_vPosition = m_vWorldPosition;
            else
            {
                pFirstParticle->randomPosition(static_cast<int>(fScale * (m_fXSize * 100.0f)),
                                              static_cast<int>(fScale * (m_fYSize * 100.0f)));
                bRandomStart = true;
            }
            Particle* pLastParticle = m_lParticles[m_lParticles.m_count - 1];
            pLastParticle->m_vPosition = m_spTarget.m_pObject->GetPosition();
            Vector& vEnd = pLastParticle->m_vPosition;
            if (m_fTargetSize != 0.0f)
            {
                Vector vOffset;
                int nRandom = rand_wincompatible();
                if (nRandom & 1)
                    vOffset.x = nRandom % static_cast<int>(m_fTargetSize * 50.0f) / 100.0f;
                else
                    vOffset.x = -(nRandom % static_cast<int>(m_fTargetSize * 50.0f)) / 100.0f;
                nRandom = rand_wincompatible();
                if (nRandom & 1)
                    vOffset.y = nRandom % static_cast<int>(m_fTargetSize * 50.0f) / 100.0f;
                else
                    vOffset.y = -(nRandom % static_cast<int>(m_fTargetSize * 50.0f)) / 100.0f;
                nRandom = rand_wincompatible();
                if (nRandom & 1)
                    vOffset.z = nRandom % static_cast<int>(m_fTargetSize * 50.0f) / 100.0f;
                else
                    vOffset.z = -(nRandom % static_cast<int>(m_fTargetSize * 50.0f)) / 100.0f;
                vEnd += vOffset;
                bRandomEnd = true;
            }
            // The ladder hand-off: only the first or the last segment is re-blended when one end moved.
            if ((bRandomStart || bRandomEnd) && m_lControlPoints.m_count == 2)
            {
                if (bRandomStart)
                    m_lControlPoints[0] = m_lParticles[0]->m_vPosition;
                else
                    m_lControlPoints[1] = m_lParticles[m_lParticles.m_count - 1]->m_vPosition;
                UpdateControlPoints();
            }
            else if (bRandomStart)
            {
                m_lControlPoints[0] = m_lNextPoints[0] = m_lParticles[0]->m_vPosition;
                float fStart = 0.0f;
                float fBlend = 0.0f;
                if (m_fControlPtDelay != 0.0f)
                    fBlend = m_fControlPtTimer / m_fControlPtDelay;
                float fEnd = 1.0f / (m_lNextPoints.m_count - 1);
                int nPoint = 1;
                for (j = 1; j < m_lParticles.m_count - 1 && nPoint <= 1; j++)
                {
                    float fPosition = static_cast<float>(j) / (m_lParticles.m_count - 1);
                    while (fPosition > fEnd)
                    {
                        fStart = fEnd;
                        fEnd = fStart + 1.0f / (m_lNextPoints.m_count - 1);
                        nPoint++;
                    }
                    float fTime = (fPosition - fStart) / (fEnd - fStart);
                    if (fTime > 1.0f)
                        fTime = 1.0f;
                    float fInverse = 1.0f - fTime;
                    float fStartWeight = fInverse * fInverse * fInverse;
                    float fStartControlWeight = 3.0f * fTime * fInverse * fInverse;
                    float fEndControlWeight = 3.0f * fTime * fTime * fInverse;
                    float fEndWeight = fTime * fTime * fTime;
                    m_lParticles[j]->m_vPosition =
                        fStartWeight *
                            ((1.0f - fBlend) * m_lPrevPoints[nPoint - 1] + fBlend * m_lNextPoints[nPoint - 1]) +
                        fStartControlWeight *
                            (((1.0f - fBlend) * m_lPrevPoints[nPoint - 1] + fBlend * m_lNextPoints[nPoint - 1]) +
                             (1.0f - fBlend) * m_lPrevTangents[nPoint - 1] + fBlend * m_lNextTangents[nPoint - 1]) +
                        fEndControlWeight *
                            (((1.0f - fBlend) * m_lPrevPoints[nPoint] + fBlend * m_lNextPoints[nPoint]) -
                             ((1.0f - fBlend) * m_lPrevTangents[nPoint] + fBlend * m_lNextTangents[nPoint])) +
                        fEndWeight *
                            ((1.0f - fBlend) * m_lPrevPoints[nPoint] + fBlend * m_lNextPoints[nPoint]);
                }
            }
            else if (bRandomEnd)
            {
                m_lControlPoints[m_lControlPoints.m_count - 1] =
                    m_lNextPoints[m_lControlPoints.m_count - 1] =
                    m_lParticles[m_lParticles.m_count - 1]->m_vPosition;
                int nPoint = m_lNextPoints.m_count - 1;
                float fBlend = 0.0f;
                if (m_fControlPtDelay != 0.0f)
                    fBlend = m_fControlPtTimer / m_fControlPtDelay;
                float fStart = static_cast<float>(m_lNextPoints.m_count - 2) / nPoint;
                float fEnd = 1.0f;
                for (j = static_cast<int>(m_lParticles.m_count * fStart) + 1; j < m_lParticles.m_count - 1; j++)
                {
                    float fPosition = static_cast<float>(j) / (m_lParticles.m_count - 1);
                    float fTime = (fPosition - fStart) / (fEnd - fStart);
                    if (fTime > 1.0f)
                        fTime = 1.0f;
                    float fInverse = 1.0f - fTime;
                    float fStartWeight = fInverse * fInverse * fInverse;
                    float fStartControlWeight = 3.0f * fTime * fInverse * fInverse;
                    float fEndControlWeight = 3.0f * fTime * fTime * fInverse;
                    float fEndWeight = fTime * fTime * fTime;
                    m_lParticles[j]->m_vPosition =
                        fStartWeight *
                            ((1.0f - fBlend) * m_lPrevPoints[nPoint - 1] + fBlend * m_lNextPoints[nPoint - 1]) +
                        fStartControlWeight *
                            (((1.0f - fBlend) * m_lPrevPoints[nPoint - 1] + fBlend * m_lNextPoints[nPoint - 1]) +
                             (1.0f - fBlend) * m_lPrevTangents[nPoint - 1] + fBlend * m_lNextTangents[nPoint - 1]) +
                        fEndControlWeight *
                            (((1.0f - fBlend) * m_lPrevPoints[nPoint] + fBlend * m_lNextPoints[nPoint]) -
                             ((1.0f - fBlend) * m_lPrevTangents[nPoint] + fBlend * m_lNextTangents[nPoint])) +
                        fEndWeight *
                            ((1.0f - fBlend) * m_lPrevPoints[nPoint] + fBlend * m_lNextPoints[nPoint]);
                }
            }
            vDistance = m_lParticles[0]->m_vPosition - vEnd;
            if (!equal(vDistance, Vector()))
            {
                m_fDelayTimer = 0;
                if (useoldlightninginterp)
                {
                    int nMidpoint = static_cast<int>(m_fLightningSubDiv * magnitude(vDistance) * 0.5f);
                    vDirection = normalize(vDistance);
                    vPerpendicular = Vector(-vDirection.y, vDirection.z, -vDirection.x);
                    RecursiveFractal(nMidpoint, nMidpoint, 1, vPerpendicular,
                                     cross(vDirection, vPerpendicular), fScale);
                    float fRange = static_cast<float>(sqrtf(vDistance.x * vDistance.x +
                                        vDistance.y * vDistance.y +
                                        vDistance.z * vDistance.z) / m_lParticles.m_count * 0.5);
                    for (j = 1; j < m_lParticles.m_count - 1; j++)
                    {
                        if (!(fRange >= 0.01))
                            break;
                        Vector vOffset;
                        if (rand_wincompatible() & 1)
                            vOffset = vDirection;
                        else
                            vOffset = -vDirection;
                        Particle* pParticle = m_lParticles[j];
                        float fRandom = (rand_wincompatible() % static_cast<int>(fRange * 100.0f)) * 0.01;
                        m_lParticles[j]->m_vPosition = pParticle->m_vPosition +
                            vOffset * fRandom * m_fLightningScale * m_fScale;
                    }
                }
                else
                {
                    float fRange = sqrtf(vDistance.x * vDistance.x + vDistance.y * vDistance.y + vDistance.z * vDistance.z) / m_lParticles.m_count * 0.5f;
                    fRange = m_fLightningScale * m_fScale * fRange;
                    Vector vLongitudinal = fRange * normalize(vDistance);
                    Vector vJitterDirection = m_vJitterAxis;
                    int nAngleRange = static_cast<int>(m_fLightningZigzag);
                    int nAngle = 0;
                    Vector vAxis = m_spTarget.m_pObject->GetPosition() - m_vWorldPosition;
                    for (int i = 1; i < m_lParticles.m_count - 1; i++)
                    {
                        if (nAngleRange != 0)
                        {
                            int nRandom = rand_wincompatible() % nAngleRange;
                            if (rand_wincompatible() & 1)
                                nRandom = 360 - nRandom;
                            nAngle += nRandom;
                            vJitterDirection = Quaternion(vAxis, nAngle * 0.017453292f) * vJitterDirection;
                        }
                        float fPosition = static_cast<float>(i) / m_lParticles.m_count;
                        if (fPosition > 0.5f)
                            fPosition = 1.0f - fPosition;
                        float fAmplitude = m_fLightningRadius * (fPosition * 2.0f);
                        float fRandom = fAmplitude * (rand_wincompatible() % 100) * 0.01f;
                        Vector vOffset;
                        vOffset = ((rand_wincompatible() % 100) * 0.01f) * vLongitudinal;
                        if (rand_wincompatible() & 1)
                            vOffset = -vOffset;
                        m_lParticleOffsets[i] = fRandom * vJitterDirection + vOffset;
                    }
                    if (pNode->m_nNumBranches > 0 && m_lBranches.m_count != 0)
                    {
                        for (int i = 0; i < m_nActiveBranches; i++)
                        {
                            m_lBranches[i]->m_vWorldPosition =
                                m_lBranches[i]->m_lPrevPoints[0] =
                                m_lBranches[i]->m_lNextPoints[0] =
                                m_lParticles[m_lBranchStartIndices[i]]->m_vPosition + m_lParticleOffsets[m_lBranchStartIndices[i]];
                            m_lBranches[i]->m_vBoltSpan =
                                m_lBranches[i]->m_spTarget.m_pObject->GetPosition() - m_lBranches[i]->m_vWorldPosition;
                            m_lBranches[i]->m_vBoltOrigin = m_lBranches[i]->m_vWorldPosition;
                        }
                    }
                }
            }
        }
        else
        {
            Vector vNewDirection = m_spTarget.m_pObject->GetPosition() - m_vWorldPosition;
            Quaternion qRotation = RotationArc(m_vBoltSpan, vNewDirection);
            for (j = 0; j < m_lParticles.m_count; j++)
            {
                Vector vDelta = m_lParticles[j]->m_vPosition - m_vBoltOrigin;
                m_lParticles[j]->m_vPosition = qRotation * vDelta + m_vWorldPosition;
            }
            for (j = 0; j < m_lControlPoints.m_count; j++)
            {
                m_lControlPoints[j] = qRotation * (m_lControlPoints[j] - m_vBoltOrigin) + m_vWorldPosition;
                const Vector& vTangent = m_lControlTangents[j];
                m_lControlTangents[j] = qRotation * vTangent;
            }
            if (pNode->m_nNumBranches > 0 && m_lBranches.m_count != 0)
            {
                for (j = 0; j < m_nActiveBranches; j++)
                {
                    m_lBranches[j]->m_vWorldPosition =
                        m_lBranches[j]->m_lPrevPoints[0] =
                        m_lBranches[j]->m_lNextPoints[0] =
                        m_lParticles[m_lBranchStartIndices[j]]->m_vPosition + m_lParticleOffsets[m_lBranchStartIndices[j]];
                        Vector vPosition;
                    vPosition = m_lBranches[j]->m_spTarget.m_pObject->GetPosition();
                    vPosition = qRotation * (vPosition - m_vBoltOrigin) + m_vWorldPosition;
                    m_lBranches[j]->m_spTarget.m_pObject->SetPosition(vPosition);
                }
            }
            m_vBoltSpan = vNewDirection;
            m_vBoltOrigin = m_vWorldPosition;
        }
        if (pNode->m_nNumBranches > 0 && !m_bIsBranch)
        {
            for (j = 0; j < m_nActiveBranches; j++)
            {
                if (bUpdateBranches)
                    m_lBranches[j]->Update(m_fLightningDelay + 0.01f);
                else
                    m_lBranches[j]->Update(fDeltaT);
            }
        }
    }
}

// The GL state bracket for the emitter render layer sets up positions, colours and texcoords with
// no normals, additive blending, and the depth mask handed to the backend when distortion output is
// on.

void SetDistortBuffer(bool bFlag);

int auremitterrendertangents;
int auremitterrenderbezier;
int auremitterrenderbranchbezier;
int auremitterrenderlightning = 1;

extern bool g_ForceSight;

void PartEmitter::StartEmitterLayer()
{
    RenderInterface::SetDepthMask(0);
    GLRender::Disable(Aurora::kCapLighting);
    GLRender::Enable(Aurora::kCapBlend);
    GLRender::Disable(Aurora::kCapAlphaTest);
    GLRender::EnableClientState(Aurora::kClientStateVertex);
    GLRender::EnableClientState(Aurora::kClientStateColor);
    GLRender::EnableClientState(Aurora::kClientStateTexCoord);
    GLRender::DisableClientState(Aurora::kClientStateNormal);
}

void PartEmitter::StopEmitterLayer()
{
    RenderInterface::SetDepthMask(1);
    GLRender::Enable(Aurora::kCapLighting);
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    GLRender::EnableClientState(Aurora::kClientStateNormal);
}

void PartEmitter::Animate(float fDeltaT) { Part::Animate(fDeltaT); }

// Per-kind birthrate clamps. Above its kind's limit the rate halves but never drops below it. Only
// the mobile build spawns at the clamped rate. The limits are tunables: every read is a load.
extern volatile float s_fExplosionThreshold __attribute__((visibility("hidden")));
extern volatile float s_fExplosionLow       __attribute__((visibility("hidden")));
extern volatile float s_fExplosionHigh      __attribute__((visibility("hidden")));
extern volatile float s_fFountainDefault    __attribute__((visibility("hidden")));
extern volatile float s_fFountainPacked     __attribute__((visibility("hidden")));
extern volatile float s_fSingleLimit        __attribute__((visibility("hidden")));
extern volatile float s_fLightningLimit     __attribute__((visibility("hidden")));
volatile float s_fSingleLimit        = 17.0f;
volatile float s_fLightningLimit     = 20.0f;
volatile float s_fExplosionThreshold = 0.3f;
volatile float s_fExplosionLow       = 3.0f;
volatile float s_fExplosionHigh      = 7.0f;
#if KOTOR1
volatile float s_fFountainPacked     = 3.0f;
volatile float s_fFountainDefault    = 15.0f;
#else
volatile float s_fFountainDefault    = 10.0f;
volatile float s_fFountainPacked     = 3.0f;
#endif

#if defined(K2_MOBILE_OPT) && !KOTOR1
static float& Max(float& fA, float& fB) { return fA < fB ? fB : fA; }

inline void ConstrainValue(float& fValue, float& fLimit)
{
    if (fValue > fLimit)
    {
        float fHalf = fValue * 0.5f;
        fValue = Max(fLimit, fHalf);
    }
}
#endif

void ConstrainBirthrateSingle(PartEmitter* pEmitter)
{
#ifdef K2_MOBILE_OPT
#if KOTOR1  // K1 re-reads the limit word for the store
    volatile float& fLimit = s_fSingleLimit;
#else
    float fLimit = s_fSingleLimit;
#endif
#if KOTOR1  // K1 clamps the rate to the limit instead of halving it
    if (pEmitter->m_fBirthRate > fLimit)
        pEmitter->m_fBirthRate = fLimit;
#else
    ConstrainValue(pEmitter->m_fBirthRate, fLimit);
#endif
#else
    K2_UNUSED(pEmitter);
#endif
}

void ConstrainBirthrateLightning(PartEmitter* pEmitter)
{
#ifdef K2_MOBILE_OPT
#if KOTOR1  // K1 re-reads the limit word for the store
    volatile float& fLimit = s_fLightningLimit;
#else
    float fLimit = s_fLightningLimit;
#endif
#if KOTOR1  // K1 clamps the rate to the limit instead of halving it
    if (pEmitter->m_fBirthRate > fLimit)
        pEmitter->m_fBirthRate = fLimit;
#else
    ConstrainValue(pEmitter->m_fBirthRate, fLimit);
#endif
#else
    K2_UNUSED(pEmitter);
#endif
}

void ConstrainBirthrateFountain(PartEmitter* pEmitter)
{
#ifdef K2_MOBILE_OPT
#if KOTOR1  // K1 clamps the rate to the limit (re-read) instead of halving it
    if (pEmitter->m_fLifeExp >= 3.0f)
    {
        if (pEmitter->m_fBirthRate > s_fFountainPacked)
            pEmitter->m_fBirthRate = s_fFountainPacked;
    }
    else if (pEmitter->m_fBirthRate > s_fFountainDefault)
        pEmitter->m_fBirthRate = s_fFountainDefault;
#else
    float fLimit = s_fFountainDefault;
    if (pEmitter->m_fLifeExp >= 3.0f)
        fLimit = s_fFountainPacked;

    ConstrainValue(pEmitter->m_fBirthRate, fLimit);
#endif
#else
    K2_UNUSED(pEmitter);
#endif
}
void ConstrainBirthrateExplosion(PartEmitter* pEmitter)
{
#ifdef K2_MOBILE_OPT
    float fMax = pEmitter->m_fSizeStart < pEmitter->m_fSizeEnd ? pEmitter->m_fSizeEnd : pEmitter->m_fSizeStart;
#if KOTOR1
    if (fMax < pEmitter->m_fSizeMid)
#else
    if (pEmitter->m_fSizeMid > fMax)
#endif
        fMax = pEmitter->m_fSizeMid;
#if KOTOR1  // K1 clamps the rate to the limit (re-read) instead of halving it
    if (fMax >= s_fExplosionThreshold)
    {
        if (pEmitter->m_fBirthRate > s_fExplosionLow)
            pEmitter->m_fBirthRate = s_fExplosionLow;
    }
    else if (pEmitter->m_fBirthRate > s_fExplosionHigh)
        pEmitter->m_fBirthRate = s_fExplosionHigh;
#else
    float fLimit = !(s_fExplosionThreshold <= fMax) ? s_fExplosionHigh : s_fExplosionLow;
    ConstrainValue(pEmitter->m_fBirthRate, fLimit);
#endif
#else
    K2_UNUSED(pEmitter);
#endif
}


void SingleEmitter::Update(float fDeltaT)
{
    // Halve the birth rate and floor it at its kind's limit.
    ConstrainBirthrateSingle(this);

    // A birth rate that has decayed below one emission per frame retires the live particle.
    if (static_cast<int>(m_fBirthRate) == 0)
    {
        if (m_lParticles.m_count != 0)
        {
            Particle* pParticle = m_lParticles.m_pData[0];
            m_lParticles.DelIndex(0);
            delete pParticle;
        }
        return;
    }

    if (m_lParticles.m_count == 0)
    {
        MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
        // On the first frame, build the particle the node's chunk name selects.
        if (pNode->m_szChunkName[0] != 0)
        {
            ChunkyParticle* pChunky = new ChunkyParticle(this, fDeltaT);
            m_lParticles.Add(pChunky);
        }
        else
        {
            Particle* pFresh = new Particle(this, fDeltaT);
            m_lParticles.Add(pFresh);
        }
        chkRandom(m_lParticles.m_pData[0]);
        return;
    }

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
    Particle* pParticle = m_lParticles.m_pData[0];

    // Age the particle; a finite lifetime either wraps (the node's `loop`) or keeps counting, and
    // an infinite one (lifetime <= 0) is only pulled back if the clock went negative.
    pParticle->m_fAge += fDeltaT;
    if (m_fLifeExp > 0.0f)
    {
        if (pParticle->m_fAge > m_fLifeExp && pNode->m_nLoop != 0)
            pParticle->m_fAge = 0.0f;
    }
    else if (pParticle->m_fAge < 0.0f)
    {
        pParticle->m_fAge = fDeltaT;
    }

    // The orientation accumulator is spun by the emitter's own rate and wrapped into +-2*pi. It
    // is a wrap rather than a clamp, so the overshoot carries.
    pParticle->m_fRotation += m_fParticleRot * fDeltaT;
    if (pParticle->m_fRotation > 6.2831855f)
        pParticle->m_fRotation -= 6.2831855f;
    else if (pParticle->m_fRotation < -6.2831855f)
        pParticle->m_fRotation += 6.2831855f;

    // The motion-blur mode trails a ghost position behind the live one, catching it up at the
    // emitter's own rate capped by the frame time.
    if (m_nRenderMode == 9)
    {
        float t = m_fBlurLength < fDeltaT ? m_fBlurLength : fDeltaT;
        t = t / m_fBlurLength;
        pParticle->m_vTrailPosition =
            pParticle->m_vPosition * t + pParticle->m_vTrailPosition * (1.0f - t);
    }

    MoveFunc(fDeltaT);
}

void FountainEmitter::Update(float fDeltaT)
{
    int i;
    ConstrainBirthrateFountain(this);
    float fBirthrate = m_fBirthRate;

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
    // Every spawn inherits the owning gob's object scale; with no gob the particles stay unit-sized.
    float fObjectScale = m_pGob ? m_pGob->m_fObjectScale : 1.0f;

    chkParticleLife(fDeltaT);

    // The motion-blur mode trails a ghost position behind every live particle, catching it up at
    // the emitter's own rate capped by the frame time. Deliberately left uninitialised: both of
    // its uses sit behind their own motion-blur test.
    float fTrail K2_UNSET;
    if (m_nRenderMode == 9)
    {
        float t = m_fBlurLength < fDeltaT ? m_fBlurLength : fDeltaT;
        fTrail = t / m_fBlurLength;
    }

    // For every live particle, update the trail, then the orientation accumulator spun by the
    // emitter's own rate and wrapped into +-2pi. It is a plain carry, not a clamp, so the overshoot
    // is kept.
    for (i = m_lParticles.m_count - 1; i >= 0; i--)
    {
        Particle* pParticle = m_lParticles.m_pData[i];
        if (m_nRenderMode == 9)
            pParticle->m_vTrailPosition = pParticle->m_vPosition * fTrail
                                  + pParticle->m_vTrailPosition * (1.0f - fTrail);
        pParticle->m_fRotation += m_fParticleRot * fDeltaT;
        if (pParticle->m_fRotation > 6.2831855f)
            pParticle->m_fRotation -= 6.2831855f;
        else if (pParticle->m_fRotation < -6.2831855f)
            pParticle->m_fRotation += 6.2831855f;
    }

    MoveFunc(fDeltaT);

    // A birth rate that has decayed below one emission per frame spawns nothing at all.
    if (static_cast<int>(fBirthrate) < 1)
        return;

    float fInvBirthrate = 1.0f / fBirthrate;

    if (pNode->m_nSpawnType != 0)
    {
        // The spread spawn type lays the spawns out along the emitter's own travel segment. The
        // direction is this frame's travel plus the accumulator from the previous frame, and the
        // tail writes the unconsumed remainder back, so the fraction carries over.
        Vector vDir = m_vWorldPosition - m_vPrevWorldPosition + m_vSpawnRemainder;
        float fLength = __builtin_sqrtf(vDir.x * vDir.x
                                      + vDir.y * vDir.y
                                      + vDir.z * vDir.z);
        // 1/|v|, and 0 for a degenerate direction.
        Vector vStep = vDir * (fLength > 0.0f ? 1.0f / fLength : 0.0f);
        int nCount = static_cast<int>(fBirthrate * fLength);

        for (i = 0; i < nCount; i++)
        {
            Particle* pParticle;
            if (m_lFreeParticles.m_count > 0)
            {
                pParticle = m_lFreeParticles.m_pData[m_lFreeParticles.m_count - 1];
                m_lFreeParticles.DelIndex(m_lFreeParticles.m_count - 1);
                pParticle->initialize(fDeltaT, fObjectScale);
            }
            else
            {
                if (pNode->m_szChunkName[0] != 0)
                    pParticle = new ChunkyParticle(this, fDeltaT);
                else
                    pParticle = new Particle(this, fDeltaT);
                pParticle->initialize(fDeltaT, fObjectScale);
            }
            m_lParticles.Add(pParticle);
            chkRandom(m_lParticles.m_pData[m_lParticles.m_count - 1]);

            // The emitter only supplies a position when it has no spread of its own, the head of
            // the segment on the first spawn, then one birth-period's worth of travel per spawn.
            if (m_fXSize == 0.0f && m_fYSize == 0.0f)
            {
                if (m_lParticles.m_count >= 2)
                {
                    m_lParticles.m_pData[m_lParticles.m_count - 1]->m_vPosition =
                        m_vPrevWorldPosition - m_vSpawnRemainder
                        + vStep * (static_cast<float>(i + 1) * fInvBirthrate);
                }
                else
                {
                    m_lParticles.m_pData[0]->m_vPosition =
                        m_vWorldPosition - vStep * fLength;
                }
            }
        }
        m_vSpawnRemainder = vDir - vStep * (static_cast<float>(nCount) * fInvBirthrate);
        return;
    }

    // The accumulator spawn type.
    m_fBirthTimer += fDeltaT;
    if (!(m_fBirthTimer >= fInvBirthrate))
        return;

    // A random emitter jitters the birth rate, signed by a second draw and floored at zero.
    int nJitter = static_cast<int>(m_fRandomBirthRate);
    int nSign;
    float fJitter;
    if (nJitter >= 1)
    {
        nSign = rand_wincompatible();
        fJitter = static_cast<float>(rand_wincompatible() % nJitter);
        if (nSign & 1)
            fBirthrate += fJitter;
        else
            fBirthrate -= fJitter;
        if (fBirthrate < 0.0f)
            fBirthrate = 0.0f;
    }

    for (i = 0; i < static_cast<int>(fBirthrate * m_fBirthTimer) % (static_cast<int>(fBirthrate) + 1); i++)
    {
        Particle* pParticle;
        if (m_lFreeParticles.m_count > 0)
        {
            pParticle = m_lFreeParticles.m_pData[m_lFreeParticles.m_count - 1];
            m_lFreeParticles.DelIndex(m_lFreeParticles.m_count - 1);
            pParticle->initialize(fDeltaT, fObjectScale);
        }
        else
        {
            if (pNode->m_szChunkName[0] != 0)
                pParticle = new ChunkyParticle(this, fDeltaT);
            else
                pParticle = new Particle(this, fDeltaT);
            pParticle->initialize(fDeltaT, fObjectScale);
        }
        m_lParticles.Add(pParticle);
        chkRandom(m_lParticles.m_pData[m_lParticles.m_count - 1]);
    }
#ifdef K2_FIX_ENGINE_BUGS
    // Only the spawned particles' share of the accumulated time is used up: dropping the
    // remainder thinned an emitter whose rate lies between the frame rate and twice it.
    {
        float fSpent = static_cast<float>(static_cast<int>(fBirthrate * m_fBirthTimer) % (static_cast<int>(fBirthrate) + 1)) / fBirthrate;
        m_fBirthTimer = m_fBirthTimer > fSpent ? m_fBirthTimer - fSpent : 0.0f;
        if (m_fBirthTimer >= fInvBirthrate)
            m_fBirthTimer = 0.0f;
    }
#else
    m_fBirthTimer = 0.0f;
#endif
}


void ExplosionEmitter::Update(float fDeltaT)
{
    int i;
    ConstrainBirthrateExplosion(this);
    float fBirthrate = m_fBirthRate;
    // For the burst count, a rate below one emission per frame spawns nothing at all.
    int nBirthrate = static_cast<int>(fBirthrate);

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
    float fObjectScale = m_pGob ? m_pGob->m_fObjectScale : 1.0f;

    chkParticleLife(fDeltaT);

    int nCount = m_lParticles.m_count;
    // The motion-blur mode trails a ghost position behind every live particle, catching it up at
    // the emitter's own rate capped by the frame time. Deliberately left uninitialised: both uses
    // sit behind their own motion-blur test.
    float fTrail K2_UNSET;
    if (m_nRenderMode == 9)
    {
        float t = m_fBlurLength < fDeltaT ? m_fBlurLength : fDeltaT;
        fTrail = t / m_fBlurLength;
    }

    // For every live particle, update the trail, then the orientation accumulator spun by the
    // emitter's own rate and wrapped into +-2pi. It is a plain carry, not a clamp.
    for (i = nCount - 1; i >= 0; i--)
    {
        if (m_nRenderMode == 9)
            m_lParticles.m_pData[i]->m_vTrailPosition =
                m_lParticles.m_pData[i]->m_vPosition * fTrail
                + m_lParticles.m_pData[i]->m_vTrailPosition * (1.0f - fTrail);
        m_lParticles.m_pData[i]->m_fRotation += m_fParticleRot * fDeltaT;
        if (m_lParticles.m_pData[i]->m_fRotation > 6.2831855f)
            m_lParticles.m_pData[i]->m_fRotation -= 6.2831855f;
        else if (m_lParticles.m_pData[i]->m_fRotation < -6.2831855f)
            m_lParticles.m_pData[i]->m_fRotation += 6.2831855f;
    }

    MoveFunc(fDeltaT);

    // The burst fires once. The detonation callback sets the trigger, and the latch records that it
    // has fired. The wind source is registered at the emitter's world frame, sized by the node's
    // blast radius and length.
    if (nBirthrate != 0 && m_bDetonate && m_fDelayTimer < 1.0f)
    {
        if (pNode->m_fBlastRadius != 0.0f)
        {
            Vector vPos;
            Quaternion qOrient;
            GetWorld(vPos, qOrient);
            currentscene->m_pWindManager->AddPointSourceWind(
                vPos, pNode->m_fBlastRadius, pNode->m_fBlastLength, 1.0f);
        }

        // The spawn loop is inside the one-shot gate; outside it, an Explosion emitter re-bursts
        // every frame.
        for (i = 0; i < nBirthrate; i++)
        {
            // The free list is used as a stack, its count the top index.
            Particle* pParticle;
            if (m_lFreeParticles.m_count > 0)
            {
                pParticle = m_lFreeParticles.m_pData[m_lFreeParticles.m_count - 1];
                m_lFreeParticles.DelIndex(m_lFreeParticles.m_count - 1);
                pParticle->initialize(fDeltaT, 1.0f);
            }
            else
            {
                if (pNode->m_szChunkName[0] != 0)
                    pParticle = new ChunkyParticle(this, fDeltaT);
                else
                    pParticle = new Particle(this, fDeltaT);
                pParticle->initialize(fDeltaT, fObjectScale);
            }
            m_lParticles.Add(pParticle);
            chkRandom(m_lParticles.m_pData[m_lParticles.m_count - 1]);
        }
    }

    m_fDelayTimer = m_bDetonate ? 1.0f : 0.0f;
    m_bDetonate = false;
}

extern float emitterfadeheight;

extern int renderemitterspheres;

extern int g_nAliasingMode;

extern unsigned char g_adjustWake;

void PartEmitter::RenderFunc()
{
    int j;
    float fT;
    int i;
    if (m_pGob != 0)
    {
        if (m_pGob->IsForcePushDistortion())
        {
#if KOTOR1  // K1 only stamps stencil bit 1 (no distortion buffer)
            GLRender::Enable(Aurora::kCapStencilTest);
            ASLgl::glColorMask(0, 0, 0, 0);
            GLRender::SetStencilOp(Aurora::kStencilKeep, Aurora::kStencilKeep, Aurora::kStencilReplace);
            ASLgl::glStencilMask(1);
            GLRender::SetStencilFunc(Aurora::kCmpAlways, 1, 0xff);
#else
            SetDistortBuffer(true);
            RenderInterface::SetDepthMask(0);
            g_useDistortionOutput = true;
            GLRender::EnablePixelShaders(GLRender::kPSDefault, m_pParticleMaterial->Textures(0).m_pObject, 0, 0, 0);
#endif
        }
        else
        {
            ASLgl::glColorMask(1, 1, 1, 1);
            ASLgl::glStencilMask(0);
            GLRender::Disable(Aurora::kCapStencilTest);
        }
    }
    else
    {
        ASLgl::glColorMask(1, 1, 1, 1);
        ASLgl::glStencilMask(0);
        GLRender::Disable(Aurora::kCapStencilTest);
    }

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode->AsMdlNodeEmitter());

    // A point-to-point emitter with no live watched target has nothing to draw at all.
    if (pNode->IsPointToPoint() && m_spTarget.m_pObject == 0)
    {
        if (m_pGob != 0 && m_pGob->IsForcePushDistortion())
        {
#if KOTOR1  // K1: the early-outs restore the stencil state like the normal exit
            ASLgl::glColorMask(1, 1, 1, 1);
            ASLgl::glStencilMask(0);
            GLRender::Disable(Aurora::kCapStencilTest);
#else
            SetDistortBuffer(true);
            RenderInterface::SetDepthMask(0);
            g_useDistortionOutput = true;
            GLRender::EnablePixelShaders(GLRender::kPSDefault, m_pParticleMaterial->Textures(0).m_pObject, 0, 0, 0);
#endif
        }
        return;
    }

    // A chunky emitter (its node carries a chunk resref) only syncs its particles' aurora objects.
    if (pNode->m_szChunkName[0] != 0)
    {
        RenderNothing();
        if (m_pGob != 0 && m_pGob->IsForcePushDistortion())
        {
#if KOTOR1  // K1: the early-outs restore the stencil state like the normal exit
            ASLgl::glColorMask(1, 1, 1, 1);
            ASLgl::glStencilMask(0);
            GLRender::Disable(Aurora::kCapStencilTest);
#else
            SetDistortBuffer(true);
            RenderInterface::SetDepthMask(0);
            g_useDistortionOutput = true;
            GLRender::EnablePixelShaders(GLRender::kPSDefault, m_pParticleMaterial->Textures(0).m_pObject, 0, 0, 0);
#endif
        }
        return;
    }

#if !KOTOR1  // K1: no force sight
    if (g_ForceSight != 0)
    {
        GLRender::EnablePixelShaders(GLRender::kPSDesat, 0, 0, 0, 0);
        const float afEnvParams[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        ASLgl::glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 1, afEnvParams);
    }
#endif

    if (m_nRenderMode == 4)
    {
        LightningEmitter* pLightning = AsLightningEmitter();
        if (pLightning == 0)
        {
            RenderLinked();
        }
        else
        {
            // The bolt's tangent and handle plot.
            if (auremitterrendertangents)
            {
                ASLgl::glDisable(GL_LIGHTING);
                ASLgl::glDisable(GL_TEXTURE_2D);
                ASLgl::glColor3f(0.0f, 1.0f, 0.0f);
                ASLgl::glLineWidth(2.5f);

                float fFrac = 0.0f;
                if (pLightning->m_fControlPtDelay != 0.0f)
                    fFrac = pLightning->m_fControlPtTimer / pLightning->m_fControlPtDelay;

                ASLgl::glBegin(GL_LINES);

                float fInv = 1.0f - fFrac;

                ASLgl::glVertex3f(pLightning->m_lPrevPoints[0].x * fInv +
                                      pLightning->m_lNextPoints[0].x * fFrac,
                                  pLightning->m_lPrevPoints[0].y * fInv +
                                      pLightning->m_lNextPoints[0].y * fFrac,
                                  pLightning->m_lPrevPoints[0].z * fInv +
                                      pLightning->m_lNextPoints[0].z * fFrac);
                ASLgl::glVertex3f(pLightning->m_lPrevPoints[0].x * fInv +
                                      pLightning->m_lNextPoints[0].x * fFrac +
                                      pLightning->m_lPrevTangents[0].x * fInv +
                                      pLightning->m_lNextTangents[0].x * fFrac,
                                  pLightning->m_lPrevPoints[0].y * fInv +
                                      pLightning->m_lNextPoints[0].y * fFrac +
                                      pLightning->m_lPrevTangents[0].y * fInv +
                                      pLightning->m_lNextTangents[0].y * fFrac,
                                  pLightning->m_lPrevPoints[0].z * fInv +
                                      pLightning->m_lNextPoints[0].z * fFrac +
                                      pLightning->m_lPrevTangents[0].z * fInv +
                                      pLightning->m_lNextTangents[0].z * fFrac);
                for (i = 1; i < pLightning->m_lPrevPoints.m_count - 1; i++)
                {
                    ASLgl::glVertex3f(pLightning->m_lPrevPoints[i].x * fInv +
                                          pLightning->m_lNextPoints[i].x * fFrac -
                                          (pLightning->m_lPrevTangents[i].x * fInv +
                                           pLightning->m_lNextTangents[i].x * fFrac),
                                      pLightning->m_lPrevPoints[i].y * fInv +
                                          pLightning->m_lNextPoints[i].y * fFrac -
                                          (pLightning->m_lPrevTangents[i].y * fInv +
                                           pLightning->m_lNextTangents[i].y * fFrac),
                                      pLightning->m_lPrevPoints[i].z * fInv +
                                          pLightning->m_lNextPoints[i].z * fFrac -
                                          (pLightning->m_lPrevTangents[i].z * fInv +
                                           pLightning->m_lNextTangents[i].z * fFrac));
                    ASLgl::glVertex3f(pLightning->m_lPrevPoints[i].x * fInv +
                                          pLightning->m_lNextPoints[i].x * fFrac +
                                          pLightning->m_lPrevTangents[i].x * fInv +
                                          pLightning->m_lNextTangents[i].x * fFrac,
                                      pLightning->m_lPrevPoints[i].y * fInv +
                                          pLightning->m_lNextPoints[i].y * fFrac +
                                          pLightning->m_lPrevTangents[i].y * fInv +
                                          pLightning->m_lNextTangents[i].y * fFrac,
                                      pLightning->m_lPrevPoints[i].z * fInv +
                                          pLightning->m_lNextPoints[i].z * fFrac +
                                          pLightning->m_lPrevTangents[i].z * fInv +
                                          pLightning->m_lNextTangents[i].z * fFrac);
                }

                int nLast = pLightning->m_lPrevPoints.m_count - 1;

                ASLgl::glVertex3f(pLightning->m_lPrevPoints[nLast].x * fInv +
                                      pLightning->m_lNextPoints[nLast].x * fFrac -
                                      (pLightning->m_lPrevTangents[nLast].x * fInv +
                                       pLightning->m_lNextTangents[nLast].x * fFrac),
                                  pLightning->m_lPrevPoints[nLast].y * fInv +
                                      pLightning->m_lNextPoints[nLast].y * fFrac -
                                      (pLightning->m_lPrevTangents[nLast].y * fInv +
                                       pLightning->m_lNextTangents[nLast].y * fFrac),
                                  pLightning->m_lPrevPoints[nLast].z * fInv +
                                      pLightning->m_lNextPoints[nLast].z * fFrac -
                                      (pLightning->m_lPrevTangents[nLast].z * fInv +
                                       pLightning->m_lNextTangents[nLast].z * fFrac));
                ASLgl::glVertex3f(pLightning->m_lPrevPoints[nLast].x * fInv +
                                      pLightning->m_lNextPoints[nLast].x * fFrac,
                                  pLightning->m_lPrevPoints[nLast].y * fInv +
                                      pLightning->m_lNextPoints[nLast].y * fFrac,
                                  pLightning->m_lPrevPoints[nLast].z * fInv +
                                      pLightning->m_lNextPoints[nLast].z * fFrac);

                ASLgl::glEnd();
                ASLgl::glEnable(GL_TEXTURE_2D);
                ASLgl::glEnable(GL_LIGHTING);
            }

            // The spline draws the two control sets, then the sampled curve.
            if (auremitterrenderbezier)
            {
                float fFrac = 0.0f;
                if (pLightning->m_fControlPtDelay != 0.0f)
                    fFrac = pLightning->m_fControlPtTimer / pLightning->m_fControlPtDelay;
                ASLgl::glDisable(GL_LIGHTING);
                ASLgl::glDisable(GL_TEXTURE_2D);
                ASLgl::glColor3f(1.0f, 0.0f, 0.0f);
                ASLgl::glPointSize(10.0f);
                ASLgl::glBegin(GL_POINTS);
                float fInv = 1.0f - fFrac;
                for (i = 0; i < pLightning->m_lPrevPoints.m_count; i++)
                {
                    ASLgl::glVertex3f(pLightning->m_lPrevPoints[i].x * fInv +
                                          pLightning->m_lNextPoints[i].x * fFrac,
                                      pLightning->m_lPrevPoints[i].y * fInv +
                                          pLightning->m_lNextPoints[i].y * fFrac,
                                      pLightning->m_lPrevPoints[i].z * fInv +
                                          pLightning->m_lNextPoints[i].z * fFrac);
                }
                ASLgl::glEnd();

                ASLgl::glColor3f(0.0f, 1.0f, 1.0f);
                ASLgl::glLineWidth(1.0f);
                ASLgl::glBegin(GL_LINE_STRIP);
                ASLgl::glVertex3f(pLightning->m_lPrevPoints[0].x * fInv +
                                      pLightning->m_lNextPoints[0].x * fFrac,
                                  pLightning->m_lPrevPoints[0].y * fInv +
                                      pLightning->m_lNextPoints[0].y * fFrac,
                                  pLightning->m_lPrevPoints[0].z * fInv +
                                      pLightning->m_lNextPoints[0].z * fFrac);

                // The result is discarded.
                m_spTarget.m_pObject->GetPosition();

                for (i = 1; i < pLightning->m_lPrevPoints.m_count; i++)
                {
                    for (fT = 0.0f; fT <= 1.0f; fT += 0.05f)
                    {
                        if (fT > 1.0f)
                            fT = 1.0f;

                        float fU = 1.0f - fT;
                        float fW0 = fU * fU * fU;
                        float fW1 = 3.0f * fT * fU * fU;
                        float fW2 = 3.0f * fT * fT * fU;
                        float fW3 = fT * fT * fT;

                        Vector vPoint =
                            fW0 * (fInv * pLightning->m_lPrevPoints[i - 1] + fFrac * pLightning->m_lNextPoints[i - 1]) +
                            fW1 * (fInv * pLightning->m_lPrevPoints[i - 1] + fFrac * pLightning->m_lNextPoints[i - 1] +
                                   fInv * pLightning->m_lPrevTangents[i - 1] + fFrac * pLightning->m_lNextTangents[i - 1]) +
                            fW2 * (fInv * pLightning->m_lPrevPoints[i] + fFrac * pLightning->m_lNextPoints[i] -
                                   (fInv * pLightning->m_lPrevTangents[i] + fFrac * pLightning->m_lNextTangents[i])) +
                            fW3 * (fInv * pLightning->m_lPrevPoints[i] + fFrac * pLightning->m_lNextPoints[i]);
                        ASLgl::glVertex3f(vPoint.x, vPoint.y, vPoint.z);
                    }
                }

                ASLgl::glVertex3f(
                    pLightning->m_lPrevPoints[pLightning->m_lPrevPoints.m_count - 1].x * fInv +
                        pLightning->m_lNextPoints[pLightning->m_lNextPoints.m_count - 1].x * fFrac,
                    pLightning->m_lPrevPoints[pLightning->m_lPrevPoints.m_count - 1].y * fInv +
                        pLightning->m_lNextPoints[pLightning->m_lNextPoints.m_count - 1].y * fFrac,
                    pLightning->m_lPrevPoints[pLightning->m_lPrevPoints.m_count - 1].z * fInv +
                        pLightning->m_lNextPoints[pLightning->m_lNextPoints.m_count - 1].z * fFrac);
                ASLgl::glEnd();
                ASLgl::glEnable(GL_TEXTURE_2D);
                ASLgl::glEnable(GL_LIGHTING);
            }

            // The same two passes, replayed per child branch emitter.
            if (auremitterrenderbranchbezier && pLightning->m_nActiveBranches > 0)
            {
                float fFrac = 0.0f;
                if (pLightning->m_fControlPtDelay != 0.0f)
                    fFrac = pLightning->m_fControlPtTimer / pLightning->m_fControlPtDelay;
                ASLgl::glDisable(GL_LIGHTING);
                ASLgl::glDisable(GL_TEXTURE_2D);

                for (i = 0; i < pLightning->m_nActiveBranches; i++)
                {
                    float fInv = 1.0f - fFrac;

                    ASLgl::glColor3f(1.0f, 0.0f, 0.0f);
                    ASLgl::glPointSize(10.0f);
                    ASLgl::glBegin(GL_POINTS);
                    for (j = 0; j < pLightning->m_lBranches[i]->m_lPrevPoints.m_count; j++)
                    {
                        ASLgl::glVertex3f(
                            pLightning->m_lBranches[i]->m_lPrevPoints[j].x * fInv +
                                pLightning->m_lBranches[i]->m_lNextPoints[j].x * fFrac,
                            pLightning->m_lBranches[i]->m_lPrevPoints[j].y * fInv +
                                pLightning->m_lBranches[i]->m_lNextPoints[j].y * fFrac,
                            pLightning->m_lBranches[i]->m_lPrevPoints[j].z * fInv +
                                pLightning->m_lBranches[i]->m_lNextPoints[j].z * fFrac);
                    }
                    ASLgl::glEnd();

                    ASLgl::glColor3f(0.0f, 1.0f, 1.0f);
                    ASLgl::glLineWidth(1.0f);
                    ASLgl::glBegin(GL_LINE_STRIP);
                    ASLgl::glVertex3f(
                        pLightning->m_lBranches[i]->m_lPrevPoints[0].x * fInv +
                            pLightning->m_lBranches[i]->m_lNextPoints[0].x * fFrac,
                        pLightning->m_lBranches[i]->m_lPrevPoints[0].y * fInv +
                            pLightning->m_lBranches[i]->m_lNextPoints[0].y * fFrac,
                        pLightning->m_lBranches[i]->m_lPrevPoints[0].z * fInv +
                            pLightning->m_lBranches[i]->m_lNextPoints[0].z * fFrac);

                    // Discarded result, as in the parent's arm.
                    pLightning->m_lBranches[i]->m_spTarget.m_pObject->GetPosition();

                    for (j = 1; j < pLightning->m_lBranches[i]->m_lPrevPoints.m_count; j++)
                    {
                        for (fT = 0.0f; fT <= 1.0f; fT += 0.05f)
                        {
                            if (fT > 1.0f)
                                fT = 1.0f;

                            float fU = 1.0f - fT;
                            float fW0 = fU * fU * fU;
                            float fW1 = 3.0f * fT * fU * fU;
                            float fW2 = 3.0f * fT * fT * fU;
                            float fW3 = fT * fT * fT;

                            Vector vPoint =
                                fW0 * (fInv * pLightning->m_lBranches[i]->m_lPrevPoints[j - 1] + fFrac * pLightning->m_lBranches[i]->m_lNextPoints[j - 1]) +
                                fW1 * (fInv * pLightning->m_lBranches[i]->m_lPrevPoints[j - 1] + fFrac * pLightning->m_lBranches[i]->m_lNextPoints[j - 1] +
                                       fInv * pLightning->m_lBranches[i]->m_lPrevTangents[j - 1] + fFrac * pLightning->m_lBranches[i]->m_lNextTangents[j - 1]) +
                                fW2 * (fInv * pLightning->m_lBranches[i]->m_lPrevPoints[j] + fFrac * pLightning->m_lBranches[i]->m_lNextPoints[j] -
                                       (fInv * pLightning->m_lBranches[i]->m_lPrevTangents[j] + fFrac * pLightning->m_lBranches[i]->m_lNextTangents[j])) +
                                fW3 * (fInv * pLightning->m_lBranches[i]->m_lPrevPoints[j] + fFrac * pLightning->m_lBranches[i]->m_lNextPoints[j]);
                            ASLgl::glVertex3f(vPoint.x, vPoint.y, vPoint.z);
                        }
                    }

                    ASLgl::glVertex3f(
                        pLightning->m_lBranches[i]->m_lPrevPoints
                                [pLightning->m_lBranches[i]->m_lPrevPoints.m_count - 1].x * fInv +
                            pLightning->m_lBranches[i]->m_lNextPoints
                                [pLightning->m_lBranches[i]->m_lPrevPoints.m_count - 1].x * fFrac,
                        pLightning->m_lBranches[i]->m_lPrevPoints
                                [pLightning->m_lBranches[i]->m_lPrevPoints.m_count - 1].y * fInv +
                            pLightning->m_lBranches[i]->m_lNextPoints
                                [pLightning->m_lBranches[i]->m_lPrevPoints.m_count - 1].y * fFrac,
                        pLightning->m_lBranches[i]->m_lPrevPoints
                                [pLightning->m_lBranches[i]->m_lPrevPoints.m_count - 1].z * fInv +
                            pLightning->m_lBranches[i]->m_lNextPoints
                                [pLightning->m_lBranches[i]->m_lPrevPoints.m_count - 1].z * fFrac);
                    ASLgl::glEnd();
                }

                ASLgl::glEnable(GL_TEXTURE_2D);
                ASLgl::glEnable(GL_LIGHTING);
            }

            if (auremitterrenderlightning)
            {
                if (pLightning->m_nActiveBranches > 0)
                {
                    for (i = 0; i < pLightning->m_nActiveBranches; i++)
                        pLightning->m_lBranches[i]->RenderLinked();
                }
            }
            if (auremitterrenderlightning)
                RenderLinked();
        }
    }
    else if (m_nRenderMode == 9)
    {
        RenderMotionBlurred();
    }
    else
    {
        RenderStandard();
    }

#if !KOTOR1
    if (g_ForceSight != 0)
        GLRender::EnablePixelShaders(GLRender::kPSDesatOff, 0, 0, 0, 0);
#endif

    if (m_pGob != 0 && m_pGob->IsForcePushDistortion())
    {
#if KOTOR1
        ASLgl::glColorMask(1, 1, 1, 1);
        ASLgl::glStencilMask(0);
        GLRender::Disable(Aurora::kCapStencilTest);
#else
        SetDistortBuffer(false);
        g_useDistortionOutput = false;
        GLRender::EnablePixelShaders(GLRender::kPSFixedFunction, 0, 0, 0, 0);
        RenderInterface::SetDepthMask(1);
#endif
    }
}

int particlecount;
extern int countfaces;

static RenderVertexVTC* ResizeEmitterPool(RenderVertexVTC* pPool, unsigned int nOldSize,
                                          unsigned int nNewSize)
{
    RenderVertexVTC* pNew = new RenderVertexVTC[nNewSize];
    memcpy(pNew, pPool, nOldSize * sizeof(RenderVertexVTC));
#ifdef K2_HOST_BUILD
    // K1's RenderObjectsVTCQuadUP leaves the colour and texcoord arrays enabled on the pool, and a
    // driver that reads every enabled array (NVIDIA) faults on a freed one: the old pool stays.
    (void)pPool;
#else
    delete[] pPool;
#endif
    return pNew;
}

void Particle::initialize(float fDeltaT, float fScale)
{
    // Re-seed the particle from its emitter.
    m_bLanded = false;
    m_fRotation = 0.0f;
    m_fAge = 0.0f;
    m_fLastFrameAge = 0.0f;
    m_fFrameTime = 0.0f;
    m_qOrientation = m_pEmitter->m_qWorldOrientation;
    m_fSpeed = 0.0f;
    m_vVelocity = Vector(0.0f, 0.0f, 0.0f);
    m_nFrame = static_cast<int>(m_pEmitter->m_fFrameStart);

    // The random speed spread takes one draw for the magnitude and one for the sign. The 0.01 test
    // is a double on purpose.
    float fSpread = m_pEmitter->m_fRandVel;
    if (fSpread > 0.01)
    {
        int n = rand_wincompatible() % static_cast<int>(fSpread * 100.0f);
        n = rand_wincompatible() % 2 > 0 ? -n : n;
        fSpread = static_cast<float>(n) * 0.01f;
    }
    else
        fSpread = 0.0f;

    int nX = static_cast<int>(m_pEmitter->m_fXSize * 100.0f * fScale);
    int nZ = static_cast<int>(m_pEmitter->m_fYSize * 100.0f * fScale);
    if (nX != 0 || nZ != 0)
        randomPosition(nX, nZ);
    else
        m_vPosition = m_pEmitter->m_vWorldPosition;

#if KOTOR1  // K1 lifts every new particle 0.06 up
    static Vector s_vLift(0.0f, 0.0f, 0.06f);
    m_vPosition += s_vLift;
#endif
    m_vTrailPosition = m_vPosition;

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pEmitter->m_pNode);
    if (pNode->IsInheritingVelocity())
        inheritVelocity(fDeltaT);

    if (m_pEmitter->m_fSpread != 0.0f)
        randomDirection(nX, nZ);

    // The particle starts out facing along the emitter's Z axis.
    m_vDirection = m_qOrientation.zdir();
    m_vSpreadVelocity = m_vDirection * (fSpread + m_pEmitter->m_fVelocity);
}

// The sprite-frame spin's two trig lookups.
float sineLUT(float f);
float cosineLUT(float f);

void PartEmitter::RenderStandard()
{
    static RenderVertexVTC* particlePool = new RenderVertexVTC[1000];
    static unsigned int poolSize = 1000;

    if (m_pGob && m_pGob->m_pTileData &&
        m_pGob->m_pTileData->m_fFade < 1.0f)
        return;

    Vector vDirection;
    Vector vRight;
    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);

    bool bSplat = (pNode->m_nEmitterFlags & MdlNodeEmitter::kEmitterSplat) != 0;
    Particle* pParticle;
    Vector vColor;
    float fXSize;
    float fYSize;
    float fAlpha;
    float fFrameAlpha;
    int nRow;
    int nColumn;
    Vector vVertical;
    int nRed, nGreen, nBlue, nAlpha;

    Quaternion qRotation;
    Quaternion qCamera;
    float fFrameTime = m_fFPS;
    int bFog = 0;
    float fScale = 1.0f;
    // Frame blending draws the whole particle set once per sprite frame, five frames deep.
    int nPass = 0;
    int nPasses = 1;
    if (pNode->m_bFrameBlending)
        nPasses = 5;

    if (renderemitterspheres)
        RenderBoundingSphere();
    // Returns on an empty particle list; the bounding sphere above still draws.
    if (m_lParticles.m_count == 0)
        return;
    if (static_cast<unsigned int>(4 * m_lParticles.m_count) > poolSize)
    {
        unsigned int nOldSize = poolSize;
        poolSize = 8 * m_lParticles.m_count;
        particlePool = ResizeEmitterPool(particlePool, nOldSize, poolSize);
    }
    if (m_pGob && m_pGob->m_fObjectScale != 1.0f)
        fScale = m_pGob->m_fObjectScale;
    if (fFrameTime > 0.0f)
        fFrameTime = 1.0f / fFrameTime;
    else
        fFrameTime = 0.0f;

    m_pParticleMaterial->BindTexture0();
    m_pParticleMaterial->SetBlendingMode(0);
    // The emitter's orientation for this draw mode and its Z axis; the world-aligned mode keeps +Z.
    Vector vUp(0.0f, 0.0f, 1.0f);
    if (m_nRenderMode == 1)
    {
        vDirection = CurrentCamera->m_qOrientation.zdir();
        qCamera = CurrentCamera->m_qOrientation;
    }
    else if (m_nRenderMode == 3)
    {
        vDirection = vUp;
        qCamera = Quaternion(vUp, 0.0f);
    }
    else if (m_nRenderMode == 2)
    {
        vDirection = m_qWorldOrientation.zdir();
        qCamera = m_qWorldOrientation;
    }
    else
    {
        vDirection = CurrentCamera->m_qOrientation.zdir();
        qCamera = CurrentCamera->m_qOrientation;
        if (dot(qCamera.ydir(), vUp) < 0.0f)
            vUp.z = -1.0f;
    }

    float fInverseLife = m_fLifeExp > 0.0f ? 1.0f / m_fLifeExp : 0.01f;
    int nXGrid = pNode->m_nXGrid ? pNode->m_nXGrid : 1;
    int nYGrid = pNode->m_nYGrid ? pNode->m_nYGrid : 1;

    RenderInterface::SetDepthMask(0);
    GLRender::Disable(Aurora::kCapLighting);
    GLRender::Enable(Aurora::kCapBlend);
    GLRender::Disable(Aurora::kCapAlphaTest);
#if !KOTOR1  // K1 leaves the multisample cap alone
    if (g_nAliasingMode > 0)
        GLRender::Disable(Aurora::kCapMultisample);
#endif
    if (static_cast<MdlNodeEmitter*>(m_pNode)->m_nTwoSidedTex)
    {
        GLRender::SetPolygonRenderMode(Aurora::kFacingFrontAndBack,
                      Aurora::kFillSolid);
        GLRender::Disable(Aurora::kCapCullFace);
    }
    if (m_nBlendMode == 0)
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha,
                    Aurora::kBlendInvSrcAlpha);
    else if (m_nBlendMode == 1)
    {
        GLRender::Disable(Aurora::kCapBlend);
        GLRender::Enable(Aurora::kCapAlphaTest);
    }
    else
    {
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
        bFog = GLRender::IsEnabled(Aurora::kCapFog);
        GLRender::Disable(Aurora::kCapFog);
    }
#if !KOTOR1  // K1 has no MG_Distort wake special case
    // The MG_Distort wake billboard is drawn with a fixed negative ignition offset on the emitter
    // and on every particle.
    if (g_adjustWake && m_pGob != NULL)
    {
        if (strcmp(m_pGob->GetName(), "MG_Distort") == 0)
        {
            m_vLocalPosition.y = -1.0f;
            for (int64_t i = 0; i < m_lParticles.m_count; i++)
                m_lParticles.m_pData[i]->m_vSpreadVelocity.y = -1.3f;
        }
    }
#endif
    updateParticleFrame(fFrameTime);
    particlecount += m_lParticles.m_count;
    float fUScale = 1.0f / nXGrid;
    float fVScale = 1.0f / nYGrid;
    ASLgl::glPushMatrix();
    float fTileAlpha = GetTileAlpha();
    fAlpha = 0.0f;

    float fObjectAlpha = GetGobAlpha();

    // Of the two frame-blend walkers, passes 1/3 step forwards and passes 2/4 backwards.
    int nNextFrame;
    int nPreviousFrame;
    for (; nPass < nPasses; nPass++)
    {
        Vector vCameraDirection = CurrentCamera->m_qOrientation.zdir();
        K2_UNUSED(vCameraDirection);
        int i = m_lParticles.m_count;
        while (i--)
        {
            pParticle = m_lParticles.m_pData[m_lParticles.m_count - i - 1];
            float fAge;
            float fT;
            if (m_fLifeExp >= 0.0f)
            {
                fAge = fInverseLife * pParticle->m_fAge;
                if (m_fPercentStart == 255.0f)
                {
                    vColor = Interpolate(m_vColorStart, m_vColorEnd, fAge);
                    fAlpha = (1.0f - fAge) * m_fAlphaStart + fAge * m_fAlphaEnd;
                    fXSize = ((1.0f - fAge) * m_fSizeStart + fAge * m_fSizeEnd) * 0.5f;
                    if (m_fSizeStartY != 0.0f || m_fSizeEndY != 0.0f)
                        fYSize = ((1.0f - fAge) * m_fSizeStartY + fAge * m_fSizeEndY) * 0.5f;
                    else
                        fYSize = fXSize;
                }
                else if (fAge >= m_fPercentEnd)
                {
                    vColor = m_vColorEnd;
                    fAlpha = m_fAlphaEnd;
                    fXSize = m_fSizeEnd * 0.5f;
                    if (m_fSizeEndY != 0.0f)
                        fYSize = m_fSizeEndY * 0.5f;
                    else
                        fYSize = fXSize;
                }

                else if (fAge >= m_fPercentMid)
                {
                    fT = (fAge - m_fPercentMid) / (m_fPercentEnd - m_fPercentMid);
                    vColor = Interpolate(m_vColorMid, m_vColorEnd, fT);
                    fAlpha = (1.0f - fT) * m_fAlphaMid + fT * m_fAlphaEnd;
                    fXSize = ((1.0f - fT) * m_fSizeMid + fT * m_fSizeEnd) * 0.5f;
                    if (m_fSizeMidY != 0.0f || m_fSizeEndY != 0.0f)
                        fYSize = ((1.0f - fT) * m_fSizeMidY + fT * m_fSizeEndY) * 0.5f;
                    else
                        fYSize = fXSize;
                }
                else if (fAge >= m_fPercentStart)
                {
                    fT = (fAge - m_fPercentStart) / (m_fPercentMid - m_fPercentStart);
                    vColor = Interpolate(m_vColorStart, m_vColorMid, fT);
                    fAlpha = (1.0f - fT) * m_fAlphaStart + fT * m_fAlphaMid;
                    fXSize = ((1.0f - fT) * m_fSizeStart + fT * m_fSizeMid) * 0.5f;
                    if (m_fSizeStartY != 0.0f || m_fSizeMidY != 0.0f)
                        fYSize = ((1.0f - fT) * m_fSizeStartY + fT * m_fSizeMidY) * 0.5f;
                    else
                        fYSize = fXSize;
                }
                else
                {
                    vColor = m_vColorStart;
                    fAlpha = m_fAlphaStart;
                    fXSize = m_fSizeStart * 0.5f;
                    if (m_fSizeStartY != 0.0f)
                        fYSize = m_fSizeStartY * 0.5f;
                    else
                        fYSize = fXSize;
                }
                vColor.x = vColor.x < 0.0f ? 0.0f : (vColor.x >= 1.0f ? 1.0f : vColor.x);
                vColor.y = vColor.y < 0.0f ? 0.0f : (vColor.y >= 1.0f ? 1.0f : vColor.y);
                vColor.z = vColor.z < 0.0f ? 0.0f : (vColor.z >= 1.0f ? 1.0f : vColor.z);
                fAlpha = fAlpha < 0.0f ? 0.0f : (fAlpha >= 1.0f ? 1.0f : fAlpha);
            }
            else
            {
                vColor = m_vColorStart;
                fAlpha = m_fAlphaStart;
                vColor.x = vColor.x < 0.0f ? 0.0f : (vColor.x >= 1.0f ? 1.0f : vColor.x);
                vColor.y = vColor.y < 0.0f ? 0.0f : (vColor.y >= 1.0f ? 1.0f : vColor.y);
                vColor.z = vColor.z < 0.0f ? 0.0f : (vColor.z >= 1.0f ? 1.0f : vColor.z);
                fAlpha = fAlpha < 0.0f ? 0.0f : (fAlpha >= 1.0f ? 1.0f : fAlpha);
                fXSize = m_fSizeStart * 0.5f;
                if (m_fSizeStartY != 0.0f || m_fSizeMidY != 0.0f || m_fSizeEndY != 0.0f)
                    fYSize = m_fSizeStartY * 0.5f;
                else
                    fYSize = fXSize;
            }

            if (bSplat)
            {
                if (pParticle->m_bLanded)
                {
                    fXSize = m_fSizeEnd;
                    if (m_fSizeEndY != 0.0f)
                        fYSize = m_fSizeEndY;
                    else
                        fYSize = fXSize;
                }
                else
                {
                    fXSize = m_fSizeStart;
                    if (m_fSizeStartY != 0.0f)
                        fYSize = m_fSizeStartY;
                    else
                        fYSize = fXSize;
                }
            }
            if (pParticle->m_bLanded)
            {
                Vector vHeading = pParticle->m_vDirection;
                qRotation = Quaternion(vHeading, pParticle->m_fRotation);
                qRotation = qRotation * pParticle->m_qOrientation;
            }
            else
            {
                qRotation = Quaternion(vDirection, pParticle->m_fRotation);
                qRotation = qRotation * qCamera;
            }
            if (fScale != 1.0f)
            {
                fXSize *= fScale;
                fYSize *= fScale;
            }

            nColumn = 0;
            nRow = 0;
            fFrameAlpha = 0.0f;
            if (nPass == 1)
            {
                nNextFrame = GetNextParticleFrame(pParticle->m_nFrame);
                if (nNextFrame >= 0)
                {
                    fFrameAlpha = (pParticle->m_fAge - pParticle->m_fFrameTime) /
                                  fFrameTime * 0.5f;
                    nRow = static_cast<int>(nNextFrame * fUScale);
                    nColumn = nNextFrame - nXGrid * nRow;
                }
            }
            else if (nPass == 2)
            {
                nPreviousFrame = GetPreviousParticleFrame(pParticle->m_nFrame);
                if (nPreviousFrame >= 0)
                {
                    fAge = (pParticle->m_fAge - pParticle->m_fFrameTime) / fFrameTime;
                    fFrameAlpha = 1.0f - fAge * 0.5f;
                    nRow = static_cast<int>(nPreviousFrame * fUScale);
                    nColumn = nPreviousFrame - nXGrid * nRow;
                }
            }
            else if (nPass == 3)
            {
                nNextFrame = GetNextParticleFrame(nNextFrame);
                if (nNextFrame >= 0)
                {
                    fFrameAlpha = (pParticle->m_fAge - pParticle->m_fFrameTime) /
                                  fFrameTime * 0.25f;
                    nRow = static_cast<int>(nNextFrame * fUScale);
                    nColumn = nNextFrame - nXGrid * nRow;
                }
            }
            else if (nPass == 4)
            {
                nPreviousFrame = GetPreviousParticleFrame(nPreviousFrame);
                if (nPreviousFrame >= 0)
                {
                    fAge = (pParticle->m_fAge - pParticle->m_fFrameTime) / fFrameTime;
                    fFrameAlpha = (1.0f - fAge) * 0.5f * 0.5f;
                    nRow = static_cast<int>(nPreviousFrame * fUScale);
                    nColumn = nPreviousFrame - nXGrid * nRow;
                }
            }
            else
            {
                nRow = static_cast<int>(pParticle->m_nFrame * fUScale);
                nColumn = pParticle->m_nFrame - nXGrid * nRow;
                if (pNode->m_bFrameBlending)
                    fFrameAlpha = 0.5f;
                else
                    fFrameAlpha = 1.0f;
            }
            // The quad's two half-axes; a self-orienting emitter takes both off the particle's quaternion.
            if (m_nRenderMode == 8)
            {
                vRight = pParticle->m_qOrientation.xdir();
                vVertical = pParticle->m_qOrientation.zdir();
            }
            else
            {
                vRight = qRotation.xdir();
                if (m_nRenderMode == 5)
                    vVertical = vUp;
                else if (bSplat)
                    vVertical = cross(pParticle->m_vDirection, vRight);
                else
                    vVertical = cross(vDirection, vRight);
            }
            vRight = vRight * fXSize;
            vVertical = vVertical * fYSize;
            nRed = static_cast<int>(vColor.x * 255.0f);
            nGreen = static_cast<int>(vColor.y * 255.0f);
            nBlue = static_cast<int>(vColor.z * 255.0f);
            nAlpha = static_cast<int>(fObjectAlpha * (fTileAlpha * (fAlpha * fFrameAlpha)) * 255.0f);
            int nColor = nRed | (nGreen << 8) | (nBlue << 16) | (nAlpha << 24);

            for (int j = 0; j < 4; j++)
                particlePool[4 * i + j].color = nColor;

            Vector vLeftCorner = pParticle->m_vPosition - vRight - vVertical;
            particlePool[4 * i + 0].pos[0] = vLeftCorner.x;
            particlePool[4 * i + 0].pos[1] = vLeftCorner.y;
            particlePool[4 * i + 0].pos[2] = vLeftCorner.z;
            particlePool[4 * i + 0].u = nColumn * fUScale;
            particlePool[4 * i + 0].v = 1.0f - (nRow + 1) * fVScale;
            Vector vRightCorner = pParticle->m_vPosition + vRight - vVertical;
            particlePool[4 * i + 1].pos[0] = vRightCorner.x;
            particlePool[4 * i + 1].pos[1] = vRightCorner.y;
            particlePool[4 * i + 1].pos[2] = vRightCorner.z;
            particlePool[4 * i + 1].u = (nColumn + 1) * fUScale;
            particlePool[4 * i + 1].v = 1.0f - (nRow + 1) * fVScale;
            vRightCorner = pParticle->m_vPosition + vRight + vVertical;
            particlePool[4 * i + 2].pos[0] = vRightCorner.x;
            particlePool[4 * i + 2].pos[1] = vRightCorner.y;
            particlePool[4 * i + 2].pos[2] = vRightCorner.z;
            particlePool[4 * i + 2].u = (nColumn + 1) * fUScale;
            particlePool[4 * i + 2].v = 1.0f - nRow * fVScale;
            vLeftCorner = pParticle->m_vPosition - vRight + vVertical;
            particlePool[4 * i + 3].pos[0] = vLeftCorner.x;
            particlePool[4 * i + 3].pos[1] = vLeftCorner.y;
            particlePool[4 * i + 3].pos[2] = vLeftCorner.z;
            particlePool[4 * i + 3].u = nColumn * fUScale;
            particlePool[4 * i + 3].v = 1.0f - nRow * fVScale;
        }
        // Every pass after the first draws additively over the previous frame's sprite.
        if (nPass > 0)
        {
            GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
            bFog = GLRender::IsEnabled(Aurora::kCapFog);
            GLRender::Disable(Aurora::kCapFog);
        }
#if !KOTOR1  // K1 keeps no draw counters
        countfaces += m_lParticles.m_count;
#endif
        GLRender::RenderObjectsVTCQuadUP(particlePool, 4 * m_lParticles.m_count);
    }
    ASLgl::glPopMatrix();
    RenderInterface::SetDepthMask(1);
    GLRender::Enable(Aurora::kCapLighting);
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha,
                Aurora::kBlendInvSrcAlpha);
#if !KOTOR1
    if (g_nAliasingMode > 0)
        GLRender::Enable(Aurora::kCapMultisample);
#endif
    if (static_cast<MdlNodeEmitter*>(m_pNode)->m_nTwoSidedTex)
    {
        GLRender::SetPolygonRenderMode(Aurora::kFacingFront, Aurora::kFillSolid);
        GLRender::Enable(Aurora::kCapCullFace);
    }
    if (bFog) GLRender::Enable(Aurora::kCapFog);
}

void PartEmitter::RenderLinked()
{
    static RenderVertexVTC* particlePool = new RenderVertexVTC[1000];
    static unsigned int poolSize = 1000;

    if (m_pGob != NULL && m_pGob->m_pTileData != NULL && m_pGob->m_pTileData->m_fFade < 1.0f)
        return;
#if KOTOR1
    Quaternion qFrame;
    Quaternion qCamera;
#endif
    int i;
    Vector vAxisX = CurrentCamera->m_qOrientation.xdir();
    Vector vAxisY = CurrentCamera->m_qOrientation.ydir();
    Vector vAxisZ = CurrentCamera->m_qOrientation.zdir();
    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
    float fWidthU;
    float fWidthV;
    float fFPS = m_fFPS;
    List<Vector> lPositions;

    if (m_lParticles.m_count == 0)
        return;
    float fScale;
    float fFade;
    float fFrameStep;
    int nXGrid;
    int nYGrid;
    int bBlendWasEnabled;
    LightningEmitter* pLightning = AsLightningEmitter();

    // The per-particle ribbon positions are the particle's own position, plus the bolt's fragment
    // vector at the same index when this emitter is a lightning bolt.
    lPositions.SetSize(m_lParticles.m_count);
    for (i = 0; i < m_lParticles.m_count; i++)
    {
        lPositions.m_pData[i] = m_lParticles.m_pData[i]->m_vPosition;
        if (pLightning != NULL)
            lPositions.m_pData[i] += pLightning->m_lParticleOffsets.m_pData[i];
    }

    if (renderemitterspheres)
        RenderBoundingSphere();

    // The shared pool is grown to `count * 8` and kept. Only the first `poolSize` vertices hold
    // valid data, so the copy stops at the old size.
    if (poolSize < static_cast<unsigned int>(m_lParticles.m_count * 4))
    {
        unsigned int nOldSize = poolSize;
        poolSize = static_cast<unsigned int>(m_lParticles.m_count * 8);
        particlePool = ResizeEmitterPool(particlePool, nOldSize, poolSize);
    }

    // A Gob colour-shift scale, applied to both ribbon widths when it is not exactly 1.0.
    fScale = 1.0f;
    if (m_pGob != NULL && m_pGob->m_fObjectScale != 1.0f)
        fScale = m_pGob->m_fObjectScale;

    fFade = fFPS > 0.0f ? 1.0f / fFPS : 0.0f;

    m_pParticleMaterial->BindTexture0();
    m_pParticleMaterial->SetBlendingMode(0);
#if KOTOR1
    qCamera = CurrentCamera->m_qOrientation;
#endif

    // The per-particle colour/frame step. A "position" emitter (mode 6) spreads the whole particle
    // set across one frame; every other kind advances by its own rate, or by the engine's 0.01
    // quantum when that rate is not positive.
    if (m_nGradientMode == 6)
        fFrameStep = 1.0f / static_cast<float>(m_lParticles.m_count);
    else
        fFrameStep = m_fLifeExp > 0.0f ? 1.0f / m_fLifeExp : 0.01f;

    // The texcoords walk (u,v) across the node's sprite-sheet grid.
    nXGrid = pNode->m_nXGrid != 0 ? pNode->m_nXGrid : 1;
    nYGrid = pNode->m_nYGrid != 0 ? pNode->m_nYGrid : 1;
    RenderInterface::SetDepthMask(0);
    GLRender::Disable(Aurora::kCapLighting);
    GLRender::Enable(Aurora::kCapBlend);
    GLRender::Disable(Aurora::kCapAlphaTest);

    // The emitter's own texture-blend mode, picked by Initialize from the node's blend name. The
    // additive arm saves and restores the fog state, not the blend cap the first two arms touch:
    // additive particle drawing turns fog off and puts it back.
    bBlendWasEnabled = 0;
    if (m_nBlendMode == 0)
    {
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    }
    else if (m_nBlendMode == 1)
    {
        GLRender::Disable(Aurora::kCapBlend);
        GLRender::Enable(Aurora::kCapAlphaTest);
    }
    else
    {
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
        bBlendWasEnabled = GLRender::IsEnabled(Aurora::kCapFog);
        GLRender::Disable(Aurora::kCapFog);
    }

    updateParticleFrame(fFade);
    particlecount += m_lParticles.m_count;
    float fInvXGrid = 1.0f / static_cast<float>(nXGrid);
    float fInvYGrid = 1.0f / static_cast<float>(nYGrid);

    float fTileAlpha = GetTileAlpha();
    float fGobAlpha = GetGobAlpha();

    for (i = 0; i < m_lParticles.m_count; i++)
    {
        // The particle's colour, its secondary alpha value and its two ribbon widths.
        Vector vColor;
        float fAlpha;
        if (m_fLifeExp >= 0.0f)
        {
            float fT;
            if (m_nGradientMode == 6)
                fT = static_cast<float>(i) * fFrameStep;
            else
                fT = fFrameStep * m_lParticles.m_pData[i]->m_fAge;
            if (m_fPercentStart == 255.0f)
            {
                vColor = Interpolate(m_vColorStart, m_vColorEnd, fT);
                fAlpha = (1.0f - fT) * m_fAlphaStart + fT * m_fAlphaEnd;
                fWidthU = ((1.0f - fT) * m_fSizeStart + fT * m_fSizeEnd) * 0.5f;
                fWidthV = (m_fSizeStartY != 0.0f || m_fSizeEndY != 0.0f)
                        ? ((1.0f - fT) * m_fSizeStartY + fT * m_fSizeEndY) * 0.5f : fWidthU;
            }
            else if (fT >= m_fPercentEnd)
            {
                vColor = m_vColorEnd;
                fAlpha = m_fAlphaEnd;
                fWidthU = m_fSizeEnd;
                fWidthV = (m_fSizeEndY != 0.0f) ? m_fSizeEndY : fWidthU;
            }
            else if (fT >= m_fPercentMid)
            {
                fT = (fT - m_fPercentMid) / (m_fPercentEnd - m_fPercentMid);
                vColor = Interpolate(m_vColorMid, m_vColorEnd, fT);
                fAlpha = (1.0f - fT) * m_fAlphaMid + fT * m_fAlphaEnd;
                fWidthU = ((1.0f - fT) * m_fSizeMid + fT * m_fSizeEnd) * 0.5f;
                fWidthV = (m_fSizeMidY != 0.0f || m_fSizeEndY != 0.0f)
                        ? ((1.0f - fT) * m_fSizeMidY + fT * m_fSizeEndY) * 0.5f : fWidthU;
            }
            else if (fT >= m_fPercentStart)
            {
                fT = (fT - m_fPercentStart) / (m_fPercentMid - m_fPercentStart);
                vColor = Interpolate(m_vColorStart, m_vColorMid, fT);
                fAlpha = (1.0f - fT) * m_fAlphaStart + fT * m_fAlphaMid;
                fWidthU = ((1.0f - fT) * m_fSizeStart + fT * m_fSizeMid) * 0.5f;
                fWidthV = (m_fSizeStartY != 0.0f || m_fSizeMidY != 0.0f)
                        ? ((1.0f - fT) * m_fSizeStartY + fT * m_fSizeMidY) * 0.5f : fWidthU;
            }
            else
            {
                vColor = m_vColorStart;
                fAlpha = m_fAlphaStart;
                fWidthU = m_fSizeStart;
                fWidthV = (m_fSizeStartY != 0.0f) ? m_fSizeStartY : fWidthU;
            }
            vColor.x = vColor.x < 0.0f ? 0.0f : (vColor.x >= 1.0f ? 1.0f : vColor.x);
            vColor.y = vColor.y < 0.0f ? 0.0f : (vColor.y >= 1.0f ? 1.0f : vColor.y);
            vColor.z = vColor.z < 0.0f ? 0.0f : (vColor.z >= 1.0f ? 1.0f : vColor.z);
            fAlpha = fAlpha < 0.0f ? 0.0f : (fAlpha >= 1.0f ? 1.0f : fAlpha);
        }
        else
        {
            vColor = m_vColorStart;
            fAlpha = m_fAlphaStart;
            vColor.x = vColor.x < 0.0f ? 0.0f : (vColor.x >= 1.0f ? 1.0f : vColor.x);
            vColor.y = vColor.y < 0.0f ? 0.0f : (vColor.y >= 1.0f ? 1.0f : vColor.y);
            vColor.z = vColor.z < 0.0f ? 0.0f : (vColor.z >= 1.0f ? 1.0f : vColor.z);
            fAlpha = fAlpha < 0.0f ? 0.0f : (fAlpha >= 1.0f ? 1.0f : fAlpha);
            fWidthU = m_fSizeStart * 0.5f;
            fWidthV = (m_fSizeStartY != 0.0f || m_fSizeMidY != 0.0f || m_fSizeEndY != 0.0f)
                    ? m_fSizeStartY * 0.5f : fWidthU;
        }

        // The per-particle sprite-frame orientation is the camera's forward axis rotated by the
        // particle's own spin angle. Its result is unused; the constructor call is the statement.
#if KOTOR1  // the product is unused too, but K1's operator* is out of line, so the call stays
        qFrame = Quaternion(vAxisZ, m_lParticles.m_pData[i]->m_fRotation);
        qFrame = qFrame * qCamera;
#else
        Quaternion qFrame(vAxisZ, m_lParticles.m_pData[i]->m_fRotation);
#endif

        int nFrame = static_cast<int>(static_cast<float>(m_lParticles.m_pData[i]->m_nFrame) * fInvXGrid);
        int nRemainder = m_lParticles.m_pData[i]->m_nFrame - nXGrid * nFrame;
        if (fScale != 1.0f)
        {
            fWidthU *= fScale;
            fWidthV *= fScale;
        }

        if (i < m_lParticles.m_count - 1)
        {
            Vector vDir = lPositions[i + 1] - lPositions.m_pData[i];

            float fScreenX = vAxisX.x * vDir.x + vAxisX.y * vDir.y + vAxisX.z * vDir.z;
            float fScreenY = vDir.x * vAxisY.x + vDir.y * vAxisY.y + vDir.z * vAxisY.z;
            float fLen = __builtin_sqrtf(fScreenX * fScreenX + fScreenY * fScreenY);

            Vector vAcross;
            Vector vAlong;
            if (fLen > 0.00001)
            {
                fScreenX /= fLen;
                fScreenY /= fLen;
                vAcross = vAxisX * fScreenY - vAxisY * fScreenX;
                vAlong = vAxisX * fScreenX + vAxisY * fScreenY;
            }
            else
            {
                vAcross = vAxisX;
                vAlong = vAxisY;
            }

            vAcross = vAcross * (fWidthU + fWidthU);
            vAlong = vAlong * (fWidthV * 0.5f);

            unsigned int nColor = static_cast<unsigned int>(vColor.x * 255.0f)
                                | (static_cast<unsigned int>(vColor.y * 255.0f) << 8)
                                | (static_cast<unsigned int>(vColor.z * 255.0f) << 16)
                                | (static_cast<unsigned int>((fGobAlpha * (fTileAlpha * fAlpha)) * 255.0f) << 24);

            for (int k = 0; k < 4; k++)
                particlePool[4 * i + k].color = nColor;

            Vector vCorner;
            if (i > 0)
            {
                vCorner.x = particlePool[4 * i - 3].pos[0];
                vCorner.y = particlePool[4 * i - 3].pos[1];
                vCorner.z = particlePool[4 * i - 3].pos[2];
            }
            else
            {
                vCorner = (vAcross + lPositions.m_pData[i]) - vAlong;
            }
            particlePool[4 * i].pos[0] = vCorner.x;
            particlePool[4 * i].pos[1] = vCorner.y;
            particlePool[4 * i].pos[2] = vCorner.z;
            particlePool[4 * i].u = static_cast<float>(nRemainder + 1) * fInvXGrid;
            particlePool[4 * i].v = 1.0f - static_cast<float>(nFrame + 1) * fInvYGrid;

            vCorner = (vAcross + lPositions.m_pData[i + 1]) + vAlong;
            particlePool[4 * i + 1].pos[0] = vCorner.x;
            particlePool[4 * i + 1].pos[1] = vCorner.y;
            particlePool[4 * i + 1].pos[2] = vCorner.z;
            particlePool[4 * i + 1].u = static_cast<float>(nRemainder + 1) * fInvXGrid;
            particlePool[4 * i + 1].v = 1.0f - static_cast<float>(nFrame) * fInvYGrid;

            vCorner = (lPositions.m_pData[i + 1] - vAcross) + vAlong;
            particlePool[4 * i + 2].pos[0] = vCorner.x;
            particlePool[4 * i + 2].pos[1] = vCorner.y;
            particlePool[4 * i + 2].pos[2] = vCorner.z;
            particlePool[4 * i + 2].u = static_cast<float>(nRemainder) * fInvXGrid;
            particlePool[4 * i + 2].v = 1.0f - static_cast<float>(nFrame) * fInvYGrid;

            if (i > 0)
            {
                vCorner.x = particlePool[4 * i - 2].pos[0];
                vCorner.y = particlePool[4 * i - 2].pos[1];
                vCorner.z = particlePool[4 * i - 2].pos[2];
            }
            else
            {
                vCorner = (lPositions.m_pData[i] - vAcross) - vAlong;
            }
            particlePool[4 * i + 3].pos[0] = vCorner.x;
            particlePool[4 * i + 3].pos[1] = vCorner.y;
            particlePool[4 * i + 3].pos[2] = vCorner.z;
            particlePool[4 * i + 3].u = static_cast<float>(nRemainder) * fInvXGrid;
            particlePool[4 * i + 3].v = 1.0f - static_cast<float>(nFrame + 1) * fInvYGrid;
        }
    }

#if !KOTOR1  // K1 keeps no draw counters
    countfaces += m_lParticles.m_count;
#endif
    GLRender::RenderObjectsVTCQuadUP(particlePool, m_lParticles.m_count * 4 - 4);

    RenderInterface::SetDepthMask(1);
    GLRender::Enable(Aurora::kCapLighting);
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    if (bBlendWasEnabled != 0)
        GLRender::Enable(Aurora::kCapFog);
}

void PartEmitter::RenderMotionBlurred()
{
    static RenderVertexVTC* particlePool = new RenderVertexVTC[1000];
    static unsigned int poolSize = 1000;

    if (m_pGob != NULL && m_pGob->m_pTileData != NULL && m_pGob->m_pTileData->m_fFade < 1.0f)
        return;

    Vector vAxisZ;
#if KOTOR1
    Quaternion qFrame;
    Quaternion qCamera;
#endif

    Vector vAxisX = CurrentCamera->m_qOrientation.xdir();
    Vector vAxisY = CurrentCamera->m_qOrientation.ydir();
    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
    float fFPS = m_fFPS;

    if (m_lParticles.m_count == 0)
        return;

    if (renderemitterspheres)
        RenderBoundingSphere();

    if (poolSize < static_cast<unsigned int>(m_lParticles.m_count * 4))
    {
        unsigned int nOldSize = poolSize;
        poolSize = static_cast<unsigned int>(m_lParticles.m_count * 8);
        particlePool = ResizeEmitterPool(particlePool, nOldSize, poolSize);
    }

    float fScale = 1.0f;
    if (m_pGob != NULL && m_pGob->m_fObjectScale != 1.0f)
        fScale = m_pGob->m_fObjectScale;

    float fFade = fFPS > 0.0f ? 1.0f / fFPS : 0.0f;

    m_pParticleMaterial->BindTexture0();
    m_pParticleMaterial->SetBlendingMode(0);

    vAxisZ = CurrentCamera->m_qOrientation.zdir();
#if KOTOR1
    qCamera = CurrentCamera->m_qOrientation;
#endif

    float fFrameStep;
    if (m_nGradientMode == 6)
        fFrameStep = 1.0f / static_cast<float>(m_lParticles.m_count);
    else
        fFrameStep = m_fLifeExp > 0.0f ? 1.0f / m_fLifeExp : 0.01f;

    int nXGrid = pNode->m_nXGrid != 0 ? pNode->m_nXGrid : 1;
    int nYGrid = pNode->m_nYGrid;
    float fYGrid = static_cast<float>(nYGrid);

    RenderInterface::SetDepthMask(0);
    GLRender::Disable(Aurora::kCapLighting);
    GLRender::Enable(Aurora::kCapBlend);
    GLRender::Disable(Aurora::kCapAlphaTest);
    GLRender::Disable(Aurora::kCapCullFace);

    int bBlendWasEnabled = 0;
    if (m_nBlendMode == 0)
    {
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    }
    else if (m_nBlendMode == 1)
    {
        GLRender::Disable(Aurora::kCapBlend);
        GLRender::Enable(Aurora::kCapAlphaTest);
    }
    else
    {
        GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendOne);
        bBlendWasEnabled = GLRender::IsEnabled(Aurora::kCapFog);
        GLRender::Disable(Aurora::kCapFog);
    }

    updateParticleFrame(fFade);
    particlecount += m_lParticles.m_count;
    float fInvXGrid = 1.0f / static_cast<float>(nXGrid);
    float fInvYGrid = nYGrid != 0 ? 1.0f / fYGrid : 1.0f;

    float fTileAlpha = GetTileAlpha();
    float fGobAlpha = GetGobAlpha();

    int i = m_lParticles.m_count;
    while (i != 0)
    {
        --i;
        Particle* pParticle = m_lParticles.m_pData[i];

        Vector vColor;
        float fAlpha;
        float fWidthU;
        float fWidthV;
        if (m_fLifeExp >= 0.0f)
        {
            float fT;
            if (m_nGradientMode == 6)
                fT = static_cast<float>(i) * fFrameStep;
            else
                fT = fFrameStep * pParticle->m_fAge;
            if (m_fPercentStart == 255.0f)
            {
                vColor = Interpolate(m_vColorStart, m_vColorEnd, fT);
                fAlpha = (1.0f - fT) * m_fAlphaStart + fT * m_fAlphaEnd;
                fWidthU = ((1.0f - fT) * m_fSizeStart + fT * m_fSizeEnd) * 0.5f;
                fWidthV = (m_fSizeStartY != 0.0f || m_fSizeEndY != 0.0f)
                        ? ((1.0f - fT) * m_fSizeStartY + fT * m_fSizeEndY) * 0.5f : fWidthU;
            }
            else if (fT >= m_fPercentEnd)
            {
                vColor = m_vColorEnd;
                fAlpha = m_fAlphaEnd;
                fWidthU = m_fSizeEnd;
                fWidthV = (m_fSizeEndY != 0.0f) ? m_fSizeEndY : fWidthU;
            }
            else if (fT >= m_fPercentMid)
            {
                float fF = (fT - m_fPercentMid) / (m_fPercentEnd - m_fPercentMid);
                vColor = Interpolate(m_vColorMid, m_vColorEnd, fF);
                fAlpha = (1.0f - fF) * m_fAlphaMid + fF * m_fAlphaEnd;
                fWidthU = ((1.0f - fF) * m_fSizeMid + fF * m_fSizeEnd) * 0.5f;
                fWidthV = (m_fSizeMidY != 0.0f || m_fSizeEndY != 0.0f)
                        ? ((1.0f - fF) * m_fSizeMidY + fF * m_fSizeEndY) * 0.5f : fWidthU;
            }
            else if (fT >= m_fPercentStart)
            {
                float fF = (fT - m_fPercentStart) / (m_fPercentMid - m_fPercentStart);
                vColor = Interpolate(m_vColorStart, m_vColorMid, fF);
                fAlpha = (1.0f - fF) * m_fAlphaStart + fF * m_fAlphaMid;
                fWidthU = ((1.0f - fF) * m_fSizeStart + fF * m_fSizeMid) * 0.5f;
                fWidthV = (m_fSizeStartY != 0.0f || m_fSizeMidY != 0.0f)
                        ? ((1.0f - fF) * m_fSizeStartY + fF * m_fSizeMidY) * 0.5f : fWidthU;
            }
            else
            {
                vColor = m_vColorStart;
                fAlpha = m_fAlphaStart;
                fWidthU = m_fSizeStart;
                fWidthV = (m_fSizeStartY != 0.0f) ? m_fSizeStartY : fWidthU;
            }
            vColor.x = vColor.x < 0.0f ? 0.0f : (vColor.x >= 1.0f ? 1.0f : vColor.x);
            vColor.y = vColor.y < 0.0f ? 0.0f : (vColor.y >= 1.0f ? 1.0f : vColor.y);
            vColor.z = vColor.z < 0.0f ? 0.0f : (vColor.z >= 1.0f ? 1.0f : vColor.z);
            fAlpha = fAlpha < 0.0f ? 0.0f : (fAlpha >= 1.0f ? 1.0f : fAlpha);
        }
        else
        {
            vColor = m_vColorStart;
            fAlpha = m_fAlphaStart;
            vColor.x = vColor.x < 0.0f ? 0.0f : (vColor.x >= 1.0f ? 1.0f : vColor.x);
            vColor.y = vColor.y < 0.0f ? 0.0f : (vColor.y >= 1.0f ? 1.0f : vColor.y);
            vColor.z = vColor.z < 0.0f ? 0.0f : (vColor.z >= 1.0f ? 1.0f : vColor.z);
            fAlpha = fAlpha < 0.0f ? 0.0f : (fAlpha >= 1.0f ? 1.0f : fAlpha);
            fWidthU = m_fSizeStart * 0.5f;
            fWidthV = (m_fSizeStartY != 0.0f || m_fSizeEndY != 0.0f)
                    ? m_fSizeStartY * 0.5f : fWidthU;
        }

        Vector vImaginary = normalize(vAxisZ) * sineLUT(pParticle->m_fRotation * 0.5f);
#if KOTOR1
        qFrame = Quaternion(cosineLUT(pParticle->m_fRotation * 0.5f),
            vImaginary.x, vImaginary.y, vImaginary.z);
        qFrame = qFrame * qCamera;
#else
        Quaternion qFrame(cosineLUT(pParticle->m_fRotation * 0.5f),
            vImaginary.x, vImaginary.y, vImaginary.z);
        (void)qFrame;
#endif

        int nRow = static_cast<int>(static_cast<float>(pParticle->m_nFrame) * fInvXGrid);
        int nColumn = pParticle->m_nFrame - nXGrid * nRow;
        Vector vOrigin = pParticle->m_vTrailPosition;
        Vector vDir = pParticle->m_vPosition - vOrigin;
        float fScreenX = vAxisX.x * vDir.x + vAxisX.y * vDir.y + vAxisX.z * vDir.z;
        float fScreenY = vAxisY.x * vDir.x + vAxisY.y * vDir.y + vAxisY.z * vDir.z;
        float fLen = __builtin_sqrtf(fScreenX * fScreenX + fScreenY * fScreenY);

        Vector vAcross;
        Vector vAlong;
        if (fLen != 1.0f && fLen > 0.00001)
        {
            float fDirX = fScreenX / fLen;
            float fDirY = fScreenY / fLen;
            vAcross = vAxisX * fDirY - vAxisY * fDirX;
            vAlong = vAxisX * fDirX + vAxisY * fDirY;
        }
        else
        {
            vAcross = vAxisX;
            vAlong = vAxisY;
            if (fLen == 0.0f)
                fLen = 1.0f;
        }

        float fTailAlpha = fWidthU / fLen * 2.0f;
        fTailAlpha = fTailAlpha >= 1.0f ? 1.0f : fTailAlpha;
        if (fScale != 1.0f)
        {
            fWidthU *= fScale;
            fWidthV *= fScale;
        }

        Vector vOffAcross = vAcross * (fWidthU * 2.0f);
        Vector vOffAlong = vAlong * (fWidthV * 0.5f);

        unsigned int nBaseColor = static_cast<unsigned int>(vColor.x * 255.0f)
                                | (static_cast<unsigned int>(vColor.y * 255.0f) << 8)
                                | (static_cast<unsigned int>(vColor.z * 255.0f) << 16);
        unsigned int nHeadColor = nBaseColor
                | (static_cast<unsigned int>(fGobAlpha * (fTileAlpha * fAlpha) * 255.0f) << 24);
        for (int j = 0; j < 2; j++)
            particlePool[i * 4 + j].color = nHeadColor;
        unsigned int nTailColor = nBaseColor
                | (static_cast<unsigned int>(fGobAlpha * (fTileAlpha * (fAlpha * fTailAlpha)) * 255.0f) << 24);
        for (int j = 2; j < 4; j++)
            particlePool[i * 4 + j].color = nTailColor;

        Vector vVertexPosition = pParticle->m_vPosition + vOffAcross + vOffAlong;
        particlePool[i * 4 + 0].pos[0] = vVertexPosition.x;
        particlePool[i * 4 + 0].pos[1] = vVertexPosition.y;
        particlePool[i * 4 + 0].pos[2] = vVertexPosition.z;
        particlePool[i * 4 + 0].u = static_cast<float>(nColumn + 1) * fInvXGrid;
        particlePool[i * 4 + 0].v = 1.0f - static_cast<float>(nRow) * fInvYGrid;

        vVertexPosition = pParticle->m_vPosition - vOffAcross + vOffAlong;
        particlePool[i * 4 + 1].pos[0] = vVertexPosition.x;
        particlePool[i * 4 + 1].pos[1] = vVertexPosition.y;
        particlePool[i * 4 + 1].pos[2] = vVertexPosition.z;
        particlePool[i * 4 + 1].u = static_cast<float>(nColumn) * fInvXGrid;
        particlePool[i * 4 + 1].v = 1.0f - static_cast<float>(nRow) * fInvYGrid;

        vVertexPosition = vOrigin - vOffAcross - vOffAlong;
        particlePool[i * 4 + 2].pos[0] = vVertexPosition.x;
        particlePool[i * 4 + 2].pos[1] = vVertexPosition.y;
        particlePool[i * 4 + 2].pos[2] = vVertexPosition.z;
        particlePool[i * 4 + 2].u = static_cast<float>(nColumn) * fInvXGrid;
        particlePool[i * 4 + 2].v = 1.0f - static_cast<float>(nRow + 1) * fInvYGrid;

        vVertexPosition = vOrigin + vOffAcross - vOffAlong;
        particlePool[i * 4 + 3].pos[0] = vVertexPosition.x;
        particlePool[i * 4 + 3].pos[1] = vVertexPosition.y;
        particlePool[i * 4 + 3].pos[2] = vVertexPosition.z;
        particlePool[i * 4 + 3].u = static_cast<float>(nColumn + 1) * fInvXGrid;
        particlePool[i * 4 + 3].v = 1.0f - static_cast<float>(nRow + 1) * fInvYGrid;
    }

#if !KOTOR1
    countfaces += m_lParticles.m_count;
#endif
    GLRender::RenderObjectsVTCQuadUP(particlePool, m_lParticles.m_count * 4);

    RenderInterface::SetDepthMask(1);
    GLRender::Enable(Aurora::kCapLighting);
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);
    GLRender::Enable(Aurora::kCapCullFace);
    if (bBlendWasEnabled != 0)
        GLRender::Enable(Aurora::kCapFog);
}

void PartEmitter::RenderNothing()
{
    int64_t i;
    // A fading-out emitter draws nothing until it is opaque.
    if (m_pGob != NULL && m_pGob->m_pTileData != NULL && m_pGob->m_pTileData->m_fFade < 1.0f)
        return;

    if (renderemitterspheres)
        RenderBoundingSphere();

    for (i = 0; i < m_lParticles.m_count; i++)
    {
        ChunkyParticle* pParticle =
            static_cast<ChunkyParticle*>(m_lParticles.m_pData[i]);
        if (pParticle->m_pAurObject == NULL)
            continue;

        pParticle->m_pAurObject->SetPosition(pParticle->m_vPosition);

        // A non-spinning emitter never touches the orientation.
        if (!(m_fParticleRot != 0.0f) || pParticle->m_bLanded)
            continue;

        pParticle->m_pAurObject->SetOrientation(
            Quaternion(pParticle->m_vDirection, pParticle->m_fRotation));
    }
}

void PartEmitter::RenderBoundingSphere()
{
    // The sphere sits at the part's world origin; the orientation is only an out-parameter.
    Vector vCenter;
    Quaternion qOrientation;
    GetWorld(vCenter, qOrientation);
    GLRender::DrawSphereBound(m_fRadius, vCenter, Vector(1.0f, 0.5f, 1.0f), 1.0f, true);
}

void PartEmitter::RecursiveFractal(int nIndex, int nCount, int nDepth, Vector vA, Vector vB,
                                   float fScale)
{
    // The scale quantises to hundredths; the halving below is a double.
    int nMax = static_cast<int>(fScale * 100.0f);
    int nRand = rand_wincompatible() % nMax;
    vB.x += m_fLightningRadius * (static_cast<float>(nRand) * 0.01f);

    // The bolt path is taken only by a LightningEmitter; every other emitter kind answers 0.
    LightningEmitter* pLightning = AsLightningEmitter();
    Vector v = vA * vB.x;
    if (pLightning)
        pLightning->m_lParticleOffsets.m_pData[nIndex] = v;
    else
        m_lParticles.m_pData[nIndex]->m_vPosition
            = m_lParticles.m_pData[nIndex]->m_vPosition + v;

    if (nCount == 0)
        return;
    nCount = static_cast<int>(nCount * 0.5);
    fScale *= 0.5f;
    RecursiveFractal(nIndex - nCount, nCount, nDepth, vA, vB, fScale);
    RecursiveFractal(nIndex + nCount, nCount, nDepth, vA, vB, fScale);
}

float PartEmitter::GetGobAlpha()
{
    // No Gob means no colour-shift record, so the emitter is opaque.
    Gob* pGob = m_pGob;
    if (pGob)
        return pGob->m_fColorShiftAmount;
    return 1.0f;
}

float PartEmitter::GetTileAlpha()
{
    TileData* pTile = m_pTileData;
    if (!pTile)
    {
        if (!m_pGob)
            return 1.0f;
        pTile = m_pGob->m_pTileData;
        if (!pTile)
            return 1.0f;
    }
    if (m_vWorldPosition.z - pTile->m_vPosition.z > emitterfadeheight)
        return pTile->m_fOpacity;
    return 1.0f;
}

FILE* pAurLogFile;

char* aurstartlog(char* pszName)
{
    K2_UNUSED(pszName);
#if KOTOR1  // K1 uses the port's tracing fopen
    pAurLogFile = _fopen("E:/Work/aspyr/KOTOR_Android/GooglePlay/app/src/main/cpp/src/libsource/AURORA/auremitter.cpp",
                         "aurstartlog", 824, "AurLogFile.txt", "w");
#else
    pAurLogFile = fopen("AurLogFile.txt", "w");
#endif
    return pAurLogFile != NULL ? const_cast<char*>("success") : const_cast<char*>("failed");
}

void PartEmitter::CalculateRadius()
{
    int i;
    if (m_pGob != 0 && m_pGob->m_pModel != 0 && (m_pGob->m_pModel->m_nFlags & 1) != 0)
    {
        m_fRadius = 10000.0f;
        return;
    }

    Vector vLocal(0.0f, 0.0f, 0.0f);
    Quaternion qLocal;
    GetWorld(vLocal, qLocal);

    if (m_spTarget.m_pObject != 0)
    {
        m_fRadius = magnitude(m_spTarget.m_pObject->GetPosition() - vLocal);
        return;
    }

    float fGravity = m_fMass * -9.81f;
    m_fGravityAccel = fGravity < 0.0f ? -fGravity : fGravity;

    // magnitude() takes its argument by address, so the wind vector needs a local.
    float fWind = 0.0f;
    if (m_spWindManager.m_pObject != 0)
    {
        fWind = magnitude(m_spWindManager.m_pObject->GetBaseWind());
    }

    // The radius terms are speed and wind travel, the two half-extent maxima, then the position
    // spread.
    float fSpeed = m_fLifeExp;
    float fTravel = fSpeed * (m_fVelocity + m_fRandVel + fWind) + m_fGravityAccel * 0.5f * fSpeed * fSpeed;
    float fHalfA = 0.5f * std::max(std::max(m_fSizeStart, m_fSizeEnd), m_fSizeMid);
    float fHalfB = 0.5f * std::max(std::max(m_fSizeStartY, m_fSizeEndY), m_fSizeMidY);
    float fPick = fHalfB;
    if (fHalfB <= 0.0f)
        fPick = fHalfA;
    float fHalfDiag = __builtin_sqrtf(fHalfA * fHalfA + fPick * fPick);
    float fSpreadX = m_fXSize / 100.0f;
    float fSpreadZ = m_fYSize / 100.0f;
    float fDiag = __builtin_sqrtf(fSpreadX * fSpreadX + fSpreadZ * fSpreadZ);

    m_fRadius = 1.15f * (fDiag + (fTravel + fHalfDiag));

    // Grow the estimate so it reaches every live particle's own aurora object.
    for (i = 0; i < m_lParticles.m_count; i++)
    {
        ChunkyParticle* pChunky = m_lParticles.m_pData[i]->AsChunkyParticle();
        if (pChunky == 0)
            break;

        Gob* pObject = static_cast<Gob*>(pChunky->m_pAurObject);
        if (pObject != 0)
        {
            float fDist = magnitude(pObject->m_vPosition - vLocal);
            m_fRadius = std::max(m_fRadius, fDist + pObject->m_fMinSphereRadius);
        }
    }

    // The emitter's birthrate is handed to the shared counter the particle spawners read.
    birth = m_fBirthRate;
}

void PartEmitter::MoveFunc(float fDeltaT)
{
    // AsMdlNodeEmitter hands back a plain MdlNode*, so the emitter view needs an explicit cast.
    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode->AsMdlNodeEmitter());
    if (!pNode->IsPointToPoint())
    {
        moveParticleStandard(fDeltaT);
        return;
    }
    // A point-to-point emitter whose watched object has died stops stepping entirely.
    if (!m_spTarget.m_pObject)
        return;
    if (pNode->IsPointToPointSel())
        moveParticleP2PBezier(fDeltaT);
    else
        moveParticleP2PGrav(fDeltaT);
}

void PartEmitter::chkParticleLife(float fDeltaT)
{
    // Snapshot the chunk resref before the loop touches the particles.
    char cHasResRef = static_cast<MdlNodeEmitter*>(m_pNode)->m_szChunkName[0];
    for (int i = m_lParticles.m_count - 1; i >= 0; i--)
    {
        Particle* pParticle = m_lParticles.m_pData[i];
        if (m_fLifeExp >= 0.0f && pParticle->m_fAge >= m_fLifeExp)
        {
            // Expired, so move the particle off the live list and onto the free list.
            m_lParticles.DelIndex(i);
            m_lFreeParticles.Add(pParticle);
            if (cHasResRef)
            {
                // Only a chunky emitter's particles have aurora objects.
                CAurObject* pObject = static_cast<ChunkyParticle*>(pParticle)->m_pAurObject;
                if (pObject)
                    pObject->AttachToScene(0);
            }
        }
        else
        {
            pParticle->m_fAge += fDeltaT;
            if (pParticle->m_fAge < 0.0f)
            {
                pParticle->m_fAge = 0.0f;
                pParticle->m_fLastFrameAge = 0.0f;
            }
        }
    }
}

void PartEmitter::updateParticleFrame(float fDeltaT)
{
    bool bRandom = false;
    bool bRandomOrder = false;
    int nAdvance;
    // The frame range is a span, not an interval, so it holds |first - last| + 1 frames.
    int nRange = static_cast<int>(m_fFrameEnd - m_fFrameStart);
    if (nRange < 0)
        nRange = -nRange;
    nRange++;

    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
    if (pNode->IsRandomOrder())
        bRandomOrder = true;
    if (pNode->IsRandom())
        bRandom = true;

    for (int i = 0; i < m_lParticles.m_count; i++)
    {
        Particle* pParticle = m_lParticles.m_pData[i];
        float fElapsed;
        // A random emitter meters its frames off one age field and everything else off the other.
        if (bRandom)
            fElapsed = pParticle->m_fAge - pParticle->m_fLastFrameAge;
        else
            fElapsed = pParticle->m_fAge - pParticle->m_fFrameTime;

        if (fDeltaT != 0.0f && fElapsed >= fDeltaT)
        {
            int nFirst;
            int nLast;
            nFirst = static_cast<int>(m_fFrameStart);
            nLast = static_cast<int>(m_fFrameEnd);

            if (m_fFrameStart != m_fFrameEnd)
            {
                if (bRandomOrder)
                {
                    pParticle->m_nFrame = rand_wincompatible() % nRange;
                }
                else if (m_fFrameEnd < m_fFrameStart)
                {
                    // Descending, the frame steps down and an underrun wraps back to the high end.
                    nAdvance = static_cast<int>(-__builtin_floorf(fElapsed / fDeltaT));
                    pParticle->m_nFrame += nAdvance;
                    if (bRandom)
                    {
                        pParticle->m_fFrameTime += nAdvance * fDeltaT;
                        while (pParticle->m_nFrame < m_fFrameEnd)
                            pParticle->m_nFrame += nFirst - nLast + 1;
                    }
                    else
                    {
#if !KOTOR1  // K1 has no "loop" wrap: an underrun is only clamped
                        if (pNode->m_nLoop && pParticle->m_nFrame < nFirst)
                            pParticle->m_nFrame = nLast;
#endif
                        pParticle->m_nFrame = std::max(nFirst, pParticle->m_nFrame);
                    }
                }
                else
                {
                    // Ascending, the frame steps up and an overrun wraps back down.
                    nAdvance = static_cast<int>(__builtin_floorf(fElapsed / fDeltaT));
                    pParticle->m_nFrame += nAdvance;
                    if (bRandom)
                    {
                        pParticle->m_fFrameTime += nAdvance * fDeltaT;
                        while (pParticle->m_nFrame > nLast)
                            pParticle->m_nFrame += nFirst - nLast - 1;
                    }
                    else
                    {
#if !KOTOR1  // K1 has no "loop" wrap: an overrun is only clamped
                        // "loop" sends an overrun back to the far end instead of clamping.
                        if (pNode->m_nLoop && pParticle->m_nFrame > nLast)
                            pParticle->m_nFrame = nFirst;
#endif
                        pParticle->m_nFrame = std::min(nLast, pParticle->m_nFrame);
                    }
                }

                if (!bRandom)
                    pParticle->m_fFrameTime = pParticle->m_nFrame * fDeltaT;

                // An emitter with an infinite lifetime keeps its particles' clocks at zero.
                if (m_fLifeExp >= 0.0f)
                    pParticle->m_fLastFrameAge = pParticle->m_fAge;
                else
                {
                    pParticle->m_fLastFrameAge = 0.0f;
                    pParticle->m_fAge = 0.0f;
                }
            }
        }
    }
}

void PartEmitter::chkRandom(Particle* pParticle)
{
    MdlNodeEmitter* pNode = static_cast<MdlNodeEmitter*>(m_pNode);
    if (!pNode->IsRandom())
        return;
    int nFrames = static_cast<int>(m_fFrameEnd - m_fFrameStart) + 1;
    if (nFrames < 0)
        nFrames = -nFrames;
    if (nFrames == 0)
        return;
    int nRand = rand_wincompatible() % nFrames;
    pParticle->m_nFrame = static_cast<int>(m_fFrameStart + static_cast<float>(nRand));
}

int PartEmitter::GetNextParticleFrame(int nFrame)
{
    // Returns -1 when there is no next frame in the current direction.
    if (m_fFrameStart != m_fFrameEnd)
    {
        if (m_fFrameEnd < m_fFrameStart)
        {
            int n = nFrame - 1;
            if (m_fFrameEnd <= static_cast<float>(n))
                return n;
        }
        else
        {
            int n = nFrame + 1;
            if (m_fFrameEnd >= static_cast<float>(n))
                return n;
        }
    }
    return -1;
}

int PartEmitter::GetPreviousParticleFrame(int nFrame)
{
    if (m_fFrameStart != m_fFrameEnd)
    {
        if (m_fFrameEnd < m_fFrameStart)
        {
            int n = nFrame + 1;
            if (m_fFrameStart >= static_cast<float>(n))
                return n;
        }
        else
        {
            int n = nFrame - 1;
            if (m_fFrameStart <= static_cast<float>(n))
                return n;
        }
    }
    return -1;
}

extern int totalparticles;

Particle::Particle(PartEmitter* pEmitter, float fDeltaT)
    : m_vPosition(), m_vVelocity(), m_qOrientation(),
      m_vDirection(), m_vSpreadVelocity(), m_vTrailPosition()
{
    m_pEmitter = pEmitter;
    initialize(fDeltaT, 1.0f);
    totalparticles++;
}

Particle::~Particle()
{
    totalparticles--;
}


void Particle::randomPosition(int nA, int nB)
{
    // The two draws multiply into the magnitude, halved before the modulo.
    int nA2 = 0;
    if (nA >= 1)
        nA2 = (rand_wincompatible() * rand_wincompatible()) % static_cast<int>(static_cast<float>(nA) * 0.5f);
    int nB2 = 0;
    if (nB >= 1)
        nB2 = (rand_wincompatible() * rand_wincompatible()) % static_cast<int>(static_cast<float>(nB) * 0.5f);

    nA2 = rand_wincompatible() % 2 > 0 ? -nA2 : nA2;
    nB2 = rand_wincompatible() % 2 > 0 ? -nB2 : nB2;

    // 0.0001f is the engine's position-spread quantum.
    m_vPosition = m_pEmitter->m_vWorldPosition
                + m_pEmitter->m_vWorldXDir * (static_cast<float>(nA2) * 0.0001f)
                + m_pEmitter->m_vWorldYDir * (static_cast<float>(nB2) * 0.0001f);
}

void Particle::inheritVelocity(float fDeltaT)
{
    Quaternion& qOrientation = m_pEmitter->m_qPrevWorldOrientation;
    Vector vTurn = m_pEmitter->m_vWorldZDir - qOrientation.zdir();
    Vector vOffset = m_pEmitter->m_vWorldPosition - m_vPosition;
    float fScale;

    if (fDeltaT > 0.0f)
        fScale = 1.0f / fDeltaT;
    else
        fScale = 0.01f;

    float fDistance = __builtin_sqrtf(dot(vOffset, vOffset));
    Vector vSlide = vTurn * fDistance * fScale;
    Vector vStep = (m_pEmitter->m_vWorldPosition - m_pEmitter->m_vPrevWorldPosition) * fScale;

    m_vVelocity = vStep + vSlide;
    m_fSpeed = __builtin_sqrtf(m_vVelocity.x * m_vVelocity.x + m_vVelocity.y * m_vVelocity.y +
                               m_vVelocity.z * m_vVelocity.z);

    if (m_fSpeed != 0.0f)
        m_vVelocity = Vector(m_vVelocity.x * (1.0f / m_fSpeed), m_vVelocity.y * (1.0f / m_fSpeed), m_vVelocity.z * (1.0f / m_fSpeed));
    else
        m_vVelocity = Vector(0.0f, 0.0f, 0.0f);
}

void Particle::randomDirection(int nA, int nB)
{
    K2_UNUSED(nA); K2_UNUSED(nB);
    // Both int arguments are unused by the body; they stay on the signature only.

    // The emitter's cone spread, in radians; the tilt below takes half of it, in hundredths.
    float fSpread = m_pEmitter->m_fSpread;
    Quaternion qResult;

    // The direction from the camera to this particle.
    Vector vDir = normalize(m_vPosition - CurrentCamera->m_vPosition);
    fSpread *= 0.5f;

    // Two random spins, a Y-axis tilt of up to half the cone spread, then a roll over a full turn
    // (628 hundredths of a radian).
    float fTilt = static_cast<float>(rand_wincompatible() % (static_cast<int>(fSpread * 100.0f) + 1)) * 0.01f;
    m_qOrientation = Quaternion(m_pEmitter->m_vWorldXDir, fTilt) * m_qOrientation;

    float fRoll = static_cast<float>(rand_wincompatible() % 628) * 0.01f;
    m_qOrientation = Quaternion(m_pEmitter->m_vWorldZDir, fRoll) * m_qOrientation;

    // The node's dead space; zero means no aim pass at all.
    float fNode = static_cast<MdlNodeEmitter*>(m_pEmitter->m_pNode)->m_fDeadSpace;
    if (!(fNode != 0.0f))
        return;

    // The orientation's row 1 (the up axis) is the aim target. The loop spins the particle about
    // cross(vDir, up) by the angle still missing from the cone.
    float fDot = dot(vDir, m_qOrientation.ydir());

    // The cosine here is evaluated in double precision; the angle arms below use float.
    qResult = m_qOrientation;
    while ((fDot < 0.0f ? -fDot : fDot)
               < cos(1.57079632 - static_cast<MdlNodeEmitter*>(m_pEmitter->m_pNode)->m_fDeadSpace))
    {
        float fDeadSpace = static_cast<MdlNodeEmitter*>(m_pEmitter->m_pNode)->m_fDeadSpace;
        float fAngle = fDot < 0.0f ? fDeadSpace + 1.5707964f - fDot
                                   : fDot - 1.5707964f + fDeadSpace;
        qResult = Quaternion(cross(vDir, m_qOrientation.ydir()), fAngle) * m_qOrientation;

        float fNewDot = dot(vDir, qResult.ydir());
        fDot = fNewDot < 0.0f ? -fNewDot : fNewDot;
    }
    m_qOrientation = qResult;
}

#include "port/libcbase.h"

#if KOTOR1  // K1: the model streams are SDL_RWops
struct SDL_RWops;
CAurObject* NewCAurObject(char* pszResRef, char* pszParam2, SDL_RWops* pFile, SDL_RWops* pAux);
#else
CAurObject* NewCAurObject(char* pszResRef, char* pszParam2, FILE* pFile, FILE* pAux);
#endif

#if KOTOR1 && !defined(_MSC_VER)  // K1 inlines this ctor into the three Update bodies; `used` keeps the exported copy
inline __attribute__((used))
#endif
ChunkyParticle::ChunkyParticle(PartEmitter* pEmitter, float fDeltaT) : Particle(pEmitter, fDeltaT)
{
    if (pEmitter)
    {
        m_pAurObject = NewCAurObject(
            static_cast<MdlNodeEmitter*>(pEmitter->m_pNode)->m_szChunkName, const_cast<char*>(""), 0, 0);
        if (m_pAurObject)
            m_pAurObject->AttachToScene(currentscene);
    }
}

ChunkyParticle::~ChunkyParticle()
{
    if (m_pAurObject)
    {
        delete m_pAurObject;
        m_pAurObject = 0;
    }
}


ChunkyParticle* Particle::AsChunkyParticle()
{
    return NULL;
}

ChunkyParticle* ChunkyParticle::AsChunkyParticle()
{
    return this;
}

void ChunkyParticle::initialize(float fA, float fB)
{
    // The base particle is re-seeded at unit scale; the scale argument goes to the aurora object.
    Particle::initialize(fA, 1.0f);
    if (m_pAurObject)
    {
        m_pAurObject->AttachToScene(currentscene);
        m_pAurObject->SetObjectScale(fB, true);
        // Returns PlayAnimation's int result.
        m_pAurObject->PlayAnimation(const_cast<char*>("impact"), 1.0f, 1, 0.0f);
    }
}

LightningEmitter* LightningEmitter::AsLightningEmitter() { return this; }

// MdlNodeEmitter is the particle-emitter flavor of a parsed .mdl node. This file hosts the
// one-line accessors over its flag word; its parser-table trampolines are aurmodel.cpp's.

void SetEmitterTarget(CAurObject* pObject, char* pszName, void* pContext)
{
    K2_UNUSED(pObject); K2_UNUSED(pszName);
    PartEmitter* pEmitter = static_cast<PartEmitter*>(pContext);

    for (int i = 0; i < pEmitter->m_aChildren.m_count; i++)
    {
        Part* pChild = pEmitter->m_aChildren.m_pData[i];
        if (pChild->AsPartReference() != 0)
        {
            pEmitter->m_spTarget = pChild->AsPartReference()->m_pObject;

            Vector vWorld;
            Quaternion qWorld;
            pEmitter->GetWorld(vWorld, qWorld);

            if (pEmitter->m_spTarget.m_pObject != 0)
                pEmitter->m_fRadius =
                    magnitude(pEmitter->m_spTarget.m_pObject->GetPosition() - vWorld);
            else
                pEmitter->m_fRadius = 0.0f;
            return;
        }
    }

    pEmitter->m_pGob->DeregisterCallback(pEmitter->m_pTargetCallBack);
}


// Part lookup by name, shared with Gob.cpp and GobAnimation.cpp.
Part* FindPart(Part* pRoot, char* pszName);

CAurObject* GetEmitterTarget(CAurObject* pObject, char* pszName)
{
    if (pObject == 0)
        return 0;

    Part* pRoot = static_cast<Gob*>(pObject)->m_pPart;
    if (pRoot == 0)
        return 0;

    if (pszName != 0)
    {
        Part* pFound = FindPart(pRoot, pszName);
        if (pFound == 0)
            return 0;
        if (pFound->AsPartEmitter() != 0)
            return pFound->AsPartEmitter()->m_spTarget;
        return 0;
    }

    List<Part*> searchParts;
    searchParts.Add(pRoot);
    while (searchParts.m_count != 0)
    {
        Part* pSearch = searchParts.m_pData[searchParts.m_count - 1];
        searchParts.m_count--;
        if (pSearch->AsPartEmitter() != 0)
            return pSearch->AsPartEmitter()->m_spTarget;
        for (int i = 0; i < pSearch->m_aChildren.m_count; i++)
            searchParts.Add(pSearch->m_aChildren.m_pData[i]);
    }
    return 0;
}

void Detonate(CAurObject* pObject, char* pszName, void* pContext)
{
    K2_UNUSED(pObject); K2_UNUSED(pszName);
    static_cast<PartEmitter*>(pContext)->m_bDetonate = true;
}


bool MdlNodeEmitter::IsPointToPoint() { return (m_nEmitterFlags & kEmitterPointToPoint) != 0; }

bool MdlNodeEmitter::IsPointToPointSel() { return (m_nEmitterFlags & kEmitterPointToPointSel) != 0; }

bool MdlNodeEmitter::IsAffectedByWind() { return (m_nEmitterFlags & kEmitterAffectedByWind) != 0; }

bool MdlNodeEmitter::IsTinted() { return (m_nEmitterFlags & kEmitterTinted) != 0; }

bool MdlNodeEmitter::IsBouncing() { return (m_nEmitterFlags & kEmitterBouncing) != 0; }

bool MdlNodeEmitter::IsRandom() { return (m_nEmitterFlags & kEmitterRandom) != 0; }

bool MdlNodeEmitter::IsRandomOrder() { return (m_nEmitterFlags & kEmitterRandomOrder) != 0; }

bool MdlNodeEmitter::IsInheriting() { return (m_nEmitterFlags & kEmitterInheriting) != 0; }

bool MdlNodeEmitter::IsInheritingVelocity() { return (m_nEmitterFlags & kEmitterInheritingVelocity) != 0; }

bool MdlNodeEmitter::IsInheritingLocal() { return (m_nEmitterFlags & kEmitterInheritingLocal) != 0; }

bool MdlNodeEmitter::IsSplat() { return (m_nEmitterFlags & kEmitterSplat) != 0; }

bool MdlNodeEmitter::IsInheritingPart() { return (m_nEmitterFlags & kEmitterInheritingPart) != 0; }

bool MdlNodeEmitter::UsesDepthTexture() { return false; }

void MdlNodeEmitter::EnablePointToPoint() { m_nEmitterFlags |= kEmitterPointToPoint; }

void MdlNodeEmitter::EnablePointToPointSel() { m_nEmitterFlags |= kEmitterPointToPointSel; }

void MdlNodeEmitter::EnableAffectedByWind() { m_nEmitterFlags |= kEmitterAffectedByWind; }

void MdlNodeEmitter::EnableTinted() { m_nEmitterFlags |= kEmitterTinted; }

void MdlNodeEmitter::EnableBouncing() { m_nEmitterFlags |= kEmitterBouncing; }

void MdlNodeEmitter::EnableRandom() { m_nEmitterFlags |= kEmitterRandom; }

void MdlNodeEmitter::EnableRandomOrder() { m_nEmitterFlags |= kEmitterRandomOrder; }

void MdlNodeEmitter::EnableInheriting() { m_nEmitterFlags |= kEmitterInheriting; }

void MdlNodeEmitter::EnableInheritingVelocity() { m_nEmitterFlags |= kEmitterInheritingVelocity; }

void MdlNodeEmitter::EnableInheritingLocal() { m_nEmitterFlags |= kEmitterInheritingLocal; }

void MdlNodeEmitter::EnableSplat() { m_nEmitterFlags |= kEmitterSplat; }

void MdlNodeEmitter::EnableInheritingPart() { m_nEmitterFlags |= kEmitterInheritingPart; }

void MdlNodeEmitter::EnableDepthTexture() { m_nEmitterFlags |= kEmitterDepthTexture; }
