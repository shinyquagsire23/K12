#include "k2stdint.h"
#include "port/sdlapi.h"
#define CSWGUIPAZAAKCARD_CTOR_DECLARED_ONLY 1
#define CSWGUITUTORIAL_CTOR_DECLARED_ONLY 1
#include "swguipazaak.h"
#if KOTOR1  // K1: FlashArrow's one-element growth inlines Allocate
#define CEXO_ARRAYLIST_KEEP_ADDUNIQUE_OUT_OF_LINE
#include "CExoArrayListImpl.h"
#endif

#include "guiingame.h"
#include "swgui.h"
#include "swguicontrol.h"
#include "swguiingame.h"
#include "swguidrawable.h"
#include "swpazaak.h"
#include <stdlib.h>
#include "exostring.h"
#include "exoresman.h"
#include "appmanager.h"
#include "Achievements.h"
#include "clientexoapp.h"
#include "serverexoapp.h"
#include "nwscreature.h"
#include "nwscreaturestats.h"
#include "nwtlktable.h"
#include "exosound.h"
#include "partytables.h"
#include "swparty.h"
#include "nwccreature.h"
#include "exolocstringinternal.h"
#include "soundprioritygroup.h"
#ifdef K2_UI_XBOX
#include <new>
#endif
extern CExoSound* g_pExoSound;
#if KOTOR1
bool IosIsIphone(int& nScreenWidth, int& nScreenHeight);
void IosAddButtonIcon(CSWGuiButton* pButton, char nIcon);
#endif
#include "port/libcbase.h"
#include "port/libcmath.h"
#include "port/k2qolapi.h"
#include "exoinput.h"
#include "strref.h"

#if KOTOR1 && !defined(K2_UI_TOUCH)
// The side panels beside the 4:3 table are the phone data's art (and_paz*); a PC install has none,
// and an image with no texture draws as a white sheet, so it is tinted black there.
static Vector K1PazaakSideColor(const char* pszName)
{
    CResRef res(pszName);
    bool bExists = g_pExoResMan->Exists(res, 3, static_cast<unsigned int*>(0)) ||
                   g_pExoResMan->Exists(res, 3007, static_cast<unsigned int*>(0));
    return bExists ? Vector(1.0f, 1.0f, 1.0f) : Vector(0.0f, 0.0f, 0.0f);
}
#endif

// The "this tutorial page was shown" bits of m_anTutorialState[0].
enum PazaakTutorialShown {
    TUTORIAL_SHOWN_FLIP = 0x01,
    TUTORIAL_SHOWN_FIRST_DRAW = 0x02,
    TUTORIAL_SHOWN_OPPONENT_RULES = 0x04,
    TUTORIAL_SHOWN_INTRO = 0x08,
    TUTORIAL_SHOWN_EXACTLY_20 = 0x10,
    TUTORIAL_SHOWN_CHANGE = 0x20,
};

enum { PAZAAK_WINNING_TOTAL = 20 };

int g_bPazaakShowNPCSideDeck;

// Formatter shared by both Pazaak panels' layout binds.

#if defined(K2_NO_FORTIFY)
#define FormatInto(pszBuf, nSize, ...) sprintf(pszBuf, __VA_ARGS__)
#else
static void FormatInto(char* pBuf, uint64_t nLen, const char* pszFmt, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, pszFmt);
    // The va_list is passed by value: `&args` is not an equivalent spelling and aborts on Darwin,
    // where va_list is a plain pointer rather than a by-reference array object.
    __vsprintf_chk(pBuf, 0, nLen, pszFmt, args);
    __builtin_va_end(args);
}
#endif

// Control accessors.
static inline void SetIgnoreMouse(CSWGuiControl& control, int bIgnoreMouse) { control.m_tail.bIgnoreMouse = bIgnoreMouse; }
static inline void SetControlId(CSWGuiControl& control, int nControlId) { control.m_tail.nControlId = nControlId; }
#if KOTOR1
static inline void SetFillStyle(CSWGuiButton& button, int nFillStyle) { button.m_border.m_params.m_flags.nFillStyle = nFillStyle; }
static inline CSWGuiExtent& GetExtent(CSWGuiControl& control) { return control.m_extent; }
#endif

// Control-name templates, of which only the digit slot is rewritten in place; the trailing spaces
// are layout-table padding.
namespace {
const char s_achBtnPlr[16]    = "BTN_PLRx       ";
const char s_achLblPlr[16]    = "LBL_PLRx       ";
const char s_achBtnNpc[16]    = "BTN_NPCx       ";
const char s_achLblNpc[16]    = "LBL_NPCx       ";
const char s_achBtnPlrSD[16]  = "BTN_PLRSIDEx   ";
const char s_achLblPlrSD[16]  = "LBL_PLRSIDEx   ";
const char s_achBtnNpcSD[16]  = "BTN_NPCSIDEx   ";
const char s_achLblNpcSD[16]  = "LBL_NPCSIDEx   ";
const char s_achBtnFlip[16]   = "BTN_FLIPx      ";
#if !KOTOR1 && !defined(K2_UI_XBOX)
const char s_achBtnChange[16] = "BTN_CHANGEx    ";
#endif
}  // namespace


CSWGuiPazaakGame::~CSWGuiPazaakGame() {
    if (m_pPazaak) {
        delete m_pPazaak;
        m_pPazaak = 0;
    }
}

void CSWGuiPazaakGame::HandleHandCardDoubleClick(CSWGuiControl* pControl) {
    if (pControl && m_nGameState == GAME_STATE_PLAYER_PLAY)
        HandlePlayHandCard(pControl->m_tail.nControlId);
}

void CSWGuiPazaakGame::HandleXButton(CSWGuiControl* pControl) {
#ifdef K2_UI_XBOX
    // Console: the PC body entered the "pick a hand card" mode of the flip/change button row;
    // the console table has no such row, so this is the touch entry for the legend captions that
    // act on a hand card, and it acts on the side card Draw last saw focused.
    if (!pControl)
        return;
    const int n = m_actbtn2.m_tail.nControlId;
    if (n < 0 || n > 3)
        return;
    CSWGuiControl* pSaved = m_pActiveControl;
    m_pActiveControl = &m_aPlrHand[n];
    if (pControl == &m_actbtn2)
        HandlePlayHandCard(n);
    else if (pControl == &m_actbtn3)
        HandleFlipHandCard();
    else if (pControl == &m_aCardButtonsB[3])
        HandleChangeHandCard();
    if (m_pActiveControl == &m_aPlrHand[n])
        m_pActiveControl = pSaved;
#else
    if (!pControl || pControl->m_tail.nCurrentEventArg) {
        m_nHandPickMode = 1;
        SetHandEnabled(1);
    }
#endif
}

void CSWGuiPazaakGame::HandleBlackButton(CSWGuiControl* pControl) {
    if (!pControl || pControl->m_tail.nCurrentEventArg) {
        m_nHandPickMode = 2;
        SetHandEnabled(1);
    }
}

void CSWGuiPazaakGame::HandleHandcardAction(CSWGuiControl* pControl) {
    HandlePlayHandCard(pControl->m_tail.nControlId);
    m_nHandPickMode = 0;
    SetHandEnabled(0);
}

#if !KOTOR1
void CSWGuiPazaakGame::HandleTutorialStand() {
    if (!m_pPazaak->m_player.m_bStanding &&
        (m_nGameState == GAME_STATE_PLAYER_PLAY || m_nGameState == GAME_STATE_PLAYER_PLAYED_CARD)) {
        m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
        m_pPazaak->m_player.m_bStanding = 1;
        m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
        m_fSequenceDelay     = 0.4f;
        RefreshDisplay();
    }
}
#endif

// The tutorial bubble's OK callback. The action depends on the page the bubble was showing when
// it closed: the intro pages chain into the next explain-a-rule page, the stand and side-deck pages
// perform that action, and the end-of-game pages walk the dialog chain and tear the match down.
// With m_bAccepted clear only the paired end-of-game strrefs latch GAME_STATE_END_MATCH.
void CSWGuiPazaakGame::HandleTutorialClose(CSWGuiControl* pControl) {
    K2_UNUSED(pControl);
    uint64_t nHelp = 0;
    if (m_tutorial.m_nCurrentHelp < m_tutorial.m_helpText.m_count)
        nHelp = m_tutorial.m_helpText.m_pData[m_tutorial.m_nCurrentHelp];
    if (m_tutorial.m_bAccepted) {
        switch (nHelp) {
        case STRREF_TUT_FIRST_DRAW: {
            const uint64_t anEndRefs[5] = {STRREF_TUT_HAND, STRREF_TUT_PLAY_HAND_CARD, STRREF_TUT_NEGATIVE_CARD_TIP, STRREF_TUT_FLIP_CARDS, STRREF_TUT_DECLARE_SIGN};
            m_tutorial.ShowMultipleHelp(anEndRefs, 5);
            m_tutorial.PlaceAbove(&m_aPlrHand[0]);
            break;
        }
        case STRREF_TUT_NEGATIVE_CARD_TIP:
        case STRREF_TUT_DECLARE_SIGN: {
            const uint64_t anDeckRefs[3] = {STRREF_TUT_TURN_OVER, STRREF_TUT_STAND, STRREF_TUT_CHOOSE_ACTION};
            m_tutorial.ShowMultipleHelp(anDeckRefs, 3);
            m_tutorial.PlaceAbove(&m_actbtn0);
            break;
        }
        case STRREF_TUT_STAND_CONFIRM:
            m_pPazaak->m_player.m_bStanding = 1;
            m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
            m_fSequenceDelay     = 0.4f;
            RefreshDisplay();
            break;
        case STRREF_TUT_END_TURN:
            m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
            m_fSequenceDelay     = 0.4f;
            RefreshDisplay();
            break;
        case STRREF_TUT_ONE_HAND_CARD:
            m_pPazaak->UsePlayerSidedeckCard(m_anTutorialState[1]);
            m_anTutorialState[1] = -1;
            g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[2]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            m_nGameState = GAME_STATE_PLAYER_PLAYED_CARD;
            RefreshDisplay();
            ReconnectSidedeckButtons();
            break;
        case STRREF_TUT_MATCH_OVER: {
#if KOTOR1
            // K1: no panel chain, just state 4.
            SetToBeDeleted(0);
            g_pAppManager->m_pClientExoApp->EndPazaakGame(
                m_pPazaak->m_player.m_nRoundsWon > m_pPazaak->m_opponent.m_nRoundsWon, m_pPazaak->m_nWager, 0,
                m_pPazaak->m_oidOpponent);
#else
            SetToBeDeleted(0);
            int bPlayerAhead = m_pPazaak->m_player.m_nRoundsWon > m_pPazaak->m_opponent.m_nRoundsWon;
            g_pAppManager->m_pClientExoApp->EndPazaakGame(bPlayerAhead, m_pPazaak->m_nWager, 0,
                                                         m_pPazaak->m_oidOpponent);
#endif
            break;
        }
        }
    } else if ((nHelp & ~1UL) == STRREF_TUT_MATCH_RULES) {
        m_nGameState = GAME_STATE_END_MATCH;
    }
}

void CSWGuiPazaakGame::HandleEndDialog(CSWGuiControl* pControl) {
    K2_UNUSED(pControl);
    if (m_pPazaak->m_player.m_nRoundsWon > 2 || m_pPazaak->m_opponent.m_nRoundsWon >= 3) {
        m_tutorial.ShowHelp(STRREF_TUT_MATCH_OVER, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
        m_nGameState = GAME_STATE_END_MATCH;
    } else {
        m_tutorial.ShowHelp(STRREF_TUT_MATCH_RULES, static_cast<unsigned>(-1), STRREF_QUIT_TUTORIAL);
        m_nGameState = GAME_STATE_NEXT_SET;
    }
}

void CSWGuiPazaakGame::Draw(float f) {
#ifdef K2_UI_XBOX
    // Console: remember the last focused side card for the touch captions (HandleXButton).
    for (int n = 0; n < 4; n++)
        if (m_pActiveControl == &m_aPlrHand[n])
            m_actbtn2.m_tail.nControlId = n;
#endif
#if KOTOR1  // K1: the side panels are drawn first, in a window-sized viewport
    AurGUIStartLayer();
    if (AurGUISetupViewport(0, 0, g_SDL_mode.w, g_SDL_mode.h, Vector(0.09f, 0.082f, 0.125f), false, 1.0f)) {
        m_imgSideLeft.Draw(f);
        m_imgSideRight.Draw(f);
        AurGUICloseViewport();
    }
    AurGUIStopLayer();
#endif
    if (m_fSequenceDelay >= 0.0f) {
        m_fSequenceDelay -= f;
        if (m_fSequenceDelay < 0.0f)
            RefreshDisplay();
    } else {
        while (m_pGuiManager->IsOnTop(this) && DoGameSequence()) {
        }
    }
    CSWGuiPanel::Draw(f);
}

void CSWGuiPazaakGame::HandleQuitDialog(CSWGuiControl* pControl) {
    K2_UNUSED(pControl);
    if (g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox->m_bAccepted) {
        SetToBeDeleted(0);
        g_pAppManager->m_pClientExoApp->EndPazaakGame(0, m_pPazaak->m_nWager, 0,
                                                      m_pPazaak->m_oidOpponent);
    }
}

#if !KOTOR1
void CSWGuiPazaakGame::HandleForfeitButton(CSWGuiControl* pControl) {
    K2_UNUSED(pControl);
    m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
    CSWGuiMessageBox* pBox = g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox;
    pBox->SetAllowCancel(1);
    pBox->SetCallback(this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleQuitDialog), 0);
    pBox->SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
    pBox->SetMessage(STRREF_CONFIRM_FORFEIT);
    m_pGuiManager->AddPanel(pBox, 1, 1);
}
#endif

void CSWGuiPazaakGame::StartNewGame() {
    m_pPazaak->ClearGameBoard();
    m_nGameState = GAME_STATE_START_SET;
    RefreshDisplay();
    int nFlags = m_anTutorialState[0];
    m_anTutorialState[0] = nFlags & ~TUTORIAL_SHOWN_EXACTLY_20;
    if (!(nFlags & TUTORIAL_SHOWN_INTRO)) {
        m_anTutorialState[0] |= TUTORIAL_SHOWN_INTRO;
        const uint64_t anHelpStrRefs[] = {STRREF_TUT_OBJECT, STRREF_TUT_BUST};
        m_tutorial.ShowMultipleHelp(anHelpStrRefs, 2);
    }
    m_nHandPickMode = 0;
#if KOTOR1
    // K1: the hand starts disabled and focus goes to the End Turn button (xbox: to the hand,
    // SetHandEnabled).
    SetHandEnabled(0);
#ifndef K1_UI_XBOX
    SetActiveControl(&m_actbtn0, 0);
#endif
#else
    SetHandEnabled(1);
#endif
}

// Rebuilds the hand row's navigation links after a board change: the up/down links are cleared,
// the held cards are ringed left/right, the row ends link to the action buttons, and a live card
// takes focus when the focused slot was emptied while a dialog choice is pending.
void CSWGuiPazaakGame::ReconnectSidedeckButtons() {
    int nSel = -1;
    for (int i = 3; i >= 0; i--) {
        m_aPlrHand[i].SetMoveToControl(0, 0);
#ifdef K2_UI_XBOX
        // Console: no flip/change button row and no End Turn or Stand buttons to link to, so the
        // d-pad only walks the live side cards, left and right (the ring below).
        m_aPlrHand[i].SetMoveToControl(1, 0);
#endif
        m_aPlrHand[i].SetMoveToControl(2, 0);
#ifdef K2_UI_XBOX
        m_aPlrHand[i].SetMoveToControl(3, 0);
        m_aPlrHand[i].m_tail.bFocusOnHover = 1;
        m_aPlrHand[i].m_bEnabled        = 1;
#endif
        CPazaakCard cCard = m_aPlrHand[i].GetCard();
        if (cCard.m_nCardType >= 0)
            nSel = i;
    }
    int bFocus = 0;
    int i = 3;
    while (i >= 0) {
        CPazaakCard cCard = m_aPlrHand[i].m_card;
        if (cCard.m_nCardType < 0) {
            if (m_pActiveControl == &m_aPlrHand[i])
                bFocus = 1;
        } else {
            if (nSel >= 0) {
                m_aPlrHand[i].SetMoveToControl(3, &m_aPlrHand[nSel]);
                m_aPlrHand[nSel].SetMoveToControl(1, &m_aPlrHand[i]);
            }
            nSel = i;
        }
        i--;
    }
#ifdef K2_UI_XBOX
    // With no buttons a played, now empty, focused slot always hands focus to the nearest live
    // card.
    if (bFocus != 0 || m_pActiveControl == 0)
#elif defined(K1_UI_XBOX)
    if (bFocus != 0)   // xbox: the focus stays on the hand (SetHandEnabled)
#else
    if (bFocus != 0 && m_nHandPickMode != 0)
#endif
    {
        if (nSel >= 0)
            SetActiveControl(&m_aPlrHand[nSel], 0);
        else
            SetActiveControl(0, 0);
    }
#ifndef K2_UI_XBOX
#if KOTOR1  // K1: no left/right links between the hand cards
    for (int i = 0; i < 4; i++) {
        m_aPlrHand[i].m_tail.bFocusOnHover = 1;
        m_aPlrHand[i].m_bEnabled        = 1;
        m_aCardButtonsA[i].SetMoveToControl(0, &m_aPlrHand[i]);
        m_aPlrHand[i].SetMoveToControl(2, &m_aCardButtonsA[i]);
#ifndef K1_UI_XBOX  // xbox: End Turn / Stand are X / Y; the d-pad keeps to the ring above
        if (i == 0) {
            m_aCardButtonsA[i].SetMoveToControl(1, &m_actbtn1);
            m_aPlrHand[i].SetMoveToControl(1, &m_actbtn1);
            m_actbtn1.SetMoveToControl(3, &m_aPlrHand[i]);
            m_actbtn1.SetMoveToControl(3, &m_aPlrHand[i]);
        } else if (i == 3) {
            m_aCardButtonsA[i].SetMoveToControl(3, &m_actbtn0);
            m_aPlrHand[i].SetMoveToControl(3, &m_actbtn0);
            m_actbtn0.SetMoveToControl(1, &m_aPlrHand[i]);
            m_actbtn0.SetMoveToControl(1, &m_aPlrHand[i]);
        }
#endif
    }
#else
    for (int i = 0; i < 4; i++) {
        CSWGuiPazaakCard* pCard = &m_aPlrHand[i];
        CSWGuiButton* pBtn = &m_aCardButtonsA[i];
        CSWGuiPazaakCard* pPrev = (i > 0) ? &m_aPlrHand[i - 1] : 0;
        CSWGuiPazaakCard* pNext = (i < 3) ? &m_aPlrHand[i + 1] : 0;
        pCard->m_tail.bFocusOnHover = 1;
        pCard->m_bEnabled = 1;
        pBtn->SetMoveToControl(0, pCard);
        pCard->SetMoveToControl(2, pBtn);
        if (i == 0) {
            m_aCardButtonsA[i].SetMoveToControl(1, &m_actbtn1);
            m_aPlrHand[i].SetMoveToControl(1, &m_actbtn1);
            m_actbtn1.SetMoveToControl(3, &m_aPlrHand[i]);
            m_actbtn1.SetMoveToControl(3, &m_aPlrHand[i]);
        } else if (i == 3) {
            m_aCardButtonsA[i].SetMoveToControl(3, &m_actbtn0);
            m_aPlrHand[i].SetMoveToControl(3, &m_actbtn0);
            m_actbtn0.SetMoveToControl(1, &m_aPlrHand[i]);
            m_actbtn0.SetMoveToControl(1, &m_aPlrHand[i]);
        }
        if (pPrev != 0)
            m_aPlrHand[i].SetMoveToControl(1, pPrev);
        if (pNext != 0)
            m_aPlrHand[i].SetMoveToControl(3, pNext);
    }
#endif
#endif
}

#if !KOTOR1
void CSWGuiPazaakGame::HandleChangeHandCard() {
    CSWGuiControl* pActive = m_pActiveControl;
    if (pActive) {
        int n = pActive->m_tail.nControlId;
        if (n >= 0 && n <= 3 && pActive == &m_aPlrHand[n]) {
            CPazaakCard* pCard = &m_pPazaak->m_player.m_hand[n];
            if (pCard->m_nCardType == PAZAAK_CARD_PLUS_MINUS_1_2) {
                pCard->m_nValue = static_cast<unsigned int>(pCard->m_nValue) < 2 ? 2 : 1;
                m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
                RefreshDisplay();
            }
        }
    }
}
#endif

#if !KOTOR1
void CSWGuiPazaakGame::HandleChangeButtons(CSWGuiControl* pControl) {
    CSWGuiControl* pSaved = m_pActiveControl;
    m_pActiveControl = &m_aPlrHand[pControl->m_tail.nControlId];
    HandleChangeHandCard();
    m_pActiveControl = pSaved;
}
#endif

#if !KOTOR1  // K2 only
// Routes the help bubble's A-press to one of the table's tutorial actions, keyed on the OK button's
// current strref, i.e. the page's own label.
void CSWGuiTutorial::HandlePazaakTutorialDismissButton()
{
    if (m_pPazaakGame == 0 || m_bEnabled == 0)
        return;

    if (m_btnOk.m_text.m_params.m_nStrRef == STRREF_END_TURN)
        m_pPazaakGame->HandleTutorialContinue();
    else if (m_btnOk.m_text.m_params.m_nStrRef == STRREF_PLAY_CARD)
        m_pPazaakGame->HandleTutorialPlayHandCard();
    else if (m_btnOk.m_text.m_params.m_nStrRef == STRREF_STAND)
        m_pPazaakGame->HandleTutorialStand();
}
#endif

#if !KOTOR1
void CSWGuiPazaakGame::HandleTutorialContinue() {
    if (!m_pPazaak->m_player.m_bStanding &&
        (m_nGameState == GAME_STATE_PLAYER_PLAY || m_nGameState == GAME_STATE_PLAYER_PLAYED_CARD) && m_nHandPickMode == 0) {
        m_actbtn0.m_fFlashTimer  = 0.8f;
        m_actbtn0.m_labelPos = CGuiInGame::COLOR_CYAN;
        m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
        m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
        m_fSequenceDelay    = 0.4f;
        RefreshDisplay();
    }
}
#endif

void CSWGuiPazaakGame::HandleStand(CSWGuiControl* pControl) {
    if ((!pControl || pControl->m_tail.nCurrentEventArg) &&
        !m_pPazaak->m_player.m_bStanding &&
        (m_nGameState == GAME_STATE_PLAYER_PLAY || m_nGameState == GAME_STATE_PLAYER_PLAYED_CARD)) {
#if KOTOR1  // K1: the Stand caption flashes cyan
        m_actbtn1.m_fFlashTimer = 0.8f;
        m_actbtn1.m_labelPos = CGuiInGame::COLOR_CYAN;
#endif
        m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
        if (m_tutorial.m_bEnabled != 0 && m_pPazaak->m_player.GetTotal() <= 13)
            m_tutorial.ShowHelp(STRREF_TUT_STAND_CONFIRM, STRREF_STAND, STRREF_PAZAAK_CANCEL);
        else {
            m_pPazaak->m_player.m_bStanding = 1;
            m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
            m_fSequenceDelay     = 0.4f;
            RefreshDisplay();
        }
    }
}

void CSWGuiPazaakGame::HandleHandCardRightClick(CSWGuiControl* pControl) {
    if (pControl) {
        CSWGuiControl* pSaved = m_pActiveControl;
        m_pActiveControl = pControl;
        HandleFlipHandCard();
        m_pActiveControl = pSaved;
    }
}

void CSWGuiPazaakGame::HandleFlipHandCard() {
    CSWGuiControl* pActive = m_pActiveControl;
    if (pActive) {
        int n = pActive->m_tail.nControlId;
        if (n >= 0 && n <= 3 && pActive == &m_aPlrHand[n] &&
            m_pPazaak->m_player.m_hand[n].m_nCardType >= PAZAAK_CARD_PLUS_MINUS_1 &&
#if KOTOR1  // K1: only the six flippable cards flip
            m_pPazaak->m_player.m_hand[n].m_nCardType < PAZAAK_CARD_MAIN_1) {
#else
            (m_pPazaak->m_player.m_hand[n].m_nCardType < PAZAAK_CARD_TIEBREAKER ||
             m_pPazaak->m_player.m_hand[n].m_nCardType == PAZAAK_CARD_TIEBREAKER ||
             m_pPazaak->m_player.m_hand[n].m_nCardType == PAZAAK_CARD_PLUS_MINUS_1_2)) {
#endif
            m_actbtn3.m_fFlashTimer = 0.8f;
            m_actbtn3.m_labelPos = CGuiInGame::COLOR_CYAN;
            m_pPazaak->m_player.m_hand[n].m_bIsNegative =
                m_pPazaak->m_player.m_hand[n].m_bIsNegative == 0;
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            RefreshDisplay();
        }
    }
}

void CSWGuiPazaakGame::HandleFlipButtons(CSWGuiControl* pControl) {
    CSWGuiControl* pSaved = m_pActiveControl;
    m_pActiveControl = &m_aPlrHand[pControl->m_tail.nControlId];
    HandleFlipHandCard();
    m_pActiveControl = pSaved;
}

void CSWGuiPazaakGame::HandleContinue(CSWGuiControl* pControl) {
    if ((!pControl || pControl->m_tail.nCurrentEventArg) &&
        !m_pPazaak->m_player.m_bStanding &&
        (m_nGameState == GAME_STATE_PLAYER_PLAY || m_nGameState == GAME_STATE_PLAYER_PLAYED_CARD) && m_nHandPickMode == 0) {
        m_actbtn0.m_fFlashTimer = 0.8f;
        m_actbtn0.m_labelPos = CGuiInGame::COLOR_CYAN;
        m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
        if (m_tutorial.m_bEnabled != 0 && m_pPazaak->m_player.GetTotal() >= 16) {
            m_tutorial.ShowHelp(STRREF_TUT_END_TURN, STRREF_END_TURN, STRREF_PAZAAK_CANCEL);
            return;
        }
        m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
        m_fSequenceDelay     = 0.4f;
        RefreshDisplay();
    }
}

// Enables or disables the four hand-action buttons. Empty main-deck slots lose their selectable
// flag, and a disabled button's label drops to the disabled tint.
void CSWGuiPazaakGame::SetHandEnabled(int bEnabled) {
#if KOTOR1  // K1: the focus moves to End Turn, or to the first live hand card
    int nFocus = -1;
    int i;
    for (i = 3; i >= 0; i--) {
        CPazaakCard cCard = m_aPlrHand[i].GetCard();
        if (cCard.m_nCardType >= 0) {
            nFocus = i;
        } else {
            m_aPlrHand[i].m_bEnabled = 0;
        }
    }
    int bDisabled = (bEnabled == 0);
    m_actbtn0.CSWGuiActivatedButton::SetEnabled(bDisabled);
    m_actbtn1.CSWGuiActivatedButton::SetEnabled(bDisabled);
    m_actbtn2.CSWGuiActivatedButton::SetEnabled(bDisabled);
    m_actbtn3.CSWGuiActivatedButton::SetEnabled(bDisabled);
#ifdef K1_UI_XBOX
    // xbox: X / Y are End Turn / Stand, so the focus stays on the hand: a focused live card keeps
    // it, else the first live card has it.
    int bOnHand = 0;
    for (i = 0; i < 4; i++)
        if (m_pActiveControl == &m_aPlrHand[i] && m_aPlrHand[i].m_card.m_nCardType >= 0)
            bOnHand = 1;
    if (!bOnHand)
        SetActiveControl(nFocus >= 0 ? &m_aPlrHand[nFocus] : 0, 0);
#else
    if (!bEnabled)
        SetActiveControl(&m_actbtn0, 0);
    else if (nFocus >= 0)
        SetActiveControl(&m_aPlrHand[nFocus], 0);
#endif
    RefreshDisplay();
#else
    int i;
    for (i = 3; i >= 0; i--) {
        CPazaakCard cCard = m_aPlrHand[i].GetCard();
        if (cCard.m_nCardType < 0) {
            m_aPlrHand[i].m_bEnabled = 0;
        }
    }
    int bDisabled = (bEnabled == 0);
    m_actbtn0.CSWGuiActivatedButton::SetEnabled(bDisabled);
    m_actbtn1.CSWGuiActivatedButton::SetEnabled(bDisabled);
    m_actbtn2.CSWGuiActivatedButton::SetEnabled(bDisabled);
    m_actbtn3.CSWGuiActivatedButton::SetEnabled(bDisabled);
    RefreshDisplay();
#endif
}

// Recolors every label and button for the current game state and pushes the card images, scores
// and round pips onto the widgets. The compare guards keep SetCard off unchanged slots so their
// drag state survives.
static inline int PazaakCardType(CPazaakCard cCard)
{
    return cCard.m_nCardType;
}
#if KOTOR1
static inline int IsPazaakCardFlippable(CPazaakCard cCard)
{
    return cCard.m_nCardType >= PAZAAK_CARD_PLUS_MINUS_1 && cCard.m_nCardType < 18;
}
#else
static inline int PazaakCardValue(const CPazaakCard& cCard)
{
    return cCard.m_nValue;
}
static inline bool IsPazaakCardFlippable(const CPazaakCard& cCard)
{
    return (cCard.m_nCardType >= PAZAAK_CARD_PLUS_MINUS_1 && cCard.m_nCardType < PAZAAK_CARD_TIEBREAKER) ||
           cCard.m_nCardType == PAZAAK_CARD_TIEBREAKER;
}
static inline int IsPazaakCardPlusMinus12(CPazaakCard cCard)
{
    return cCard.m_nCardType == PAZAAK_CARD_PLUS_MINUS_1_2;
}
#endif
static inline CPazaakCard PazaakPlayedCard(CPazaakPlayer& player, int nCard)
{
    return player.m_cardsPlayed[nCard];
}
static inline CPazaakCard PazaakHandCard(CPazaakPlayer& player, int nCard)
{
    return player.m_hand[nCard];
}
static inline CPazaakCard MakePazaakCardRD(int nType)
{
    CPazaakCard c;
    c.m_nCardType = nType;
    c.m_bIsNegative = 0;
#if !KOTOR1
    c.m_nValue = 0;
#endif
    return c;
}
static inline void SetPazaakCardDimmedRD(CSWGuiPazaakCard& c, int bDimmed)
{
    c.m_border.m_params.m_color = bDimmed ? Vector(0.667f, 0.667f, 0.667f) : Vector(1.0f, 1.0f, 1.0f);
}

void CSWGuiPazaakGame::RefreshDisplay() {
    int bPlayerChanged = 0;
    int bNpcChanged = 0;
    int bPlayerStand = m_pPazaak->m_player.m_bStanding;
    int bNpcStand = m_pPazaak->m_opponent.m_bStanding;
    if (m_nGameState >= GAME_STATE_RESULT_SHOWN) {
        bPlayerStand = 0;
        bNpcStand = 0;
    }
    int i;
    for (i = 0; i < 9; i++) {
        CPazaakCard cCard = PazaakPlayedCard(m_pPazaak->m_player, i);
#if KOTOR1
        if (m_aPlrBoard[i].GetCard() != cCard) {
#else
        if (m_aPlrBoard[i].GetCard() != cCard || PazaakCardValue(cCard) != 0) {
#endif
            m_aPlrBoard[i].SetCard(cCard);
            bPlayerChanged = 1;
        }
        SetPazaakCardDimmedRD(m_aPlrBoard[i], bPlayerStand);

        cCard = PazaakPlayedCard(m_pPazaak->m_opponent, i);
        if (m_aNpcBoard[i].GetCard() != cCard) {
            m_aNpcBoard[i].SetCard(cCard);
            bNpcChanged = 1;
        }
        SetPazaakCardDimmedRD(m_aNpcBoard[i], bNpcStand);
    }

    int bAnyCard = 0;
    int bAnyFlip = 0;
#if !KOTOR1 || defined(K2_UI_XBOX)
    int bAnyChange = 0;
#endif
    for (i = 0; i < 4; i++) {
        CPazaakCard cCard = PazaakHandCard(m_pPazaak->m_player, i);
#if KOTOR1
        bAnyFlip = bAnyFlip || IsPazaakCardFlippable(cCard);
        if (m_aPlrHand[i].GetCard() != cCard) {
            m_aPlrHand[i].SetCard(cCard);
#ifndef K2_UI_XBOX
            m_aCardButtonsA[i].SetEnabled(IsPazaakCardFlippable(cCard));
            m_aCardButtonsA[i].SetVisible(IsPazaakCardFlippable(cCard));
#endif
        }
#else
        bAnyFlip = bAnyFlip || (IsPazaakCardFlippable(cCard) ? 1 : IsPazaakCardPlusMinus12(cCard));
        bAnyChange = bAnyChange ? 1 : cCard.m_nCardType == PAZAAK_CARD_PLUS_MINUS_1_2;
        if (m_aPlrHand[i].GetCard() != cCard) {
            m_aPlrHand[i].SetCard(cCard);
#ifndef K2_UI_XBOX
            m_aCardButtonsA[i].SetEnabled(IsPazaakCardFlippable(cCard) || IsPazaakCardPlusMinus12(cCard));
            m_aCardButtonsA[i].SetVisible(IsPazaakCardFlippable(cCard) || IsPazaakCardPlusMinus12(cCard));
            m_aCardButtonsB[i].SetVisible(cCard.m_nCardType == PAZAAK_CARD_PLUS_MINUS_1_2);
#endif
        }
#endif
        SetPazaakCardDimmedRD(m_aPlrHand[i], m_nGameState != GAME_STATE_PLAYER_PLAY);
        CPazaakCard cShown = m_aPlrHand[i].GetCard();
        if (PazaakCardType(cShown) >= 0) {
            bAnyCard = 1;
        }

        cCard = PazaakHandCard(m_pPazaak->m_opponent, i);
        if (g_bPazaakShowNPCSideDeck == 0) {
            if (PazaakCardType(cCard) >= 0) {
                cCard = MakePazaakCardRD(PAZAAK_CARD_FACE_DOWN);
            }
            if (m_aNpcHand[i].GetCard() != cCard) {
                m_aNpcHand[i].SetCard(cCard);
            }
        } else {
            if (m_aNpcHand[i].GetCard() != cCard) {
                m_aNpcHand[i].SetCard(cCard);
            }
        }
    }

#ifndef K2_UI_XBOX
    m_blbl0.SetVisible(bAnyFlip);
    m_blbl1.SetVisible(bAnyFlip);
#if !KOTOR1
    m_blbl2.SetVisible(bAnyChange);
    m_blbl3.SetVisible(bAnyChange);
#endif
#endif

    if (bPlayerChanged != 0) {
        int nTotal = m_pPazaak->m_player.GetTotal();
        m_lbl2.m_text.m_params.SetText(CExoString(nTotal));
    }
    if (bNpcChanged != 0) {
        int nTotal = m_pPazaak->m_opponent.GetTotal();
        m_lbl3.m_text.m_params.SetText(CExoString(nTotal));
    }

    if (m_nGameState == GAME_STATE_RESULT_SHOWN) {
        int nPlayerWin = m_pPazaak->m_player.m_nRoundsWon - 1;
        if (nPlayerWin >= 0 && nPlayerWin < 3) {
#if KOTOR1
            m_aPlrScore[nPlayerWin].m_border.m_params.SetFillImage(CResRef("lbl_winmark02"));
#else
            m_aPlrScore[nPlayerWin].m_border.m_params.SetFillImage(CResRef("pz_rounds_on"));
#endif
        }
        int nNpcWin = m_pPazaak->m_opponent.m_nRoundsWon - 1;
        if (nNpcWin >= 0 && nNpcWin < 3) {
#if KOTOR1
            m_aNpcScore[nNpcWin].m_border.m_params.SetFillImage(CResRef("lbl_winmark02"));
#else
            m_aNpcScore[nNpcWin].m_border.m_params.SetFillImage(CResRef("pz_rounds_on"));
#endif
        }
    }

#ifdef K2_UI_XBOX
    // Console: the captions take the same enable rules as the PC action buttons (disabled text
    // against the gold tint), and the fifth caption, Change, is coloured by hand the same way.
    const int bTurn = m_pPazaak->m_player.m_bStanding == 0 && static_cast<unsigned int>(m_nGameState - GAME_STATE_PLAYER_PLAY) < 2;
    const int bPlay = m_nGameState == GAME_STATE_PLAYER_PLAY && bAnyCard;
    m_actbtn0.CSWGuiActivatedButton::SetEnabled(bTurn);
    m_actbtn1.CSWGuiActivatedButton::SetEnabled(bTurn);
    m_actbtn2.CSWGuiActivatedButton::SetEnabled(bPlay);
    m_actbtn3.CSWGuiActivatedButton::SetEnabled(bAnyFlip && bAnyCard);
    // SetEnabled ends in SetActive, and SetActive(0) restores the layout's caption colour, so
    // re-apply the intended tint afterwards unless a flash is running.
    for (int i = 0; i < 4; i++) {
        CSWGuiActivatedButton& rCaption = (&m_actbtn0)[i];
        if (rCaption.m_fFlashTimer < 0.0f)
            rCaption.m_text.m_params.SetColor(rCaption.m_tail.bEnabled ? CGuiInGame::COLOR_PAZAAK_GOLD
                                                                        : CGuiInGame::DISABLED_TEXT);
    }
    {
        const Vector& rColor = (bAnyChange && bAnyCard) ? CGuiInGame::COLOR_PAZAAK_GOLD
                                                      : CGuiInGame::DISABLED_TEXT;
        m_aCardButtonsB[3].m_text.m_params.SetColor(rColor);
    }
#else
    bool bG2 = 0;
    if (m_nGameState == GAME_STATE_PLAYER_PLAY && m_pActiveControl != 0 && m_nHandPickMode == 0) {
        bG2 = bAnyCard;
    }
    m_actbtn2.CSWGuiActivatedButton::SetEnabled(bG2);
    m_actbtn3.CSWGuiActivatedButton::SetEnabled(bAnyCard && m_nHandPickMode == 0);
    int bG01 = 0;
    if (m_pPazaak->m_player.m_bStanding == 0 && static_cast<unsigned int>(m_nGameState - GAME_STATE_PLAYER_PLAY) < 2 &&
        m_nHandPickMode == 0) {
        bG01 = 1;
    }
    m_actbtn0.CSWGuiActivatedButton::SetEnabled(bG01);
    m_actbtn1.CSWGuiActivatedButton::SetEnabled(bG01);

    if (GetActiveControl() == &m_actbtn0 && (m_nGameState & ~1) != GAME_STATE_OPPONENT_TURN) {
        SetActiveControl(0, 0);
        SetActiveControl(&m_actbtn0, 0);
    }
#endif
}

void CSWGuiPazaakGame::HandleInputEvent(int nType, int nValue) {
#ifdef K2_UI_XBOX
    // Console input goes through a jump table over the face-button events on a press, then the base
    // call for every event. Each arm is the PC table's own handler with the console's guards, so
    // the handlers are called rather than re-spelled, and the d-pad walks the links that
    // ReconnectSidedeckButtons sets. The bumpers arrive as menu events and drive Flip/Change.
    if (nValue != 0) {
        switch (nType) {
        case INPUTEVENT_GUI_A:
        case INPUTEVENT_GUI_START:
            HandleContinue(0);
            break;
        case INPUTEVENT_GUI_Y:
            if (!m_pPazaak->m_player.m_bStanding &&
                (m_nGameState == GAME_STATE_PLAYER_PLAY || m_nGameState == GAME_STATE_PLAYER_PLAYED_CARD)) {
                m_actbtn1.m_fFlashTimer = 0.8f;
                m_actbtn1.m_labelPos = CGuiInGame::COLOR_CYAN;
            }
            HandleStand(0);
            break;
        case INPUTEVENT_GUI_X: {
            CSWGuiControl* pActive = m_pActiveControl;
            if (m_nGameState == GAME_STATE_PLAYER_PLAY && pActive) {
                const int n = pActive->m_tail.nControlId;
                if (n >= 0 && n <= 3 && pActive == &m_aPlrHand[n])
                    HandlePlayHandCard(n);
            }
            break;
        }
        case INPUTEVENT_GUI_B:
        case INPUTEVENT_GUI_BACK: {
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            CSWGuiMessageBox* pBox = g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox;
            pBox->SetAllowCancel(1);
            pBox->SetCallback(this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleQuitDialog), 0);
            pBox->SetMessage(STRREF_CONFIRM_FORFEIT);
            pBox->SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
            m_pGuiManager->AddPanel(pBox, 1, 1);
            break;
        }
        case INPUTEVENT_GUI_BLACK:
        case INPUTEVENT_GUI_LEFT_SHOULDER:
        case INPUTEVENT_GUI_WHITE:
        case INPUTEVENT_GUI_RIGHT_SHOULDER: {
            const int bFlip = nType == INPUTEVENT_GUI_BLACK || nType == INPUTEVENT_GUI_LEFT_SHOULDER;
            // One "help shown" bit per action lives in this table's flags word.
            const int nBit = bFlip ? TUTORIAL_SHOWN_FLIP : TUTORIAL_SHOWN_CHANGE;
            if (!(m_anTutorialState[0] & nBit)) {
                m_anTutorialState[0] |= nBit;
                const uint64_t anHelpRefs[2] = {STRREF_TUT_FLIP_CARDS, STRREF_TUT_DECLARE_SIGN};
                m_tutorial.ShowMultipleHelp(anHelpRefs, 2);
            }
            if (bFlip)
                HandleFlipHandCard();
            else
                HandleChangeHandCard();
            break;
        }
        }
    }
#else
#if KOTOR1 && defined(K1_UI_XBOX)
    if (nValue != 0 && nType == INPUTEVENT_GUI_X)
        HandleContinue(0);
    else if (nValue != 0 && nType == INPUTEVENT_GUI_Y)
        HandleStand(0);
#endif
    if (nValue != 0 && (nType == INPUTEVENT_GUI_BACK || nType == INPUTEVENT_GUI_B)) {
        if (m_nHandPickMode != 0) {
            m_nHandPickMode = 0;
            SetHandEnabled(0);
        } else {
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            CSWGuiMessageBox* pBox = g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox;
            pBox->SetAllowCancel(1);
            pBox->SetCallback(this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleQuitDialog), 0);
            pBox->SetMessage(STRREF_CONFIRM_FORFEIT);
#if !KOTOR1  // K1: the box keeps its own colours
            pBox->SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
#endif
            m_pGuiManager->AddPanel(pBox, 1, 1);
        }
    }
#endif
    CSWGuiPanel::HandleInputEvent(nType, nValue);
}


void CSWGuiPazaakGame::OnPanelAdded() {
    StartNewGame();
#if !KOTOR1  // K1: StartNewGame has already placed the focus
    SetActiveControl(&m_aPlrHand[3], 0);
#endif
    m_lbl0.m_text.m_params.SetText(
        g_pAppManager->m_pServerExoApp->GetPlayerCreature()->m_pStats->GetFullName());
    ReconnectSidedeckButtons();
    CSWGuiPanel::OnPanelAdded();
}

#if !KOTOR1
// Runs the tutorial's Play Card action, with the same guard and auto-stand as HandlePlayHandCard
// plus the tutorial caption flash.
void CSWGuiPazaakGame::HandleTutorialPlayHandCard() {
    if (m_nGameState == GAME_STATE_PLAYER_PLAY && m_anTutorialState[1] >= 0 && m_anTutorialState[1] <= 3 &&
        m_pPazaak->CanUsePlayerSidedeckCard(m_anTutorialState[1])) {
        m_actbtn2.m_fFlashTimer = 0.8f;
        m_actbtn2.m_labelPos = CGuiInGame::COLOR_CYAN;
        m_pPazaak->UsePlayerSidedeckCard(m_anTutorialState[1]);
        int nPlayerTotal = m_pPazaak->m_player.GetTotal();
        int nOpponentStanding = m_pPazaak->m_opponent.m_bStanding;
        int nOpponentTotal = m_pPazaak->m_opponent.GetTotal();
        if (nOpponentStanding != 0 && nPlayerTotal > nOpponentTotal &&
            nOpponentTotal >= -999999 && nPlayerTotal <= 19 && nOpponentTotal <= 19)
            m_pPazaak->m_player.m_bStanding = 1;
        g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[2]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
        m_nGameState = GAME_STATE_PLAYER_PLAYED_CARD;
        m_fSequenceDelay     = 0.4f;
        int nSlot = m_anTutorialState[1];
        m_aPlrHand[nSlot].m_bEnabled = 0;
        m_aPlrHand[nSlot].SetActive(0);
        RefreshDisplay();
        ReconnectSidedeckButtons();
    }
}
#endif

void CSWGuiPazaakGame::HandleHandCardDrop(CSWGuiControl* pControl) {
    CSWGuiControl* pDragged = g_pGuiMan->m_pMouseOverControl;
    if (!pDragged)
        return;
    if (pDragged == &m_actbtn3) {
        CSWGuiControl* pSaved = m_pActiveControl;
        m_pActiveControl = pControl;
        HandleFlipHandCard();
        m_pActiveControl = pSaved;
    } else if (m_nGameState == GAME_STATE_PLAYER_PLAY) {
        int bHit = 0;
        if (pDragged == &m_actbtn2) {
            bHit = 1;
        } else {
            for (int i = 0; i < 9; i++) {
                if (pDragged == &m_aPlrBoard[i]) {
                    bHit = 1;
                    break;
                }
            }
        }
        if (bHit)
            HandlePlayHandCard(pControl->m_tail.nControlId);
    }
}

// Plays the side-deck card in hand slot nSlot, with the auto-stand rule for a winning card.
void CSWGuiPazaakGame::HandlePlayHandCard(int nSlot) {
    if (m_nGameState == GAME_STATE_PLAYER_PLAY && nSlot >= 0 && nSlot <= 3 &&
        m_pPazaak->CanUsePlayerSidedeckCard(nSlot)) {
        m_actbtn2.m_fFlashTimer = 0.8f;
        m_actbtn2.m_labelPos = CGuiInGame::COLOR_CYAN;
        if (m_tutorial.m_bEnabled != 0 && m_pPazaak->m_player.GetTotal() <= 12) {
            m_anTutorialState[1] = nSlot;
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            m_tutorial.ShowHelp(STRREF_TUT_ONE_HAND_CARD, STRREF_PLAY_CARD, STRREF_PAZAAK_CANCEL);
            return;
        }
        m_pPazaak->UsePlayerSidedeckCard(nSlot);
#if !KOTOR1  // K1: no auto-stand, and the played slot stays live
        int nPlayerTotal = m_pPazaak->m_player.GetTotal();
        int nOpponentStanding = m_pPazaak->m_opponent.m_bStanding;
        int nOpponentTotal = m_pPazaak->m_opponent.GetTotal();
        if (nOpponentStanding != 0 && nPlayerTotal > nOpponentTotal &&
            nOpponentTotal >= -999999 && nPlayerTotal <= 19 && nOpponentTotal <= 19)
            m_pPazaak->m_player.m_bStanding = 1;
#endif
        g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[2]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
        m_nGameState = GAME_STATE_PLAYER_PLAYED_CARD;
        m_fSequenceDelay     = 0.4f;
#if !KOTOR1
        m_aPlrHand[nSlot].m_bEnabled = 0;
        m_aPlrHand[nSlot].SetActive(0);
#endif
        RefreshDisplay();
        ReconnectSidedeckButtons();
    }
}

int CSWGuiPazaakGame::DoGameSequence()
{
#if KOTOR1  // K1: the player always opens, no auto-stand, turn lights are label visibility
    switch (m_nGameState) {
    case GAME_STATE_START_SET:
        m_nGameState = GAME_STATE_PLAYER_TURN;
        return 1;
    case GAME_STATE_PLAYER_TURN:
        if (m_pPazaak->m_player.m_bStanding == 0) {
            m_lbl6.m_tail.bVisible = 1;
            m_lbl7.m_tail.bVisible = 0;
            g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[0]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            m_fSequenceDelay = 0.4f;
            m_nGameState = GAME_STATE_PLAYER_DRAW;
            return 0;
        }
        m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
        return 1;
    case GAME_STATE_PLAYER_DRAW: {
        m_pPazaak->DrawPlayerCard();
        g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[1]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
        if ((m_anTutorialState[0] & TUTORIAL_SHOWN_FIRST_DRAW) == 0) {
            m_anTutorialState[0] |= TUTORIAL_SHOWN_FIRST_DRAW;
            m_tutorial.ShowHelp(STRREF_TUT_FIRST_DRAW, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
            m_tutorial.PlaceRightOf(&m_aPlrBoard[0]);
        }
        if (m_pPazaak->m_player.m_bStanding != 0) {
            m_actbtn1.m_fFlashTimer = 0.8f;
            m_actbtn1.m_labelPos = CGuiInGame::COLOR_CYAN;
            m_fSequenceDelay = 0.4f;
        }
        if (m_pPazaak->m_player.GetTotal() > PAZAAK_WINNING_TOTAL)
            g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[3]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
        m_nGameState = GAME_STATE_PLAYER_PLAY;
        CSWGuiControl* pActive = GetActiveControl();
        SetActiveControl(0, 0);
        SetActiveControl(pActive, 0);
        RefreshDisplay();
        return 0;
    }
    case GAME_STATE_PLAYER_PLAY:
    case GAME_STATE_PLAYER_PLAYED_CARD:
        if (m_pPazaak->m_player.m_bStanding != 0) {
            m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
            return 1;
        }
        return 0;
    case GAME_STATE_PLAYER_TURN_OVER: {
        int nMyTotal = m_pPazaak->m_player.GetTotal();
        if (nMyTotal >= 21) {
            m_tutorial.ShowHelp(STRREF_TUT_OVER_20, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
        } else if (nMyTotal == PAZAAK_WINNING_TOTAL && (m_anTutorialState[0] & TUTORIAL_SHOWN_EXACTLY_20) == 0) {
            m_anTutorialState[0] |= TUTORIAL_SHOWN_EXACTLY_20;
            m_tutorial.ShowHelp(STRREF_TUT_EXACTLY_20, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
        }
        if (m_pPazaak->DetermineWinner() != CSWPazaak::WINNER_NONE)
            goto lSetOver;
        m_nGameState = GAME_STATE_OPPONENT_TURN;
    }
    case GAME_STATE_OPPONENT_TURN:
        if (m_pPazaak->m_opponent.m_bStanding != 0) {
        lSetOver:
            m_nGameState = GAME_STATE_SET_OVER;
            return 1;
        }
        m_lbl6.m_tail.bVisible = 0;
        m_lbl7.m_tail.bVisible = 1;
        g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[0]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
        m_fSequenceDelay = 0.4f;
        m_nGameState = GAME_STATE_OPPONENT_PLAY;
        if ((m_anTutorialState[0] & TUTORIAL_SHOWN_OPPONENT_RULES) == 0) {
            m_anTutorialState[0] |= TUTORIAL_SHOWN_OPPONENT_RULES;
            m_tutorial.ShowHelp(STRREF_TUT_OPPONENT_RULES, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
        }
        return 0;
    case GAME_STATE_OPPONENT_PLAY: {
        CSWPazaak* pPazaak = m_pPazaak;
        int nResult = pPazaak->PlayAITurn(pPazaak->m_opponent, pPazaak->m_player,
                                          static_cast<CSWPazaak::EAIState>(pPazaak->m_nAIState));
        pPazaak->m_nAIState = nResult;
        switch (nResult) {
        case CSWPazaak::EAISTATE_START_TURN:
            m_fSequenceDelay = 0.4f;
            m_nGameState = GAME_STATE_SET_OVER;
            break;
        case CSWPazaak::EAISTATE_DREW_CARD:
            g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[1]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            if (m_pPazaak->m_opponent.GetTotal() > PAZAAK_WINNING_TOTAL)
                g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[3]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            break;
        case CSWPazaak::EAISTATE_PLAYED_SIDE_CARD:
            m_actbtn2.m_fFlashTimer = 0.8f;
            m_actbtn2.m_labelPos = CGuiInGame::COLOR_RED;
            g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[2]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            break;
        case CSWPazaak::EAISTATE_STOOD:
            m_actbtn1.m_fFlashTimer = 0.8f;
            m_actbtn1.m_labelPos = CGuiInGame::COLOR_RED;
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            break;
        case CSWPazaak::EAISTATE_ENDED_TURN:
            m_actbtn0.m_fFlashTimer = 0.8f;
            m_actbtn0.m_labelPos = CGuiInGame::COLOR_RED;
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            break;
        default:
            break;
        }
        if (nResult == CSWPazaak::EAISTATE_DREW_CARD || nResult == CSWPazaak::EAISTATE_PLAYED_SIDE_CARD) {
            m_fSequenceDelay = 0.8f;
            if (m_pPazaak->m_opponent.GetTotal() == PAZAAK_WINNING_TOTAL && (m_anTutorialState[0] & TUTORIAL_SHOWN_EXACTLY_20) == 0) {
                m_anTutorialState[0] |= TUTORIAL_SHOWN_EXACTLY_20;
                m_tutorial.ShowHelp(STRREF_TUT_EXACTLY_20, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
            }
        }
        if (nResult != CSWPazaak::EAISTATE_START_TURN) {
            RefreshDisplay();
            return 0;
        }
    }
    case GAME_STATE_SET_OVER: {
        int nWinner = m_pPazaak->DetermineWinner();
        if (nWinner == CSWPazaak::WINNER_NONE) {
            m_nGameState = GAME_STATE_PLAYER_TURN;
            RefreshDisplay();
            return 0;
        }
        m_dialog.SetAllowCancel(0);
        if (nWinner == CSWPazaak::WINNER_PLAYER) {
            m_pPazaak->m_player.m_nRoundsWon++;
            if (m_pPazaak->m_player.m_nRoundsWon >= 3) {
                m_dialog.SetMessage(STRREF_YOU_WIN_MATCH);
                m_pszPendingSound = reinterpret_cast<unsigned long long>("mgs_winmatch");
            } else {
                m_dialog.SetMessage(STRREF_YOU_WIN_SET);
                m_pszPendingSound = reinterpret_cast<unsigned long long>("mgs_winset");
            }
        } else if (nWinner == CSWPazaak::WINNER_OPPONENT) {
            m_pPazaak->m_opponent.m_nRoundsWon++;
            if (m_pPazaak->m_opponent.m_nRoundsWon >= 3) {
                m_dialog.SetMessage(STRREF_YOU_LOSE_MATCH);
                m_pszPendingSound = reinterpret_cast<unsigned long long>("mgs_losematch");
            } else {
                m_dialog.SetMessage(STRREF_OPPONENT_WINS_SET);
                m_pszPendingSound = reinterpret_cast<unsigned long long>("mgs_loseset");
            }
        } else {
            m_dialog.SetMessage(STRREF_SET_TIED);
        }
        m_nGameState = GAME_STATE_SHOW_RESULT;
        RefreshDisplay();
        return 0;
    }
    case GAME_STATE_SHOW_RESULT:
        if (m_pszPendingSound != 0) {
            g_pExoSound->PlayOneShotSound(CResRef(reinterpret_cast<char*>(m_pszPendingSound)), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            m_pszPendingSound = 0;
        }
        m_dialog.SetCallback(this,
                             static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleEndDialog), 0);
        m_pGuiManager->AddPanel(&m_dialog, 1, 1);
        m_nGameState = GAME_STATE_RESULT_SHOWN;
        RefreshDisplay();
        return 0;
    case GAME_STATE_NEXT_SET:
        StartNewGame();
        return 0;
    case GAME_STATE_END_MATCH:
        SetToBeDeleted(0);
        g_pAppManager->m_pClientExoApp->EndPazaakGame(
            m_pPazaak->m_player.m_nRoundsWon > m_pPazaak->m_opponent.m_nRoundsWon, m_pPazaak->m_nWager, 0,
            m_pPazaak->m_oidOpponent);
        return 0;
    case GAME_STATE_RESULT_SHOWN:
        break;
    }
    return 0;
#else
    switch (m_nGameState) {
    case GAME_STATE_START_SET:
        m_nGameState = m_bPlayerStarts ? GAME_STATE_PLAYER_TURN : GAME_STATE_OPPONENT_PLAY;
        m_bPlayerStarts = !m_bPlayerStarts;
        return 1;
    case GAME_STATE_PLAYER_TURN:
        if (m_pPazaak->m_player.m_bStanding == 0) {
            m_lbl6.m_border.m_params.SetFillImage(CResRef("pz_playerliteon"));
            m_lbl7.m_border.m_params.SetFillImage(CResRef("PZ_PLAYERLITEOFF"));
            g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[0]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            m_fSequenceDelay = 0.1f;
            m_nGameState = GAME_STATE_PLAYER_DRAW;
            return 0;
        }
        m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
        return 1;
    case GAME_STATE_PLAYER_DRAW: {
        m_pPazaak->DrawPlayerCard();
        g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[1]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
        if ((m_anTutorialState[0] & TUTORIAL_SHOWN_FIRST_DRAW) == 0) {
            m_anTutorialState[0] |= TUTORIAL_SHOWN_FIRST_DRAW;
            m_tutorial.ShowHelp(STRREF_TUT_FIRST_DRAW, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
            m_tutorial.PlaceRightOf(&m_aPlrBoard[0]);
        }
        if (m_pPazaak->m_player.m_bStanding != 0)
            m_fSequenceDelay = 0.4f;
        int nMyTotal = m_pPazaak->m_player.GetTotal();
        if (nMyTotal > PAZAAK_WINNING_TOTAL)
            g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[3]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
        int nOppStanding = m_pPazaak->m_opponent.m_bStanding;
        int nOppTotal = m_pPazaak->m_opponent.GetTotal();
        if (nOppStanding != 0 && nMyTotal > nOppTotal && nOppTotal > -1000000 && nMyTotal < PAZAAK_WINNING_TOTAL &&
            nOppTotal < PAZAAK_WINNING_TOTAL)
            m_pPazaak->m_player.m_bStanding = 1;
        m_nGameState = GAME_STATE_PLAYER_PLAY;
        CSWGuiControl* pActive = GetActiveControl();
        SetActiveControl(0, 0);
        SetActiveControl(pActive, 0);
        RefreshDisplay();
        return 0;
    }
    case GAME_STATE_PLAYER_PLAY: {
        int nOppStanding = m_pPazaak->m_opponent.m_bStanding;
        int nOppTotal = m_pPazaak->m_opponent.GetTotal();
        int nMyTotal  = m_pPazaak->m_player.GetTotal();
        if (nOppStanding != 0 && nMyTotal > nOppTotal && nOppTotal > -1000000 && nMyTotal < PAZAAK_WINNING_TOTAL &&
            nOppTotal < PAZAAK_WINNING_TOTAL)
            m_pPazaak->m_player.m_bStanding = 1;
    }
        // fallthrough: the shared already-stood check
    case GAME_STATE_PLAYER_PLAYED_CARD:
        if (m_pPazaak->m_player.m_bStanding != 0) {
            m_nGameState = GAME_STATE_PLAYER_TURN_OVER;
            return 1;
        }
        return 0;
    case GAME_STATE_PLAYER_TURN_OVER: {
        int nMyTotal = m_pPazaak->m_player.GetTotal();
        if (nMyTotal >= 21) {
            m_tutorial.ShowHelp(STRREF_TUT_OVER_20, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
        } else if (nMyTotal == PAZAAK_WINNING_TOTAL && (m_anTutorialState[0] & TUTORIAL_SHOWN_EXACTLY_20) == 0) {
            m_anTutorialState[0] |= TUTORIAL_SHOWN_EXACTLY_20;
            m_tutorial.ShowHelp(STRREF_TUT_EXACTLY_20, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
        }
        if (m_pPazaak->DetermineWinner() != CSWPazaak::WINNER_NONE)
            goto lSetOver;
        m_nGameState = GAME_STATE_OPPONENT_TURN;
    }
    case GAME_STATE_OPPONENT_TURN:
        if (m_pPazaak->m_opponent.m_bStanding != 0) {
        lSetOver:
            m_nGameState = GAME_STATE_SET_OVER;
            return 1;
        }
        m_lbl6.m_border.m_params.SetFillImage(CResRef("pz_playerliteoff"));
        m_lbl7.m_border.m_params.SetFillImage(CResRef("pz_playerliteon"));
        g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[0]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
        m_fSequenceDelay = 0.1f;
        m_nGameState = GAME_STATE_OPPONENT_PLAY;
        if ((m_anTutorialState[0] & TUTORIAL_SHOWN_OPPONENT_RULES) == 0) {
            m_anTutorialState[0] |= TUTORIAL_SHOWN_OPPONENT_RULES;
            m_tutorial.ShowHelp(STRREF_TUT_OPPONENT_RULES, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
        }
        return 0;
    case GAME_STATE_OPPONENT_PLAY: {
        int nResult = m_pPazaak->AIPlayNPCTurn();
        switch (nResult) {
        case CSWPazaak::EAISTATE_DREW_CARD:
            g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[1]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            if (m_pPazaak->m_opponent.GetTotal() > PAZAAK_WINNING_TOTAL)
                g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[3]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            break;
        case CSWPazaak::EAISTATE_PLAYED_SIDE_CARD:
            m_actbtn2.m_fFlashTimer = 0.8f;
            m_actbtn2.m_labelPos = CGuiInGame::COLOR_RED;
            g_pExoSound->PlayOneShotSound(CResRef(m_apszCueSounds[2]), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            break;
        case CSWPazaak::EAISTATE_ENDED_TURN:
            m_actbtn0.m_fFlashTimer = 0.8f;
            m_actbtn0.m_labelPos = CGuiInGame::COLOR_RED;
            // fallthrough
        case CSWPazaak::EAISTATE_STOOD:
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            break;
        case CSWPazaak::EAISTATE_START_TURN:
            m_fSequenceDelay = 0.4f;
            m_nGameState = GAME_STATE_SET_OVER;
            break;
        default:
            break;
        }
        if (nResult == CSWPazaak::EAISTATE_DREW_CARD || nResult == CSWPazaak::EAISTATE_PLAYED_SIDE_CARD) {
            m_fSequenceDelay = 0.2f;
            if (m_pPazaak->m_opponent.GetTotal() == PAZAAK_WINNING_TOTAL && (m_anTutorialState[0] & TUTORIAL_SHOWN_EXACTLY_20) == 0) {
                m_anTutorialState[0] |= TUTORIAL_SHOWN_EXACTLY_20;
                m_tutorial.ShowHelp(STRREF_TUT_EXACTLY_20, static_cast<unsigned>(-1), STRREF_PAZAAK_CANCEL);
            }
        }
        if (nResult != CSWPazaak::EAISTATE_START_TURN) {
            RefreshDisplay();
            return 0;
        }
        // EAISTATE_START_TURN means the AI finished the round; resolve it as GAME_STATE_SET_OVER does
    }
    case GAME_STATE_SET_OVER: {
        int nWinner = m_pPazaak->DetermineWinner();
        if (nWinner == CSWPazaak::WINNER_NONE) {
            m_nGameState = GAME_STATE_PLAYER_TURN;
            RefreshDisplay();
            return 0;
        }
        m_dialog.SetAllowCancel(0);
        if (nWinner == CSWPazaak::WINNER_PLAYER) {
#if !KOTOR1  // K1: no nine-card achievement
            if (m_pPazaak->m_player.GetNumCardsPlayed() == 9)
                Achievements::UnlockAchievement(Achievements::ACHIEVEMENT_PAZAAK_NINE_CARDS);
#endif
            m_pPazaak->m_player.m_nRoundsWon++;
            if (m_pPazaak->m_player.m_nRoundsWon >= 3) {
                m_dialog.SetMessage(STRREF_YOU_WIN_MATCH);
                m_pszPendingSound = reinterpret_cast<unsigned long long>("mgs_winmatch");
            } else {
                m_dialog.SetMessage(STRREF_YOU_WIN_SET);
                m_pszPendingSound = reinterpret_cast<unsigned long long>("mgs_winset");
            }
        } else if (nWinner == CSWPazaak::WINNER_OPPONENT) {
            m_pPazaak->m_opponent.m_nRoundsWon++;
            if (m_pPazaak->m_opponent.m_nRoundsWon >= 3) {
                m_dialog.SetMessage(STRREF_YOU_LOSE_MATCH);
                m_pszPendingSound = reinterpret_cast<unsigned long long>("mgs_losematch");
            } else {
                m_dialog.SetMessage(STRREF_OPPONENT_WINS_SET);
                m_pszPendingSound = reinterpret_cast<unsigned long long>("mgs_loseset");
            }
        } else {
            m_dialog.SetMessage(STRREF_SET_TIED);
        }
        m_nGameState = GAME_STATE_SHOW_RESULT;
        RefreshDisplay();
        return 0;
    }
    case GAME_STATE_SHOW_RESULT:
        if (m_pszPendingSound != 0) {
            g_pExoSound->PlayOneShotSound(CResRef(reinterpret_cast<char*>(m_pszPendingSound)), PRIORITY_GROUP_GUI, 0, 0, 0.0f, 0.0f);
            m_pszPendingSound = 0;
        }
        m_dialog.SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
        m_dialog.SetCallback(this,
                             static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleEndDialog), 0);
        m_pGuiManager->AddPanel(&m_dialog, 1, 1);
        m_nGameState = GAME_STATE_RESULT_SHOWN;
        RefreshDisplay();
        return 0;
    case GAME_STATE_NEXT_SET:
        StartNewGame();
        return 0;
    case GAME_STATE_END_MATCH:
        SetToBeDeleted(0);
        g_pAppManager->m_pClientExoApp->EndPazaakGame(
            m_pPazaak->m_player.m_nRoundsWon > m_pPazaak->m_opponent.m_nRoundsWon, m_pPazaak->m_nWager, 0,
            m_pPazaak->m_oidOpponent);
        return 0;
    case GAME_STATE_RESULT_SHOWN:
        break;
    }
    return 0;
#endif
}










// True when the active control is one of the ten chosen cards.
int CSWGuiPazaakStart::IsRightSideActive()
{
    int n = m_pActiveControl->m_tail.nControlId;
    return static_cast<unsigned int>(n) <= 9 ? m_pActiveControl == &m_aChosen[n] : false;
}

// The left-side counterpart.
int CSWGuiPazaakStart::IsLeftSideActive()
{
    int n = m_pActiveControl->m_tail.nControlId;
#if KOTOR1
    return static_cast<unsigned int>(n) <= 17 ? m_pActiveControl == &m_aAvail[n] : false;
#else
    return static_cast<unsigned int>(n) <= 23 ? m_pActiveControl == &m_aAvail[n] : false;
#endif
}

// Records the wager when the wager dialog closes and puts focus back on the first Avail-card slot.
void CSWGuiPazaakStart::HandleWagerExit(int nWager)
{
    m_pPazaak->m_nWager = nWager;
    SetActiveControl(&m_aAvail[0], 0);
}

void CSWGuiPazaakStart::OnChosenCardEntered(CSWGuiControl* pControl)
{
#if KOTOR1
    K2_UNUSED(pControl);
#endif
#if !KOTOR1  // K1: no help line
    UpdateHelpText(pControl->m_tail.nControlId);
#endif
    ShowDisabledButtons();
}

namespace {
const char s_achBtnChosen[16]   = "BTN_CHOSENx    ";
const char s_achLblChosen[16]   = "LBL_CHOSENx    ";
const char s_achBtnAvail[16]    = "BTN_AVAILxx    ";
const char s_achLblAvail[16]    = "LBL_AVAILxx    ";
const char s_achLblAvailNum[16] = "LBL_AVAILNUMxx ";
}  // namespace

#ifdef K2_UI_XBOX
// Console setup screen. The PC layout has a Play button, a Clear Cards button with a floating
// icon, and d-pad links that run across the two card panes; the console layout has none of those
// and is driven by the face buttons and the bumpers instead.
namespace {
// Storage for the setup screen's legend controls, which the class has no member for: raw bytes and
// placement new, since static constructors do not run in this build. Only one setup screen exists
// at a time, and each one rebuilds its own legend.
enum { LEGEND_YTEXT, LEGEND_YBUTTON, LEGEND_ABUTTON, LEGEND_XBUTTON, LEGEND_LBUTTON, LEGEND_RBUTTON,
       LEGEND_COUNT };
alignas(16) unsigned char k2PazaakSetupLegendStore[LEGEND_COUNT * sizeof(CSWGuiLabel)];
int k2PazaakSetupLegendLive;

CSWGuiLabel* Legend() { return reinterpret_cast<CSWGuiLabel*>(k2PazaakSetupLegendStore); }

CSWGuiLabel* RebuildLegend() {
    CSWGuiLabel* p = Legend();
    if (k2PazaakSetupLegendLive)
        for (int i = 0; i < LEGEND_COUNT; i++)
            p[i].~CSWGuiLabel();
    for (int i = 0; i < LEGEND_COUNT; i++)
        new (&p[i]) CSWGuiLabel();
    k2PazaakSetupLegendLive = 1;
    return p;
}
}  // namespace
#endif


#if KOTOR1
void CSWGuiPazaakStart::Draw(float f)
{
    AurGUIStartLayer();
    if (AurGUISetupViewport(0, 0, g_SDL_mode.w, g_SDL_mode.h, Vector(0.09f, 0.082f, 0.125f), false, 1.0f)) {
        m_imgSideLeft.Draw(f);
        m_imgSideRight.Draw(f);
        AurGUICloseViewport();
    }
    AurGUIStopLayer();
    CSWGuiPanel::Draw(f);
}
#endif

CSWGuiPazaakStart::~CSWGuiPazaakStart()
{
    if (m_pWagerPopup)
    {
        delete m_pWagerPopup;
        m_pWagerPopup = 0;
    }
    if (m_pPazaak)
    {
        delete m_pPazaak;
        m_pPazaak = 0;
    }
}

void CSWGuiPazaakStart::OnAvailCardEntered(CSWGuiControl* pControl)
{
#if KOTOR1
    K2_UNUSED(pControl);
#endif
#if !KOTOR1  // K1: no help line
    UpdateHelpText(pControl->m_tail.nControlId);
#endif
    ShowDisabledButtons();
}

// Tears down the wager popup once the shared query box confirms the quit, restores the panel
// chain's state, and hands the match's bookkeeping back to the app.
void CSWGuiPazaakStart::HandleQuitDialog(CSWGuiControl* pControl)
{
    K2_UNUSED(pControl);
    if (!g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox->m_bAccepted)
        return;
    if (m_pGuiManager->PanelExists(m_pWagerPopup))
        m_pGuiManager->RemovePanel(m_pWagerPopup);
#if KOTOR1
    // K1: no panel chain, just state 4, and K1 passes 0 rather than the table's m_nWager as
    // EndPazaakGame's second argument.
    SetToBeDeleted(0);
    g_pAppManager->m_pClientExoApp->EndPazaakGame(0, 0, 0, m_pPazaak->m_oidOpponent);
#else
    SetToBeDeleted(0);
    g_pAppManager->m_pClientExoApp->EndPazaakGame(0, m_pPazaak->m_nWager, 0, m_pPazaak->m_oidOpponent);
#endif
}

// Handles a deck card dropped onto the grid. The drop target is the control under the mouse. Only a
// drop onto one of the ten Chosen slots is meaningful, swapping that slot's card out for the
// dragged one (id = m_tail.nControlId of the dropped control).
void CSWGuiPazaakStart::HandleAvailCardDrop(CSWGuiControl* pControl)
{
    CSWGuiControl* pOver = g_pGuiMan->m_pMouseOverControl;
    if (!pOver)
        return;
    int nSlot = pOver->m_tail.nControlId;
    if (static_cast<unsigned>(nSlot) > 9)
        return;
    if (pOver != &m_aChosen[nSlot])
        return;
    int nId = pControl->m_tail.nControlId;
    RemoveChosenCard(nSlot);
    AddChosenCard(nId, nSlot);
}

#if !KOTOR1
void CSWGuiPazaakStart::ClearSideDeck(CSWGuiControl* pControl)
{
    K2_UNUSED(pControl);
    for (int n = 0; n < 10; n++)
        RemoveChosenCard(n);
}
#endif

// Accept (build deck) confirms through the in-panel message box when one is armed, else through the
// game's shared query box; either way the box is added as a modal-ish panel.
void CSWGuiPazaakStart::HandleAcceptButton(CSWGuiControl* pControl)
{
    if (pControl && pControl->m_tail.nCurrentEventArg) {
        m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
        if (m_nSideDeckComplete) {
            m_dialog.SetMessage(STRREF_CONFIRM_SIDEDECK);
            m_dialog.SetCallback(this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleStartDialog), 0);
#if !KOTOR1  // K1: the boxes keep their own colours
            m_dialog.SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
#endif
            m_pGuiManager->AddPanel(&m_dialog, 1, 1);
        } else {
            CSWGuiMessageBox* pMsg = g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox;
            pMsg->SetAllowCancel(0);
            pMsg->SetCallback(0, 0, 0);
            pMsg->SetMessage(STRREF_TUT_SIDEDECK_REQUIRED);
#if !KOTOR1  // K1: the boxes keep their own colours
            pMsg->SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
#endif
            m_pGuiManager->AddPanel(pMsg, 1, 1);
        }
    }
}

// Enables the accept button and tints it according to whether the side deck is complete.
void CSWGuiPazaakStart::ShowDisabledButtons()
{
    m_btnAccept.SetEnabled(m_nSideDeckComplete);
#if KOTOR1  // K1: the move button is live when the focused card can move
    if (m_pActiveControl) {
        if (IsLeftSideActive()) {
            int nIndex = m_pActiveControl->m_tail.nControlId;
            int bEnabled = m_nSideDeckComplete == 0;
            if (&m_aAvail[nIndex] == m_pActiveControl && m_anCopies[nIndex] < 1)
                bEnabled = 0;
            m_btnMoveCard.SetEnabled(bEnabled);
        } else if (IsRightSideActive()) {
            int nIndex = m_pActiveControl->m_tail.nControlId;
            int bEnabled = 1;
            if (&m_aChosen[nIndex] == m_pActiveControl && m_aSidedeck[nIndex].m_nCardType < 0)
                bEnabled = 0;
            m_btnMoveCard.SetEnabled(bEnabled);
        } else {
            m_btnMoveCard.SetEnabled(0);
        }
    } else {
        m_btnMoveCard.SetEnabled(0);
    }
#else
    if (!m_nSideDeckComplete) {
        m_btnAccept.m_text.m_params.SetDefaultColor(CGuiInGame::COLOR_DARK_TAN);
        m_btnAccept.m_border.m_params.m_color = CGuiInGame::COLOR_DARK_TAN;
    } else {
        m_btnAccept.m_text.m_params.SetDefaultColor(CGuiInGame::COLOR_PAZAAK_GOLD);
        m_btnAccept.m_border.m_params.m_color = CGuiInGame::COLOR_PAZAAK_GOLD;
    }
#endif
}

// Handles a chosen card being dropped. Onto another chosen slot the two swap through the drag-row
// scratch (a -1 id means an empty side); onto the avail grid the dragged card just leaves the
// chosen side.
void CSWGuiPazaakStart::HandleChosenCardDrop(CSWGuiControl* pControl)
{
    int nSlot = pControl->m_tail.nControlId;
    int nSlotCard = m_aSidedeck[nSlot].m_nCardType;
    CSWGuiControl* pOver = g_pGuiMan->m_pMouseOverControl;
    if (pOver != 0) {
        int nTarget = pOver->m_tail.nControlId;
        int nSource;
        if (static_cast<unsigned>(nTarget) < 10 && pOver == &m_aChosen[nTarget]) {
            nSource = 2;
        } else {
#if KOTOR1
            if (static_cast<unsigned>(nTarget) >= 18 || pOver != &m_aAvail[nTarget])
#else
            if (static_cast<unsigned>(nTarget) >= 24 || pOver != &m_aAvail[nTarget])
#endif
                return;
            nSource = 1;
        }
        RemoveChosenCard(nSlot);
        if (nSource == 2) {
            int nTargetCard = m_aSidedeck[nTarget].m_nCardType;
            RemoveChosenCard(nTarget);
            if (nTargetCard >= 0)
                AddChosenCard(nTargetCard, nSlot);
            if (nSlotCard >= 0)
                AddChosenCard(nSlotCard, nTarget);
        }
    }
}

// Empties side-deck slot nSlot and returns its card to the avail side, relabelling both tiles.
// The complete flag clears first, so the slot-state buttons grey out with one fewer card placed.
int CSWGuiPazaakStart::RemoveChosenCard(int nSlot)
{
    int nCard = m_aSidedeck[nSlot].m_nCardType;
    if (nCard < 0)
        return false;
    m_nSideDeckComplete = 0;
    ShowDisabledButtons();
#if KOTOR1
    CPazaakCard empty;
    empty.m_nCardType = PAZAAK_CARD_NONE;
    empty.m_bIsNegative = 0;
    m_aSidedeck[nSlot] = empty;
#else
    CPazaakCard& card = m_aSidedeck[nSlot];
    card.m_nCardType = PAZAAK_CARD_NONE;
    card.m_bIsNegative = 0;
    card.m_nValue = 0;
#endif
    ++m_anCopies[nCard];
    m_aLabels[nCard].m_text.m_params.SetText(CExoString(m_anCopies[nCard]));
    CSWGuiPazaakCard& rAvail = m_aAvail[nCard];
    rAvail.m_border.m_params.m_color = Vector(1.0f, 1.0f, 1.0f);
    rAvail.m_bDragLatch = 1;
    CSWGuiPazaakCard& rChosen = m_aChosen[nSlot];
    rChosen.m_border.m_params.SetFillImage(CResRef(""));
    rChosen.m_label.m_text.m_params.SetText(CExoString(""));
    return 1;
}
// Places nCard on chosen slot nSlotPref (0..9 taken verbatim, otherwise the first empty slot, none
// -> false) and relabels both tiles.
int CSWGuiPazaakStart::AddChosenCard(int nCard, int nSlotPref)
{
    if (m_anCopies[nCard] < 1)
        return false;
    int nSlot = nSlotPref;
    if (nSlot < 0) {
        for (nSlot = 0; nSlot < 10; nSlot++) {
            if (m_aSidedeck[nSlot].m_nCardType < 0)
                break;
        }
        if (nSlot == 10)
            return false;
    } else if (nSlot > 9) {
        return false;
    }
#if KOTOR1
    CPazaakCard added;
    added.m_nCardType = nCard;
    added.m_bIsNegative = 0;
    m_aSidedeck[nSlot] = added;
#else
    CPazaakCard& card = m_aSidedeck[nSlot];
    card.m_nCardType = nCard;
    card.m_bIsNegative = 0;
    card.m_nValue = 0;
#endif
    --m_anCopies[nCard];
    m_aLabels[nCard].m_text.m_params.SetText(CExoString(m_anCopies[nCard]));
    CSWGuiPazaakCard& rChosen = m_aChosen[nSlot];
    CSWGuiPazaakCard& rAvail = m_aAvail[nCard];
    const CResRef& rFillImage = rAvail.m_border.m_params.m_fillImage;
    CResRef cFillImage(rFillImage);
    rChosen.m_border.m_params.SetFillImage(cFillImage);
    if (m_anCopies[nCard] == 0) {
        rAvail.m_border.m_params.m_color = Vector(0.666999996f, 0.666999996f, 0.666999996f);
        rAvail.m_bDragLatch = 0;
    }
    CExoString sCaption(rAvail.m_label.m_text.m_params.m_sText);
    rChosen.m_label.m_text.m_params.SetText(sCaption);
    m_nSideDeckComplete = 1;
    int i;
    for (i = 0; i < 10; i++) {
        if (!(m_aSidedeck[i].m_nCardType >= 0))
            break;
    }
    if (i < 10)
        m_nSideDeckComplete = 0;
    ShowDisabledButtons();
    return 1;
}

// Handles a card tap. Tapping a chosen card returns it to the avail side, tapping an avail card
// places it on the first empty chosen slot. The tapped card must also be the panel's active
// control; once every chosen slot is occupied again the accept button takes active-control duty.
void CSWGuiPazaakStart::HandleMoveCard(CSWGuiControl* pControl)
{
    int i;
    if (!pControl || !pControl->m_tail.nCurrentEventArg)
        return;
    int nSlot = pControl->m_tail.nControlId;
    m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
    if (IsRightSideActive()) {
        if (&m_aChosen[nSlot] == m_pActiveControl && RemoveChosenCard(nSlot))
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
    } else if (IsLeftSideActive() && &m_aAvail[nSlot] == m_pActiveControl) {
        if (AddChosenCard(nSlot, -1)) {
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            ShowDisabledButtons();
            for (i = 0; i < 10; i++)
                if (m_aSidedeck[i].m_nCardType < 0)
                    return;
            SetActiveControl(&m_btnAccept, 0);
            return;
        }
    }
    ShowDisabledButtons();
}

// Per-slot help strrefs for avail slots 18..22, in the engine's own permuted order.
#if !KOTOR1
static const int s_anHelpStrrefs[5] = {STRREF_HELP_TIEBREAKER_CARD, STRREF_HELP_DOUBLE_CARD, STRREF_HELP_FLIP_2_4_CARD,
                                        STRREF_HELP_FLIP_3_6_CARD, STRREF_HELP_PLUS_MINUS_1_2_CARD};
#endif

// Pumps the panel's input events. A nonzero nVal gates everything, and the switch handles the
// panel's private messages, which move focus between the two card panes.
void CSWGuiPazaakStart::HandleInputEvent(int nType, int nVal)
{
#ifdef K2_UI_XBOX
    // Console: A and Start return without the base call, which would otherwise route the click to
    // the focused card and move it.
    if (nVal != 0) {
        CSWGuiControl* pActive = m_pActiveControl;
        const int nId = pActive ? pActive->m_tail.nControlId : -1;
        const bool bChosen = pActive && static_cast<unsigned>(nId) <= 9 && pActive == &m_aChosen[nId];
        const bool bAvail  = pActive && static_cast<unsigned>(nId) <= 23 && pActive == &m_aAvail[nId];
        switch (nType) {
        case INPUTEVENT_GUI_A:
        case INPUTEVENT_GUI_START: {
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            CSWGuiMessageBox* pMsg;
            if (m_nSideDeckComplete) {
                m_dialog.SetMessage(STRREF_CONFIRM_SIDEDECK);
                m_dialog.SetCallback(this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleStartDialog), 0);
                pMsg = &m_dialog;
            } else {
                pMsg = g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox;
                pMsg->SetAllowCancel(0);
                pMsg->SetCallback(0, 0, 0);
                pMsg->SetMessage(STRREF_TUT_SIDEDECK_REQUIRED);
            }
            pMsg->SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
            m_pGuiManager->AddPanel(pMsg, 1, 1);
            return;
        }
        case INPUTEVENT_GUI_B:
        case INPUTEVENT_GUI_BACK: {
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            CSWGuiMessageBox* pBox = g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox;
            pBox->SetAllowCancel(1);
            pBox->SetCallback(this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleQuitDialog), 0);
            pBox->SetMessage(STRREF_QUIT_IS_FORFEIT);
            pBox->SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
            m_pGuiManager->AddPanel(pBox, 1, 1);
            break;
        }
        case INPUTEVENT_GUI_X:
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            ClearSideDeck(0);
            break;
        case INPUTEVENT_GUI_Y:
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            if (bAvail) {
                if (AddChosenCard(nId, -1))
                    m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            } else if (bChosen) {
                if (RemoveChosenCard(nId))
                    m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            }
            ShowDisabledButtons();
            if (bAvail || bChosen)
                UpdateHelpText(nId);
            break;
        case INPUTEVENT_GUI_LEFT_SHOULDER:  // L: to the Available pane
            if (bChosen) {
                m_pDragChosen = static_cast<CSWGuiPazaakCard*>(pActive);
                SetActiveControl(m_pDragAvail, 0);
                m_pGuiManager->PlayGuiSound(GUISOUND_ENTERED_DEFAULT);
                UpdateHelpText(m_pDragAvail->m_tail.nControlId);
            }
            break;
        case INPUTEVENT_GUI_RIGHT_SHOULDER:  // R: to the Chosen pane
            if (bAvail) {
                m_pDragAvail = static_cast<CSWGuiPazaakCard*>(pActive);
                SetActiveControl(m_pDragChosen, 0);
                m_pGuiManager->PlayGuiSound(GUISOUND_ENTERED_DEFAULT);
                UpdateHelpText(m_pDragChosen->m_tail.nControlId);
            }
            break;
        }
    }
#else
    if (nVal != 0) {
        unsigned nMsg = nType;
        if (nType == INPUTEVENT_KEY_SPACE) {
            CSWGuiControl* pActive = m_pActiveControl;
            int nId = pActive->m_tail.nControlId;
            nMsg = (static_cast<unsigned>(nId) > 9 || pActive != GetChosenCard(nId)) ? INPUTEVENT_GUI_RIGHT_SHOULDER : INPUTEVENT_GUI_LEFT_SHOULDER;
        }
        switch (nMsg) {
        case INPUTEVENT_GUI_B:
        case INPUTEVENT_GUI_BACK: {
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            CSWGuiMessageBox* pBox = g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox;
            pBox->SetAllowCancel(1);
            pBox->SetCallback(this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleQuitDialog), 0);
            pBox->SetMessage(STRREF_QUIT_IS_FORFEIT);
#if !KOTOR1  // K1: the box keeps its own colours
            pBox->SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
#endif
            m_pGuiManager->AddPanel(pBox, 1, 1);
        } break;
#if KOTOR1  // K1: the third button moves the focused card
        case INPUTEVENT_GUI_Y:
            HandleMoveCard(m_pActiveControl);
            break;
#else
        case INPUTEVENT_GUI_Y:
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            ClearSideDeck(0);
            break;
#endif
        // The two bumper events are two different list switches: each remembers the focused tile of
        // one list and moves focus to the remembered tile of the other, skipping the move when the
        // focus is already on that list.
        case INPUTEVENT_GUI_LEFT_SHOULDER: {
            CSWGuiControl* pActive = m_pActiveControl;
            int nId = pActive->m_tail.nControlId;
            if (static_cast<unsigned>(nId) <= 9 && pActive == GetChosenCard(nId))
                m_pDragChosen = static_cast<CSWGuiPazaakCard*>(pActive);
#if KOTOR1  // K1: the move button's caption follows the list
            if (static_cast<unsigned>(nId) > 17 || pActive != GetAvailCard(nId)) {
                SetActiveControl(static_cast<CSWGuiControl*>(m_pDragAvail), 0);
                m_btnMoveCard.m_text.m_params.SetStrRef(STRREF_ADD_CARD);
#ifdef K1_UI_XBOX
                IosAddButtonIcon(&m_btnMoveCard, 'y');
#endif
                m_pGuiManager->PlayGuiSound(GUISOUND_ENTERED_DEFAULT);
            }
#else
            if (static_cast<unsigned>(nId) > 23 || pActive != GetAvailCard(nId)) {
                SetActiveControl(static_cast<CSWGuiControl*>(m_pDragAvail), 0);
                m_pGuiManager->PlayGuiSound(GUISOUND_ENTERED_DEFAULT);
            }
#endif
        } break;
        case INPUTEVENT_GUI_RIGHT_SHOULDER: {
            CSWGuiControl* pActive = m_pActiveControl;
            int nId = pActive->m_tail.nControlId;
#if KOTOR1
            if (static_cast<unsigned>(nId) <= 17 && pActive == GetAvailCard(nId))
                m_pDragAvail = static_cast<CSWGuiPazaakCard*>(pActive);
            if (static_cast<unsigned>(nId) > 9 || pActive != GetChosenCard(nId)) {
                SetActiveControl(static_cast<CSWGuiControl*>(m_pDragChosen), 0);
                m_btnMoveCard.m_text.m_params.SetStrRef(STRREF_REMOVE_CARD);
#ifdef K1_UI_XBOX
                IosAddButtonIcon(&m_btnMoveCard, 'y');
#endif
                m_pGuiManager->PlayGuiSound(GUISOUND_ENTERED_DEFAULT);
            }
#else
            if (static_cast<unsigned>(nId) <= 23 && pActive == GetAvailCard(nId))
                m_pDragAvail = static_cast<CSWGuiPazaakCard*>(pActive);
            if (static_cast<unsigned>(nId) > 9 || pActive != GetChosenCard(nId)) {
                SetActiveControl(static_cast<CSWGuiControl*>(m_pDragChosen), 0);
                m_pGuiManager->PlayGuiSound(GUISOUND_ENTERED_DEFAULT);
            }
#endif
        } break;
        }
    }
#endif
    CSWGuiPanel::HandleInputEvent(nType, nVal);
}

// Accepts the start dialog: copies the assembled side deck into the party table (the stored per-PC
// deck snapshot), deals 4 of the 10 cards into player 0's hand, hides this panel chain (state 4),
// then swaps itself for the live CSWGuiPazaakGame panel, which takes over the m_pPazaak ownership
// (the field is nulled before AddPanel).
void CSWGuiPazaakStart::HandleStartDialog(CSWGuiControl* pControl)
{
    K2_UNUSED(pControl);
    if (!m_dialog.m_bAccepted)
        return;

    CSWPartyTable* pPartyTable = g_pAppManager->m_pServerExoApp->GetPartyTable();
    for (int i = 0; i < 10; i++)
        pPartyTable->m_pazaakSideDeck[i] = m_aSidedeck[i].m_nCardType;

    m_pPazaak->m_player.ChooseSidedeck(m_aSidedeck);
    m_pGuiManager->PopModalPanel();
    SetToBeDeleted(0);

    CSWGuiPazaakGame* pGame = new CSWGuiPazaakGame(m_pGuiManager, m_pPazaak, m_tutorial.m_bEnabled,
                                                  m_pPazaak->m_oidOpponent);
#if !KOTOR1
    pGame->AddExtraBorderPanel(m_pGuiManager, CExoString("bg_replacement"));
#endif
    m_pPazaak = 0;
    m_pGuiManager->AddPanel(pGame, 3, 1);
}

#if !KOTOR1
// The bottom help line mirrors the hovered card: the focused slot's help or tutorial strref, or
// blank for a chosen card or an exhausted avail slot.
void CSWGuiPazaakStart::UpdateHelpText(int nId)
{
    int nStr;
    unsigned u = nId;
    if (nId == -1)
        nStr = -1;
    else if (u < PAZAAK_CARD_MINUS_1)
        nStr = STRREF_HELP_PLUS_CARD;
    else if (u - PAZAAK_CARD_MINUS_1 < 6)
        nStr = STRREF_HELP_MINUS_CARD;
    else if (u - PAZAAK_CARD_PLUS_MINUS_1 < 6)
        nStr = STRREF_HELP_FLIP_CARD;
    else if (u - PAZAAK_CARD_TIEBREAKER < 5)
        nStr = s_anHelpStrrefs[nId - PAZAAK_CARD_TIEBREAKER];
    else
        nStr = -1;
    CSWGuiControl* pActive = m_pActiveControl;
    int nActive = pActive->m_tail.nControlId;
#ifdef K2_FIX_ENGINE_BUGS
    if (static_cast<unsigned>(nActive) <= 23 && pActive == &m_aAvail[nActive] &&
        static_cast<unsigned>(nId) < sizeof(m_anCopies) / sizeof(m_anCopies[0]) && m_anCopies[nId] == -1)
        nStr = -1;
#else
    if (static_cast<unsigned>(nActive) <= 23 && pActive == GetAvailCard(nActive) && m_anCopies[nId] == -1)
        nStr = -1;
#endif
    if (static_cast<unsigned>(nActive) <= 9 && pActive == GetChosenCard(nActive))
        nStr = -1;
    CSWGuiTextParams& rHelp = m_lblHelp.m_text.m_params;
    if (nStr == -1) {
        rHelp.SetText(CExoString(""));
    } else {
        rHelp.SetStrRef(nStr);
    }
#ifdef K2_QOL_IMPROVEMENTS
    // Fit the card description into LBL_HELP's box.
    K2QolFitText(m_lblHelp.m_text, m_lblHelp.m_text.m_extent.h);
#endif
#ifdef K2_UI_XBOX
    // Console: the Y caption follows the focused pane (the Add card / Remove card strrefs).
    if (k2PazaakSetupLegendLive) {
        const bool bChosen = static_cast<unsigned>(nActive) <= 9 && pActive == &m_aChosen[nActive];
        Legend()[LEGEND_YTEXT].m_text.m_params.SetStrRef(bChosen ? STRREF_REMOVE_CARD : STRREF_ADD_CARD);
#ifdef K2_QOL_IMPROVEMENTS
        CSWGuiText& rYText = Legend()[LEGEND_YTEXT].m_text;
        K2QolFitText(rYText, rYText.m_extent.h);
#endif
    }
#endif
}
#endif

// Sets the panel up: replays the wager popup, snapshots the party's card counts into m_anCopies (a
// zero-count type becomes the "unavailable" sentinel with a blanked avail tile), rebuilds the
// side-deck rows from the saved per-PC deck, mirrors the counts into the avail captions, then wires
// the navigation graph and adds the quit-button icon.
void CSWGuiPazaakStart::OnPanelAdded()
{
    int k;
    int e;
    int nSlot;
    int i;
    if (m_pWagerPopup) {
        SetActiveControl(0, 0);
        m_pGuiManager->AddPanel(m_pWagerPopup, 1, 1);
    }

    CSWPartyTable* pPartyTable = g_pAppManager->m_pServerExoApp->GetPartyTable();

#if KOTOR1
    for (i = 0; i < 18; i++) {
        m_anCopies[i] = pPartyTable->m_pazaakCards[i];
        if (m_anCopies[i] == 0) {
            m_anCopies[i] = -1;
            CPazaakCard empty;
            empty.m_nCardType = PAZAAK_CARD_NONE;
            empty.m_bIsNegative = 0;
            m_aAvail[i].SetCard(empty);
        }
    }
#else
    for (i = 0; i < 24; i++) {
        CSWGuiPazaakCard& slot = m_aAvail[i];
        m_anCopies[i] = pPartyTable->m_pazaakCards[i];
        if (m_anCopies[i] == 0) {
            m_anCopies[i] = -1;
            CPazaakCard empty;
            empty.m_nCardType = PAZAAK_CARD_NONE;
            slot.SetCard(empty);
        }
    }
#endif

    m_nSideDeckComplete = 1;

    for (nSlot = 0; nSlot < 10; nSlot++) {
        CPazaakCard& card = m_aSidedeck[nSlot];
#if !KOTOR1
        CSWGuiPazaakCard& chosen = m_aChosen[nSlot];
#endif
#if KOTOR1  // K1: whole-card copies
        CPazaakCard saved;
        saved.m_nCardType = pPartyTable->m_pazaakSideDeck[nSlot];
        saved.m_bIsNegative = 0;
        card = saved;
        if (card.m_nCardType >= 0 && m_anCopies[card.m_nCardType] > 0) {
            --m_anCopies[card.m_nCardType];
        } else {
            CPazaakCard none;
            none.m_nCardType = PAZAAK_CARD_NONE;
            none.m_bIsNegative = 0;
            card = none;
        }
#else
        card.m_nCardType = pPartyTable->m_pazaakSideDeck[nSlot];
        card.m_bIsNegative = 0;
        card.m_nValue = 0;
        if (card.m_nCardType >= 0 && m_anCopies[card.m_nCardType] > 0) {
            --m_anCopies[card.m_nCardType];
        } else {
            card.m_nCardType = PAZAAK_CARD_NONE;
            card.m_bIsNegative = 0;
            card.m_nValue = 0;
        }
#endif
#if KOTOR1
        m_aChosen[nSlot].SetCard(m_aSidedeck[nSlot]);
#else
        chosen.SetCard(m_aSidedeck[nSlot]);
#endif
        if (m_aSidedeck[nSlot].m_nCardType < 0)
            m_nSideDeckComplete = 0;
    }

#if KOTOR1  // K1: an unavailable card's count is left blank
    for (i = 0; i < 18; i++) {
        if (m_anCopies[i] < 0)
            continue;
        m_aLabels[i].m_text.m_params.SetText(CExoString(m_anCopies[i]));
        if (m_anCopies[i] == 0) {
#else
    for (i = 0; i < 24; i++) {
        if (!(!(m_anCopies[i] >= 0)))
            m_aLabels[i].m_text.m_params.SetText(CExoString(m_anCopies[i]));
        else
            m_aLabels[i].m_text.m_params.SetText(CExoString("0"));
        if (m_anCopies[i] == 0) {
#endif
            m_aAvail[i].m_border.m_params.m_color = Vector(0.667f, 0.667f, 0.667f);
            m_aAvail[i].m_bDragLatch = 0;
        }
    }

    for (i = 0; i < 10; i++) {
        m_aChosen[i].SetMoveToControl(1, &m_aChosen[(i + 9) % 10]);
        m_aChosen[i].SetMoveToControl(3, &m_aChosen[(i + 1) % 10]);
        m_aChosen[i].SetMoveToControl(0, &m_aChosen[(i + 8) % 10]);
        m_aChosen[i].SetMoveToControl(2, &m_aChosen[(i + 2) % 10]);
    }

#if KOTOR1  // K1: a full 6x3 grid, wrapping both ways
    for (e = 0; e < 18; e++) {
        m_aAvail[e].SetMoveToControl(1, &m_aAvail[(e + 12) % 18]);
        m_aAvail[e].SetMoveToControl(3, &m_aAvail[(e + 6) % 18]);
        m_aAvail[e].SetMoveToControl(0, &m_aAvail[e - e % 6 + (e + 5) % 6]);
        m_aAvail[e].SetMoveToControl(2, &m_aAvail[e - e % 6 + (e + 1) % 6]);
    }
#else
    for (e = 0; e < 24; e++) {
        m_aAvail[e].SetMoveToControl(0, &m_aAvail[(e + 18) % 24]);
        m_aAvail[e].SetMoveToControl(2, &m_aAvail[(e + 6) % 24]);
        m_aAvail[e].SetMoveToControl(1, &m_aAvail[e - e % 6 + (e + 5) % 6]);
        m_aAvail[e].SetMoveToControl(3, &m_aAvail[e - e % 6 + (e + 1) % 6]);
    }

    m_aAvail[23].m_tail.bVisible = 0;
    m_aAvail[23].m_label.m_tail.bVisible = 0;
    m_aLabels[23].m_tail.bVisible = 0;

    m_aAvail[17].SetMoveToControl(2, &m_aAvail[5]);
    m_aAvail[5].SetMoveToControl(0, &m_aAvail[17]);
    m_aAvail[22].SetMoveToControl(3, &m_aAvail[18]);
    m_aAvail[18].SetMoveToControl(1, &m_aAvail[22]);
#endif

    if (!m_pWagerPopup)
        SetActiveControl(&m_aAvail[0], 0);

    ShowDisabledButtons();
    const uint64_t anHelpIds[3] = {STRREF_TUT_SIDEDECK_INTRO, STRREF_TUT_BASIC_DECK, STRREF_TUT_SELECT_SIDEDECK};
    m_tutorial.ShowMultipleHelp(anHelpIds, 3);
    CSWGuiPanel::OnPanelAdded();

#ifdef K2_UI_XBOX
    // Console: no cross-pane or Play links and no Aspyr icon; the d-pad wraps inside each pane and
    // each pane starts remembering its first card.
    m_pDragAvail  = &m_aAvail[0];
    m_pDragChosen = &m_aChosen[0];
    if (m_pActiveControl)
        UpdateHelpText(m_pActiveControl->m_tail.nControlId);
#elif KOTOR1  // K1: the chosen column sits beside the grid's rows
    for (k = 0; k < 5; k++) {
        m_aChosen[2 * k].SetMoveToControl(1, &m_aAvail[k + 12]);
        m_aChosen[2 * k + 1].SetMoveToControl(3, &m_aAvail[k]);
        m_aAvail[k + 12].SetMoveToControl(3, &m_aChosen[2 * k]);
        m_aAvail[k].SetMoveToControl(1, &m_aChosen[2 * k + 1]);
    }
    m_aAvail[17].SetMoveToControl(3, &m_aChosen[8]);
    m_aAvail[5].SetMoveToControl(1, &m_aChosen[9]);
    m_aAvail[5].SetMoveToControl(2, &m_btnAccept);
    m_aAvail[0].SetMoveToControl(0, &m_btnAccept);
    m_aAvail[11].SetMoveToControl(2, &m_btnAccept);
    m_aAvail[6].SetMoveToControl(0, &m_btnAccept);
    m_aAvail[17].SetMoveToControl(2, &m_btnAccept);
    m_aAvail[12].SetMoveToControl(0, &m_btnAccept);
    m_aChosen[0].SetMoveToControl(0, &m_btnAccept);
    m_aChosen[8].SetMoveToControl(2, &m_btnAccept);
    m_aChosen[1].SetMoveToControl(0, &m_btnAccept);
    m_aChosen[9].SetMoveToControl(2, &m_btnAccept);
    m_btnAccept.SetMoveToControl(2, &m_aAvail[0]);
    m_btnAccept.SetMoveToControl(0, &m_aAvail[5]);
#else
    // The chosen column's rows link to each grid row's ends; row 3's last card is hidden.
    for (k = 0; k < 4; k++) {
        int nCol = 2 * k;
        CSWGuiPazaakCard* pLeft = &m_aAvail[6 * k];
        CSWGuiPazaakCard* pEdge = (k == 3) ? &m_aAvail[6 * (k + 1) - 2] : &m_aAvail[6 * (k + 1) - 1];
        CSWGuiPazaakCard* pInner = &m_aChosen[nCol];
        pLeft->SetMoveToControl(1, &m_aChosen[nCol + 1]);
        m_aChosen[nCol + 1].SetMoveToControl(3, pLeft);
        pEdge->SetMoveToControl(3, pInner);
        pInner->SetMoveToControl(1, pEdge);
    }
    for (i = 0; i < 6; i++) {
        if (i != 0)
            m_aAvail[18 + (5 - i)].SetMoveToControl(2, &m_btnAccept);
        m_aAvail[i].SetMoveToControl(0, &m_btnAccept);
    }
    for (i = 8; i < 10; i++) {
        m_aChosen[i - 8].SetMoveToControl(0, &m_btnAccept);
        m_aChosen[i].SetMoveToControl(2, &m_btnAccept);
    }
    m_aChosen[8].SetMoveToControl(1, &m_aChosen[9]);
    m_aChosen[9].SetMoveToControl(3, &m_aChosen[8]);
    m_btnAccept.SetMoveToControl(2, &m_aAvail[0]);
    m_btnAccept.SetMoveToControl(0, &m_aAvail[22]);

    AspyrAddButtonIcon(&m_btnClearCards, 'y');
#endif
}



// The on-card caption strings, indexed by card type. The first six flippable types are read at
// [type-6], the second six at [type-12], and the rest at [type]. The replacement glyphs reproduce
// the bytes the shipped data actually carries rather than the intended codepoints. The K1 table has
// 28 entries and spells the sign as a Latin-1 byte.
#if KOTOR1  // K1: 28 card types, with the +/- glyph as Latin-1
static const char* const s_pszCardLabels[] = {
    "+1", "+2", "+3", "+4", "+5", "+6",
    "-1", "-2", "-3", "-4", "-5", "-6",
    "\xb1" "1", "\xb1" "2", "\xb1" "3", "\xb1" "4", "\xb1" "5", "\xb1" "6",
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"
};
#else
static const char* const s_pszCardLabels[] = {
    "+1", "+2", "+3", "+4", "+5", "+6",
    "-1", "-2", "-3", "-4", "-5", "-6",
    "\xef\xbf\xbd" "1", "\xef\xbf\xbd" "2", "\xef\xbf\xbd" "3", "\xef\xbf\xbd" "4",
    "\xef\xbf\xbd" "5", "\xef\xbf\xbd" "6",
    "\xef\xbf\xbd" "1T", "D", "2|4", "3|6", "\xef\xbf\xbd" "1|2",
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"
};
#endif

CSWGuiPazaakCard::~CSWGuiPazaakCard() {
    if (g_pGuiMan->m_pDragDropControl == this)
        g_pGuiMan->m_pDragDropControl = 0;
}

void CSWGuiPazaakCard::Load(CResGFF* pGFF, CResStruct& resStruct) {
    CSWGuiButton::Load(pGFF, resStruct);
    // The highlight border's "pulsing" is turned on for cards.
    m_borderHilight.m_params.SetPulsingAlpha(1, 0, 1);
}

void CSWGuiPazaakCard::SetCard(CPazaakCard card) {
    m_card = card;
#if KOTOR1  // K1: no value cards, caption by type
    if (card.m_nCardType >= 0 && card.m_nCardType < 28) {
        if (card.m_nCardType >= PAZAAK_CARD_PLUS_MINUS_1 && card.m_nCardType <= PAZAAK_CARD_PLUS_MINUS_6) {
            if (card.m_bIsNegative)
                m_label.m_text.m_params.SetText(CExoString(s_pszCardLabels[card.m_nCardType - 6]));
            else
                m_label.m_text.m_params.SetText(CExoString(s_pszCardLabels[card.m_nCardType - 12]));
        } else {
            m_label.m_text.m_params.SetText(CExoString(s_pszCardLabels[card.m_nCardType]));
        }
    } else {
        m_label.m_text.m_params.SetText(CExoString(""));
    }

    CResRef res;
    switch (card.m_nCardType + 1) {
        case PAZAAK_CARD_PLUS_1 + 1: case PAZAAK_CARD_PLUS_2 + 1: case PAZAAK_CARD_PLUS_3 + 1:
        case PAZAAK_CARD_PLUS_4 + 1: case PAZAAK_CARD_PLUS_5 + 1: case PAZAAK_CARD_PLUS_6 + 1:
            res = const_cast<char*>("lbl_cardmpos");
            break;
        case PAZAAK_CARD_MINUS_1 + 1: case PAZAAK_CARD_MINUS_2 + 1: case PAZAAK_CARD_MINUS_3 + 1:
        case PAZAAK_CARD_MINUS_4 + 1: case PAZAAK_CARD_MINUS_5 + 1: case PAZAAK_CARD_MINUS_6 + 1:
            res = const_cast<char*>("lbl_cardmneg");
            break;
        case PAZAAK_CARD_PLUS_MINUS_1 + 1: case PAZAAK_CARD_PLUS_MINUS_2 + 1: case PAZAAK_CARD_PLUS_MINUS_3 + 1:
        case PAZAAK_CARD_PLUS_MINUS_4 + 1: case PAZAAK_CARD_PLUS_MINUS_5 + 1: case PAZAAK_CARD_PLUS_MINUS_6 + 1:
            if (card.m_bIsNegative)
                res = const_cast<char*>("lbl_cardraref");
            else
                res = const_cast<char*>("lbl_cardrarem");
            break;
        case PAZAAK_CARD_MAIN_1 + 1: case PAZAAK_CARD_MAIN_2 + 1: case PAZAAK_CARD_MAIN_3 + 1:
        case PAZAAK_CARD_MAIN_4 + 1: case PAZAAK_CARD_MAIN_5 + 1: case PAZAAK_CARD_MAIN_6 + 1:
        case PAZAAK_CARD_MAIN_7 + 1: case PAZAAK_CARD_MAIN_8 + 1: case PAZAAK_CARD_MAIN_9 + 1:
        case PAZAAK_CARD_MAIN_10 + 1:
            res = const_cast<char*>("lbl_cardstand");
            break;
        case PAZAAK_CARD_NONE + 1:
            res = const_cast<char*>("");
            break;
        default:
            res = const_cast<char*>("lbl_cardback");
            break;
    }
    m_border.m_params.SetFillImage(res);
#else

    if (card.m_nCardType >= 0 && card.m_nCardType < 33) {
        if (card.m_nCardType >= PAZAAK_CARD_TIEBREAKER && card.m_nCardType < PAZAAK_CARD_MAIN_1) {
            CExoString s;
            if (card.m_nCardType == PAZAAK_CARD_TIEBREAKER) {
                if (card.m_bIsNegative)
                    s = "-1T";
                else
                    s = "+1T";
            } else if (card.m_nCardType == PAZAAK_CARD_DOUBLE) {
                if (card.GetCardValue())
                    s.Format(const_cast<char*>("%d"), card.GetCardValue());
                else
                    s = "D";
            } else if (card.m_nCardType == PAZAAK_CARD_FLIP_2_4) {
                if (card.m_nValue)
                    s = "0";
                else
                    s = "2&4";
            } else if (card.m_nCardType == PAZAAK_CARD_FLIP_3_6) {
                if (card.m_nValue)
                    s = "0";
                else
                    s = "3&6";
            } else if (card.m_nCardType == PAZAAK_CARD_PLUS_MINUS_1_2) {
                s.Format(const_cast<char*>("%d"), card.GetCardValue());
            }
            m_label.m_text.m_params.SetText(s);
        } else if (card.m_nValue != 0) {
            CExoString s;
            s.Format(const_cast<char*>("%d"), card.m_nValue);
            m_label.m_text.m_params.SetText(s);
        } else if (card.m_nCardType >= PAZAAK_CARD_PLUS_MINUS_1 && card.m_nCardType < PAZAAK_CARD_TIEBREAKER) {
            if (card.m_bIsNegative)
                m_label.m_text.m_params.SetText(CExoString(s_pszCardLabels[card.m_nCardType - 6]));
            else
                m_label.m_text.m_params.SetText(CExoString(s_pszCardLabels[card.m_nCardType - 12]));
        } else {
            m_label.m_text.m_params.SetText(CExoString(s_pszCardLabels[card.m_nCardType]));
        }
    } else {
        m_label.m_text.m_params.SetText(CExoString(""));
    }

    // The border key is (type + 1).
    CResRef res;
    switch (card.m_nCardType + 1) {
        case PAZAAK_CARD_PLUS_1 + 1: case PAZAAK_CARD_PLUS_2 + 1: case PAZAAK_CARD_PLUS_3 + 1:
        case PAZAAK_CARD_PLUS_4 + 1: case PAZAAK_CARD_PLUS_5 + 1: case PAZAAK_CARD_PLUS_6 + 1:
            res = const_cast<char*>("PCARDS_POS_P");
            break;
        case PAZAAK_CARD_MINUS_1 + 1: case PAZAAK_CARD_MINUS_2 + 1: case PAZAAK_CARD_MINUS_3 + 1:
        case PAZAAK_CARD_MINUS_4 + 1: case PAZAAK_CARD_MINUS_5 + 1: case PAZAAK_CARD_MINUS_6 + 1:
            res = const_cast<char*>("PCARDS_NEG_P");
            break;
        case PAZAAK_CARD_PLUS_MINUS_1 + 1: case PAZAAK_CARD_PLUS_MINUS_2 + 1: case PAZAAK_CARD_PLUS_MINUS_3 + 1:
        case PAZAAK_CARD_PLUS_MINUS_4 + 1: case PAZAAK_CARD_PLUS_MINUS_5 + 1: case PAZAAK_CARD_PLUS_MINUS_6 + 1:
            // The positive artwork is selected when the card is not negative.
            if (card.m_bIsNegative)
                res = const_cast<char*>("PCARDS_DBLNEG_P");
            else
                res = const_cast<char*>("PCARDS_DBLPOS_P");
            break;
        case PAZAAK_CARD_TIEBREAKER + 1: case PAZAAK_CARD_DOUBLE + 1: case PAZAAK_CARD_FLIP_2_4 + 1:
        case PAZAAK_CARD_FLIP_3_6 + 1: case PAZAAK_CARD_PLUS_MINUS_1_2 + 1:
            res = const_cast<char*>("PCARDS_GOLD_P");
            break;
        case PAZAAK_CARD_MAIN_1 + 1: case PAZAAK_CARD_MAIN_2 + 1: case PAZAAK_CARD_MAIN_3 + 1:
        case PAZAAK_CARD_MAIN_4 + 1: case PAZAAK_CARD_MAIN_5 + 1: case PAZAAK_CARD_MAIN_6 + 1:
        case PAZAAK_CARD_MAIN_7 + 1: case PAZAAK_CARD_MAIN_8 + 1: case PAZAAK_CARD_MAIN_9 + 1:
        case PAZAAK_CARD_MAIN_10 + 1:
            res = const_cast<char*>("PCARDS_GENERIC_P");
            break;
        case PAZAAK_CARD_NONE + 1:
            res = const_cast<char*>("");
            break;
        default:
            res = const_cast<char*>("PCARDS_BACK_P");
            break;
    }
    m_border.m_params.SetFillImage(res);
#endif
}

void CSWGuiPazaakCard::Draw(float f) {
    if (m_tail.bActive) {
        // Active cards paint both chrome borders themselves...
        m_border.Draw(f);
        m_borderHilight.Draw(f);
    } else {
        // ...inactive cards fall back to the button's own Draw, which paints only the main border.
        CSWGuiButton::Draw(f);
    }
}

void CSWGuiPazaakCard::DrawDragDrop(int x, int y) {
    if (!(g_pGuiMan->m_pMouseCaptureObject == this && g_pGuiMan->m_nCaptureFlags == 1)) {
        // When this is not the captured drag source, nothing is dragging, so clear the ghost latch.
        g_pGuiMan->m_pDragDropControl = 0;
    } else {
        // Reposition the card and its caption for the drag, then put both back.
        int ow = m_border.m_extent.w;
        int oh = m_border.m_extent.h;
        int ox = m_border.m_extent.x;
        int oy = m_border.m_extent.y;
        int nx = x - ow / 2;
        int ny = y - oh / 2;
        m_border.m_extent.x = nx;
        m_border.m_extent.y = ny;
        m_border.Draw(0.0f);

        CSWGuiExtent saved = m_label.m_extent;
        CSWGuiExtent cur = m_label.m_extent;
        cur.x += nx - ox;
        cur.y += ny - oy;
        m_label.SetExtent(cur);
        m_label.Draw(0.0f);
        m_label.SetExtent(saved);

        m_border.m_extent.x = ox;
        m_border.m_extent.y = oy;
        m_border.m_extent.w = ow;
        m_border.m_extent.h = oh;
    }
}

void CSWGuiPazaakCard::HandleInputEvent(int type, int val) {
    if (type == INPUTEVENT_GUI_A)
        CSWGuiNavigable::HandleInputEvent(type, val);
    else
        CSWGuiButton::HandleInputEvent(type, val);
}

void CSWGuiPazaakCard::HandleLMouseDown() {
    m_dragStartPos.x = g_pGuiMan->m_currentMousePos.x;
    m_dragStartPos.y = g_pGuiMan->m_currentMousePos.y;
    CSWGuiControl::HandleLMouseDown();
}

int CSWGuiPazaakCard::HandleMouseCapturedMovement(int x, int y) {
    if (m_bDragLatch && g_pGuiMan->m_nCaptureFlags == 1 && g_pGuiMan->m_pDragDropControl != this) {
        // No fill image yet => nothing to drag (an unskinned card).
        if (m_border.m_params.m_fillImage.GetResRef()[0] != 0) {
            // Latch as the drag ghost once the pointer leaves the dead zone.
            if (abs(x - m_dragStartPos.x) > 12 || abs(y - m_dragStartPos.y) > 12)
                g_pGuiMan->m_pDragDropControl = this;
        }
    }
    return 0;
}

void CSWGuiPazaakCard::HandleLMouseUp() {
    if (g_pGuiMan->m_pDragDropControl == this) {
        // We were the drag ghost, so clear the latch, tell the input system the drag ended, release
        // the mouse and drop focus.
        g_pGuiMan->m_pDragDropControl = 0;
        HandleInputEvent(SWGUIEVENT_CARD_DROPPED, 1);
        g_pGuiMan->ReleaseMouse(this);
        HandleLoseMouseFocus();
    } else {
        CSWGuiControl::HandleLMouseUp();
    }
}

int CSWGuiPazaakCard::GetIsSelectable() {
    // Selectable only while enabled and the inherited control is enabled too.
    return m_bEnabled & m_tail.bEnabled;
}

CSWGuiPazaakCard::CSWGuiPazaakCard() {
    m_bDragLatch = 1;
    m_bEnabled   = 1;
    CPazaakCard empty;
    empty.m_nCardType = PAZAAK_CARD_NONE;
    empty.m_bIsNegative = 0;
#if !KOTOR1
    empty.m_nValue = 0;
#endif
    m_card = empty;
    m_label.m_tail.bIgnoreMouse = 1;
}







void CSWGuiTutorial::ShowHelp(uint64_t nHelpStrRef, uint64_t nOkStrRef,
                              uint64_t nCancelStrRef)
{
    m_helpText.m_count = 0;
    m_nCurrentHelp = 0;
    m_pAnchorControl = 0;
    // If it is already on screen, take it down first so AddPanel below re-pushes it on top.
    if (m_stateFlags & PANEL_REMOVE_MASK)
    {
        m_stateFlags &= ~PANEL_REMOVE_STATE_MASK;
        m_pGuiManager->RemovePanel(this);
    }
    if (!m_bEnabled)
        return;

    m_helpText.Add(nHelpStrRef);
    // For the single-page spelling, hide cancel and caption the remaining button "Next".
    if (nOkStrRef == 0xffffffff && nCancelStrRef == STRREF_PAZAAK_CANCEL)
    {
        SetAllowCancel(0);
        m_btnOk.m_text.m_params.SetStrRef(STRREF_CONTINUE);
    }
    else
    {
        SetAllowCancel(1);
        m_btnOk.m_text.m_params.SetStrRef(nOkStrRef);
        m_btnCancel.m_text.m_params.SetStrRef(nCancelStrRef);
    }
    SetMessage(nHelpStrRef);
    m_pGuiManager->AddPanel(this, 1, 1);
}

void CSWGuiTutorial::SetBButtonEnabled(int bEnabled)
{
    SetAllowCancel(bEnabled);
}

void CSWGuiTutorial::ShowMultipleHelp(const uint64_t* panStrRefs, int nCount)
{
    if (!m_bEnabled)
        return;
    // The first page goes through ShowHelp (which resets the list and pushes the panel); the rest
    // are appended behind it, and the cancel button becomes "Back".
    ShowHelp(panStrRefs[0], 0xffffffff, STRREF_PAZAAK_CANCEL);
    for (int i = 1; i < nCount; i++)
        m_helpText.Add(panStrRefs[i]);
    m_btnCancel.m_text.m_params.SetStrRef(STRREF_PAZAAK_BACK);
}

void CSWGuiTutorial::PlaceRightOf(CSWGuiControl* pControl)
{
    CSWGuiExtent extent = pControl->m_extent;
    int nX = extent.x + extent.w;
    int nY = extent.y + extent.h / 2;
    // The control's extent is panel-relative, so add the owning panel's own offset back in.
    if (pControl->m_pContainer)
    {
        CSWGuiPanel* pPanel = pControl->m_pContainer->AsSWGuiPanel();
        if (pPanel)
            pPanel->GetExtentAccountingForPanelOffset(&extent);
        nX = extent.x + nX;
        nY = extent.y + nY;
    }
    extent = m_extent;
    extent.x = nX;
    extent.y = nY - extent.h / 2;
    SetExtent(extent);
}

void CSWGuiTutorial::PlaceAbove(CSWGuiControl* pControl)
{
    m_pAnchorControl = pControl;
    CSWGuiExtent extent = pControl->m_extent;
    int nX = extent.x;
    int nY = extent.y;
    if (pControl->m_pContainer)
    {
        CSWGuiPanel* pPanel = pControl->m_pContainer->AsSWGuiPanel();
        if (pPanel)
            pPanel->GetExtentAccountingForPanelOffset(&extent);
        nX = extent.x + nX;
        nY = extent.y + nY;
    }
    extent = m_extent;
    extent.x = nX;
    extent.y = nY - extent.h;
    SetExtent(extent);
}

uint64_t CSWGuiTutorial::GetHelpText()
{
    if (m_nCurrentHelp >= m_helpText.m_count)
        return 0;
    return m_helpText.m_pData[m_nCurrentHelp];
}

void CSWGuiTutorial::HandleInputEvent(int nType, int nValue)
{
    if (nValue)
    {
        switch (nType)
        {
            // A / next: step one page towards the back, which also makes "Back" available.
            case INPUTEVENT_GUI_A:
            case SWGUIEVENT_MSGBOX_OK:
#if !KOTOR1  // K1: the pazaak tutorial is not interactive
                HandlePazaakTutorialDismissButton();
#endif
                if (m_nCurrentHelp < m_helpText.m_count - 1)
                {
                    m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
                    m_nCurrentHelp++;
                    SetAllowCancel(1);
                    int nIndex = m_nCurrentHelp;
                    SetMessage(m_helpText.m_pData[nIndex]);
                    if (m_pAnchorControl)
                        PlaceAbove(m_pAnchorControl);
                    return;
                }
                break;
            // B / back: step one page towards the front. Reaching page 0 takes the cancel button
            // away again, since there is nothing left to go back to.
            case INPUTEVENT_GUI_B:
            case INPUTEVENT_GUI_BACK:
            case SWGUIEVENT_MSGBOX_CANCEL:
                if (m_nCurrentHelp >= 1)
                {
                    m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
                    m_nCurrentHelp--;
                    if (!m_nCurrentHelp)
                        SetAllowCancel(0);
                    SetMessage(m_helpText.m_pData[m_nCurrentHelp]);
                    if (m_pAnchorControl)
                        PlaceAbove(m_pAnchorControl);
                    return;
                }
                break;
        }
    }
    CSWGuiMessageBox::HandleInputEvent(nType, nValue);
}


CSWGuiTutorial::CSWGuiTutorial(CSWGuiManager* pGuiManager) : CSWGuiMessageBox(pGuiManager)
{
    m_bEnabled = 1;
    m_nCurrentHelp = 0;
    m_pAnchorControl = 0;
#if !KOTOR1
    m_pPazaakGame = 0;
#endif
}

#ifdef K2_UI_XBOX
// The console wager popup loads pazaakwager_x in a sized window. The console popup has no buttons:
// the two arrows and the two captions bind into the PC's four button members so they stay tap
// targets with the PC handlers, and the two badges live in k2PazaakWagerBadgeStore.
namespace {
// Storage for the two badge labels the class has no member for (LBL_A, LBL_B): raw bytes and
// placement new, since static constructors do not run in this build. One popup exists at a time and
// each one rebuilds them.
alignas(16) unsigned char k2PazaakWagerBadgeStore[2 * sizeof(CSWGuiLabel)];
int k2PazaakWagerBadgeLive;

CSWGuiLabel* RebuildBadges() {
    CSWGuiLabel* p = reinterpret_cast<CSWGuiLabel*>(k2PazaakWagerBadgeStore);
    if (k2PazaakWagerBadgeLive)
        for (int i = 0; i < 2; i++)
            p[i].~CSWGuiLabel();
    for (int i = 0; i < 2; i++)
        new (&p[i]) CSWGuiLabel();
    k2PazaakWagerBadgeLive = 1;
    return p;
}
}  // namespace
#endif

CSWGuiWagerPopup::CSWGuiWagerPopup(CSWGuiManager* pManager, CSWGuiPazaakStart* pOwner, int nWager)
    : CSWGuiPanel(pManager) {
    m_nWagerMax = nWager;
    m_nWager = nWager;
    m_pOwner = pOwner;
#ifdef K2_UI_XBOX
    // Console: pazaakwager_x in a sized window; the background and bar bind first, then the
    // captions, the arrows and the two badges.
    const int nSavedGUIWidth  = g_nGUIWidth;
    const int nSavedGUIHeight = g_nGUIHeight;
    g_nGUIWidth  = 640;
    g_nGUIHeight = 480;
    StartLoadFromLayout(CResRef("pazaakwager_x"), 1, 1, 1);

    CSWGuiLabel* pBadges = RebuildBadges();
    InitControl(m_lblBg, CExoString("LBL_BG"), 1, 1, 0, 0, 0);
    InitControl(m_alblBar[0], CExoString("LBL_BAR1"), 1, 1, 0, 0, 0);
    InitControl(m_lblTitle, CExoString("LBL_TITLE"), 1, 1, 0, 0, 0);
    InitControl(m_lblMaximum, CExoString("LBL_MAXIMUM"), 1, 1, 0, 0, 0);
    InitControl(m_lblWagerVal, CExoString("LBL_WAGERVAL"), 1, 1, 0, 0, 0);
    InitControl(m_btnLess, CExoString("LBL_LESS"), 1, 1, 0, 0, 0);
    InitControl(m_btnMore, CExoString("LBL_MORE"), 1, 1, 0, 0, 0);
    InitControl(m_btnWager, CExoString("LBL_WAGER"), 1, 1, 0, 0, 0);
    InitControl(m_btnQuit, CExoString("LBL_QUIT"), 1, 1, 0, 0, 0);
    InitControl(pBadges[0], CExoString("LBL_A"), 1, 1, 0, 0, 0);
    InitControl(pBadges[1], CExoString("LBL_B"), 1, 1, 0, 0, 0);
    StopLoadFromLayout();
    g_nGUIWidth  = nSavedGUIWidth;
    g_nGUIHeight = nSavedGUIHeight;
#elif KOTOR1
    StartLoadFromLayout(CResRef("pazaakwager"), 1, 1, 1);

    InitControl(m_lblTitle, CExoString("LBL_TITLE"), 1, 1, 0, 0, 0);
    InitControl(m_lblMaximum, CExoString("LBL_MAXIMUM"), 1, 1, 0, 0, 0);
    InitControl(m_lblWagerVal, CExoString("LBL_WAGERVAL"), 1, 1, 0, 0, 0);
    InitControl(m_btnLess, CExoString("BTN_LESS"), 1, 1, 0, 0, 0);
    InitControl(m_btnMore, CExoString("BTN_MORE"), 1, 1, 0, 0, 0);
    InitControl(m_btnWager, CExoString("BTN_WAGER"), 1, 1, 0, 0, 0);
    InitControl(m_btnQuit, CExoString("BTN_QUIT"), 1, 1, 0, 0, 0);
    InitControl(m_lblBg, CExoString("LBL_BG"), 1, 1, 0, 0, 0);
    StopLoadFromLayout();

    // K1: rescale, widen the panel to the window and shift every control by half the gain.
#ifdef K2_QOL_FULLSCREEN   // desktop: the window can change size (swguioptions.cpp K1QolApplyDisplay)
    float s_fScale = static_cast<float>(g_SDL_mode.h) / 480.0f;
#else
    static float s_fScale = static_cast<float>(g_SDL_mode.h) / 480.0f;
#endif
    ScaleExtentForResolution(s_fScale);
    CSWGuiExtent extent = m_extent;
    int nShift = (g_SDL_mode.w - extent.w) / 2;
    extent.w = g_SDL_mode.w;
    SetExtent(extent);
    CSWGuiControl* apControls[8] = {&m_lblTitle, &m_lblMaximum, &m_lblWagerVal, &m_btnLess,
                                    &m_btnMore,  &m_btnWager,   &m_btnQuit,     &m_lblBg};
    for (int i = 0; i < 8; i++) {
        extent = apControls[i]->m_extent;
        extent.x += nShift;
        apControls[i]->SetExtent(extent);
    }
#else
    StartLoadFromLayout(CResRef("pazaakwager_p"), 1, 1, 1);

    InitControl(m_lblTitle, CExoString("LBL_TITLE"), 1, 1, 0, 0, 0);
    InitControl(m_lblMaximum, CExoString("LBL_MAXIMUM"), 1, 1, 0, 0, 0);
    InitControl(m_lblWagerVal, CExoString("LBL_WAGERVAL"), 1, 1, 0, 0, 0);
    InitControl(m_btnLess, CExoString("BTN_LESS"), 1, 1, 0, 0, 0);
    InitControl(m_btnMore, CExoString("BTN_MORE"), 1, 1, 0, 0, 0);
    InitControl(m_btnWager, CExoString("BTN_WAGER"), 1, 1, 0, 0, 0);
    InitControl(m_btnQuit, CExoString("BTN_QUIT"), 1, 1, 0, 0, 0);
    InitControl(m_alblBar[0], CExoString("LBL_BAR1"), 1, 1, 0, 0, 0);
    InitControl(m_lblBg, CExoString("LBL_BG"), 1, 1, 0, 0, 0);
    StopLoadFromLayout();
#endif


    m_btnLess.AddEvent(SWGUIEVENT_SPEED_BUTTON_LEFT, this,
                       static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiWagerPopup::HandleButtonLess));
    m_btnMore.AddEvent(SWGUIEVENT_SPEED_BUTTON_LEFT, this,
                       static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiWagerPopup::HandleButtonMore));
    m_btnWager.AddEvent(INPUTEVENT_GUI_A, this,
                        static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiWagerPopup::HandleButtonWager));
    m_btnQuit.AddEvent(INPUTEVENT_GUI_A, this,
                       static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiWagerPopup::HandleButtonQuit));
    m_btnLess.m_fStep = 0.06666667f;
    m_btnMore.m_fStep = 0.06666667f;
    m_btnLess.m_tail.bFocusOnHover = 0;
    m_btnMore.m_tail.bFocusOnHover = 0;
    m_btnWager.m_tail.bFocusOnHover = 0;
    m_btnQuit.m_tail.bFocusOnHover = 0;

    // The gold readout for the title bar follows client PC -> server id -> server creature ->
    // m_nGold, and is 0 when the lookup comes up empty.
    CSWCCreature* pPlayer = g_pAppManager->m_pClientExoApp->GetSWParty()->GetPlayerCharacter();
    uint64_t oidServer = g_pAppManager->m_pServerExoApp->ClientToServerObjectId(pPlayer->m_objectId);
    CSWSCreature* pPC = g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(oidServer);
    int nGold = 0;
    if (pPC)
        nGold = pPC->GetGold();

    // The wager readout, then the stakes banner, which is the first TLK strref, the maximum, a
    // newline, the second TLK strref and the gold.
    UpdateWagerText();
    CExoString sMaximum = g_pTlkTable->GetSimpleString(STRREF_MAXIMUM_WAGER) + CExoString(" ") +
                          CExoString(m_nWagerMax) + CExoString("\n") +
                          g_pTlkTable->GetSimpleString(STRREF_CREDITS_LABEL) + CExoString(" ") + CExoString(nGold);
    m_lblMaximum.m_text.m_params.SetText(sMaximum);
#if KOTOR1
    IosAddButtonIcon(&m_btnQuit, 'b');
    IosAddButtonIcon(&m_btnWager, 'a');
#endif
#ifdef K2_QOL_IMPROVEMENTS
    // Fit the title, the wager and the stakes banner into their layout boxes; the two buttons fit
    // themselves. The readout starts at the maximum, its widest value, and keeps this size as the
    // wager steps down and back.
    K2QolFitText(m_lblTitle.m_text, m_lblTitle.m_text.m_extent.h);
    K2QolFitText(m_lblWagerVal.m_text, m_lblWagerVal.m_text.m_extent.h);
    K2QolFitText(m_lblMaximum.m_text, m_lblMaximum.m_text.m_extent.h);
#endif
}

void CSWGuiWagerPopup::UpdateWagerText()
{
    m_lblWagerVal.m_text.m_params.SetText(CExoString(m_nWager));
}

void CSWGuiWagerPopup::HandleInputEvent(int nEvent, int nParam)
{
    if (nParam != 0) {
        switch (nEvent) {
        case INPUTEVENT_GUI_DPAD_LEFT:
        case INPUTEVENT_GUI_DPAD_DOWN:
        case INPUTEVENT_GUI_SCROLL_DOWN:
        case INPUTEVENT_GUI_SCROLL_LEFT:
        case INPUTEVENT_GUI_KEY_DOWN:
        case INPUTEVENT_GUI_KEY_LEFT:  // wager down (keys + the Less button's code)
            if (m_nWager >= 2) {
                m_pGuiManager->PlayGuiSound(GUISOUND_ENTERED_DEFAULT);
                --m_nWager;
                UpdateWagerText();
            }
            break;
        case INPUTEVENT_GUI_DPAD_RIGHT:
        case INPUTEVENT_GUI_DPAD_UP:
        case INPUTEVENT_GUI_SCROLL_UP:
        case INPUTEVENT_GUI_SCROLL_RIGHT:
        case INPUTEVENT_GUI_KEY_UP:
        case INPUTEVENT_GUI_KEY_RIGHT:  // wager up (keys + the More button's code)
            if (m_nWager < m_nWagerMax) {
                m_pGuiManager->PlayGuiSound(GUISOUND_ENTERED_DEFAULT);
                ++m_nWager;
                UpdateWagerText();
            }
            break;
        case INPUTEVENT_GUI_B:
        case INPUTEVENT_GUI_BACK: {  // the Quit button / its key equivalent: confirm through the shared box
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            CSWGuiMessageBox* pMsg = g_pAppManager->m_pClientExoApp->GetInGameGui()->m_pSoloModeQueryBox;
            pMsg->SetAllowCancel(1);
            pMsg->SetCallback(m_pOwner, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleQuitDialog), 0);
            pMsg->SetMessage(STRREF_QUIT_IS_FORFEIT);
#if !KOTOR1  // K1: the box keeps its own colours
            pMsg->SetMessageColors(CGuiInGame::COLOR_DARK_GOLD, CGuiInGame::COLOR_NEW_HIGHLIGHT);
#endif
            m_pGuiManager->AddPanel(pMsg, 1, 1);
        } break;
        case INPUTEVENT_GUI_A:
        case INPUTEVENT_GUI_START:  // the Wager button / its key equivalent: commit and leave
            m_pOwner->m_pPazaak->m_nWager = m_nWager;
            m_pOwner->SetActiveControl(&m_pOwner->m_aAvail[0], 0);
            m_pGuiManager->PlayGuiSound(GUISOUND_CLICKED_DEFAULT);
            m_pGuiManager->PopModalPanel();
            m_pGuiManager->RemovePanel(this);
            break;
        }
    }
    CSWGuiPanel::HandleInputEvent(nEvent, nParam);
}

void CSWGuiWagerPopup::Draw(float f)
{
    CSWGuiPanel::Draw(f);
}

#if KOTOR1
// Light an arrow button yellow for a quarter of a second; an arrow already lit is only re-armed.
void CSWGuiWagerPopup::FlashArrow(CSWGuiButton& button)
{
    int nCount = m_aArrowFlashes.m_count;
    for (int i = 0; i < nCount; i++) {
        if (m_aArrowFlashes[i].m_pButton == &button) {
            m_aArrowFlashes[i].m_fTimer = 0.25f;
            return;
        }
    }
    m_aArrowFlashes.SetSize(nCount + 1);
    m_aArrowFlashes[nCount].m_pButton = &button;
    m_aArrowFlashes[nCount].m_fTimer = 0.25f;
    button.m_border.m_params.m_color = CGuiInGame::COLOR_YELLOW;
    button.m_borderHilight.m_params.m_color = CGuiInGame::COLOR_YELLOW;
}
#endif


void CSWGuiActivatedButton::ActivateLabel(const Vector& pos) {
    m_fFlashTimer = 0.8f;
    m_labelPos = pos;
}

void CSWGuiActivatedButton::Draw(float dt) {
    float t = m_fFlashTimer;
    if (t >= 0.0f) {
        Vector color = CGuiInGame::DISABLED_TEXT;
        t -= dt;
        m_fFlashTimer = t;
        if (t < 0.0f) {
            // countdown finished: settle on the resting tint
            if (m_tail.bEnabled)
#if KOTOR1  // K1: blue, and the border colour is not touched
                color = CGuiInGame::COLOR_BLUE;
#else
                color = CGuiInGame::COLOR_PAZAAK_GOLD;
#endif
        } else {
            // 3 full sine pulses across the 0.8 s activation window
            float k = (sinf((t / 0.8f) * 2.0f * 3.14159265f * 3.0f) + 1.0f) * 0.5f;
            float s = 1.0f - k;
            color = m_labelPos * k + color * s;
        }
        m_text.m_params.SetColor(color);
#if !KOTOR1
        m_border.m_params.m_color = color;
#endif
    }
    CSWGuiButton::Draw(dt);
}

void CSWGuiActivatedButton::SetEnabled(int bEnabled) {
    CSWGuiButton::SetEnabled(bEnabled);
    if (m_fFlashTimer < 0.0f) {
#if KOTOR1  // K1 uses blue text and leaves the border colour alone
        m_text.m_params.SetColor(m_tail.bEnabled ? CGuiInGame::COLOR_BLUE
                                                 : CGuiInGame::DISABLED_TEXT);
#else
        m_text.m_params.SetColor(m_tail.bEnabled ? CGuiInGame::COLOR_PAZAAK_GOLD
                                                 : CGuiInGame::DISABLED_TEXT);
        m_border.m_params.m_color =
            (m_tail.bEnabled ? CGuiInGame::COLOR_PAZAAK_GOLD
                                                   : CGuiInGame::DISABLED_TEXT);
#endif
        SetActive(m_tail.bEnabled && this == g_pGuiMan->m_pMouseOverControl);
    }
}


//
// Deck-builder screen. Builds the match state and the wager popup when one is at stake, preloads
// the opponent's side deck, then pulls the layout and binds every control by name. OnPanelAdded
// does the runtime half of the setup.
CSWGuiPazaakStart::CSWGuiPazaakStart(CSWGuiManager* pManager, int nWager, int nOpponentDeck,
                                     int bTutorialsEnabled, unsigned long long oidPCCreature)
    : CSWGuiPanel(pManager), m_dialog(pManager), m_tutorial(pManager) {
    m_pWagerPopup = 0;
    m_pDragChosen = m_aChosen;
    m_pDragAvail  = m_aAvail;
    m_nSideDeckComplete = 0;

#if KOTOR1
    for (int i = 0; i < 18; i++)
        m_anCopies[i] = 0;
#else
    for (int i = 0; i < 24; i++)
        m_anCopies[i] = 0;
#endif

    for (int i = 0; i < 10; i++) {
        CPazaakCard empty;
        empty.m_nCardType = PAZAAK_CARD_NONE;
        empty.m_bIsNegative = 0;
#if !KOTOR1
        empty.m_nValue = 0;
#endif
        m_aSidedeck[i] = empty;
    }

    m_tutorial.m_bEnabled = bTutorialsEnabled;
    m_pPazaak = new CSWPazaak;
    m_pPazaak->m_nWager = nWager;
    m_pPazaak->m_oidOpponent = oidPCCreature;
    if (nWager >= 1) {
        m_pPazaak->m_nWager = 1;
        m_pWagerPopup = new CSWGuiWagerPopup(pManager, this, nWager);
    }

    CPazaakCard anInitial[10];
#if KOTOR1
    for (int i = 0; i < 10; i++)
        anInitial[i].m_bIsNegative = 0;
#endif
    m_pPazaak->LoadInitialSideDeck(nOpponentDeck, anInitial);
    CSWPazaak* pPazaak = m_pPazaak;
    pPazaak->m_opponent.ChooseSidedeck(anInitial);

#ifdef K2_UI_XBOX
    // Console: pazaaksetup_x is a 640x480 composition, so the load and the binds run inside a
    // sized window.
    const int nSavedGUIWidth  = g_nGUIWidth;
    const int nSavedGUIHeight = g_nGUIHeight;
    g_nGUIWidth  = 640;
    g_nGUIHeight = 480;
    StartLoadFromLayout(CResRef("pazaaksetup_x"), 1, 1, 1);
#elif KOTOR1
    StartLoadFromLayout(CResRef("pazaaksetup"), 1, 1, 1);
#else
    StartLoadFromLayout(CResRef("pazaaksetup_p"), 1, 1, 1);
#endif

#ifdef K2_UI_XBOX
    // In the console legend, the PC's Play and Clear Cards buttons become the A and X captions,
    // still tap targets with the PC handlers; the rest are labels.
    CSWGuiLabel* pLegend = RebuildLegend();
#endif
    CSWGuiPanel::InitControl(m_lblTitle, CExoString("LBL_TITLE"), 1, 1, 0, 0, 0);
#ifdef K2_UI_XBOX
    CSWGuiPanel::InitControl(m_btnAccept, CExoString("LBL_ATEXT"), 1, 1, 0, 0, 0);
    CSWGuiPanel::InitControl(m_btnClearCards, CExoString("LBL_XTEXT"), 1, 1, 0, 0, 0);
#else
    CSWGuiPanel::InitControl(m_btnAccept, CExoString("BTN_ATEXT"), 1, 1, 0, 0, 0);
#if !KOTOR1
    CSWGuiPanel::InitControl(m_btnClearCards, CExoString("BTN_CLEARCARDS"), 1, 1, 0, 0, 0);
#elif defined(K1_UI_XBOX)
    // xbox: the move button takes the PC layout's slot between the panes, as the Y legend.
    CSWGuiPanel::InitControl(m_btnMoveCard, CExoString("BTN_YTEXT"), 1, 1, 0, 0, 0);
    IosAddButtonIcon(&m_btnMoveCard, 'y');
    IosAddButtonIcon(&m_btnAccept, 'a');
#endif
#endif
    CSWGuiPanel::InitControl(m_lblLText, CExoString("LBL_LTEXT"), 1, 1, 0, 0, 0);
    CSWGuiPanel::InitControl(m_lblRText, CExoString("LBL_RTEXT"), 1, 1, 0, 0, 0);
#ifdef K2_UI_XBOX
    CSWGuiPanel::InitControl(pLegend[LEGEND_YTEXT], CExoString("LBL_YTEXT"), 1, 1, 0, 0, 0);
    CSWGuiPanel::InitControl(pLegend[LEGEND_YBUTTON], CExoString("LBL_YBUTTON"), 1, 1, 0, 0, 0);
    CSWGuiPanel::InitControl(pLegend[LEGEND_ABUTTON], CExoString("LBL_ABUTTON"), 1, 1, 0, 0, 0);
    CSWGuiPanel::InitControl(pLegend[LEGEND_XBUTTON], CExoString("LBL_XBUTTON"), 1, 1, 0, 0, 0);
    CSWGuiPanel::InitControl(pLegend[LEGEND_LBUTTON], CExoString("LBL_LBUTTON"), 1, 1, 0, 0, 0);
    CSWGuiPanel::InitControl(pLegend[LEGEND_RBUTTON], CExoString("LBL_RBUTTON"), 1, 1, 0, 0, 0);
#endif

    // For the chosen-side slots, name the card and its caption per slot, then wire the
    // pick/drop/move events.
    char achBtn[16];
    __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achBtn, s_achBtnChosen, 16);
    char achLbl[16];
    __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achLbl, s_achLblChosen, 16);
    for (int n = 0; n < 10; n++) {
        FormatInto(achBtn + 10, 6, "%d", n);
        FormatInto(achLbl + 10, 6, "%d", n);
        CSWGuiPanel::InitControl(m_aChosen[n], achBtn, 1, 1, 0, 0, 0);
        CSWGuiPanel::InitControl(m_aChosen[n].m_label, achLbl, 1, 1, 0, 0, 0);
        SetControlId(m_aChosen[n], n);
        m_aChosen[n].AddEvent(SWGUIEVENT_FOCUS, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::OnChosenCardEntered));
        m_aChosen[n].AddEvent(SWGUIEVENT_CARD_DROPPED, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleChosenCardDrop));
        m_aChosen[n].AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleMoveCard));
    }

    // In the avail-side grid, the card, its caption label and its count label take row/col-patched
    // names and get the same event trio with the avail handlers, plus the count label's highlight
    // bit.
    char achAvailBtn[16];
    __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achAvailBtn, s_achBtnAvail, 16);
    char achAvailLbl[16];
    __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achAvailLbl, s_achLblAvail, 16);
    char achNum[16];
    __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achNum, s_achLblAvailNum, 16);
#if KOTOR1
    for (int n = 0; n < 18; n++) {
#else
    for (int n = 0; n < 24; n++) {
#endif
        CSWGuiLabel* pCount = &m_aLabels[n];
        int nRow = n / 6;
        int nColumn = n % 6;
        FormatInto(achAvailBtn + 9, 7, "%d%d", nRow, nColumn);
        FormatInto(achAvailLbl + 9, 7, "%d%d", nRow, nColumn);
        FormatInto(achNum + 12, 4, "%d%d", nRow, nColumn);
        CSWGuiPanel::InitControl(m_aAvail[n], achAvailBtn, 1, 1, 0, 0, 0);
        CSWGuiPanel::InitControl(m_aAvail[n].m_label, achAvailLbl, 1, 1, 0, 0, 0);
        CSWGuiPanel::InitControl(*pCount, achNum, 1, 1, 0, 0, 0);
        SetControlId(m_aAvail[n], n);
        m_aAvail[n].AddEvent(SWGUIEVENT_FOCUS, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::OnAvailCardEntered));
        m_aAvail[n].AddEvent(SWGUIEVENT_CARD_DROPPED, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleAvailCardDrop));
        m_aAvail[n].AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleMoveCard));
        SetIgnoreMouse(*pCount, 1);
    }

#if !KOTOR1
    CSWGuiPanel::InitControl(m_lblHelp, CExoString("LBL_HELP"), 1, 1, 0, 0, 0);
#endif
    StopLoadFromLayout();
#if KOTOR1  // K1: rescale to the window, then hang the two side panels beside the 4:3 screen
#ifdef K2_UI_TOUCH
#ifdef K2_QOL_FULLSCREEN   // desktop: the window can change size (swguioptions.cpp K1QolApplyDisplay)
    float s_fScale = static_cast<float>(g_SDL_mode.h) / 624.0f;
#else
    static float s_fScale = static_cast<float>(g_SDL_mode.h) / 624.0f;
#endif
#else
    // pc / xbox: the 640x480 layout fills the height, between the side panels
#ifdef K2_QOL_FULLSCREEN   // desktop: the window can change size (swguioptions.cpp K1QolApplyDisplay)
    float s_fScale = static_cast<float>(g_SDL_mode.h) / 480.0f;
#else
    static float s_fScale = static_cast<float>(g_SDL_mode.h) / 480.0f;
#endif
#endif
    ScaleExtentForResolution(s_fScale);
    CSWGuiExtent extent;
    extent.w = static_cast<int>(ceilf(static_cast<float>(g_SDL_mode.h) * 204.0f / 512.0f));
    extent.h = g_SDL_mode.h;
    extent.x = static_cast<int>((static_cast<float>(g_SDL_mode.w) - ceilf(static_cast<float>(g_SDL_mode.h) * 4.0f / 3.0f)) * 0.5f -
                     static_cast<float>(extent.w));
    extent.y = 0;
    m_imgSideLeft.Initialize(extent, CSWGuiImageParams(CResRef("and_paz01_left"), 0, 0, 0.0f, SWGUIALIGN_MIDDLE | SWGUIALIGN_CENTER,
#ifdef K2_UI_TOUCH
                                                       1.0f, Vector(1.0f, 1.0f, 1.0f)));
#else
                                                       1.0f, K1PazaakSideColor("and_paz01_left")));
#endif
    extent.x = g_SDL_mode.w - extent.x - extent.w;
    m_imgSideRight.Initialize(extent, CSWGuiImageParams(CResRef("and_paz01_right"), 0, 0, 0.0f, SWGUIALIGN_MIDDLE | SWGUIALIGN_CENTER,
#ifdef K2_UI_TOUCH
                                                        1.0f, Vector(1.0f, 1.0f, 1.0f)));
#else
                                                        1.0f, K1PazaakSideColor("and_paz01_right")));
#endif
#endif
#ifdef K2_UI_XBOX
    g_nGUIWidth  = nSavedGUIWidth;
    g_nGUIHeight = nSavedGUIHeight;
#endif
#ifdef K2_QOL_IMPROVEMENTS
    // Fit the title and the pane captions into their layout boxes; the two button captions fit
    // themselves and LBL_HELP is fitted by UpdateHelpText.
    K2QolFitText(m_lblTitle.m_text, m_lblTitle.m_text.m_extent.h);
    K2QolFitText(m_lblLText.m_text, m_lblLText.m_text.m_extent.h);
    K2QolFitText(m_lblRText.m_text, m_lblRText.m_text.m_extent.h);
#ifdef K2_UI_XBOX
    K2QolFitText(pLegend[LEGEND_YTEXT].m_text, pLegend[LEGEND_YTEXT].m_text.m_extent.h);
#endif
#endif

#if KOTOR1  // K1: the move button carries HandleMoveCard, and there is no clear-cards button
    m_btnMoveCard.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleMoveCard));
    m_btnAccept.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleAcceptButton));
    m_btnMoveCard.SetFocusOnHover(0);
#else
    m_btnAccept.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::HandleAcceptButton));
    m_btnAccept.SetFocusOnHover(0);
    m_btnClearCards.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakStart::ClearSideDeck));
    m_btnClearCards.SetFocusOnHover(0);
#endif
    m_nFullScreenBGIndex = 2;
}

CSWGuiPazaakGame::CSWGuiPazaakGame(CSWGuiManager* pManager, CSWPazaak* pPazaak,
                                   int bTutorialsEnabled, unsigned long long oidOpponent)
#if KOTOR1
    : CSWGuiPanel(pManager), m_dialog(pManager), m_tutorial(pManager) {
    m_apszCueSounds[0] = const_cast<char*>("mgs_startturn");
    m_apszCueSounds[1] = const_cast<char*>("mgs_drawmain");
    m_apszCueSounds[2] = const_cast<char*>("mgs_playside");
    m_apszCueSounds[3] = const_cast<char*>("mgs_warnbust");
    m_pPazaak = pPazaak;
    m_nGameState = GAME_STATE_START_SET;
    m_fSequenceDelay = -1.0f;
    m_anTutorialState[0] = 0;
    m_anTutorialState[1] = -1;
    m_pszPendingSound = 0;
    m_nHandPickMode = 0;
#else
    : CSWGuiPanel(pManager), m_dialog(pManager), m_tutorial(pManager) {
    m_apszCueSounds[0] = const_cast<char*>("mgs_startturn");
    m_apszCueSounds[1] = const_cast<char*>("mgs_drawmain");
    m_apszCueSounds[2] = const_cast<char*>("mgs_playside");
    m_apszCueSounds[3] = const_cast<char*>("mgs_warnbust");
    m_pPazaak = pPazaak;
    m_nGameState = GAME_STATE_START_SET;
    m_fSequenceDelay = -1.0f;
    m_anTutorialState[0] = 0;
    m_anTutorialState[1] = -1;
    m_pszPendingSound = 0;
    m_nHandPickMode = 0;
#endif
    m_tutorial.SetCallback(this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleTutorialClose), 0);
#if !KOTOR1
    m_tutorial.m_pPazaakGame = this;
#endif
    m_tutorial.m_bEnabled    = bTutorialsEnabled;
    m_dialog.SetAllowCancel(0);

#ifdef K2_UI_XBOX
    // In the console layout, pazaakgame_x is authored at 640x480 while g_nGUIWidth/g_nGUIHeight are
    // pinned at 800x600 for the mobile layouts, and the load and every bind scale off those
    // globals, so the work runs inside a sized window. The console table has no End Turn, Stand or
    // flip/change buttons: its legend is five captions plus face-button badges.
    const int nSavedGUIWidth  = g_nGUIWidth;
    const int nSavedGUIHeight = g_nGUIHeight;
    g_nGUIWidth  = 640;
    g_nGUIHeight = 480;
    {
        CResRef res("pazaakgame_x");
        CSWGuiPanel::StartLoadFromLayout(res, 1, 1, 1);
    }
#else
    // Load the table layout; the binds below use its control tags.
    {
#if KOTOR1
        CResRef res("pazaakgame");
#else
        CResRef res("pazaakgame_p");
#endif
        CSWGuiPanel::StartLoadFromLayout(res, 1, 1, 1);
    }
#endif

    {
        CExoString s("LBL_PLRNAME");
        CSWGuiPanel::InitControl(m_lbl0, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_NPCNAME");
        CSWGuiPanel::InitControl(m_lbl1, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_PLRTOTAL");
        CSWGuiPanel::InitControl(m_lbl2, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_NPCTOTAL");
        CSWGuiPanel::InitControl(m_lbl3, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_PLRSIDEDECK");
        CSWGuiPanel::InitControl(m_lbl4, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_NPCSIDEDECK");
        CSWGuiPanel::InitControl(m_lbl5, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_PLRTURN");
        CSWGuiPanel::InitControl(m_lbl6, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_NPCTURN");
        CSWGuiPanel::InitControl(m_lbl7, s, 1, 1, 0, 0, 0);
    }

#if KOTOR1  // K1: the two turn indicators start hidden
    m_lbl6.m_tail.bVisible = 0;
    m_lbl7.m_tail.bVisible = 0;
#else
    // The turn-indicator card art goes into both turn labels' fill image.
    {
        CResRef res("PZ_PLAYERLITEOFF");
        m_lbl6.m_border.m_params.SetFillImage(res);
    }
    {
        CResRef res("PZ_PLAYERLITEOFF");
        m_lbl7.m_border.m_params.SetFillImage(res);
    }
#endif
    {
        CExoString s("LBL_PLRSCORE0");
        CSWGuiPanel::InitControl(m_aPlrScore[0], s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_PLRSCORE1");
        CSWGuiPanel::InitControl(m_aPlrScore[1], s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_PLRSCORE2");
        CSWGuiPanel::InitControl(m_aPlrScore[2], s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_NPCSCORE0");
        CSWGuiPanel::InitControl(m_aNpcScore[0], s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_NPCSCORE1");
        CSWGuiPanel::InitControl(m_aNpcScore[1], s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_NPCSCORE2");
        CSWGuiPanel::InitControl(m_aNpcScore[2], s, 1, 1, 0, 0, 0);
    }
#ifndef K2_UI_XBOX  // pazaakgame_x has none of these: its legend is bound after the card loops
    {
        CExoString s("LBL_FLIPICON");
        CSWGuiPanel::InitControl(m_blbl0, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_FLIPLEGEND");
        CSWGuiPanel::InitControl(m_blbl1, s, 1, 1, 0, 0, 0);
    }
#if !KOTOR1
    {
        CExoString s("LBL_CHANGEICON");
        CSWGuiPanel::InitControl(m_blbl2, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_CHANGELEGEND");
        CSWGuiPanel::InitControl(m_blbl3, s, 1, 1, 0, 0, 0);
    }
    {
        // The forfeit button is the ninth card button.
        CExoString s("BTN_FORFEITGAME");
        CSWGuiPanel::InitControl(m_btnForfeitGame, s, 1, 1, 0, 0, 0);
    }
#endif
#endif

    // The player-hand card slots each rebind the prebuilt card widget to its layout button and
    // label, then gate it.
    {
        // Patch the slot digit into the name templates.
        char achBtnPlr[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achBtnPlr, s_achBtnPlr, 16);
        char achBtnNpc[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achBtnNpc, s_achBtnNpc, 16);
        char achLblPlr[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achLblPlr, s_achLblPlr, 16);
        char achLblNpc[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achLblNpc, s_achLblNpc, 16);
        for (int n = 0; n < 9; n++) {
            CSWGuiPazaakCard* pNpcCard = &m_aNpcBoard[n];
            FormatInto(achBtnPlr + 7, 9, "%d", n);
            FormatInto(achBtnNpc + 7, 9, "%d", n);
            FormatInto(achLblPlr + 7, 9, "%d", n);
            FormatInto(achLblNpc + 7, 9, "%d", n);
            CSWGuiPanel::InitControl(m_aPlrBoard[n], achBtnPlr, 1, 1, 0, 0, 0);
            CSWGuiPanel::InitControl(m_aPlrBoard[n].m_label, achLblPlr, 1, 1, 0, 0, 0);
            CSWGuiPanel::InitControl(*pNpcCard, achBtnNpc, 1, 1, 0, 0, 0);
            CSWGuiPanel::InitControl(pNpcCard->m_label, achLblNpc, 1, 1, 0, 0, 0);
            SetIgnoreMouse(*pNpcCard, 1);
            m_aPlrBoard[n].SetEnabled(0);
            m_aPlrBoard[n].m_bDragLatch = 0;
        }
    }
    // For the side-deck slots and the flip/change button pairs, four iterations cover cards 9..12
    // of the player's side deck and 22..25 of the NPC's (nine hand plus four side per side), plus
    // the four flip and four change controls. The hand-card events bind to the player's side-deck
    // cards, not to any action button.
    {
        char achBtnPlrSD[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achBtnPlrSD, s_achBtnPlrSD, 16);
        char achBtnNpcSD[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achBtnNpcSD, s_achBtnNpcSD, 16);
        char achLblPlrSD[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achLblPlrSD, s_achLblPlrSD, 16);
        char achLblNpcSD[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achLblNpcSD, s_achLblNpcSD, 16);
#ifndef K2_UI_XBOX  // pazaakgame_x has no BTN_FLIPx / BTN_CHANGEx buttons
        char achBtnFlip[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achBtnFlip, s_achBtnFlip, 16);
#if !KOTOR1
        char achBtnChange[16];
        __builtin_memcpy(/* idiom-exempt: fixed 16-byte name template */achBtnChange, s_achBtnChange, 16);
#endif
#endif
        for (int n = 0; n < 4; n++) {
            CSWGuiPazaakCard* pNpcCard = &m_aNpcHand[n];
#if !KOTOR1 && !defined(K2_UI_XBOX)
            CSWGuiButton* pChange = &m_aCardButtonsB[n];
#endif
            FormatInto(achBtnPlrSD + 11, 5, "%d", n);
            FormatInto(achBtnNpcSD + 11, 5, "%d", n);
            FormatInto(achLblPlrSD + 11, 5, "%d", n);
            FormatInto(achLblNpcSD + 11, 5, "%d", n);
#ifndef K2_UI_XBOX
            FormatInto(achBtnFlip + 8, 8, "%d", n);
#if !KOTOR1
            FormatInto(achBtnChange + 10, 6, "%d", n);
#endif
#endif
            CSWGuiPanel::InitControl(m_aPlrHand[n], achBtnPlrSD, 1, 1, 0, 0, 0);
            CSWGuiPanel::InitControl(m_aPlrHand[n].m_label, achLblPlrSD, 1, 1, 0, 0, 0);
#ifndef K2_UI_XBOX
            CSWGuiPanel::InitControl(m_aCardButtonsA[n], achBtnFlip, 1, 1, 0, 0, 0);
#if KOTOR1  // K1: on a phone the flip buttons double in size about their centre
            int nScreenW, nScreenH;
            if (IosIsIphone(nScreenW, nScreenH)) {
                CSWGuiExtent extent = GetExtent(m_aCardButtonsA[n]);
                int nSize = extent.w;
                extent.w = nSize * 2;
                extent.h = nSize * 2;
                extent.x -= nSize / 2;
                extent.y -= nSize / 2;
                m_aCardButtonsA[n].SetExtent(extent);
                if (n == 1)
                    SetFillStyle(m_aPlrHand[n], 2);
            }
#else
            CSWGuiPanel::InitControl(*pChange, achBtnChange, 1, 1, 0, 0, 0);
#endif
#endif
            SetControlId(m_aPlrHand[n], n);
#ifndef K2_UI_XBOX
            SetControlId(m_aCardButtonsA[n], n);
#if !KOTOR1
            SetControlId(*pChange, n);
#endif
#endif
            CSWGuiPanel::InitControl(*pNpcCard, achBtnNpcSD, 1, 1, 0, 0, 0);
            CSWGuiPanel::InitControl(pNpcCard->m_label, achLblNpcSD, 1, 1, 0, 0, 0);
            // On the console table the side cards take no click event: A ends the turn there, and
            // the base panel would otherwise route A to the focused side card and play it. The
            // drag, double-click and right-click events stay, so touch can still drag or
            // double-tap a card onto the table.
#ifndef K2_UI_XBOX
            m_aPlrHand[n].AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleHandcardAction));
#endif
            m_aPlrHand[n].AddEvent(SWGUIEVENT_CARD_DROPPED, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleHandCardDrop));
            m_aPlrHand[n].AddEvent(SWGUIEVENT_DOUBLE_CLICK, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleHandCardDoubleClick));
            m_aPlrHand[n].AddEvent(INPUTEVENT_MOUSE_RIGHT, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleHandCardRightClick));
#if !KOTOR1  // K1 leaves bit 2 of the hand cards, flip buttons and action buttons set
            m_aPlrHand[n].SetFocusOnHover(0);
#endif
            SetIgnoreMouse(*pNpcCard, 1);
#ifndef K2_UI_XBOX
            m_aCardButtonsA[n].AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleFlipButtons));
#if !KOTOR1
            pChange->AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleChangeButtons));
            m_aCardButtonsA[n].SetFocusOnHover(0);
            pChange->SetFocusOnHover(0);
#endif
#endif
        }
    }

#ifdef K2_UI_XBOX
    // The console legend is ten controls where the PC table binds the flip/change buttons,
    // BTN_XTEXT/BTN_YTEXT and BTN_FORFEITGAME. The layout tags do not name the button they show, so
    // the caption text and badge fill carry the mapping. The four captions the PC table already has
    // buttons for keep their PC roles in m_aActionButtons; the fifth caption and the five badges
    // reuse members the console table leaves idle (the four flip/change icon labels and
    // m_aCardButtons[7]/[8]).
    {
        CExoString s("LBL_XBUTTON");
        CSWGuiPanel::InitControl(m_blbl0, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_XTEXT");
        CSWGuiPanel::InitControl(m_actbtn0, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_YBUTTON");
        CSWGuiPanel::InitControl(m_blbl1, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_YTEXT");
        CSWGuiPanel::InitControl(m_actbtn1, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_ABUTTON");
        CSWGuiPanel::InitControl(m_blbl2, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_ATEXT");
        CSWGuiPanel::InitControl(m_actbtn2, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_BBUTTON");
        CSWGuiPanel::InitControl(m_blbl3, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_BTEXT");
        CSWGuiPanel::InitControl(m_actbtn3, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_WBUTTON");
        CSWGuiPanel::InitControl(m_btnForfeitGame, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("LBL_WTEXT");
        CSWGuiPanel::InitControl(m_aCardButtonsB[3], s, 1, 1, 0, 0, 0);
    }
#else
    {
        CExoString s("BTN_XTEXT");
        CSWGuiPanel::InitControl(m_actbtn0, s, 1, 1, 0, 0, 0);
    }
    {
        CExoString s("BTN_YTEXT");
        CSWGuiPanel::InitControl(m_actbtn1, s, 1, 1, 0, 0, 0);
    }
#endif
#ifndef K2_UI_XBOX
    CSWGuiText* pText;
#endif
    CSWGuiPanel::StopLoadFromLayout();
#if KOTOR1  // K1: rescale to the window, then hang the two side panels beside the 4:3 table
#ifdef K2_UI_TOUCH
#ifdef K2_QOL_FULLSCREEN   // desktop: the window can change size (swguioptions.cpp K1QolApplyDisplay)
    float s_fScale = static_cast<float>(g_SDL_mode.h) / 720.0f;
#else
    static float s_fScale = static_cast<float>(g_SDL_mode.h) / 720.0f;
#endif
#else
    // pc / xbox: the 640x480 layout fills the height, between the side panels
#ifdef K2_QOL_FULLSCREEN   // desktop: the window can change size (swguioptions.cpp K1QolApplyDisplay)
    float s_fScale = static_cast<float>(g_SDL_mode.h) / 480.0f;
#else
    static float s_fScale = static_cast<float>(g_SDL_mode.h) / 480.0f;
#endif
#endif
    ScaleExtentForResolution(s_fScale);
    CSWGuiExtent extent;
    extent.w = static_cast<int>(ceilf(static_cast<float>(g_SDL_mode.h) * 204.0f / 512.0f));
    extent.h = g_SDL_mode.h;
    extent.x = static_cast<int>((static_cast<float>(g_SDL_mode.w) - ceilf(static_cast<float>(g_SDL_mode.h) * 4.0f / 3.0f)) * 0.5f -
                     static_cast<float>(extent.w));
    extent.y = 0;
    m_imgSideLeft.Initialize(extent, CSWGuiImageParams(CResRef("and_paz_left"), 0, 0, 0.0f, SWGUIALIGN_MIDDLE | SWGUIALIGN_CENTER,
#ifdef K2_UI_TOUCH
                                                       1.0f, Vector(1.0f, 1.0f, 1.0f)));
#else
                                                       1.0f, K1PazaakSideColor("and_paz_left")));
#endif
    extent.x = g_SDL_mode.w - extent.x - extent.w;
    m_imgSideRight.Initialize(extent, CSWGuiImageParams(CResRef("and_paz_right"), 0, 0, 0.0f, SWGUIALIGN_MIDDLE | SWGUIALIGN_CENTER,
#ifdef K2_UI_TOUCH
                                                        1.0f, Vector(1.0f, 1.0f, 1.0f)));
#else
                                                        1.0f, K1PazaakSideColor("and_paz_right")));
#endif
#endif
#ifdef K2_UI_XBOX
    g_nGUIWidth  = nSavedGUIWidth;
    g_nGUIHeight = nSavedGUIHeight;

    // The White/Black buttons do not exist on a modern pad: Flip and Change are driven by the
    // bumper events, so the badges show the left and right trigger glyphs.
    {
        CResRef res("uibut_LTrig");
        m_blbl3.m_border.m_params.SetFillImage(res);
    }
    {
        CResRef res("uibut_RTrig");
        m_btnForfeitGame.m_border.m_params.SetFillImage(res);
    }

    // Every caption is also a tap target. End Turn and Stand keep the PC handlers; Play, Flip and
    // Change go to HandleXButton, which dispatches on the caption tapped and acts on the side card
    // Draw last saw focused (recorded in m_aActionButtons[2].m_tail.nControlId).
#endif

    m_actbtn0.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleContinue));
    m_actbtn1.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleStand));
    m_actbtn2.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleXButton));
#ifdef K2_UI_XBOX
    m_actbtn3.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleXButton));
    m_aCardButtonsB[3].AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleXButton));
#else
    m_actbtn3.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleBlackButton));
#if !KOTOR1
    m_btnForfeitGame.AddEvent(INPUTEVENT_GUI_A, this, static_cast<void (CSWGuiObject::*)(CSWGuiControl*)>(&CSWGuiPazaakGame::HandleForfeitButton));
#endif
#endif
#if !KOTOR1
    m_actbtn0.m_tail.bFocusOnHover = 0;
    m_actbtn1.m_tail.bFocusOnHover = 0;
    m_actbtn2.m_tail.bFocusOnHover = 0;
    m_actbtn3.m_tail.bFocusOnHover = 0;
#ifdef K2_UI_XBOX
    m_aCardButtonsB[3].m_tail.bFocusOnHover   = 0;
    m_actbtn2.m_tail.nControlId = -1;
#else
    m_btnForfeitGame.m_tail.bFocusOnHover   = 0;
#endif
#endif

    // Fill the opponent's name plate, gender-parsing the name through the TLK singleton. The
    // player's own plate is filled by OnPanelAdded.
    CSWSCreature* pOpponent =
        g_pAppManager->m_pServerExoApp->GetCreatureByGameObjectID(oidOpponent);
    if (pOpponent) {
        CExoString strName = pOpponent->m_pStats->GetFullName();
#if !KOTOR1  // K1: the name is shown as is, with no gender-token parse
        g_pSWTlkTable->ParseStr(strName, pOpponent, 1, 1);
#endif
        m_lbl1.m_text.m_params.SetText(strName);
    }
#if KOTOR1 && defined(K1_UI_XBOX)
    // xbox: X ends the turn and Y stands (HandleInputEvent); A stays on the focused control.
    IosAddButtonIcon(&m_actbtn0, 'x');
    IosAddButtonIcon(&m_actbtn1, 'y');
#endif
    // When a caption cannot fit its button's extent height, center it instead of top-aligning.
#ifndef K2_UI_XBOX  // the console captions keep pazaakgame_x's own alignment
    pText = &m_actbtn0.m_text;
    if (pText->GetIdealHeight() > m_actbtn0.m_extent.h)
        m_actbtn0.m_text.m_params.SetAlignment(10);
    pText = &m_actbtn1.m_text;
    if (pText->GetIdealHeight() > m_actbtn1.m_extent.h)
        m_actbtn1.m_text.m_params.SetAlignment(10);
#endif
    m_nFullScreenBGIndex = 2;
#if !KOTOR1
    m_bPlayerStarts         = 1;
#ifndef K2_UI_XBOX  // console: m_aCardButtons[8] is the RB badge, and B is Forfeit
    AspyrAddButtonIcon(&m_btnForfeitGame, 'b');
#endif
#endif
}
