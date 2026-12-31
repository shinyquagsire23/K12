#include "k2stdint.h"
#include "port/aslpaths.h"
#if KOTOR1
#define K1_AURORA_LIST  // K1's AURORA library: List.h grows from 8
#endif
#include "aurStringFont.h"

#include "aurtexman.h"
#include "aurglcore.h"
#include "aurfont.h"
#include "aurstring.h"

#include "port/libcstring.h"

extern CAurTexture* AurTextureGetReference(char* sName, char* sExtension);
void AurTextureRelease(CAurTexture* pTexture);

List<CAurFont*> CAurFont::s_LoadedFontList;
CStringColor g_cSavedCol;

// One corner of a glyph quad in TextOutA's vertex pool: position, packed colour, texture coordinate.
struct CAurFontVertex {
    float x;
    float y;
    float z;
    unsigned int color;
    float u;
    float v;
};

// Vertices the shared font pool holds: six per character, grown by TextOutA and never shrunk.
static int64_t g_nFontPoolVerts = 100;

// Pen X the glyph quads advance, and the parse cursor a nested measurement pass shares with its
// caller.
static float g_fPenX;
static int g_nParseIndex;

void AurDeleteAllFonts()
{
    int64_t i;
    // Back to front: ~CAurFont removes its own slot from the list being walked.
    for (i = CAurFont::s_LoadedFontList.m_count; i > 0; i--)
        delete CAurFont::s_LoadedFontList.m_pData[i - 1];
}

CAurFont::CAurFont(char* pszName)
{
    m_nPasswordFontIndex = 0;
    m_nRefCount = 0;
    m_pTexture = AurTextureGetReference(pszName, 0);
    m_pFontInfo = m_pTexture.m_pObject->GetFontInfo();
    strncpy(m_szName, pszName, 16);
    m_szName[15] = '\0';
#if KOTOR1  // K1 does not test the font info for null; a texture without one faults here
    if (m_pFontInfo->m_nCharCount != 0) {
        m_nIndex = s_LoadedFontList.m_count;
        s_LoadedFontList.Add(this);
    } else {
        m_nIndex = -1;
    }
#else
    if (m_pFontInfo != 0) {
        if (m_pFontInfo->m_nCharCount != 0) {
            m_nIndex = s_LoadedFontList.m_count;
            s_LoadedFontList.Add(this);
        } else {
            m_nIndex = -1;
        }
    }
#endif
}

CAurFont::CAurFont(int nFont, char chChar)
{
    m_nRefCount = 0;

    CAurFont* pFont = s_LoadedFontList.m_pData[nFont];
    m_pFontInfo = pFont->m_pFontInfo;
    m_pTexture = pFont->m_pTexture;

    // Writes through the shared CAurFontInfo just aliased, so the source font's glyphs are
    // remapped too. Only u and v are copied, not the whole Vector.
    for (int i = 32; i < 128; i++) {
        m_pFontInfo->m_aMin[i].x = pFont->m_pFontInfo->m_aMin[chChar].x;
        m_pFontInfo->m_aMax[i].x = pFont->m_pFontInfo->m_aMax[chChar].x;
        m_pFontInfo->m_aMin[i].y = pFont->m_pFontInfo->m_aMin[chChar].y;
        m_pFontInfo->m_aMax[i].y = pFont->m_pFontInfo->m_aMax[chChar].y;
    }

    m_nIndex = s_LoadedFontList.m_count;
    s_LoadedFontList.Add(this);
}

CAurFont::~CAurFont()
{
    CAurTexture* pTexture = m_pTexture.m_pObject;
    m_pTexture = 0;
    AurTextureRelease(pTexture);
    m_pTexture = 0;

    if (m_nIndex >= 0) {
        int i;
        for (i = m_nIndex + 1; i < s_LoadedFontList.m_count; i++)
            s_LoadedFontList.m_pData[i]->m_nIndex--;

        s_LoadedFontList.DelIndex(m_nIndex);
    }
}

// Recognises one markup tag: `<fN>` selects s_LoadedFontList[N], `<cRGB>` sets a colour,
// `</f>` returns to the enclosing font (via a null *ppFont), `</c>` restores g_cSavedCol. Returns
// the width of the tag in characters, or 0 if this is not a tag.
int CAurFont::ProcessTextMarkup(char* pszText, CAurFont** ppFont, CStringColor& cColor)
{
    int nLength;

    cColor = g_cSavedCol;
    *ppFont = this;
    nLength = 0;

    switch (pszText[1]) {
    case '/':
        switch (pszText[2]) {
        case 'c':
            cColor = g_cSavedCol;
            nLength = 4;
            break;
        case 'f':
            *ppFont = 0;
            nLength = 4;
            break;
        }
        break;
    case 'c':
        cColor.r = static_cast<unsigned char>(pszText[2]) / 255.0f;
        cColor.g = static_cast<unsigned char>(pszText[3]) / 255.0f;
        cColor.b = static_cast<unsigned char>(pszText[4]) / 255.0f;
        cColor.a = 1.0f;
        nLength = 6;
        break;
    case 'f':
        *ppFont = s_LoadedFontList[static_cast<unsigned char>(pszText[2]) - '0'];
        nLength = 4;
        break;
    case '<':
        nLength = 1;
        break;
    }

    return nLength;
}

// Draws `nLength` characters at the current pen, six vertices per glyph into one shared GL pool.
// A `<f>` tag naming a different font flushes the batch and recurses into that font, whose return
// value is how much of the tail it consumed; `</f>` (a null font) ends this level and returns the
// index reached, which is where the outer text resumes. Returns nLength otherwise.
#if KOTOR1
int CAurFont::TextOut(char* pszText, int nLength)
#else
int CAurFont::TextOutA(char* pszText, int nLength)
#endif
{
    CAurFont* pFont;
    static uint32_l_t nPool = GLRender::RequestPool(static_cast<Aurora::AuroraBufferRequestType>(0),
                                                      static_cast<unsigned int>(g_nFontPoolVerts * 24), 0x42, 0x1011, &nPool);

    if (nLength * 6 > g_nFontPoolVerts) {
        GLRender::ResizePool(nPool, nLength * 6 * 24);
        g_nFontPoolVerts = nLength * 6;
    }

    float fY0 = m_pFontInfo->m_fBottom;
    float fY1 = m_pFontInfo->m_fTop;
    CStringColor cColor = g_cSavedCol;
    fY0 = fY1 - fY0;

    CAurFontVertex* pVerts = static_cast<CAurFontVertex*>(GLRender::LockPool(nPool, 0, 0, 1));

    unsigned int nColor = 0;
    int i;
    int64_t nVerts = 0;
    bool bColorDirty = true;
    for (i = 0; i < nLength; i++) {
        char* p = &pszText[i];
        unsigned char c = *p;
        if (c == '<') {
            int nSkip = ProcessTextMarkup(p, &pFont, cColor);
            bColorDirty = true;

            if (nSkip > 1) {
                int nNext = i + nSkip;
                if (pFont == this) {
                    i = nNext - 1;
                    continue;
                }
                GLRender::UnlockPool(nPool);
                GLRender::RenderObjectsVTC(static_cast<Aurora::AuroraPrimitiveTypes>(3), nPool, static_cast<int>(nVerts));
                if (pFont == 0)
                    return nNext;
                pVerts = static_cast<CAurFontVertex*>(GLRender::LockPool(nPool, 0, 0, 1));
                pFont->m_pTexture.m_pObject->Bind();
                nNext += pFont->TextOutA(&pszText[nNext], nLength - nNext);
                pVerts = static_cast<CAurFontVertex*>(GLRender::LockPool(nPool, 0, 0, 1));
                m_pTexture.m_pObject->Bind();
                nVerts = 0;
                i = nNext - 1;
                continue;
            }
        }

        CAurFontInfo* pInfo = m_pFontInfo;
        unsigned char g = c;
        if (g >= pInfo->m_aMax.m_count)
            g = static_cast<unsigned char>(pInfo->m_aMax.m_count - 1);
        if (g >= pInfo->m_aMin.m_count)
            g = static_cast<unsigned char>(pInfo->m_aMin.m_count - 1);

        float fX0 = pInfo->m_fSpacing + g_fPenX;
        float fX1 = fX0 + (pInfo->m_aMax[g].x - pInfo->m_aMin[g].x) * pInfo->m_fWidthScale;
        g_fPenX = fX1;

        if (bColorDirty) {
            unsigned int nR = static_cast<int>(cColor.r * 255.0f);
            unsigned int nG = static_cast<int>(cColor.g * 255.0f);
            unsigned int nB = static_cast<int>(cColor.b * 255.0f);
            unsigned int nA = static_cast<int>(cColor.a * 255.0f);
            nColor = nR | (nG << 8) | (nB << 16) | (nA << 24);
        }
        bColorDirty = false;

        // Positions and texture coordinates are written as plain floats (the image re-reads each
        // glyph's u / v after every vertex: a float store may alias the font's Vector tables).
        float* pQuad = reinterpret_cast<float*>(&pVerts[nVerts]);
        for (int k = 0; k < 6; k++)
            pVerts[nVerts + k].color = nColor;

        pQuad[4] = pInfo->m_aMin[g].x;  pQuad[5] = pInfo->m_aMax[g].y;
        pQuad[0] = fX0;  pQuad[1] = fY0;  pQuad[2] = 0.0f;
        pQuad[10] = pInfo->m_aMax[g].x; pQuad[11] = pInfo->m_aMax[g].y;
        pQuad[6] = fX1;  pQuad[7] = fY0;  pQuad[8] = 0.0f;
        pQuad[16] = pInfo->m_aMin[g].x; pQuad[17] = pInfo->m_aMin[g].y;
        pQuad[12] = fX0; pQuad[13] = fY1; pQuad[14] = 0.0f;
        pQuad[22] = pInfo->m_aMin[g].x; pQuad[23] = pInfo->m_aMin[g].y;
        pQuad[18] = fX0; pQuad[19] = fY1; pQuad[20] = 0.0f;
        pQuad[28] = pInfo->m_aMax[g].x; pQuad[29] = pInfo->m_aMax[g].y;
        pQuad[24] = fX1; pQuad[25] = fY0; pQuad[26] = 0.0f;
        pQuad[34] = pInfo->m_aMax[g].x; pQuad[35] = pInfo->m_aMin[g].y;
        pQuad[30] = fX1; pQuad[31] = fY1; pQuad[32] = 0.0f;
        nVerts += 6;
    }

    GLRender::UnlockPool(nPool);
    GLRender::RenderObjectsVTC(static_cast<Aurora::AuroraPrimitiveTypes>(3), nPool, static_cast<int>(nVerts));
    g_fPenX = 0.0f;
    return nLength;
}

// Measuring twin of TextOutA: how much of pItem's string fits inside fMaxWidth and how wide that
// prefix is. Understands the same markup (recursing into an `<f>` font, through the shared
// g_nParseIndex cursor); with bWrap set it backs the answer up to the last space instead of
// cutting mid-word.
void CAurFont::CalculateVisibleStringLengthAndWidth(CStringItem* pItem, float fMaxWidth, bool bWrap)
{
    CAurFontInfo* pInfo = m_pFontInfo;

    if (pItem->m_fTop < pInfo->m_fTop)
        pItem->m_fTop = pInfo->m_fTop;
    if (pItem->m_fBottom - pItem->m_fTop < pInfo->m_fBottom - pInfo->m_fTop)
        pItem->m_fBottom = pItem->m_fTop + pInfo->m_fBottom - pInfo->m_fTop;

    char* pszText = pItem->m_pszText;
    int nLength = static_cast<int>(strlen(pszText));
    pItem->m_fVisibleWidth = 0.0f;

    // A zero clip width means "no limit"; otherwise allow a hair of slack so a glyph that lands
    // exactly on the boundary still counts as fitting.
    float fLimit = fMaxWidth == 0.0f ? 1000000.0f : fMaxWidth + 1.0000001e-5f;

    int nLastSpace = 0;
    float fWidth = 0.0f;
    for (; g_nParseIndex < nLength; g_nParseIndex++) {
        char* p = &pszText[g_nParseIndex];
        unsigned char c = *p;
        if (c == '<') {
            CAurFont* pFont;
            CStringColor cColor;
            int nSkip = ProcessTextMarkup(p, &pFont, cColor);
            if (nSkip > 1) {
                g_nParseIndex += nSkip;
                if (pFont != this) {
                    if (pFont == 0)
                        return;
                    // The nested font is handed the already-adjusted limit, not the outer fMaxWidth, so
                    // every `<f>` level adds another epsilon of slack.
                    pFont->CalculateVisibleStringLengthAndWidth(pItem, fLimit, bWrap);
                    g_nParseIndex--;
                    continue;
                }
                g_nParseIndex--;
                continue;
            }
        }
        if (c == ' ')
            nLastSpace = g_nParseIndex;

        float fAdvance = fWidth + (m_pFontInfo->m_aMax[c].x - m_pFontInfo->m_aMin[c].x) * m_pFontInfo->m_fWidthScale;
        if (c == '\n' || fAdvance > fLimit) {
            pItem->m_nVisibleLength = g_nParseIndex;
            if (nLastSpace != 0 && bWrap && fAdvance > fLimit) {
                // Un-count everything since the last space so the line breaks on a word.
                for (int j = nLastSpace; j < g_nParseIndex; j++) {
                    unsigned char g = pszText[j];
                    if (g >= m_pFontInfo->m_aMax.m_count)
                        g = static_cast<unsigned char>(m_pFontInfo->m_aMax.m_count - 1);
                    if (g >= m_pFontInfo->m_aMin.m_count)
                        g = static_cast<unsigned char>(m_pFontInfo->m_aMin.m_count - 1);
                    pItem->m_fVisibleWidth -= m_pFontInfo->m_fWidthScale
                                            * (m_pFontInfo->m_aMax[g].x - m_pFontInfo->m_aMin[g].x);
                }
                pItem->m_nVisibleLength = nLastSpace;
            }
            g_nParseIndex = 0;
            return;
        }
        pItem->m_fVisibleWidth = fAdvance;
        fWidth = fAdvance + m_pFontInfo->m_fSpacing;
    }

    pItem->m_nVisibleLength = nLength;
    g_nParseIndex = 0;
}

// Snaps the caret to the character fX falls inside, recording the advance accumulated so far.
void CAurFont::UpdateCaret(CCaret* pCaret, char* pszText, float fX, bool bStopAtNewline)
{
    int i;
    int nLength = static_cast<int>(strlen(pszText));
    float fWidth = 0.0f;
    for (i = 0; i < nLength; i++) {
        unsigned char c = pszText[i];
        float fAdvance = (m_pFontInfo->m_aMax[c].x - m_pFontInfo->m_aMin[c].x)
                       * m_pFontInfo->m_fWidthScale;
        // Stop at the caret's own index, past the glyph's midpoint, or at a newline when not
        // stopping at newlines.
        if (fWidth + fAdvance * 0.5f > fX || i == pCaret->nColumn
                || (!bStopAtNewline && c == '\n')) {
            pCaret->nColumn = i;
            pCaret->m_fOffset = fWidth;
            return;
        }
        fWidth += fAdvance + m_pFontInfo->m_fSpacing;
    }
    pCaret->nColumn = nLength;
    pCaret->m_fOffset = fWidth;
}
