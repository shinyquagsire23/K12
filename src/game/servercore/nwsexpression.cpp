// The node list behind CSWSExpression's pattern matcher.

#include "k2stdint.h"
#include "port/aslpaths.h"
#include "nwsexpression.h"
#include "CExoArrayListImpl.h"

#include "port/libcstring.h"
#include "exostringinline.h"

CSWSExpressionNode::CSWSExpressionNode()
{
    m_pNext = NULL;
    m_nVisits = 0;
}

// The body is empty; only the m_sText teardown runs.
CSWSExpressionNode::~CSWSExpressionNode()
{
}

CSWSExpressionList::CSWSExpressionList() : m_pHead(NULL), m_pCursor(NULL), m_pTail(NULL)
{
}

CSWSExpressionList::~CSWSExpressionList()
{
}

// Frees every node from the head down, recursing into an alternation node's alternate chain
// first. The three anchors are left dangling for the owner to re-initialise.
void CSWSExpressionList::DeleteList()
{
    CSWSExpressionNode* pNode = m_pHead;
    while (pNode != NULL) {
        CSWSExpressionNode* pNext = pNode->m_pNext;
        if (pNode->m_nType == CSWSExpressionNode::NODE_ALTERNATION)
            DeleteAlternate(pNode->m_pAlternate);
        delete pNode;
        pNode = pNext;
    }
}

// Deletes an alternate chain as DeleteList does a main one. The two are separate because this one
// stops at the join node without freeing it, since that node is the point the alternate branches
// converge on and the main list still owns it.
void CSWSExpressionList::DeleteAlternate(CSWSExpressionNode* pNode)
{
    while (pNode != NULL) {
        if (pNode->m_nType == CSWSExpressionNode::NODE_JOIN)
            return;
        CSWSExpressionNode* pNext = pNode->m_pNext;
        if (pNode->m_nType == CSWSExpressionNode::NODE_ALTERNATION)
            DeleteAlternate(pNode->m_pAlternate);
        delete pNode;
        pNode = pNext;
    }
}

// Append after the cursor (not after the tail) and leave the cursor on the new node.
void CSWSExpressionList::AddNode(CSWSExpressionNode* pNode)
{
    if (m_pHead == NULL && m_pTail == NULL) {
        m_pHead = pNode;
        m_pTail = pNode;
        m_pCursor = pNode;
        return;
    }
    if (m_pCursor == m_pTail)
        m_pTail = pNode;
    pNode->m_pNext = m_pCursor->m_pNext;
    m_pCursor->m_pNext = pNode;
    m_pCursor = pNode;
}

void CSWSExpressionList::AddNodeToHead(CSWSExpressionNode* pNode)
{
    if (m_pHead == NULL && m_pTail == NULL) {
        m_pHead = pNode;
        m_pTail = pNode;
        m_pCursor = pNode;
        return;
    }
    if (m_pCursor == m_pHead)
        m_pCursor = pNode;
    pNode->m_pNext = m_pHead;
    m_pHead = pNode;
}


CSWSExpressionNode* CSWSExpression::NewNode(int nType)
{
    CSWSExpressionNode* pNode = new CSWSExpressionNode;
    pNode->m_nType = nType;
    return pNode;
}

CSWSExpression::CSWSExpression()
{
    m_pList = NULL;
    m_bCaseSensitive = 0;
    m_nId = 0;
}

// Tear down the compiled graph, then the captured match strings this class owns, then let the two
// members destroy themselves.
CSWSExpression::~CSWSExpression()
{
    if (m_pList != NULL) {
        m_pList->DeleteList();
        delete m_pList;
    }
    for (int i = 0; i < m_aMatchedStrings.m_count; i++)
        delete m_aMatchedStrings.m_pArray[i];
    m_aMatchedStrings.SetSize(0);
}

void CSWSExpression::ClearGraph()
{
    CSWSExpressionNode* pNode = m_pList->m_pHead;
    while (pNode != NULL) {
        if (pNode->m_nType == CSWSExpressionNode::NODE_ALTERNATION)
            ClearAlternate(pNode->m_pAlternate);
        pNode->m_nVisits = 0;
        pNode = pNode->m_pNext;
    }
}

void CSWSExpression::ClearAlternate(CSWSExpressionNode* pNode)
{
    while (pNode != NULL) {
        if (pNode->m_nType == CSWSExpressionNode::NODE_ALTERNATION)
            ClearAlternate(pNode->m_pAlternate);
        else if (pNode->m_nType == CSWSExpressionNode::NODE_JOIN)
            return;
        pNode->m_nVisits = 0;
        pNode = pNode->m_pNext;
    }
}

// Compile a pattern into a fresh match graph hung off m_pList.
//
// The pattern language, from the node types this builds:
//   '('  push a nested list;  ')'  pop it and splice it into its parent
//   '|'  alternation: wrap what the current list holds so far as a NODE_ALTERNATION whose
//        alternate chain is the old head, joined by a NODE_JOIN sentinel
//   '*X' a wildcard class: '**' any run, then *w, *p, *a, *n, *A
//   anything else accumulates into a literal run, flushed as one NODE_LITERAL when the next
//        character is a metacharacter or the string ends
// The graph is terminated with a NODE_ACCEPT.
//
// Returns 1 when the pattern is already compiled, 0 when it compiled, and five negative parse
// errors: -1000 ')' with no open '(', -1001 unbalanced '(' at the end, -1002 '|' with nothing to its
// left, -1003 trailing '*', -1004 unknown '*X' class.
static inline CSWSExpressionNode* ExprGetHead(CSWSExpressionList* p) { return p->m_pHead; }
static inline CSWSExpressionNode* ExprGetCurrent(CSWSExpressionList* p) { return p->m_pCursor; }
static inline CSWSExpressionNode* ExprGetTail(CSWSExpressionList* p) { return p->m_pTail; }
static inline void ExprSetHead(CSWSExpressionList* p, CSWSExpressionNode* n) { p->m_pHead = n; }
static inline void ExprSetCurrent(CSWSExpressionList* p, CSWSExpressionNode* n) { p->m_pCursor = n; }
static inline void ExprSetTail(CSWSExpressionList* p, CSWSExpressionNode* n) { p->m_pTail = n; }
static inline CSWSExpressionNode* ExprGetNext(CSWSExpressionNode* p) { return p->m_pNext; }
static inline void ExprSetNext(CSWSExpressionNode* p, CSWSExpressionNode* n) { p->m_pNext = n; }

int CSWSExpression::ParseString(CExoString sString)
{
    int i;
    char ch;
    char chNext;
    char chClass;
    if (m_bCaseSensitive == 0)
        sString = sString.LowerCase();

    if (m_sExpression == sString)
        return 1;

    if (m_pList != NULL) {
        m_pList->DeleteList();
        delete m_pList;
    }

    // The stack of open lists. Index 0 is the whole pattern, and every unmatched '(' pushes one.
    CExoArrayList<CSWSExpressionList*> aLists;
    aLists.Add(new CSWSExpressionList);

    // The literal run accumulated since the last flush.
    CExoArrayList<char> aChars;

    int nDepth = 0;
    int nLength = sString.GetLength();
    for (i = 0; i < nLength; i++) {
        ch = sString[i];
        switch (ch) {
        case '(':
            aLists.Add(new CSWSExpressionList);
            nDepth++;
            break;

        case ')': {
            if (nDepth < 1)
                return -1000;
            if (ExprGetHead(aLists[nDepth - 1]) == NULL) {
                ExprSetHead(aLists[nDepth - 1], ExprGetHead(aLists[nDepth]));
                ExprSetTail(aLists[nDepth - 1], ExprGetTail(aLists[nDepth]));
                ExprSetCurrent(aLists[nDepth - 1], ExprGetTail(aLists[nDepth]));
            } else {
                ExprSetNext(ExprGetTail(aLists[nDepth]), ExprGetNext(ExprGetCurrent(aLists[nDepth - 1])));
                if (ExprGetCurrent(aLists[nDepth - 1]) == ExprGetTail(aLists[nDepth - 1]))
                    ExprSetTail(aLists[nDepth - 1], ExprGetTail(aLists[nDepth]));
                ExprSetNext(ExprGetCurrent(aLists[nDepth - 1]), ExprGetHead(aLists[nDepth]));
                ExprSetCurrent(aLists[nDepth - 1], ExprGetTail(aLists[nDepth]));
            }
            delete aLists.m_pArray[nDepth];
            aLists.DelIndex(nDepth);
            nDepth--;
            break;
        }

        case '*': {
            i++;
            if (i >= nLength)
                return -1003;
            chClass = sString[i];
            switch (chClass) {
            case '*':
                aLists.m_pArray[nDepth]->AddNode(NewNode(CSWSExpressionNode::NODE_ANY_RUN));
                break;
            case 'A':
                aLists.m_pArray[nDepth]->AddNode(NewNode(CSWSExpressionNode::NODE_ALPHANUMERIC));
                break;
            case 'a':
                aLists.m_pArray[nDepth]->AddNode(NewNode(CSWSExpressionNode::NODE_LETTER));
                break;
            case 'p':
                aLists.m_pArray[nDepth]->AddNode(NewNode(CSWSExpressionNode::NODE_PUNCTUATION));
                break;
            case 'w':
                aLists.m_pArray[nDepth]->AddNode(NewNode(CSWSExpressionNode::NODE_SPACE));
                break;
            default:
                return -1004;
            case 'n':
                aLists.m_pArray[nDepth]->AddNode(NewNode(CSWSExpressionNode::NODE_DIGIT));
                break;
            }
            break;
        }

        case '|': {
            if (aLists.m_pArray[nDepth]->m_pHead == NULL)
                return -1002;
            CSWSExpressionNode* pJoin = NewNode(CSWSExpressionNode::NODE_JOIN);
            CSWSExpressionNode* pAlt = NewNode(CSWSExpressionNode::NODE_ALTERNATION);
            aLists.m_pArray[nDepth]->AddNode(pJoin);
            pAlt->m_pAlternate = aLists.m_pArray[nDepth]->m_pHead;
            pAlt->m_pNext = pJoin;
            aLists.m_pArray[nDepth]->m_pHead = pAlt;
            aLists.m_pArray[nDepth]->m_pCursor = pAlt;
            break;
        }

        default: {
            aChars.Add(ch);
            // Keep accumulating while the next character is another literal; otherwise flush the
            // run as one literal node.
            if (i + 1 < sString.GetLength()) {
                chNext = sString[i + 1];
                if (IsAToken(chNext) == 0)
                    break;
            }
            CSWSExpressionNode* pNode = NewNode(CSWSExpressionNode::NODE_LITERAL);
            CExoString sText(aChars.m_pArray, aChars.m_count);
            pNode->m_sText = sText;
            aChars.m_count = 0;
            aLists.m_pArray[nDepth]->AddNode(pNode);
            break;
        }
        }
    }

    if (nDepth > 0)
        return -1001;

    // Terminate with the accept node. With a tail already present it is linked in directly
    // rather than through AddNode, which would also move the insertion cursor.
    CSWSExpressionNode* pTail = aLists.m_pArray[0]->m_pTail;
    if (pTail != NULL)
        pTail->m_pNext = NewNode(CSWSExpressionNode::NODE_ACCEPT);
    else
        aLists.m_pArray[0]->AddNode(NewNode(CSWSExpressionNode::NODE_ACCEPT));

    m_pList = aLists.m_pArray[0];
    m_sExpression = sString;
    return 0;
}

// Run a subject past the compiled graph. Returns 1 on a match, 0 otherwise.
//
// This is a backtracking walk rather than an NFA simulation. aPath is the list of nodes on the path
// taken so far, nIndex the node last committed to, and each node records in m_nPos how far into the
// subject the match had got when the walk left it. On failure the walk pops aPath until it finds a
// node that can be retried: a literal never can, a wildcard or an alternation can, and m_nVisits
// selects the next alternative. m_nVisits resets to 0 whenever a node is entered forwards, so
// "visited again" means "backtracked into".
//
// aPath[0] is a throwaway join node that gives the backtrack walk a bottom to hit; it is deleted
// on the way out and never linked into the graph.
int CSWSExpression::TestString(const CExoString& sString, int bStoreMatches)
{
    CExoString sTest;
    if (m_bCaseSensitive)
        sTest = sString;
    else
        sTest = sString.LowerCase();

    if (m_pList == NULL)
        return 0;

    CSWSExpressionNode* pNode = m_pList->m_pHead;
    CExoArrayList<CSWSExpressionNode*> aPath;

    aPath.Add(NewNode(CSWSExpressionNode::NODE_JOIN));

    int nPos = 0;
    int nLen = sTest.GetLength();
    int nTop = 0;
    int bBacktrack = 0;

    while (pNode != NULL) {
        pNode->m_nVisits++;

        switch (pNode->m_nType) {
        case CSWSExpressionNode::NODE_ACCEPT:
            bBacktrack = 1;
            if (nPos == nLen) {
                if (bStoreMatches != 0) {
                    for (int j = 0; j < m_aMatchedStrings.m_count; j++) {
                        if (m_aMatchedStrings[j] != NULL)
                            delete m_aMatchedStrings[j];
                    }
                    m_aMatchedStrings.SetSize(0);

                    int k;
                    CSWSExpressionNode* pStacked;
                    int nCount;
                    int nStart = 0;

                    m_aMatchedStrings.Add(new CExoString(sString));

                    for (k = 1; k < aPath.m_count; k++) {
                        pStacked = aPath[k];
                        if (pStacked->m_nType != CSWSExpressionNode::NODE_ALTERNATION) {
                            nCount = pStacked->m_nPos - nStart;
                            m_aMatchedStrings.Add(new CExoString(sString.CStr() + nStart, nCount));
                            nStart = aPath[k]->m_nPos;
                        }
                    }
                }

                delete aPath[0];
                ClearGraph();
                return 1;
            }
            break;

        case CSWSExpressionNode::NODE_LITERAL: {
            aPath.Add(pNode);
            nTop++;

            int nTextLen = pNode->m_sText.GetLength();
            for (int i = 0; i < nTextLen; i++) {
                if (sTest[nPos + i] != pNode->m_sText[i]) {
                    bBacktrack = 1;
                    break;
                }
            }
            if (bBacktrack)
                break;

            nPos += nTextLen;
            pNode->m_nPos = nPos;
            pNode = pNode->m_pNext;
            break;
        }

        case CSWSExpressionNode::NODE_ANY_RUN:
            aPath.Add(pNode);
            nTop++;

            if (nPos == nLen && pNode->m_nVisits > 1) {
                delete aPath[0];
                ClearGraph();
                return 0;
            }
            if (pNode->m_nVisits > 1)
                nPos++;
            pNode->m_nPos = nPos;
            pNode = pNode->m_pNext;
            break;

        case CSWSExpressionNode::NODE_ALTERNATION:
            pNode->m_nPos = nPos;
            aPath.Add(pNode);
            nTop++;

            if (pNode->m_nVisits == 1) {
                pNode = pNode->m_pNext;
                break;
            }

            if (pNode->m_nVisits == 2) {
                pNode = pNode->m_pAlternate;
                break;
            }

            aPath.DelIndex(nTop);
            nTop--;
            bBacktrack = 1;
            break;

        case CSWSExpressionNode::NODE_SPACE:
        case CSWSExpressionNode::NODE_PUNCTUATION:
        case CSWSExpressionNode::NODE_LETTER:
        case CSWSExpressionNode::NODE_DIGIT:
        case CSWSExpressionNode::NODE_ALPHANUMERIC: {
            if (nPos == nLen) {
                delete aPath[0];
                ClearGraph();
                return 0;
            }

            aPath.Add(pNode);
            nTop++;

            char ch = sTest[nPos];

            if ((pNode->m_nType == CSWSExpressionNode::NODE_LETTER && ch >= 'a' && ch <= 'z') ||
                (pNode->m_nType == CSWSExpressionNode::NODE_DIGIT && ch >= '0' && ch <= '9') ||
                (pNode->m_nType == CSWSExpressionNode::NODE_ALPHANUMERIC &&
                 ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))) ||
                (pNode->m_nType == CSWSExpressionNode::NODE_SPACE && ch == ' ') ||
                (pNode->m_nType == CSWSExpressionNode::NODE_PUNCTUATION &&
                 (ch == '.' || ch == '?' || ch == '!'))) {
                nPos++;
                pNode->m_nPos = nPos;
                pNode = pNode->m_pNext;
                break;
            }

            aPath.DelIndex(nTop);
            nTop--;
            bBacktrack = 1;
            break;
        }

        default:
            pNode = pNode->m_pNext;
            break;
        }

        if (bBacktrack == 1) {
            bBacktrack = 0;
            do {
                pNode = aPath[nTop];
                nPos = pNode->m_nPos;
                aPath.DelIndex(nTop);
                nTop--;

                if (nTop < 0) {
                    delete pNode;
                    ClearGraph();
                    return 0;
                }
            } while (pNode->m_nType == CSWSExpressionNode::NODE_LITERAL);
        } else {
            pNode->m_nVisits = 0;
        }
    }

    delete aPath[0];
    ClearGraph();
    return 1;
}
