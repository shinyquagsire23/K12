// AURORA's on-screen text overlay, made of the bitmap console font, the timed message queue behind
// AurPrintf and AurPostString, and the trace/untrace console commands.
#include "k2stdint.h"
#include "port/aslpaths.h"
#include "port/aslglapi.h"
#if KOTOR1
#define K1_AURORA_LIST  // K1's AURORA library; List.h grows from 8
#endif
#include <stdio.h>

#include "aurfont.h"

#include "aurStringFont.h"
#include "aurtexman.h"
#include "aurstring.h"
#include "aurglcore.h"

#include "port/libcbase.h"
#include "port/libcstring.h"

extern float DeltaT;
extern bool g_bKeepHistory;
char* FuncInterp(char* pszExpr);
void countreset();
void SpitLetters(char* pszText);

int initialized;
#if KOTOR1
static bool s_bUseBitmapFont;
#endif
static StringGob* textureFont;
CStringColor g_cDefCol;
CStringColor g_cDefCol2;
List<PostedString*> posts;
List<TraceString*> TraceStrings;
int g_nCurrentPrintLine;
int g_nPrintfIndentChars;
int g_bEnableAurPrintf;
int g_bEnableAurPostString = 1;
bool g_bPrintfUseRightSide = true;

static int consoleFont = -1;

// Point the console at a named font, creating the shared StringGob on first use.
void SetConsoleFont(char* pszFont)
{
    if (!initialized)
        AurInitFont();

#if KOTOR1
    s_bUseBitmapFont = false;
#endif
    if (textureFont == 0)
        textureFont = new StringGob(1);

    consoleFont = textureFont->SetFont(pszFont);
#if KOTOR1
    if (consoleFont >= CAurFont::s_LoadedFontList.m_count)
        s_bUseBitmapFont = true;
#endif
}

#if !KOTOR1
// Compiles one display list per printable ASCII glyph out of the raster table.
inline void GLRender::SetUpTextFormat()
{
    ASLgl::glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    fontOffset = ASLgl::glGenLists(128);

    for (int i = 0; i < 95; i++) {
        ASLgl::glNewList(i + 32 + fontOffset, GL_COMPILE);
        ASLgl::glBitmap(8, 13, 0.0f, 2.0f, 10.0f, 0.0f, rasters[i]);
        ASLgl::glEndList();
    }
}
#endif

inline void GLRender::FreeTextFont()
{
    ASLgl::glDeleteLists(fontOffset, 128);
}

// Draw one line with the bitmap font in a 0..1 screen-space ortho projection.
inline void GLRender::PrintStringAtScreenPos(char* pszText, float fX, float fY)
{
    ASLgl::glPushAttrib(GL_TEXTURE_BIT | GL_DEPTH_BUFFER_BIT | GL_LIGHTING_BIT);
    ASLgl::glDisable(GL_TEXTURE_2D);
    ASLgl::glDisable(GL_LIGHTING);
    ASLgl::glDisable(GL_DEPTH_TEST);
    ASLgl::glMatrixMode(GL_PROJECTION);
    ASLgl::glPushMatrix();
    ASLgl::glLoadIdentity();
    ASLgl::glOrtho(0.0, 1.0, 0.0, 1.0, -1.0, 1.0);
    ASLgl::glRasterPos2f(fX, fY);
    SpitLetters(pszText);
    ASLgl::glRasterPos2f(0.0f, 0.0f);
    ASLgl::glPopMatrix();
    ASLgl::glMatrixMode(GL_MODELVIEW);
    ASLgl::glPopAttrib();
}

void AurInitFont()
{
#if KOTOR1  // K1: the console font is the texture font "fnt_console"; no bitmap display lists
    s_bUseBitmapFont = false;
    textureFont = new StringGob(1);
    consoleFont = textureFont->SetFont(const_cast<char*>("fnt_console"));
#else
    GLRender::SetUpTextFormat();
#endif
    initialized = 1;
}

void AurFreeFont()
{
    if (initialized) {
        initialized = 0;
        GLRender::FreeTextFont();
        delete textureFont;
        textureFont = 0;
    }
}

void PrintStringScreenPos(char* pszText, float fX, float fY)
{
    if (pszText == 0 || *pszText == 0)
        return;
    GLRender::PrintStringAtScreenPos(pszText, fX, fY);
}

// Draws the same line with the current texture font, in a centred hundredth-of-a-pixel ortho box.
// The two GL state changes at the top happen even for an empty string.
void PrintStringScreenPos_UseTextureFont(char* pszText, float fX, float fY)
{
    GLRender::Enable(Aurora::kCapBlend);
    GLRender::SetBlendFunc(Aurora::kBlendSrcAlpha, Aurora::kBlendInvSrcAlpha);

    if (pszText == 0 || *pszText == 0)
        return;

    int viewport[4];
    GLRender::GetViewPort(viewport);

    ASLgl::glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_LIGHTING_BIT);
    GLRender::Disable(Aurora::kCapDepthTest);
    GLRender::EnableColorMaterial();
    GLRender::SetMatrixMode(Aurora::kMatrixProjection);
    ASLgl::glPushMatrix();
    ASLgl::glLoadIdentity();

    ASLgl::glOrtho(static_cast<float>(-(viewport[2] / 2)) * 0.01f, (static_cast<float>(viewport[2] / 2)) * 0.01f,
                   static_cast<float>(-(viewport[3] / 2)) * 0.01f, (static_cast<float>(viewport[3] / 2)) * 0.01f, 0.0, 10.0);
    ASLgl::glTranslatef(fX * 0.01f, fY * 0.01f, 0.0f);

    CAurFont::s_LoadedFontList[consoleFont]->m_pTexture.m_pObject->Bind();
    CAurFont::s_LoadedFontList[consoleFont]->TextOutA(pszText, static_cast<int>(strlen(pszText)));

    ASLgl::glPopMatrix();
    GLRender::SetMatrixMode(Aurora::kMatrixModelView2);
    GLRender::Enable(Aurora::kCapDepthTest);
    GLRender::DisableColorMaterial();
    GLRender::Disable(Aurora::kCapBlend);
    ASLgl::glPopAttrib();
}

// A stub in the shipped K2 build. K1 has a real body: the grid is 7 by 10 pixels of the viewport, a
// negative column is right-aligned, and the font is the texture font unless SetConsoleFont fell
// back to the bitmap.
void AurPrintString(char* pszText, int nX, int nY)
{
#if !KOTOR1
    K2_UNUSED(pszText); K2_UNUSED(nX); K2_UNUSED(nY);
#endif
#if KOTOR1
    if (!g_bEnableAurPostString)
        return;

    int viewport[4];
    GLRender::GetViewPort(viewport);
    if (viewport[2] < 300 || viewport[3] < 100)
        return;

    int nRows = viewport[3] / 2 / 7;
    int nCols = viewport[2] / 10;
    if (nY >= nRows)
        nY = nRows - 1;
    if (nY < 0)
        nY += nRows;
    if (nY < 0)
        nY = 0;
    if (nX < 0)
        nX = static_cast<int>(nX + nCols - strlen(pszText) + 1);
    if (nX + static_cast<int>(strlen(pszText)) > nCols)
        nX = static_cast<int>(nCols - strlen(pszText));

    if (nX < 0)
        nX = 0;
    nY = nRows - nY - 1;
    GLRender::Disable(Aurora::kCapLighting);
    if (!initialized)
        AurInitFont();

    if (!s_bUseBitmapFont)
        PrintStringScreenPos_UseTextureFont(pszText, static_cast<float>(nX) / static_cast<float>(nCols) * static_cast<float>(viewport[2]) - static_cast<float>(viewport[2] / 2),
                                            static_cast<float>(nY) / static_cast<float>(nRows) * static_cast<float>(viewport[3]) - static_cast<float>(viewport[3] / 2));
    else
        PrintStringScreenPos(pszText, static_cast<float>(nX) / static_cast<float>(nCols), static_cast<float>(nY) / static_cast<float>(nRows));
    GLRender::Enable(Aurora::kCapLighting);
#endif
}

// Parses "r g b a r2 g2 b2 a2"; the second quad is the colour a timed message fades to. Fewer than
// five parsed fields means only one colour was given, so both ends get it.
void SetConsoleFontColor(char* pszColor)
{
    g_cDefCol.r = 1.0f;
    g_cDefCol.g = 1.0f;
    g_cDefCol.b = 1.0f;
    g_cDefCol.a = 1.0f;
    g_cDefCol2.r = 1.0f;
    g_cDefCol2.g = 1.0f;
    g_cDefCol2.b = 1.0f;
    g_cDefCol2.a = 1.0f;

    if (sscanf(pszColor, "%f %f %f %f %f %f %f %f",
               &g_cDefCol.r, &g_cDefCol.g, &g_cDefCol.b, &g_cDefCol.a,
               &g_cDefCol2.r, &g_cDefCol2.g, &g_cDefCol2.b, &g_cDefCol2.a) <= 4)
        g_cDefCol2 = g_cDefCol;
}

// Queues one message. Any message already queued on the same row whose column span overlaps this
// one is dropped first, so a per-frame AurPrintf does not stack up.
PostedString::PostedString(char* pszText, int nX, int nY, float fTime)
{
    __strcpy_chk(m_szText, pszText, sizeof(m_szText));
    m_fTotalTime = fTime;
    m_fTimeLeft = fTime;
    m_nX = nX;
    m_nY = nY;
    int64_t i = posts.m_count;
    m_nLength = static_cast<int>(strlen(pszText));

    for (; i != 0; ) {
        i--;
        PostedString* pOld = posts.m_pData[i];
        if (((pOld->m_nX <= m_nX && pOld->m_nX + pOld->m_nLength >= m_nX) ||
             (m_nX <= pOld->m_nX && m_nX + m_nLength >= pOld->m_nX)) &&
            pOld->m_nY == m_nY) {
            pOld->~PostedString();
            operator delete(pOld);
        }
    }

    posts.Add(this);

    m_fStartRed = g_cDefCol.r;
    m_fStartGreen = g_cDefCol.g;
    m_fStartBlue = g_cDefCol.b;
    m_fStartAlpha = g_cDefCol.a;
    m_fEndRed = g_cDefCol2.r;
    m_fEndGreen = g_cDefCol2.g;
    m_fEndBlue = g_cDefCol2.b;
    m_fEndAlpha = g_cDefCol2.a;
}

PostedString::~PostedString()
{
    posts.Remove(this);
}

// Draws this message in its current colour and ages it by a frame; a message with a finite lifetime
// deletes itself once it runs out.
void PostedString::Post()
{
    float fFade = 0.0f;
    if (m_fTotalTime > 0.0f)
        fFade = (m_fTotalTime - m_fTimeLeft) / m_fTotalTime;

    ASLgl::glColor4f(m_fStartRed * (1.0f - fFade) + fFade * m_fEndRed,
                     (1.0f - fFade) * m_fStartGreen + fFade * m_fEndGreen,
                     (1.0f - fFade) * m_fStartBlue + fFade * m_fEndBlue,
                     (1.0f - fFade) * m_fStartAlpha + fFade * m_fEndAlpha);

    // Saved around the draw below, which publishes the faded colour through g_cSavedCol.
    CStringColor cSaved = g_cSavedCol;
    g_cSavedCol.r = m_fStartRed * (1.0f - fFade) + m_fEndRed * fFade;
    g_cSavedCol.g = m_fStartGreen * (1.0f - fFade) + m_fEndGreen * fFade;
    g_cSavedCol.b = m_fStartBlue * (1.0f - fFade) + m_fEndBlue * fFade;
    g_cSavedCol.a = m_fStartAlpha * (1.0f - fFade) + m_fEndAlpha * fFade;
    AurPrintString(m_szText, m_nX, m_nY);
    g_cSavedCol = cSaved;

    m_fTimeLeft -= DeltaT;
    if (m_fTotalTime > 0.0f && m_fTimeLeft < 0.0f)
        delete this;
}

void AurStringsFree()
{
    for (int64_t i = posts.m_count; i != 0; ) {
        i--;
        delete posts.m_pData[i];
    }
}

TraceString::TraceString(char* pszText)
{
    char* pszDest = m_szText;
    strcpy(pszDest, pszText);
    TraceStrings.Add(this);
}

TraceString::~TraceString()
{
    TraceStrings.Remove(this);
}

// Re-posts every watched expression, one row per entry, counting upwards from row -1. History is
// suppressed for the duration so the posts do not accumulate in the scrollback.
void PostTraceStrings()
{
    bool bWasKeepingHistory = g_bKeepHistory;
    g_bKeepHistory = false;

    for (int64_t i = 0; i < TraceStrings.m_count; i++) {
        char szLine[512];
        TraceString* pTrace = TraceStrings.m_pData[i];
        sprintf(szLine, "%s: %s", pTrace->m_szText, FuncInterp(pTrace->m_szText));
#if !KOTOR1  // K1 formats the line and never posts it
        AurPostString(szLine, 0, -1 - static_cast<int>(i), 0.0f);
#endif
    }

    g_bKeepHistory = bWasKeepingHistory;
}

void AurPostString(char* pszText, int nX, int nY, float fTime)
{
#if KOTOR1
    K2_UNUSED(pszText); K2_UNUSED(nX); K2_UNUSED(nY); K2_UNUSED(fTime);
#endif
#if !KOTOR1  // K1: an empty body
    new PostedString(pszText, nX, nY, fTime);
#endif
}

// The `trace` console command starts watching an expression, unless it already is.
char* trace(char* pszExpr)
{
    for (int64_t i = 0; i < TraceStrings.m_count; i++)
        if (strcmp(TraceStrings.m_pData[i]->m_szText, pszExpr) == 0)
            return const_cast<char*>("already being traced");

    TraceString* pTrace = new TraceString(pszExpr);
    return pTrace->m_szText;
}

// The `untrace` console command drops every watched expression prefixed by the argument, or all of
// them when the argument is empty.
char* untrace(char* pszExpr)
{
    static char szResult[256];

    int nDeleted = 0;
    int i = TraceStrings.m_count;
    while (i-- != 0) {
        TraceString* pTrace = TraceStrings.m_pData[i];
        if (pszExpr != 0 && *pszExpr != 0 &&
            strncmp(pTrace->m_szText, pszExpr, strlen(pszExpr)) != 0)
            continue;
        delete pTrace;
        nDeleted++;
    }

    sprintf(szResult, "deleted %d trace commands", nDeleted);
    return szResult;
}

void AurRenderStrings()
{
    PostTraceStrings();
    ASLgl::glLoadIdentity();

    for (int64_t i = posts.m_count - 1; i != -1; i--)
        posts.m_pData[i]->Post();

#if !KOTOR1
    countreset();
#endif
}

// printf into the message queue, cycling through 40 rows. Right-aligned mode indents from column
// 80 by the formatted length instead of from the left margin.
void AurPrintf(const char* pszFormat, ...)
{
    if (!g_bEnableAurPrintf)
        return;

    char szLine[512];
    __builtin_va_list ap;
    __builtin_va_start(ap, pszFormat);
    vsprintf(szLine, pszFormat, ap);
    __builtin_va_end(ap);
#if KOTOR1  // K1 formats the line and never queues it
}
#else

    PostedString* pPost = new PostedString(
        szLine,
        static_cast<int>(g_bPrintfUseRightSide
                             ? 80 - (__strlen_chk(szLine, sizeof(szLine)) + g_nPrintfIndentChars)
                             : g_nPrintfIndentChars),
        g_nCurrentPrintLine = (g_nCurrentPrintLine + 1) % 40,
        10.0f);

    pPost->m_fStartRed = 0.92f;
    pPost->m_fStartGreen = 0.91f;
    pPost->m_fStartBlue = 0.90f;
    pPost->m_fStartAlpha = 0.75f;
    pPost->m_fEndRed = 0.35f;
    pPost->m_fEndGreen = 0.30f;
    pPost->m_fEndBlue = 0.40f;
    pPost->m_fEndAlpha = 0.30f;
}
#endif
