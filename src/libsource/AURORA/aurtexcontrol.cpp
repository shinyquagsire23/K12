#include "k2stdint.h"
#include <string.h>
#include "aurres.h"
#if KOTOR1
// K1's own library; List.h's List grows from 8.
#define K1_AURORA_LIST
#endif
#include "aurtexcontrol.h"
#include "aurtexman.h"

int lowqualityblur;

#include "port/libcbase.h"
#include "port/libcstring.h"
#include "port/libcmath.h"
#include "port/crtapi.h"

// A hand-expanded fortify strlen, since <string.h> would redeclare memcpy without its exception
// spec.
#define strlen(s) __strlen_chk((s), sizeof(s))

char* firstword(char* pszLine);
char* skipspace(char* pszLine);
unsigned char* AurResGetData(int nBytes);
void Parse(char* pszLine, char* pszValue);
void Parse(char* pszLine, float& fValue);
void Parse(char* pszLine, int& nValue);
// Defined below, with its explicit instantiation.
template <class T> void Parse(char* pszLine, List<T>& list);

float cosineLUT(float fAngle);
float sineLUT(float fAngle);

// Bilinear sample of an nWidth x nHeight grid that wraps at both far edges. The cell is picked
// from the coordinate less a half, but the weights are measured from the unbiased coordinate.
inline float FloatInterpolate(float* pfGrid, float fX, float fY, int nWidth, int nHeight)
{
    int nColumn = static_cast<int>(fX - 0.5f);
    int nRow = static_cast<int>(fY - 0.5f);
    int nNextColumn = (nColumn + 1) % nWidth;
    int nNextRow = (nRow + 1) % nHeight;
    float fColumnWeight = fX - static_cast<float>(nColumn);
    float fRowWeight = fY - static_cast<float>(nRow);

    return (1.0f - fRowWeight) *
               ((1.0f - fColumnWeight) * pfGrid[nRow * nWidth + nColumn] +
                fColumnWeight * pfGrid[nRow * nWidth + nNextColumn]) +
           fRowWeight *
               ((1.0f - fColumnWeight) * pfGrid[nNextRow * nWidth + nColumn] +
                fColumnWeight * pfGrid[nNextRow * nWidth + nNextColumn]);
}

TextureController::TextureController(CAurTexture* pTexture)
{
    m_pTexture = pTexture;
    m_pSourceImage = 0;
    m_nLastFrame = 0;
    m_nDistort = 0;
    m_nDistortAngle = 1;
    m_fDistortionAmplitude = 5.0f;
    m_fSpeed = 1.0f;
}

// Each per-channel key lazily sizes the scale/translate list to four slots filled with 1.0f,
// and uses -1.0f as the "unset" sentinel.
void TextureController::ParseField(char* pszLine)
{
    if (!_stricmp("channelscale", firstword(pszLine)))
        Parse(pszLine + strlen("channelscale"), m_lstChannelScale);
    if (!_stricmp("channeltranslate", firstword(pszLine)))
        Parse(pszLine + strlen("channeltranslate"), m_lstChannelTranslate);
    if (!_stricmp("distort", firstword(pszLine)))
        Parse(pszLine + strlen("distort"), m_nDistort);
    if (!_stricmp("distortangle", firstword(pszLine)))
        Parse(pszLine + strlen("distortangle"), m_nDistortAngle);
    if (!_stricmp("distortionamplitude", firstword(pszLine)))
        Parse(pszLine + strlen("distortionamplitude"), m_fDistortionAmplitude);
    if (!_stricmp("speed", firstword(pszLine)))
        Parse(pszLine + strlen("speed"), m_fSpeed);

    {
        float fValue = -1.0f;
        if (!_stricmp("channelscale0", firstword(pszLine)))
            Parse(pszLine + strlen("channelscale0"), fValue);
        if (fValue >= 0.0f) {
            if (m_lstChannelScale.m_count == 0) {
                m_lstChannelScale.SetSize(4);
                for (int i = 0; i < 4; i++)
                    m_lstChannelScale.m_pData[i] = 1.0f;
            }
            m_lstChannelScale.m_pData[0] = fValue;
        }
    }
    {
        float fValue = -1.0f;
        if (!_stricmp("channelscale1", firstword(pszLine)))
            Parse(pszLine + strlen("channelscale1"), fValue);
        if (fValue >= 0.0f) {
            if (m_lstChannelScale.m_count == 0) {
                m_lstChannelScale.SetSize(4);
                for (int i = 0; i < 4; i++)
                    m_lstChannelScale.m_pData[i] = 1.0f;
            }
            m_lstChannelScale.m_pData[1] = fValue;
        }
    }
    {
        float fValue = -1.0f;
        if (!_stricmp("channelscale2", firstword(pszLine)))
            Parse(pszLine + strlen("channelscale2"), fValue);
        if (fValue >= 0.0f) {
            if (m_lstChannelScale.m_count == 0) {
                m_lstChannelScale.SetSize(4);
                for (int i = 0; i < 4; i++)
                    m_lstChannelScale.m_pData[i] = 1.0f;
            }
            m_lstChannelScale.m_pData[2] = fValue;
        }
    }
    {
        float fValue = -1.0f;
        if (!_stricmp("channelscale3", firstword(pszLine)))
            Parse(pszLine + strlen("channelscale3"), fValue);
        if (fValue >= 0.0f) {
            if (m_lstChannelScale.m_count == 0) {
                m_lstChannelScale.SetSize(4);
                for (int i = 0; i < 4; i++)
                    m_lstChannelScale.m_pData[i] = 1.0f;
            }
            m_lstChannelScale.m_pData[3] = fValue;
        }
    }
    {
        float fValue = -1.0f;
        if (!_stricmp("channeltranslate0", firstword(pszLine)))
            Parse(pszLine + strlen("channeltranslate0"), fValue);
        if (fValue >= 0.0f) {
            if (m_lstChannelTranslate.m_count == 0) {
                m_lstChannelTranslate.SetSize(4);
                for (int i = 0; i < 4; i++)
                    m_lstChannelTranslate.m_pData[i] = 1.0f;
            }
            m_lstChannelTranslate.m_pData[0] = fValue;
        }
    }
    {
        float fValue = -1.0f;
        if (!_stricmp("channeltranslate1", firstword(pszLine)))
            Parse(pszLine + strlen("channeltranslate1"), fValue);
        if (fValue >= 0.0f) {
            if (m_lstChannelTranslate.m_count == 0) {
                m_lstChannelTranslate.SetSize(4);
                for (int i = 0; i < 4; i++)
                    m_lstChannelTranslate.m_pData[i] = 1.0f;
            }
            m_lstChannelTranslate.m_pData[1] = fValue;
        }
    }
    {
        float fValue = -1.0f;
        if (!_stricmp("channeltranslate2", firstword(pszLine)))
            Parse(pszLine + strlen("channeltranslate2"), fValue);
        if (fValue >= 0.0f) {
            if (m_lstChannelTranslate.m_count == 0) {
                m_lstChannelTranslate.SetSize(4);
                for (int i = 0; i < 4; i++)
                    m_lstChannelTranslate.m_pData[i] = 1.0f;
            }
            m_lstChannelTranslate.m_pData[2] = fValue;
        }
    }
    {
        float fValue = -1.0f;
        if (!_stricmp("channeltranslate3", firstword(pszLine)))
            Parse(pszLine + strlen("channeltranslate3"), fValue);
        if (fValue >= 0.0f) {
            if (m_lstChannelTranslate.m_count == 0) {
                m_lstChannelTranslate.SetSize(4);
                for (int i = 0; i < 4; i++)
                    m_lstChannelTranslate.m_pData[i] = 1.0f;
            }
            m_lstChannelTranslate.m_pData[3] = fValue;
        }
    }
}

WaterTextureController::WaterTextureController(CAurTexture* pTexture)
    : TextureController(pTexture), m_fForceCycleSpeed(57.295776f),   // 180/pi, so the cycle speed is in radians per second
      m_fAngleCycleSpeed(2.8647888f)
{
    m_pBlurImage = 0;
    m_pfHeights = 0;
    m_pfVelocities = 0;
    m_pfNextHeights = 0;
    m_nWaterHeight = m_nWaterWidth = 31;
    m_pImage = 0;
    m_nCycle = 2;
}

WaveTextureController::WaveTextureController(CAurTexture* pTexture)
    : TextureController(pTexture)
{
    m_pfHeights = 0;
    m_pfPrevHeights = 0;
}

ArturoTextureController::ArturoTextureController(CAurTexture* pTexture)
    : TextureController(pTexture)
{
    m_nArturoWidth = 15;
    m_nArturoHeight = 15;
    m_nLastFrame = -1;
    m_pImage = 0;
    m_pfNextHeights = 0;
    m_pfHeights = 0;
    m_pfPrevHeights = 0;
}

CycleTIDTextureController::CycleTIDTextureController(CAurTexture* pTexture)
    : TextureController(pTexture)
{
    m_fFPS = 1.0f;
    m_nTIDIndex = 0;
    m_fFrameTime = 0;
}

TextureController::~TextureController()
{
    delete[] m_pSourceImage;
}

void TextureController::SetImage()
{
    int nSize = m_pTexture->GetWidth() * m_pTexture->GetHeight() * m_pTexture->GetBPP();
    m_pSourceImage = new unsigned char[nSize];
    memcpy(m_pSourceImage, m_pTexture->GetImage(), nSize);  // idiom-exempt: runtime length
}

unsigned char TextureController::newimage[256 * 256 * 4];

// Per-pixel barrel/lens displacement, written into the shared scratch image which is also the
// return value. m_nDistortAngle picks the mode: nonzero derives a polar angle from the pixel
// value (cosine displaces the row, sine the column); zero applies one radial magnitude to both
// axes. The - 0.5f bias is inside the truncation, and the wrap masks are power-of-two row and
// column masks, not a modulo.
unsigned char* TextureController::Distort(unsigned char* pImage)
{
    int x;
    int y;
    int nBPP = m_pTexture->GetBPP();
    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();

    if (m_nDistortAngle != 0) {
        for (y = 0; y < nHeight; y++) {
            int nPix = y * nWidth;
            for (x = 0; x < nWidth; x++) {
                float fAngle = static_cast<float>(pImage[nPix + x]) * 0.024543693f;
                int nOffX = static_cast<int>(m_fDistortionAmplitude * cosineLUT(fAngle) - 0.5f);
                int nOffY = static_cast<int>(m_fDistortionAmplitude * sineLUT(fAngle) - 0.5f);
                int nRow = (nHeight + y + nOffX) & (nHeight - 1);
                int nCol = (nWidth + x + nOffY) & (nWidth - 1);
                memcpy(&newimage[(nPix + x) * nBPP],
                       &m_pSourceImage[(nRow * nWidth + nCol) * nBPP],
                       nBPP);  // idiom-exempt: runtime length
            }
        }
    } else {
        for (y = 0; y < nHeight; y++) {
            int nPix = y * nWidth;
            for (x = 0; x < nWidth; x++) {
                float fHeight = static_cast<float>(pImage[nPix + x] - 127) * 0.0078125f;
                int nOff = static_cast<int>(fHeight * m_fDistortionAmplitude - 0.5f);
                int nRow = (y + nOff) & (nHeight - 1);
                int nCol = (x + nOff) & (nWidth - 1);
                memcpy(&newimage[(nPix + x) * nBPP],
                       &m_pSourceImage[(nRow * nWidth + nCol) * nBPP],
                       nBPP);  // idiom-exempt: runtime length
            }
        }
    }
    return newimage;
}

// The parser itself lives in aurparse/; this TU spells the List<float> instantiation, so the
// body must stay identical to the copy there.
#include "List.h"

template <class T>
void Parse(char* pszLine, List<T>& list)
{
    int nCount = 0;
    char cType;
    int nScan = sscanf(pszLine, "%d %c", &nCount, &cType);
    if (nScan > 0) {
        list.SetSize(nCount);
        if (nScan == 1) {
            // In the count-only form there is one element per following line.
            for (int64_t i = 0; i < list.m_count; i++) {
                char* pszNext = AurResGetNextLine();
                if (!pszNext)
                    break;
                Parse(pszNext, list.m_pData[i]);
            }
        } else {
            // In the packed-blob form the elements are the resource's raw bytes.
            int nBytes = nCount * sizeof(T);
            memcpy(list.m_pData, AurResGetData(nBytes), nBytes);  // idiom-exempt: runtime length
            pszLine[0] = 0;
        }
    } else {
        // `endlist`-terminated form: one element per line until the terminator (or EOF).
        while ((pszLine = AurResGetNextLine()) != 0) {
            if (!strncmp(skipspace(pszLine), "endlist", strlen("endlist")))
                break;
            if (list.m_count == 0)
                list.SetSize(1);
            else if (list.m_count == nCount)
                list.Add(list.m_pData[list.m_count - 1]);
            int n = nCount;
            Parse(pszLine, list.m_pData[n]);
            nCount++;
        }
        skipspace(skipspace(pszLine) + strlen("endlist"));
    }
}

#if KOTOR1  // K1 spells this instantiation in its own parser TU
extern template void Parse<float>(char*, List<float>&);
#else
template void Parse<float>(char*, List<float>&);
#endif

// The channel packer the upload tail calls. pSrc is the height field, one byte per pixel, and the
// destination is written per channel pair with the two List<float> tuning arrays applied as an
// affine map.
//
// The nBPP == 4 path writes four bytes per pixel and scales the translate term by 255.0f; every
// other nBPP scales it by 15.0f after shifting the source byte right by 4, treating the same byte
// as a 0..15 intensity, and fills all nBPP bytes of the pixel: byte n packs channel 2n in its low
// nibble and channel 2n + 1 in its high nibble. Each channel's scale and translate are guarded loads that default to
// 1.0f and 0.0f, and each term is gated independently: a zero or negative coefficient contributes
// zero, not a zero product.
// A null pDst is allocated here and returned.
unsigned char* TextureController::Height2Channel(unsigned char* pSrc, unsigned char* pDst)
{
    int i;
    int nHeight = m_pTexture->GetHeight();
    int nWidth = m_pTexture->GetWidth();
    int nBPP = m_pTexture->GetBPP();
    unsigned char* pResult;
    if (pDst == 0)
        pResult = new unsigned char[nHeight * nWidth * nBPP];
    else
        pResult = pDst;

    for (i = 0; i < nHeight; i++)
    {
        for (int j = 0; j < nWidth; j++)
        {
            int nPixel = (i * nWidth) + j;
            float fScale;
            float fTranslate;
            if (nBPP == 4)
            {
                unsigned char nHeightValue = pSrc[nPixel];
                for (int k = 0; k < nBPP; k++)
                {
                    int nOffset = nPixel * 4 + k;
                    fScale = 1.0f;
                    fTranslate = 0.0f;
                    if (m_lstChannelScale.m_count > k)
                        fScale = m_lstChannelScale[k];
                    if (m_lstChannelTranslate.m_count > k)
                        fTranslate = m_lstChannelTranslate[k];
                    pResult[nOffset] = 0;
                    if (fScale > 0.0f)
                        pResult[nOffset] = static_cast<unsigned char>(nHeightValue * fScale);
                    if (fTranslate > 0.0f)
                        pResult[nOffset] += static_cast<unsigned char>(fTranslate * 255.0f);
                }
            }
            else
            {
                unsigned char nHeightValue = pSrc[nPixel] >> 4;
                for (int k = 0; k < nBPP; k++)
                {
                    int nOffset = nPixel * nBPP + k;
                    fScale = 1.0f;
                    fTranslate = 0.0f;
                    if (m_lstChannelScale.m_count > k * 2)
                        fScale = m_lstChannelScale[k * 2];
                    if (m_lstChannelTranslate.m_count > k * 2)
                        fTranslate = m_lstChannelTranslate[k * 2];
                    pResult[nOffset] = 0;
                    if (fScale > 0.0f)
                        pResult[nOffset] = static_cast<unsigned char>(nHeightValue * fScale) & 0x0F;
                    if (fTranslate > 0.0f)
                        pResult[nOffset] = (pResult[nOffset] + static_cast<unsigned char>(fTranslate * 15.0f)) & 0x0F;
                    fScale = 1.0f;
                    fTranslate = 0.0f;
                    if (m_lstChannelScale.m_count > k * 2 + 1)
                        fScale = m_lstChannelScale[k * 2 + 1];
                    if (m_lstChannelTranslate.m_count > k * 2 + 1)
                        fTranslate = m_lstChannelTranslate[k * 2 + 1];
                    if (fScale > 0.0f)
                        pResult[nOffset] = (pResult[nOffset] + (static_cast<unsigned char>(nHeightValue * fScale) << 4)) & 0xF0;
                    if (fTranslate > 0.0f)
                        pResult[nOffset] = (pResult[nOffset] + (static_cast<unsigned char>(fTranslate * 15.0f) << 4)) & 0xF0;
                }
            }
        }
    }
    return pResult;
}

// Engine-scope globals, declared at the point of use because no header in src/ declares them.
// texcurrentframe is the renderer's frame counter, DeltaT the last frame's duration, and the rest
// are the water and ring-distort tuning knobs.
extern int   texcurrentframe;
extern float DeltaT;
extern int   lowqualityblur;
int lowqualityblur2 = 1;
int enablerandomimpulses = 1;
int filterwater = 1;
float amplitude = 0.0299999993f;
float frequency1 = 60.0f;
float frequency2 = 25.0f;
float distortionspeed = 1.0f;
#if KOTOR1  // K1 clamps with the libm pair and converts through a call
int FloatToIntSSE(float f);
#endif
// The clamps below are if-statements, not fminf/fmaxf.
void ImageLowpassBlur(unsigned char*, int, int, int);
void ImageLowpassLowQualityBlur(unsigned char*, unsigned char*, int, int, int);
void ImageLowpassLowQualityBlur2(unsigned char*, int, int);
unsigned char* ImageBuildPerlin(int nSize, float fScale);
// The 4th argument is a mode flag, constant 0 at its only call site.
unsigned char* ImageBuildParameterPerlin(int nSize, float fScale, int nMaxChannel, int nBase);
unsigned char ImageGetPerlinPixel(unsigned char** ppImages, int nX, int nY, int nBase, int nCount,
                                  int nDim);

// g_nArturoPass is the interlace pass (0 and 1 each redraw half the rows, 2 uploads) and
// g_fArturoTime the renderer-time accumulator. The pass starts at -1, so the first Control() call
// runs pass 0.
static int   g_nArturoPass = -1;
static float g_fArturoTime = 0.0f;

void WaterTextureController::ParseField(char* pszLine)
{
    TextureController::ParseField(pszLine);
    if (!_stricmp("forcecyclespeed", firstword(pszLine)))
        Parse(pszLine + strlen("forcecyclespeed"), m_fForceCycleSpeed);
    if (!_stricmp("anglecyclespeed", firstword(pszLine)))
        Parse(pszLine + strlen("anglecyclespeed"), m_fAngleCycleSpeed);
    if (!_stricmp("waterwidth", firstword(pszLine)))
        Parse(pszLine + strlen("waterwidth"), m_nWaterWidth);
    if (!_stricmp("waterheight", firstword(pszLine)))
        Parse(pszLine + strlen("waterheight"), m_nWaterHeight);
}

void WaterTextureController::Init()
{
    int x;
    int y;
    int nWidth = m_nWaterWidth;
    int nHeight = m_nWaterHeight;
    int nSize = nHeight * nWidth;
    m_nFrameCounter = 0;
    if (m_nDistort != 0)
        SetImage();
    m_pfVelocities = new float[nSize];
    m_pfHeights = new float[nSize];
    m_pfNextHeights = new float[nSize];
    for (y = 0; y < nHeight; y++) {
        for (x = 0; x < nWidth; x++) {
            K2_ASSUME(nWidth * y + x < nSize);   // y < nHeight, x < nWidth
            m_pfVelocities[nWidth * y + x] = 0.0f;
            m_pfHeights[nWidth * y + x] = 127.0f;
        }
    }
    int nTexWidth = m_pTexture->GetWidth();
    int nTexHeight = m_pTexture->GetHeight();
    int nTexSize = nTexHeight * nTexWidth;
    m_pImage = new unsigned char[nTexSize];
    m_pBlurImage = new unsigned char[nTexSize];
    m_fForcePhase = 0.0f;
    m_fAnglePhase = 0.0f;
}

void WaveTextureController::Init()
{
    int x;
    int y;
    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();
    int nSize = nHeight * nWidth;
    if (m_nDistort != 0)
        SetImage();
    m_pfHeights = new float[nSize];
    m_pfPrevHeights = new float[nSize];
    unsigned char* pImage = static_cast<unsigned char*>(m_pTexture->GetImage());
    for (y = 0; y < nHeight; y++) {
        for (x = 0; x < nWidth; x++) {
            int n = nWidth * y + x;
            K2_ASSUME(n < nSize);   // y < nHeight, x < nWidth
            m_pfPrevHeights[n] = 127.0f;
            if (pImage)
                m_pfHeights[n] = static_cast<float>(pImage[m_pTexture->GetBPP() * n]);
            else
                m_pfHeights[n] = 127.0f;
            m_pfHeights[n] = static_cast<float>(rand_wincompatible() % 256);
        }
    }
}

void WaveTextureController::ParseField(char* pszLine)
{
    TextureController::ParseField(pszLine);
}

// Runs the finite-difference wave solver, a 5-point Laplacian over m_pfHeights written into
// m_pfPrevHeights minus its old value, then a buffer swap, a random impulse, a clamp to [40, 215], and
// the conversion to a byte image. The impulse lands on the buffer the next frame reads.
void WaveTextureController::Control()
{
    int nX;
    int nY;
    int x;
    int y;
    if (m_nLastFrame == texcurrentframe)
        return;
    m_nLastFrame = texcurrentframe;

    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();

#if KOTOR1  // K1 clamps with fminf
    float fDelta = fminf(DeltaT, 0.04f);
#else
    float fDelta = (DeltaT < 0.04f) ? DeltaT : 0.04f;
#endif
    float afKernel[3][3] = {
        {0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f}
    };
    afKernel[1][0] = fDelta * fDelta;
    afKernel[0][1] = fDelta * fDelta;
    afKernel[2][1] = fDelta * fDelta;
    afKernel[1][2] = fDelta * fDelta;
    afKernel[1][1] = (2.0f - (4.0f * (fDelta * fDelta)));
    for (y = 0; y < nHeight; y++) {
        for (x = 0; x < nWidth; x++) {
            int nIndex = nWidth * y + x;
            float fPrev = m_pfPrevHeights[nIndex];
            float fSum = 0.0f;
            for (nY = 0; nY < 3; nY++) {
                for (nX = 0; nX < 3; nX++) {
                    int nNeighbor = ((y + nY + nWidth - 1) % nHeight) * nWidth
                                  + ((x + nX + nHeight - 1) % nWidth);
                    fSum = fSum + m_pfHeights[nNeighbor] * afKernel[nY][nX];
                }
            }
            m_pfPrevHeights[nIndex] = fSum - fPrev;
        }
    }

    // Ping-pong the two scratch buffers.
    float* pfTemp = m_pfHeights;
    m_pfHeights = m_pfPrevHeights;
    m_pfPrevHeights = pfTemp;

    if (enablerandomimpulses != 0) {
        int nRow = rand_wincompatible() % nHeight;
        int nCol = rand_wincompatible() % nWidth;
        m_pfPrevHeights[nRow * nWidth + nCol] += static_cast<float>(rand_wincompatible() % 32);
    }

    for (y = 0; y < nHeight; y++) {
        for (x = 0; x < nWidth; x++) {
            float fValue = m_pfHeights[nWidth * y + x];
            if (fValue < 40.0f)
                fValue = 40.0f;
            if (fValue > 215.0f)
                fValue = 215.0f;
            m_pfHeights[nWidth * y + x] = fValue;
        }
    }

    unsigned char* pImage = new unsigned char[nHeight * nWidth];
    for (y = 0; y < nHeight; y++) {
        for (x = 0; x < nWidth; x++) {
            pImage[nWidth * y + x] = static_cast<unsigned char>(m_pfHeights[nWidth * y + x]);
        }
    }

    bool bKeep = m_pTexture->IsBumpMap();
    if (m_nDistort != 0) {
        pImage = Distort(pImage);
        bKeep = true;
    } else {
        pImage = Height2Channel(pImage, 0);
        bKeep = false;
    }
    m_pTexture->glImage(true, pImage);
    if (bKeep == 0)
        delete[] pImage;
}

void PerlinTextureController::ParseField(char* pszLine)
{
    TextureController::ParseField(pszLine);
}

void ArturoTextureController::ParseField(char* pszLine)
{
    TextureController::ParseField(pszLine);
    if (!_stricmp("arturowidth", firstword(pszLine)))
        Parse(pszLine + strlen("arturowidth"), m_nArturoWidth);
    if (!_stricmp("arturoheight", firstword(pszLine)))
        Parse(pszLine + strlen("arturoheight"), m_nArturoHeight);
}

void CycleTIDTextureController::ParseField(char* pszLine)
{
    if (!_stricmp("fps", firstword(pszLine)))
        Parse(pszLine + strlen("fps"), m_fFPS);
    TextureController::ParseField(pszLine);
}

void HeatDistortTextureController::Init()
{
}

void HeatDistortTextureController::Control()
{
}

// Advances the accumulated time and, when it passes one frame at m_fFPS, steps the texture-ID
// index on.
void CycleTIDTextureController::Control()
{
    if (m_nLastFrame != texcurrentframe) {
        m_nLastFrame = texcurrentframe;
        m_fFrameTime = DeltaT + m_fFrameTime;
        if (m_fFrameTime > 1.0f / m_fFPS) {
            m_fFrameTime = 0.0f;
            int nFrame = m_nTIDIndex + 1;
            int nCount = m_pTexture->GetNumX() * m_pTexture->GetNumY();
            m_nTIDIndex = nFrame - (nFrame / nCount) * nCount;
            m_pTexture->IncrementTIDIndex(m_nTIDIndex);
        }
    }
}

void RandomTextureController::Init()
{
    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();
    int nBPP = m_pTexture->GetBPP();
    if (m_nDistort != 0)
        SetImage();
    int nSize = nWidth * nHeight;
    m_pNoise = new unsigned char[nSize];
    m_pImage = new unsigned char[nSize * nBPP];
}

void RingDistortTextureController::Init()
{
    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();
    int nBPP = m_pTexture->GetBPP();
    int nSize = nHeight * nWidth * nBPP;
    m_fPhase = 0.0f;
    m_pImage = new unsigned char[nSize];
}

void RandomTextureController::Control()
{
    int x;
    int y;
    if (m_nLastFrame != texcurrentframe) {
        m_nLastFrame = texcurrentframe;
        if (m_pImage != 0) {
            int nWidth = m_pTexture->GetWidth();
            int nHeight = m_pTexture->GetHeight();
            for (y = 0; y < nHeight; y++) {
                for (x = 0; x < nWidth; x++) {
                    m_pNoise[nWidth * y + x] = static_cast<unsigned char>(rand_wincompatible());
                }
            }
            unsigned char* pImage;
            if (m_nDistort != 0) {
                pImage = Distort(m_pNoise);
                m_pTexture->glImage(true, pImage);
            } else {
                pImage = Height2Channel(m_pNoise, m_pImage);
                m_pImage = pImage;
                m_pTexture->glImage(true, pImage);
            }
        }
    }
}

#if !KOTOR1  // K2-only (no K1 counterpart)
void DirtyTextureController::Control()
{
    if (m_nLastFrame != texcurrentframe && m_pImage != 0)
        m_nLastFrame = texcurrentframe;
}
#endif // !KOTOR1

void PerlinTextureController::Init()
{
    if (m_nDistort != 0)
        SetImage();
    m_fBlend = 0.0f;
    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();
    int nSize = nWidth * nHeight;
    m_pPrevNoise = new unsigned char[nSize];
    m_pNextNoise = new unsigned char[nSize];
    BuildPerlinImage(m_pPrevNoise, m_pTexture->GetWidth());
    BuildPerlinImage(m_pNextNoise, m_pTexture->GetWidth());
}

// Builds the octave pyramid for a square nDim image and evaluates it with ImageGetPerlinPixel.
void PerlinTextureController::BuildPerlinImage(unsigned char* pDst, int nDim)
{
    int nImageSize = 4;
    float fScale = 1.0f;
    int nLevels = 1;
    int i;
    int j;
    unsigned char** ppImages;

    while ((4 << nLevels) <= nDim)
        nLevels++;

    ppImages = new unsigned char*[nLevels];
    for (i = 0; i < nLevels; i++, nImageSize *= 2, fScale *= 0.5f) {
        ppImages[i] = ImageBuildPerlin(nImageSize, fScale);
    }

    for (i = 0; i < nDim; i++) {
        for (j = 0; j < nDim; j++)
            pDst[i * nDim + j] = static_cast<unsigned char>(ImageGetPerlinPixel(ppImages, i, j, 4, nLevels, nDim));
    }

    for (i = 0; i < nLevels; i++)
        delete[] ppImages[i];
    delete[] ppImages;
}

#if !KOTOR1  // K2-only (no K1 counterpart)
// Generates the dirty-glass image. nTextureSize is the cube dimension, the three temporary byte
// layers are the noise octaves MakePerlinTexture builds when nFunction == 1, and each texel byte
// is nValue % channel, where nValue is the sum of the three layers (or a raw random byte).
//
// Texel (A, B, C) reads L0[A*nHeight + B] + L1[A*nHeight + C] + L2[B*nWidth + C]. The three
// layers are indexed asymmetrically, and nWidth/nHeight are the texture's own dimensions read
// back after the three setters, not nTextureSize. The destination is a flat byte counter that
// runs across the whole image.
void DirtyTextureController::Init(int nColor, int nTextureSize, int nFormula, int nFunction)
{
    int nB;
    int nA;
    int nC;
    int nBPP = m_pTexture->GetBPP();
    m_nReserved1 = 0;
    m_nFormula = static_cast<char>(nFormula);
    unsigned char* pLayer0 = new unsigned char[nTextureSize * nTextureSize];
    unsigned char* pLayer1 = new unsigned char[nTextureSize * nTextureSize];
    unsigned char* pLayer2 = new unsigned char[nTextureSize * nTextureSize];
    m_pImage = new unsigned char[nBPP * nTextureSize * nTextureSize * nTextureSize];
    m_pTexture->SetDepth(nTextureSize);
    m_pTexture->SetHeight(nTextureSize);
    m_pTexture->SetWidth(nTextureSize);
    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();
    int nAlpha = nColor >> 24;
    int nRed = (nColor >> 16) & 0xFF;
    int nGreen = (nColor >> 8) & 0xFF;
    int nBlue = nColor & 0xFF;
    int nDepth = m_pTexture->GetHeight();
    m_pTexture->SetDepth(nDepth);
    int nDest = 0;
    int nMaxChannel = nRed > nGreen ? nRed : nGreen;
    nMaxChannel = nMaxChannel > nBlue ? nMaxChannel : nBlue;
    if (nFunction == 1) {
        MakePerlinTexture(pLayer0, nMaxChannel);
        MakePerlinTexture(pLayer1, nMaxChannel);
        MakePerlinTexture(pLayer2, nMaxChannel);
    }
    for (nA = 0; nA < nHeight; nA++) {
        for (nB = 0; nB < nWidth; nB++) {
            for (nC = 0; nC < nWidth; nC++) {
                if (nFunction == 1) {
                    int nValue = pLayer0[nA * nHeight + nB] + pLayer1[nA * nHeight + nC] + pLayer2[nB * nWidth + nC];
                    if (nAlpha)
                        m_pImage[nDest + 3] = nValue % nAlpha;
                    else
                        m_pImage[nDest + 3] = 0;
                    if (nRed)
                        m_pImage[nDest] = nValue % nRed;
                    else
                        m_pImage[nDest] = 0;
                    if (nGreen)
                        m_pImage[nDest + 1] = nValue % nGreen;
                    else
                        m_pImage[nDest + 1] = 0;
                    if (nBlue)
                        m_pImage[nDest + 2] = nValue % nBlue;
                    else
                        m_pImage[nDest + 2] = 0;
                } else {
                    int nValue = static_cast<unsigned char>(rand_wincompatible());
                    if (nAlpha == 0)
                        m_pImage[nDest + 3] = 0;
                    else
                        m_pImage[nDest + 3] = nValue % nAlpha;
                    if (nRed == 0)
                        m_pImage[nDest] = 0;
                    else
                        m_pImage[nDest] = nValue % nRed;
                    if (nGreen == 0)
                        m_pImage[nDest + 1] = 0;
                    else
                        m_pImage[nDest + 1] = nValue % nGreen;
                    if (nBlue == 0)
                        m_pImage[nDest + 2] = 0;
                    else
                        m_pImage[nDest + 2] = nValue % nBlue;
                }
                nDest += 4;
            }
        }
    }
    delete[] pLayer0;
    delete[] pLayer1;
    delete[] pLayer2;
    m_pTexture->glImage(false, m_pImage);
}
#endif // !KOTOR1

#if !KOTOR1  // K2-only (no K1 counterpart)
// The parameterised twin of PerlinTextureController::BuildPerlinImage: same octave pyramid and
// pixel pass, but the dimension comes from GetHeight() and the image buffer is a parameter.
void DirtyTextureController::MakePerlinTexture(unsigned char* pImage, int nMaxChannel)
{
    m_pTexture->GetWidth();  // result discarded
    int nImageSize = 4;
    int nSize = m_pTexture->GetHeight();
    float fScale = 1.0f;
    int nLevels = 1;
    int i;
    int j;
    unsigned char** ppImages;

    while ((4 << nLevels) <= nSize)
        nLevels++;

    ppImages = new unsigned char*[nLevels];
    for (i = 0; i < nLevels; i++, nImageSize *= 2, fScale *= 0.5f) {
        ppImages[i] = ImageBuildParameterPerlin(nImageSize, fScale, nMaxChannel, 0);
    }

    for (i = 0; i < nSize; i++) {
        for (j = 0; j < nSize; j++)
            pImage[i * nSize + j] = static_cast<unsigned char>(ImageGetPerlinPixel(ppImages, i, j, 4, nLevels, nSize));
    }

    for (i = 0; i < nLevels; i++)
        delete[] ppImages[i];
    delete[] ppImages;
}
#endif // !KOTOR1

void LifeTextureController::Init()
{
    int x;
    int y;
    char aColor[4] = {0, 0, 0, static_cast<char>(0xff)};
    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();
    int nBPP = m_pTexture->GetBPP();
    int nSize = nHeight * nWidth * nBPP;
    unsigned char* pImage = static_cast<unsigned char*>(m_pTexture->GetImage());
    m_pCells = new unsigned char[nSize];
    for (y = 0; y < nHeight; y++) {
        for (x = 0; x < nWidth; x++) {
            aColor[0] = 0;
            aColor[1] = 0;
            aColor[2] = 0;
            aColor[3] = static_cast<char>(0xff);
            if (rand_wincompatible() % 100 >= 61)
                aColor[0] = static_cast<char>(0xff);
            memcpy(pImage + (y * nWidth + x) * nBPP, aColor, nBPP);  // idiom-exempt: runtime length
            memcpy(m_pCells + (y * nWidth + x) * nBPP, aColor, nBPP);  // idiom-exempt: runtime length
        }
    }
}

// A radial sine ripple written straight into the colour image, then one phase advance. Both
// channels use the same phase argument. The clamps are min-then-max; the bytes are stored 2, 1, 0, 3.
void RingDistortTextureController::Control()
{
    int x;
    int y;
    if (m_nLastFrame != texcurrentframe && m_pImage != 0) {
        m_nLastFrame = texcurrentframe;
        int nWidth = m_pTexture->GetWidth();
        int nHeight = m_pTexture->GetHeight();
        m_pTexture->GetBPP();
        float fInvWidth = 1.0f / static_cast<float>(nWidth);
        int nOffset = 0;
        for (y = 0; y < nHeight; y++) {
            float fY = (static_cast<float>(y) + 1.0f) * fInvWidth - 0.5f;
            float fYSq = fY * fY;
            for (x = 0; x < nWidth; x++) {
                float fX = (static_cast<float>(x) + 1.0f) * fInvWidth - 0.5f;
                float fR = sqrtf(fX * fX + fYSq);
                float fRVal = amplitude * cosineLUT(fR * frequency1 + m_fPhase * frequency2) + 0.5f;
                float fGVal = amplitude * cosineLUT(fR * frequency1 + m_fPhase * frequency2) + 0.5f;
#if KOTOR1
                // K1 clamps with fminf/fmaxf and converts through FloatToIntSSE.
                float fR0 = fmaxf(fminf(fRVal * 255.0f, 255.0f), 0.0f);
                float fG0 = fmaxf(fminf(fGVal * 255.0f, 255.0f), 0.0f);
                unsigned char nR = static_cast<unsigned char>(FloatToIntSSE(fR0));
                unsigned char nG = static_cast<unsigned char>(FloatToIntSSE(fG0));
#else
                float fR0 = fRVal * 255.0f;
                if (fR0 > 255.0f)
                    fR0 = 255.0f;
                if (fR0 < 0.0f)
                    fR0 = 0.0f;
                float fG0 = fGVal * 255.0f;
                if (fG0 > 255.0f)
                    fG0 = 255.0f;
                if (fG0 < 0.0f)
                    fG0 = 0.0f;
                unsigned char nR = static_cast<unsigned char>(static_cast<int>(fR0));
                unsigned char nG = static_cast<unsigned char>(static_cast<int>(fG0));
#endif
                m_pImage[nOffset + 2] = 0xFF;
                m_pImage[nOffset + 1] = nG;
                m_pImage[nOffset + 0] = nR;
                m_pImage[nOffset + 3] = 0xFF;
                nOffset += 4;
            }
        }
        m_pTexture->glImage(true, m_pImage);
        m_fPhase += distortionspeed * DeltaT;
        while (m_fPhase > 6.2831855f)
            m_fPhase += -6.2831855f;
    }
}

// A 5-point Laplacian relaxation over m_pfHeights, written to m_pfNextHeights with a random impulse, then
// the double-buffer rotation. The nHeight guard covers the loops only, so the rotation still runs
// without them.
void ArturoTextureController::BuildArturoImage()
{
    int x;
    int nWidth = m_nArturoWidth;
    int nHeight = m_nArturoHeight;
    int nSize = nHeight * nWidth;
    int nRand0 = rand_wincompatible();
    int nRand1 = rand_wincompatible();
    int nXStart = nRand0 % nWidth;
    int nYStart = nRand1 % nHeight;
    for (int y = 0; y < nHeight; y++) {
        for (x = 0; x < nWidth; x++) {
            float fCur = m_pfHeights[y * nWidth + x];
            float fSum = m_pfHeights[y * nWidth + (x - 1 + nWidth) % nWidth] + 0.0f
                       + m_pfHeights[y * nWidth + (x + 1) % nWidth]
                       + m_pfHeights[((y + nHeight - 1) % nHeight) * nWidth + x]
                       + m_pfHeights[((y + 1) % nHeight) * nWidth + x];
            float fValue = fCur * 0.0f + (fSum * 0.5f - m_pfPrevHeights[y * nWidth + x]);
            if (enablerandomimpulses && y == nYStart && x == nXStart)
                fValue += static_cast<float>(rand_wincompatible() % 256 - 128);
            float fV = fValue + 127.0f;
#if KOTOR1  // K1 clamps with the libm pair, so a NaN takes the bound
            fV = fmaxf(fminf(fV, 255.0f), 0.0f);
#else
            if (fV > 255.0f)
                fV = 255.0f;
            if (fV < 0.0f)
                fV = 0.0f;
#endif
            m_pfNextHeights[y * nWidth + x] = fV - 127.0f;
        }
    }
    memcpy(m_pfPrevHeights, m_pfHeights, nSize * sizeof(float));
    memcpy(m_pfHeights, m_pfNextHeights, nSize * sizeof(float));
}

// Conway's Game of Life over the byte image, one generation per call. The previous image is read
// from a copy so the write-back can be in place, and the frame gate is a five-frame throttle.
//
// Each pixel's byte 2 carries the cell's age, raised by 4 when alive and lowered by 4 when dead.
void LifeTextureController::Control()
{
    int nDX;
    int nDY;
    int x;
    int y;
    if (m_nLastFrame > texcurrentframe - 5)
        return;
    m_nLastFrame = texcurrentframe;

    unsigned char aPixel[4] = { 0, 0, 0, 0xFF };

    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();
    int nBPP = m_pTexture->GetBPP();
    int nSize = nWidth * nHeight * nBPP;
    unsigned char* pNew = new unsigned char[nSize];
    memcpy(pNew, m_pCells, nSize);  // idiom-exempt: runtime length

    for (y = 0; y < nHeight; y++) {
        for (x = 0; x < nWidth; x++) {
            int nCount = 0;
            int nCentre = 0;
            for (nDY = -1; nDY <= 1; nDY++) {
                for (nDX = -1; nDX <= 1; nDX++) {
                    unsigned char nValue = pNew[(((y + nDY + nHeight) % nHeight) * nWidth
                                               + ((x + nDX + nWidth) % nWidth)) * nBPP];
                    if (nDY == 0 && nDX == 0)
                        nCentre = nValue;
                    else if (nValue != 0)
                        nCount++;
                }
            }

            if (nCentre != 0 ? (nCount == 2 || nCount == 3) : nCount == 3) {
                int nHot = 0;
                if (nBPP >= 3) {
                    nHot = m_pCells[(y * nWidth + x) * nBPP + 2] + 4;
                    if (nHot > 255)
                        nHot = 255;
                }
                aPixel[0] = 0xFF;
                aPixel[1] = static_cast<unsigned char>(nHot);
                aPixel[2] = static_cast<unsigned char>(nHot);
            } else {
                if (m_pCells[(y * nWidth + x) * nBPP] != 0) {
                    aPixel[0] = 0;
                    aPixel[1] = 0;
                    aPixel[2] = 128;
                } else {
                    aPixel[0] = 0;
                    aPixel[1] = 0;
                    if (nBPP >= 3) {
                        int nCold = m_pCells[(y * nWidth + x) * nBPP + 2] - 4;
                        if (nCold < 0)
                            nCold = 0;
                        aPixel[2] = static_cast<unsigned char>(nCold);
                    }
                }
            }
            memcpy(m_pCells + (y * nWidth + x) * nBPP, aPixel, nBPP);  // idiom-exempt: runtime length
        }
    }

    m_pTexture->GetImage();
    unsigned char* pTemp = new unsigned char[nSize];  // idiom-exempt: deliberately leaked
    memcpy(pTemp, m_pCells, nSize);                   // idiom-exempt: runtime length
    m_pTexture->glImage(true, 0);
    m_pTexture->FreeImage();
    delete[] pNew;
}

// A two-phase blend. m_fBlend advances by DeltaT * 4 and, whenever it passes 1, the previous
// octave is rotated into m_pPrevNoise and the next one regenerated through BuildPerlinImage; either
// way the frame ends by blending the two octaves into a fresh byte image.
void PerlinTextureController::Control()
{
    if (m_nLastFrame == texcurrentframe)
        return;
    m_nLastFrame = texcurrentframe;

    int nWidth = m_pTexture->GetWidth();
    int nSize = m_pTexture->GetWidth() * nWidth;

    m_fBlend = m_fBlend + DeltaT * 4.0f;
    if (m_fBlend > 1.0f) {
        memcpy(m_pPrevNoise, m_pNextNoise, nSize);  // idiom-exempt: runtime length
        BuildPerlinImage(m_pNextNoise, m_pTexture->GetWidth());
        while (m_fBlend >= 1.0f)
            m_fBlend = m_fBlend - 1.0f;
    }

    unsigned char* pNew = new unsigned char[nSize];
    for (int i = 0; i < nSize; i++)
        pNew[i] = static_cast<unsigned char>((1.0f - m_fBlend) * m_pPrevNoise[i] + m_fBlend * m_pNextNoise[i]);

    m_pTexture->GetImage();
    unsigned char* pImage;
    bool bKeep;
    if (m_nDistort != 0) {
        pImage = Distort(pNew);
        bKeep = true;
    } else {
        pImage = Height2Channel(pNew, 0);
        bKeep = false;
    }
    delete[] pNew;
    m_pTexture->glImage(true, pImage);
    if (bKeep == 0)
        delete[] pImage;
}

// Runs the water solver, a 3x3 stencil over the height field into m_pfNextHeights and m_pfVelocities, then a
// bilinear resample of the level into the texture image, the water filter chain, and the upload
// tail.
//
// The solver runs on a square m_nWaterWidth field, so m_nWaterHeight appears only in the
// resample. Both out-of-range clamp arms zero m_pfVelocities as well, and the tail's first arm tests
// GetBPP() == 1 where the Arturo tail tests IsBumpMap.
void WaterTextureController::Control()
{
    if (m_nLastFrame == texcurrentframe)
        return;
    m_nLastFrame = texcurrentframe;

    if (lowqualityblur == 0) {
        if (m_nFrameCounter & 1) {
            m_nFrameCounter = m_nFrameCounter + 1;
            return;
        }
        m_nFrameCounter = 0;
    }
    m_nCycle = (m_nCycle + 1) % 3;

    if (lowqualityblur == 0 || m_nCycle == 0) {
#if KOTOR1  // K1 clamps with fminf
        float fDelta = fminf(DeltaT, 0.04f) * m_fSpeed;
#else
        float fDelta = (DeltaT < 0.04f ? DeltaT : 0.04f) * m_fSpeed;
#endif
        int nWidth = m_nWaterWidth;

        m_fForcePhase = m_fForcePhase + m_fForceCycleSpeed * fDelta / 57.295776f;
        if (m_fForcePhase > 6.2831855f)
            m_fForcePhase = m_fForcePhase - 6.2831855f;
        m_fAnglePhase = m_fAnglePhase + m_fAngleCycleSpeed * fDelta / 57.295776f;
        if (m_fAnglePhase > 6.2831855f)
            m_fAnglePhase = m_fAnglePhase - 6.2831855f;

        // The wave is driven by four phase-shifted cosine taps around a quarter-cycle: [0] is the
        // amplitude, [8] a quarter-cycle of it, and the four kernel corners are the ramps. All
        // four subtract their offset; with + they would land on the mirrored corners.
        float fAmplitude = cosineLUT(m_fForcePhase) * 0.25f + 0.2f;
        float fPhase = cosineLUT(m_fAnglePhase) + 0.0f;
        float afKernel[3][3] = {
            {0.5f, 1.0f, 0.5f},
            {1.0f, 0.0f, 1.0f},
            {0.5f, 1.0f, 0.5f}
        };
        afKernel[0][0] += cosineLUT(fPhase - 0.7853982f) * fAmplitude;
        afKernel[0][2] += cosineLUT(fPhase - 2.3561945f) * fAmplitude;
        afKernel[2][2] += cosineLUT(fPhase - 3.926991f) * fAmplitude;
        afKernel[2][0] += cosineLUT(fPhase - 5.4977875f) * fAmplitude;

        int nImageWidth = m_pTexture->GetWidth();
        float fStepY = static_cast<float>(m_nWaterHeight) / m_pTexture->GetHeight();
        float fStepX = static_cast<float>(m_nWaterWidth) / m_pTexture->GetWidth();

        // The wave kernel is a 3x3 stencil over the height field, damped by m_pfVelocities.
        for (int y = 0; y < nWidth; y++) {
            for (int x = 0; x < nWidth; x++) {
                float fSum = 0.0f;
                float fLevel = m_pfVelocities[y * nWidth + x];
                float fCenter = m_pfHeights[y * nWidth + x] - 127.0f;
                for (int nY = 0; nY < 3; nY++) {
                    for (int nX = 0; nX < 3; nX++) {
                        int nRow = (y + nY + nWidth - 1) % nWidth;
                        int nColumn = (x + nX + nWidth - 1) % nWidth;
                        float fDifference;
                        if (nY == 1 && nX == 1)
                            fDifference = fCenter;
                        else
                            fDifference = -(m_pfHeights[nRow * nWidth + nColumn] - 127.0f - fCenter);
                        fSum -= fDifference * afKernel[nY][nX];
                    }
                }
                fSum = fSum + fLevel * -0.025f;
                float fNextHeight = fCenter + fLevel * fDelta + 0.5f * fSum * fDelta * fDelta;
                float fNextVelocity = fLevel + fSum * fDelta;
                m_pfVelocities[y * nWidth + x] = fNextVelocity;
                m_pfNextHeights[y * nWidth + x] = fNextHeight;
            }
        }

        // One random drop per frame.
        if (enablerandomimpulses != 0) {
            int nRow = rand_wincompatible() % nWidth;
            int nCol = rand_wincompatible() % nWidth;
            m_pfVelocities[nRow * nWidth + nCol] += static_cast<float>(rand_wincompatible() % 127);
        }

        // Centre the level on 127 and hold it inside [40, 215], zeroing m_pfVelocities wherever it clips.
        for (int y = 0; y < nWidth; y++) {
            for (int x = 0; x < nWidth; x++) {
                int nIndex = y * nWidth + x;
                float fValue = m_pfNextHeights[nIndex] + 127.0f;
                if (fValue < 40.0f) {
                    m_pfVelocities[nIndex] = 0;
                    fValue = 40.0f;
                } else if (fValue > 215.0f) {
                    m_pfVelocities[nIndex] = 0;
                    fValue = 215.0f;
                }
                m_pfHeights[nIndex] = fValue;
            }
        }

        // Bilinear resample of the level into the texture image.
        {
            for (int y = 0; y < m_pTexture->GetHeight(); y++) {
                float fFY = fStepY * static_cast<float>(y);
                for (int x = 0; x < nImageWidth; x++) {
                    float fFX = fStepX * static_cast<float>(x);
                    float fValue = FloatInterpolate(m_pfHeights, fFX, fFY, m_nWaterWidth, m_nWaterHeight);
                    unsigned char* pDest = (lowqualityblur == 0) ? m_pImage : m_pBlurImage;
                    pDest[y * nImageWidth + x] = static_cast<unsigned char>(fValue);
                }
            }
        }

        if (lowqualityblur != 0)
            memset(m_pImage, 0,
                   m_pTexture->GetHeight() * nImageWidth);  // idiom-exempt: runtime length
    }

    // The water filter chain.
    if (filterwater != 0) {
        if (lowqualityblur != 0) {
            ImageLowpassLowQualityBlur(m_pImage, m_pBlurImage, m_pTexture->GetWidth(),
                                       m_pTexture->GetHeight(), m_nCycle);
        } else if (lowqualityblur2 != 0) {
            ImageLowpassLowQualityBlur2(m_pImage, m_pTexture->GetWidth(), m_pTexture->GetHeight());
        } else {
            ImageLowpassBlur(m_pImage, m_pTexture->GetWidth(), m_pTexture->GetHeight(), 1);
        }
    }

    if (m_nCycle == 2 || lowqualityblur == 0) {
        unsigned char* pImage = m_pImage;
        bool bDelete = false;
        // This arm converts unless GetBPP() == 1; Arturo's tail tests IsBumpMap and Wave's discards it.
        if (m_pTexture->GetBPP() != 1) {
            if (m_nDistort != 0) {
                pImage = Distort(m_pImage);
            } else {
                pImage = Height2Channel(m_pImage, 0);
                bDelete = true;
            }
        }
        m_pTexture->glImage(true, pImage);
        if (bDelete)
            delete[] pImage;
        m_nFrameCounter = m_nFrameCounter + 1;
    }
}

static inline int ArturoPass()
{
    return g_nArturoPass;
}

// Two nested frame gates. g_fArturoTime advances by DeltaT and, when it passes 0.03f, wraps by
// that amount; the second gate is the frame counter. g_nArturoPass then selects the behaviour:
// pass 0 advances m_fBlend and rebuilds the image, passes 0 and 1 each redraw half the rows, and
// pass 2 uploads.
//
// The redraw is a bilinear resample of the two float buffers into the byte image over the
// m_nArturoWidth x m_nArturoHeight octave grid, not the texture's own dimensions; the +1 wrap applies to both
// axes while the base index cannot run off the edge.
void ArturoTextureController::Control()
{
    int x;
    int nY;
    g_fArturoTime = DeltaT + g_fArturoTime;
    if (g_fArturoTime > 0.03f) {
    g_fArturoTime = g_fArturoTime - floorf(g_fArturoTime / 0.03f) * 0.03f;

    if (m_nLastFrame == texcurrentframe)
        return;
    m_nLastFrame = texcurrentframe;
    g_nArturoPass = (g_nArturoPass + 1) % 3;

    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();
    if (g_nArturoPass == 0) {
        m_fBlend = m_fBlend + DeltaT * m_fSpeed * 1.5f;
        if (m_fBlend > 1.0f) {
            BuildArturoImage();
            while (m_fBlend > 1.0f)
                m_fBlend = m_fBlend - 1.0f;
        }
    }

    if (m_nDistort != 0 && ArturoPass() <= 1) {
        int nHalf = nHeight / 2;
        int nYStart = g_nArturoPass * nHalf;
        int nYEnd = (g_nArturoPass == 1) ? nHeight : nHalf * (g_nArturoPass + 1);
        float fStepX = static_cast<float>(m_nArturoWidth) / static_cast<float>(nWidth);
        float fStepY = static_cast<float>(m_nArturoHeight) / static_cast<float>(nHeight);
        float fFY = fStepY * static_cast<float>(nYStart);
        for (nY = nYStart; nY < nYEnd; nY++) {
            float fFX = 0.0f;
            for (x = 0; x < nWidth; x++) {
                float f68 = FloatInterpolate(m_pfPrevHeights, fFX, fFY, m_nArturoWidth, m_nArturoHeight);
                float f60 = FloatInterpolate(m_pfHeights, fFX, fFY, m_nArturoWidth, m_nArturoHeight);
                m_pImage[nY * nWidth + x] = static_cast<unsigned char>(static_cast<int>(
                    (1.0f - m_fBlend) * f68 + m_fBlend * f60 + 127.0f));
                fFX += fStepX;
            }
            fFY += fStepY;
        }
    }

    if (g_nArturoPass == 2) {
        unsigned char* pImage = m_pImage;
        bool bKeep = true;
        if (!m_pTexture->IsBumpMap()) {
            if (m_nDistort != 0) {
                pImage = Distort(m_pImage);
            } else {
                pImage = Height2Channel(m_pImage, 0);
                bKeep = false;
            }
        }
        m_pTexture->glImage(true, pImage);
        if (bKeep == 0)
            delete[] pImage;
    }
    }
}

// Allocates the three float buffers and the byte image, writes a radial sine ramp into m_pfHeights
// while m_pfPrevHeights is zeroed, then builds the image twice.
void ArturoTextureController::Init()
{
    int x;
    int y;
    int nWidth = m_pTexture->GetWidth();
    int nHeight = m_pTexture->GetHeight();
    int nSize = nHeight * nWidth;
    int nCount = m_nArturoWidth * m_nArturoHeight;
    m_fBlend = 0.0f;
    if (m_nDistort != 0)
        SetImage();
    m_pfHeights = new float[nCount];
    m_pfPrevHeights = new float[nCount];
    m_pfNextHeights = new float[nCount];
    m_pImage = new unsigned char[nSize];

    for (y = 0; y < m_nArturoHeight; y++) {
        float fY = static_cast<float>(y) / static_cast<float>(m_nArturoHeight) * 2.0f - 1.0f;
        float fYSq = fY * fY;
        for (x = 0; x < m_nArturoWidth; x++) {
            float fX = static_cast<float>(x) / static_cast<float>(m_nArturoWidth) * 2.0f - 1.0f;
            float fFalloff = 1.0f - sqrtf(fYSq + fX * fX);
            K2_ASSUME(y * m_nArturoWidth + x < nCount);   // y < m_nArturoHeight, x < m_nArturoWidth
            m_pfPrevHeights[y * m_nArturoWidth + x] = 0.0f;
            m_pfHeights[y * m_nArturoWidth + x] = sinf(fFalloff * 3.14159274f) * 127.0f;
        }
    }
    BuildArturoImage();
    BuildArturoImage();
}

