// CScriptCompilerInternal's parser: the shift-reduce parse of the token stream into a parse tree,
// the subroutine stack it runs on, and the parse-time identifier and global-variable bookkeeping.

#include "k2stdint.h"
#include "nwscriptinternal.h"

#include "exolocstringinternal.h"

#include "exofile.h"
#include "exoresman.h"
#include "gameobjectarray.h"
#include "restype.h"

#include "port/libcstring.h"

#include <stdio.h>
#include "exostringinline.h"

void CScriptCompilerInternal::TokenInitialize()
{
    m_nTokenType = TOKEN_NONE;
    m_nTokenLength = 0;
}

// Pushes one entry on the subroutine stack, doubling the table when it is full.
void CScriptCompilerInternal::PushSRStack(int nType, int nSubType, int nLocation, CScriptParseTreeNode* pNode)
{
    int nCapacity = m_nSubroutineStackCapacity;
    if (m_nSubroutineStackSize + 1 >= nCapacity) {
        int nNewCapacity = nCapacity * 2;
        CScriptSRStackEntry* pNewEntries = new CScriptSRStackEntry[nNewCapacity];
        for (int i = 0; i < nCapacity; i++) {
            pNewEntries[i].m_nType = m_pSubroutineStack[i].m_nType;
            pNewEntries[i].m_nSubType = m_pSubroutineStack[i].m_nSubType;
            pNewEntries[i].m_nLocation = m_pSubroutineStack[i].m_nLocation;
            pNewEntries[i].m_pNode = m_pSubroutineStack[i].m_pNode;
            pNewEntries[i].m_pReturnNode = m_pSubroutineStack[i].m_pReturnNode;
        }
        m_nSubroutineStackCapacity = nNewCapacity;
        delete[] m_pSubroutineStack;
        m_pSubroutineStack = pNewEntries;
    }
    m_nSubroutineStackSize = m_nSubroutineStackSize + 1;
    CScriptSRStackEntry& entry = m_pSubroutineStack[m_nSubroutineStackSize];
    entry.m_nType = nType;
    entry.m_nSubType = nSubType;
    entry.m_nLocation = nLocation;
    entry.m_pNode = pNode;
    entry.m_pReturnNode = 0;
}

int CScriptCompilerInternal::PopSRStack(int* pnType, int* pnSubType, int* pnLocation,
                                        CScriptParseTreeNode** ppNode, CScriptParseTreeNode** ppReturnNode)
{
    if (m_nSubroutineStackSize < 0)
        return 0;
    *pnType = m_pSubroutineStack[m_nSubroutineStackSize].m_nType;
    *pnSubType = m_pSubroutineStack[m_nSubroutineStackSize].m_nSubType;
    *pnLocation = m_pSubroutineStack[m_nSubroutineStackSize].m_nLocation;
    *ppNode = m_pSubroutineStack[m_nSubroutineStackSize].m_pNode;
    *ppReturnNode = m_pSubroutineStack[m_nSubroutineStackSize].m_pReturnNode;
    m_nSubroutineStackSize = m_nSubroutineStackSize - 1;
    return 1;
}

void CScriptCompilerInternal::ModifySRStackReturnTree(CScriptParseTreeNode* pReturnNode)
{
    if (m_nSubroutineStackSize >= 0)
        m_pSubroutineStack[m_nSubroutineStackSize].m_pReturnNode = pReturnNode;
}

// Allocates and initialises one parse-tree node.
CScriptParseTreeNode* CScriptCompilerInternal::CreateScriptParseTreeNode(int nType,
                                                                       CScriptParseTreeNode* pLeft,
                                                                       CScriptParseTreeNode* pRight)
{
    CScriptParseTreeNode* pNode = new CScriptParseTreeNode;
    pNode->m_nType = nType;
    pNode->m_pLeft = pLeft;
    pNode->m_pRight = pRight;
    pNode->m_nLine = m_nLine;
    pNode->m_nColumn = m_nColumn;
    return pNode;
}

// Deep copy of one parse tree.
CScriptParseTreeNode* CScriptCompilerInternal::DuplicateScriptParseTree(CScriptParseTreeNode* pNode)
{
    if (pNode == 0)
        return 0;
    CScriptParseTreeNode* pNew = new CScriptParseTreeNode();
    pNew->m_nType = pNode->m_nType;
    pNew->m_sName = pNode->m_sName;
    pNew->m_nValue = pNode->m_nValue;
    pNew->m_nCodeStart = pNode->m_nCodeStart;
    pNew->m_fValue = pNode->m_fValue;
    pNew->m_fVectorX = pNode->m_fVectorX;
    pNew->m_fVectorY = pNode->m_fVectorY;
    pNew->m_fVectorZ = pNode->m_fVectorZ;
    pNew->m_nLine = pNode->m_nLine;
    pNew->m_nColumn = pNode->m_nColumn;
    pNew->m_nResultType = pNode->m_nResultType;
    pNew->m_sResultStructureName = pNode->m_sResultStructureName;
    pNew->m_nSavedStackDepth = pNode->m_nSavedStackDepth;
    pNew->m_pLeft = DuplicateScriptParseTree(pNode->m_pLeft);
    pNew->m_pRight = DuplicateScriptParseTree(pNode->m_pRight);
    return pNew;
}

int CScriptCompilerInternal::CheckForBadLValue(CScriptParseTreeNode* pNode)
{
    if (pNode->m_nType == NODE_VARIABLE)
        return 0;
    if (pNode->m_nType == NODE_STRUCTURE_PART) {
        int bReturnValue = 1;
        CScriptParseTreeNode* p = pNode;
        while (p->m_pLeft != 0 && bReturnValue == 1) {
            p = p->m_pLeft;
            if (p->m_nType == NODE_VARIABLE)
                bReturnValue = 0;
        }
        return bReturnValue;
    }
    return 1;
}

// Runs the tokeniser-driven shift/reduce step, once per token: drains the subroutine stack,
// running one reduction rule per popped entry. A rule either pushes the next expected operand
// and returns 0 to wait for the next token, or reduces a construct and loops. Running the stack
// dry returns -2.
int CScriptCompilerInternal::GenerateParseTree()
{
    int nType;
    int nSubType;
    int nLocation;
    CScriptParseTreeNode* pNode;
    CScriptParseTreeNode* pReturnNode;
    int bAlwaysTrue = 1;
    while (bAlwaysTrue) {
        if (PopSRStack(&nType, &nSubType, &nLocation,
                       &pNode, &pReturnNode) == 0) {
            return -SCRIPT_ERROR_FATAL_COMPILER_ERROR;
        }
        switch (nType) {
        case GRAMMAR_CONSTANT:
            if (nSubType == 0 && nLocation == 0) {
                int nCount;
                if (m_nTokenType == TOKEN_LEFT_SQUARE) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CONSTANT_VECTOR, 0, 0);
                    pNewNode->m_fVectorX = 0.0f;
                    pNewNode->m_fVectorY = 0.0f;
                    pNewNode->m_fVectorZ = 0.0f;
                    PushSRStack(GRAMMAR_CONSTANT, 6, 2, pNewNode);
                    return 0;
                }
                if (m_nTokenType == TOKEN_NUMBER) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CONSTANT_INTEGER, 0, 0);
                    pNewNode->m_nValue = 0;
                    int nSign = 1;
                    for (nCount = 0; nCount < m_nTokenLength; ++nCount) {
                        if (m_szTokenText[nCount] == '-' && nCount == 0) {
                            nSign = -1;
                        } else {
                            pNewNode->m_nValue *= 10;
                            pNewNode->m_nValue += (m_szTokenText[nCount] - '0');
                        }
                    }
                    if (nSign == -1) {
                        pNewNode->m_nValue *= nSign;
                    }
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else if (m_nTokenType == TOKEN_HEX_NUMBER) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CONSTANT_INTEGER, 0, 0);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode->m_nValue = 0;
                    for (nCount = 2; nCount < m_nTokenLength; ++nCount) {
                        if (m_szTokenText[nCount] >= '0' && m_szTokenText[nCount] <= '9') {
                            pNewNode->m_nValue *= 16;
                            pNewNode->m_nValue += (m_szTokenText[nCount] - '0');
                        } else {
                            pNewNode->m_nValue *= 16;
                            pNewNode->m_nValue += 10 + (m_szTokenText[nCount] - 'a');
                        }
                    }
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else if (m_nTokenType == TOKEN_FLOAT) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CONSTANT_FLOAT, 0, 0);
                    pNewNode->m_fValue = ParseFloatFromTokenString();
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else if (m_nTokenType == TOKEN_STRING) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CONSTANT_STRING, 0, 0);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else if (m_nTokenType == KEYWORD_OBJECT_SELF) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CONSTANT_OBJECT, 0, 0);
                    pNewNode->m_nValue = 0;
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else if (m_nTokenType == KEYWORD_OBJECT_INVALID) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CONSTANT_OBJECT, 0, 0);
                    pNewNode->m_nValue = 1;
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER;
                }
            }
            if (nSubType == 6 && nLocation == 2) {
                if (m_nTokenType == TOKEN_RIGHT_SQUARE) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else if (m_nTokenType == TOKEN_FLOAT) {
                    pNode->m_fVectorX = ParseFloatFromTokenString();
                    PushSRStack(GRAMMAR_CONSTANT, 6, 3, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_CONSTANT_VECTOR;
                }
            }
            if (nSubType == 6 && nLocation == 3) {
                if (m_nTokenType == TOKEN_RIGHT_SQUARE) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else if (m_nTokenType == TOKEN_COMMA) {
                    PushSRStack(GRAMMAR_CONSTANT, 6, 4, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_CONSTANT_VECTOR;
                }
            }
            if (nSubType == 6 && nLocation == 4) {
                if (m_nTokenType == TOKEN_FLOAT) {
                    pNode->m_fVectorY = ParseFloatFromTokenString();
                    PushSRStack(GRAMMAR_CONSTANT, 6, 5, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_CONSTANT_VECTOR;
                }
            }
            if (nSubType == 6 && nLocation == 5) {
                if (m_nTokenType == TOKEN_RIGHT_SQUARE) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else if (m_nTokenType == TOKEN_COMMA) {
                    PushSRStack(GRAMMAR_CONSTANT, 6, 6, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_CONSTANT_VECTOR;
                }
            }
            if (nSubType == 6 && nLocation == 6) {
                if (m_nTokenType == TOKEN_FLOAT) {
                    pNode->m_fVectorZ = ParseFloatFromTokenString();
                    PushSRStack(GRAMMAR_CONSTANT, 6, 7, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_CONSTANT_VECTOR;
                }
            }
            if (nSubType == 6 && nLocation == 7) {
                if (m_nTokenType == TOKEN_RIGHT_SQUARE) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_CONSTANT_VECTOR;
                }
            }
            break;

        case GRAMMAR_PRIMARY_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_NUMBER ||
                    m_nTokenType == TOKEN_HEX_NUMBER ||
                    m_nTokenType == TOKEN_FLOAT ||
                    m_nTokenType == TOKEN_STRING ||
                    m_nTokenType == KEYWORD_OBJECT_SELF ||
                    m_nTokenType == KEYWORD_OBJECT_INVALID ||
                    m_nTokenType == TOKEN_LEFT_SQUARE) {
                    PushSRStack(GRAMMAR_PRIMARY_EXPRESSION, 2, 1, 0);
                    PushSRStack(GRAMMAR_CONSTANT, 0, 0, 0);
                } else if (m_nTokenType == TOKEN_VARIABLE) {
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_VARIABLE, 0, 0);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode2->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    ModifySRStackReturnTree(pNewNode2);
                    return 0;
                } else if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    PushSRStack(GRAMMAR_PRIMARY_EXPRESSION, 3, 2, 0);
                    PushSRStack(GRAMMAR_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_INTEGER_IDENTIFIER ||
                         m_nTokenType == TOKEN_FLOAT_IDENTIFIER ||
                         m_nTokenType == TOKEN_STRING_IDENTIFIER ||
                         m_nTokenType == TOKEN_VOID_IDENTIFIER ||
                         m_nTokenType == TOKEN_OBJECT_IDENTIFIER ||
                         m_nTokenType == TOKEN_STRUCTURE_IDENTIFIER ||
                         (m_nTokenType >= TOKEN_ENGINE_STRUCTURE0_IDENTIFIER &&
                          m_nTokenType <= TOKEN_ENGINE_STRUCTURE9_IDENTIFIER)) {
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_ACTION_ID, 0, 0);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode2->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_ACTION, 0, pNewNode2);
                    if (m_nTokenType == TOKEN_VOID_IDENTIFIER) {
                        CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_ACTION_PARAMETER, pNewNode, 0);
                        PushSRStack(GRAMMAR_PRIMARY_EXPRESSION, 5, 2, pNewNode3);
                    } else {
                        PushSRStack(GRAMMAR_PRIMARY_EXPRESSION, 1, 2, pNewNode);
                    }
                    return 0;
                } else {
                    return -SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER;
                }
            }
            if (nSubType == 1 && nLocation == 2) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    PushSRStack(GRAMMAR_PRIMARY_EXPRESSION, 1, 3, pNode);
                    PushSRStack(GRAMMAR_ARGUMENT_LIST, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_LEFT_BRACKET_ON_ARG_LIST;
                }
            }
            if (nSubType == 1 && nLocation == 3) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    pNode->m_pLeft = pReturnNode;
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_RIGHT_BRACKET_ON_ARG_LIST;
                }
            }
            if (nSubType == 5 && nLocation == 2) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    PushSRStack(GRAMMAR_PRIMARY_EXPRESSION, 5, 3, pNode);
                    PushSRStack(GRAMMAR_ARGUMENT_LIST, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_LEFT_BRACKET_ON_ARG_LIST;
                }
            }
            if (nSubType == 5 && nLocation == 3) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    pNode->m_pLeft->m_pLeft = pReturnNode;
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_RIGHT_BRACKET_ON_ARG_LIST;
                }
            }
            if (nSubType == 2 && nLocation == 1) {
                ModifySRStackReturnTree(pReturnNode);
            }
            if (nSubType == 3 && nLocation == 2) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    ModifySRStackReturnTree(pReturnNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER;
                }
            }
            break;

        case GRAMMAR_POSTFIX_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_POSTFIX_EXPRESSION, 1, 2, 0);
                PushSRStack(GRAMMAR_PRIMARY_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 2) || nLocation == 4) {
                if (m_nTokenType == TOKEN_PERIOD) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_STRUCTURE_PART, 0, 0);
                    if (nLocation == 4) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    } else if (pNode != 0 && pReturnNode == 0) {
                        pNewNode->m_pLeft = pNode;
                    } else {
                        pNewNode->m_pLeft = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_POSTFIX_EXPRESSION, 2, 4, pNewNode);
                    PushSRStack(GRAMMAR_POSTFIX_EXPRESSION, 2, 3, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_PLUS_PLUS) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_POST_INCREMENT, 0, 0);
                    if (nLocation == 4) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    } else {
                        pNewNode->m_pLeft = pReturnNode;
                    }
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else if (m_nTokenType == TOKEN_MINUS_MINUS) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_POST_DECREMENT, 0, 0);
                    if (nLocation == 4) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    } else {
                        pNewNode->m_pLeft = pReturnNode;
                    }
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else {
                    if (nLocation == 4) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            if (nSubType == 2 && nLocation == 3) {
                CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_VARIABLE, 0, 0);
                m_szTokenText[m_nTokenLength] = 0;
                pNewNode2->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                ModifySRStackReturnTree(pNewNode2);
                return 0;
            }
            break;

        case GRAMMAR_UNARY_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_MINUS) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_NEGATE, 0, 0);
                    PushSRStack(GRAMMAR_UNARY_EXPRESSION, 1, 1, pNewNode);
                    PushSRStack(GRAMMAR_POSTFIX_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_TILDE) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_ONES_COMPLEMENT, 0, 0);
                    PushSRStack(GRAMMAR_UNARY_EXPRESSION, 2, 1, pNewNode);
                    PushSRStack(GRAMMAR_POSTFIX_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_EXCLAMATION) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_BOOLEAN_NOT, 0, 0);
                    PushSRStack(GRAMMAR_UNARY_EXPRESSION, 3, 1, pNewNode);
                    PushSRStack(GRAMMAR_POSTFIX_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_PLUS_PLUS) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_PRE_INCREMENT, 0, 0);
                    PushSRStack(GRAMMAR_UNARY_EXPRESSION, 4, 1, pNewNode);
                    PushSRStack(GRAMMAR_POSTFIX_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_MINUS_MINUS) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_PRE_DECREMENT, 0, 0);
                    PushSRStack(GRAMMAR_UNARY_EXPRESSION, 5, 1, pNewNode);
                    PushSRStack(GRAMMAR_POSTFIX_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_UNARY_EXPRESSION, 6, 1, 0);
                    PushSRStack(GRAMMAR_POSTFIX_EXPRESSION, 0, 0, 0);
                }
            }
            if ((nSubType >= 1 && nSubType <= 5) && nLocation == 1) {
                pNode->m_pLeft = pReturnNode;
                ModifySRStackReturnTree(pNode);
            }
            if (nSubType == 6 && nLocation == 1) {
                ModifySRStackReturnTree(pReturnNode);
            }
            break;

        case GRAMMAR_MULTIPLICATIVE_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_MULTIPLICATIVE_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_UNARY_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_ASTERISK) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_MULTIPLY, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_MULTIPLICATIVE_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_UNARY_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_DIVIDE) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_DIVIDE, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_MULTIPLICATIVE_EXPRESSION, 3, 3, pNewNode);
                    PushSRStack(GRAMMAR_UNARY_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_PERCENT) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_MODULUS, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_MULTIPLICATIVE_EXPRESSION, 4, 3, pNewNode);
                    PushSRStack(GRAMMAR_UNARY_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_ADDITIVE_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_ADDITIVE_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_MULTIPLICATIVE_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_PLUS) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_ADD, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_ADDITIVE_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_MULTIPLICATIVE_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_MINUS) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_SUBTRACT, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_ADDITIVE_EXPRESSION, 3, 3, pNewNode);
                    PushSRStack(GRAMMAR_MULTIPLICATIVE_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_SHIFT_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_SHIFT_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_ADDITIVE_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_SHIFT_LEFT) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_SHIFT_LEFT, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_SHIFT_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_ADDITIVE_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_SHIFT_RIGHT) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_SHIFT_RIGHT, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_SHIFT_EXPRESSION, 3, 3, pNewNode);
                    PushSRStack(GRAMMAR_ADDITIVE_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_TRIPLE_SHIFT_RIGHT) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_UNSIGNED_SHIFT_RIGHT, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_SHIFT_EXPRESSION, 4, 3, pNewNode);
                    PushSRStack(GRAMMAR_ADDITIVE_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_RELATIONAL_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_RELATIONAL_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_SHIFT_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_GREATER_EQUAL) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_GREATER_EQUAL, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_RELATIONAL_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_SHIFT_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_LESS_EQUAL) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_LESS_EQUAL, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_RELATIONAL_EXPRESSION, 3, 3, pNewNode);
                    PushSRStack(GRAMMAR_SHIFT_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_LESS_THAN) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_LESS_THAN, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_RELATIONAL_EXPRESSION, 4, 3, pNewNode);
                    PushSRStack(GRAMMAR_SHIFT_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_GREATER_THAN) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_GREATER_THAN, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_RELATIONAL_EXPRESSION, 5, 3, pNewNode);
                    PushSRStack(GRAMMAR_SHIFT_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_EQUALITY_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_EQUALITY_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_RELATIONAL_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_NOT_EQUAL) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_NOT_EQUAL, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_EQUALITY_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_RELATIONAL_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_EQUAL) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_EQUAL, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_EQUALITY_EXPRESSION, 3, 3, pNewNode);
                    PushSRStack(GRAMMAR_RELATIONAL_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_BOOLEAN_AND_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_BOOLEAN_AND_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_EQUALITY_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_AMPERSAND) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_BOOLEAN_AND, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_BOOLEAN_AND_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_EQUALITY_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_EXCLUSIVE_OR_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_EXCLUSIVE_OR_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_BOOLEAN_AND_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_CARAT) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_EXCLUSIVE_OR, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_EXCLUSIVE_OR_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_BOOLEAN_AND_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_INCLUSIVE_OR_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_INCLUSIVE_OR_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_EXCLUSIVE_OR_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_VERTICAL_BAR) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_INCLUSIVE_OR, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_INCLUSIVE_OR_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_EXCLUSIVE_OR_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_LOGICAL_AND_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_LOGICAL_AND_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_INCLUSIVE_OR_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_LOGICAL_AND) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_LOGICAL_AND, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_LOGICAL_AND_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_INCLUSIVE_OR_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_LOGICAL_OR_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_LOGICAL_OR_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_LOGICAL_AND_EXPRESSION, 0, 0, 0);
            }
            if ((nSubType == 1 && nLocation == 1) || nLocation == 3) {
                if (m_nTokenType == TOKEN_LOGICAL_OR) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_LOGICAL_OR, pReturnNode, 0);
                    if (nLocation == 3) {
                        pNewNode->m_pLeft = pNode;
                        pNewNode->m_pLeft->m_pRight = pReturnNode;
                    }
                    PushSRStack(GRAMMAR_LOGICAL_OR_EXPRESSION, 2, 3, pNewNode);
                    PushSRStack(GRAMMAR_LOGICAL_AND_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (nLocation == 3) {
                        pNode->m_pRight = pReturnNode;
                        ModifySRStackReturnTree(pNode);
                    } else {
                        ModifySRStackReturnTree(pReturnNode);
                    }
                }
            }
            break;

        case GRAMMAR_CONDITIONAL_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_CONDITIONAL_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_LOGICAL_OR_EXPRESSION, 0, 0, 0);
            }
            if (nSubType == 1 && nLocation == 1) {
                if (m_nTokenType == TOKEN_QUESTION_MARK) {
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_CONDITIONAL_CONDITION, pReturnNode, 0);
                    CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_CONDITIONAL_CHOICE, 0, 0);
                    CScriptParseTreeNode* pNewNode1 = CreateScriptParseTreeNode(NODE_CONDITIONAL_BLOCK, pNewNode2, pNewNode3);
                    PushSRStack(GRAMMAR_CONDITIONAL_EXPRESSION, 2, 3, pNewNode1);
                    PushSRStack(GRAMMAR_CONDITIONAL_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    ModifySRStackReturnTree(pReturnNode);
                }
            }
            if (nSubType == 2 && nLocation == 3) {
                if (m_nTokenType != TOKEN_COLON) {
                    return -SCRIPT_ERROR_CONDITIONAL_REQUIRES_SECOND_EXPRESSION;
                }
                pNode->m_pRight->m_pLeft = pReturnNode;
                PushSRStack(GRAMMAR_CONDITIONAL_EXPRESSION, 2, 5, pNode);
                PushSRStack(GRAMMAR_CONDITIONAL_EXPRESSION, 0, 0, 0);
                return 0;
            }
            if (nSubType == 2 && nLocation == 5) {
                pNode->m_pRight->m_pRight = pReturnNode;
                ModifySRStackReturnTree(pNode);
            }
            break;

        case GRAMMAR_ASSIGNMENT_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_ASSIGNMENT_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_CONDITIONAL_EXPRESSION, 0, 0, 0);
            }
            if (nSubType == 1 && nLocation == 1) {
                if (m_nTokenType != TOKEN_ASSIGN &&
                    m_nTokenType != TOKEN_MINUS_ASSIGN &&
                    m_nTokenType != TOKEN_PLUS_ASSIGN &&
                    m_nTokenType != TOKEN_ASTERISK_ASSIGN &&
                    m_nTokenType != TOKEN_SLASH_ASSIGN &&
                    m_nTokenType != TOKEN_PERCENT_ASSIGN &&
                    m_nTokenType != TOKEN_AMPERSAND_ASSIGN &&
                    m_nTokenType != TOKEN_CARAT_ASSIGN &&
                    m_nTokenType != TOKEN_VERTICALBAR_ASSIGN &&
                    m_nTokenType != TOKEN_SHIFT_LEFT_ASSIGN &&
                    m_nTokenType != TOKEN_SHIFT_RIGHT_ASSIGN &&
                    m_nTokenType != TOKEN_TRIPLE_SHIFT_RIGHT_ASSIGN) {
                    ModifySRStackReturnTree(pReturnNode);
                } else {
                    if (CheckForBadLValue(pReturnNode) == 1) {
                        return -SCRIPT_ERROR_CANNOT_ASSIGN_TO_LEFT_SIDE;
                    }
                    if (m_nTokenType == TOKEN_ASSIGN) {
                        CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_ASSIGNMENT, 0, pReturnNode);
                        PushSRStack(GRAMMAR_ASSIGNMENT_EXPRESSION, 2, 3, pNewNode);
                        PushSRStack(GRAMMAR_CONDITIONAL_EXPRESSION, 0, 0, 0);
                    } else {
                        CScriptParseTreeNode* pDupTree = DuplicateScriptParseTree(pReturnNode);
                        int nNewTerm = 0;
                        CScriptParseTreeNode* pNewNode2;
                        if (m_nTokenType == TOKEN_MINUS_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_SUBTRACT, pDupTree, 0);
                            nNewTerm = 3;
                        }
                        if (m_nTokenType == TOKEN_PLUS_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_ADD, pDupTree, 0);
                            nNewTerm = 4;
                        }
                        if (m_nTokenType == TOKEN_ASTERISK_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_MULTIPLY, pDupTree, 0);
                            nNewTerm = 5;
                        }
                        if (m_nTokenType == TOKEN_SLASH_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_DIVIDE, pDupTree, 0);
                            nNewTerm = 6;
                        }
                        if (m_nTokenType == TOKEN_PERCENT_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_MODULUS, pDupTree, 0);
                            nNewTerm = 7;
                        }
                        if (m_nTokenType == TOKEN_AMPERSAND_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_BOOLEAN_AND, pDupTree, 0);
                            nNewTerm = 8;
                        }
                        if (m_nTokenType == TOKEN_CARAT_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_EXCLUSIVE_OR, pDupTree, 0);
                            nNewTerm = 9;
                        }
                        if (m_nTokenType == TOKEN_VERTICALBAR_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_INCLUSIVE_OR, pDupTree, 0);
                            nNewTerm = 10;
                        }
                        if (m_nTokenType == TOKEN_SHIFT_LEFT_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_SHIFT_LEFT, pDupTree, 0);
                            nNewTerm = 11;
                        }
                        if (m_nTokenType == TOKEN_SHIFT_RIGHT_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_SHIFT_RIGHT, pDupTree, 0);
                            nNewTerm = 12;
                        }
                        if (m_nTokenType == TOKEN_TRIPLE_SHIFT_RIGHT_ASSIGN) {
                            pNewNode2 = CreateScriptParseTreeNode(NODE_UNSIGNED_SHIFT_RIGHT, pDupTree, 0);
                            nNewTerm = 13;
                        }
                        CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_ASSIGNMENT, pNewNode2, pReturnNode);
                        PushSRStack(GRAMMAR_ASSIGNMENT_EXPRESSION, nNewTerm, 3, pNewNode);
                        PushSRStack(GRAMMAR_CONDITIONAL_EXPRESSION, 0, 0, 0);
                    }
                    return 0;
                }
            }
            if (nLocation == 3) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    if (pReturnNode != 0) {
                        if (pReturnNode->m_nType == NODE_VARIABLE) {
                            m_sUndefinedIdentifier = pReturnNode->m_sName;
                            return -SCRIPT_ERROR_UNDEFINED_IDENTIFIER;
                        }
                    }
                }
                if (nSubType == 2) {
                    pNode->m_pLeft = pReturnNode;
                } else {
                    pNode->m_pLeft->m_pRight = pReturnNode;
                }
                ModifySRStackReturnTree(pNode);
            }
            break;

        case GRAMMAR_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_ASSIGNMENT_EXPRESSION, 0, 0, 0);
            }
            if (nSubType == 1 && nLocation == 1) {
                ModifySRStackReturnTree(pReturnNode);
            }
            break;

        case GRAMMAR_NON_VOID_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_NON_VOID_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_EXPRESSION, 0, 0, 0);
            }
            if (nSubType == 1 && nLocation == 1) {
                CreateScriptParseTreeNode(NODE_NON_VOID_EXPRESSION, pReturnNode, 0);
                ModifySRStackReturnTree(pReturnNode);
            }
            break;

        case GRAMMAR_BOOLEAN_EXPRESSION:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_BOOLEAN_EXPRESSION, 1, 1, 0);
                PushSRStack(GRAMMAR_NON_VOID_EXPRESSION, 0, 0, 0);
            }
            if (nSubType == 1 && nLocation == 1) {
                CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_INTEGER_EXPRESSION, pReturnNode, 0);
                ModifySRStackReturnTree(pNewNode);
            }
            break;

        case GRAMMAR_ARGUMENT_LIST_TAIL:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    ModifySRStackReturnTree(0);
                } else if (m_nTokenType == TOKEN_COMMA) {
                    PushSRStack(GRAMMAR_ARGUMENT_LIST_TAIL, 2, 2, 0);
                    PushSRStack(GRAMMAR_NON_VOID_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    if (m_pSubroutineStack[m_nSubroutineStackSize].m_pNode != 0) {
                        if (m_pSubroutineStack[m_nSubroutineStackSize].m_pNode->m_pRight != 0) {
                            if (m_pSubroutineStack[m_nSubroutineStackSize].m_pNode->m_pRight->m_nType == NODE_VARIABLE) {
                                m_sUndefinedIdentifier = m_pSubroutineStack[m_nSubroutineStackSize].m_pNode->m_pRight->m_sName;
                                return -SCRIPT_ERROR_UNDEFINED_IDENTIFIER;
                            }
                        }
                    }
                    return -SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER;
                }
            }
            if (nSubType == 2 && nLocation == 2) {
                CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_ACTION_ARG_LIST, 0, pReturnNode);
                PushSRStack(GRAMMAR_ARGUMENT_LIST_TAIL, 2, 3, pNewNode);
                PushSRStack(GRAMMAR_ARGUMENT_LIST_TAIL, 0, 0, 0);
            }
            if (nSubType == 2 && nLocation == 3) {
                pNode->m_pLeft = pReturnNode;
                ModifySRStackReturnTree(pNode);
            }
            break;

        case GRAMMAR_ARGUMENT_LIST:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_RIGHT_BRACE) {
                    return -SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER;
                } else if (m_nTokenType != TOKEN_RIGHT_BRACKET) {
                    PushSRStack(GRAMMAR_ARGUMENT_LIST, 2, 1, 0);
                    PushSRStack(GRAMMAR_NON_VOID_EXPRESSION, 0, 0, 0);
                }
            }
            if (nSubType == 2 && nLocation == 1) {
                CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_ACTION_ARG_LIST, 0, pReturnNode);
                PushSRStack(GRAMMAR_ARGUMENT_LIST, 2, 2, pNewNode);
                PushSRStack(GRAMMAR_ARGUMENT_LIST_TAIL, 0, 0, 0);
            }
            if (nSubType == 2 && nLocation == 2) {
                pNode->m_pLeft = pReturnNode;
                ModifySRStackReturnTree(pNode);
            }
            break;

        case GRAMMAR_VARIABLE_DECLARATOR_TAIL:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pNode);
                } else if (m_nTokenType == TOKEN_COMMA) {
                    CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(0, 0, 0);
                    if (pNode != 0 &&
                        pNode->m_pLeft != 0 &&
                        pNode->m_pLeft->m_pLeft != 0) {
                        pNewNode3->m_nType = pNode->m_pLeft->m_pLeft->m_nType;
                        if (pNewNode3->m_nType == NODE_TYPE_STRUCT) {
                            pNewNode3->m_sName = pNode->m_pLeft->m_pLeft->m_sName;
                        }
                    }
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_DECLARATION, pNewNode3, 0);
                    CScriptParseTreeNode* pNewNode1 = CreateScriptParseTreeNode(NODE_STATEMENT, pNewNode2, 0);
                    pNode->m_pRight = pNewNode1;
                    PushSRStack(GRAMMAR_VARIABLE_DECLARATOR, 0, 0, pNewNode1);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_VARIABLE_LIST;
                }
            } else {
                return -SCRIPT_ERROR_PARSING_VARIABLE_LIST;
            }
            break;

        case GRAMMAR_VARIABLE_DECLARATOR:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_VARIABLE) {
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_VARIABLE, 0, 0);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode2->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_VARIABLE_LIST, pNewNode2, 0);
                    if (pNode != 0 &&
                        pNode->m_pLeft != 0) {
                        pNode->m_pLeft->m_pRight = pNewNode;
                    }
                    PushSRStack(GRAMMAR_VARIABLE_DECLARATOR, 1, 2, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_VARIABLE_LIST;
                }
            } else if (nSubType == 1 && nLocation == 2) {
                if (m_nTokenType == TOKEN_ASSIGN) {
                    CScriptParseTreeNode* pNewNode0 = CreateScriptParseTreeNode(NODE_VARIABLE, 0, 0);
                    if (pNode != 0 &&
                        pNode->m_pLeft != 0 &&
                        pNode->m_pLeft->m_pRight != 0 &&
                        pNode->m_pLeft->m_pRight->m_pLeft != 0) {
                        pNewNode0->m_sName.Format(const_cast<char*>("%s"), pNode->m_pLeft->m_pRight->m_pLeft->m_sName.CStr());
                    }
                    CScriptParseTreeNode* pNewNode1 = CreateScriptParseTreeNode(NODE_ASSIGNMENT, 0, pNewNode0);
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_STATEMENT, pNewNode1, 0);
                    pNode->m_pRight = pNewNode2;
                    PushSRStack(GRAMMAR_VARIABLE_DECLARATOR, 2, 2, pNewNode2);
                    PushSRStack(GRAMMAR_NON_VOID_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_VARIABLE_DECLARATOR_TAIL, 0, 0, pNode);
                }
            } else if (nSubType == 2 && nLocation == 2) {
                pNode->m_pLeft->m_pLeft = pReturnNode;
                PushSRStack(GRAMMAR_VARIABLE_DECLARATOR_TAIL, 0, 0, pNode);
            }
            break;

        case GRAMMAR_NON_VOID_TYPE_SPECIFIER:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == KEYWORD_VECTOR) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_TYPE_STRUCT, 0, 0);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                }
                if (m_nTokenType == KEYWORD_STRUCT) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_TYPE_STRUCT, 0, 0);
                    PushSRStack(GRAMMAR_NON_VOID_TYPE_SPECIFIER, 5, 1, pNewNode);
                    return 0;
                } else if (m_nTokenType == KEYWORD_INT ||
                         m_nTokenType == KEYWORD_FLOAT ||
                         m_nTokenType == KEYWORD_STRING ||
                         m_nTokenType == KEYWORD_OBJECT ||
                         (m_nTokenType >= KEYWORD_ENGINE_STRUCTURE0 &&
                          m_nTokenType <= KEYWORD_ENGINE_STRUCTURE9)) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(0, 0, 0);
                    if (m_nTokenType == KEYWORD_INT) {
                        pNewNode->m_nType = NODE_TYPE_INT;
                    } else if (m_nTokenType == KEYWORD_FLOAT) {
                        pNewNode->m_nType = NODE_TYPE_FLOAT;
                    } else if (m_nTokenType == KEYWORD_STRING) {
                        pNewNode->m_nType = NODE_TYPE_STRING;
                    } else if (m_nTokenType == KEYWORD_OBJECT) {
                        pNewNode->m_nType = NODE_TYPE_OBJECT;
                    } else if (m_nTokenType >= KEYWORD_ENGINE_STRUCTURE0 &&
                             m_nTokenType <= KEYWORD_ENGINE_STRUCTURE9) {
                        pNewNode->m_nType = NODE_TYPE_ENGINE_STRUCTURE0 +
                                               (m_nTokenType - KEYWORD_ENGINE_STRUCTURE0);
                    }
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_INVALID_DECLARATION_TYPE;
                }
            }
            if (nSubType == 5 && nLocation == 1) {
                if (m_nTokenType == TOKEN_VARIABLE) {
                    m_szTokenText[m_nTokenLength] = 0;
                    pNode->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_INVALID_DECLARATION_TYPE;
                }
            }
            break;

        case GRAMMAR_TYPE_SPECIFIER:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == KEYWORD_VOID) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_TYPE_VOID, 0, 0);
                    ModifySRStackReturnTree(pNewNode);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_NON_VOID_TYPE_SPECIFIER, 0, 0, 0);
                }
            }
            break;

        case GRAMMAR_STATEMENT:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_LEFT_BRACE) {
                    PushSRStack(GRAMMAR_STATEMENT, 1, 2, 0);
                    PushSRStack(GRAMMAR_COMPOUND_STATEMENT_BODY, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == KEYWORD_RETURN) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_RETURN, 0, 0);
                    PushSRStack(GRAMMAR_STATEMENT, 6, 2, pNewNode);
                    return 0;
                } else if (m_nTokenType == KEYWORD_SWITCH) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_SWITCH_BLOCK, 0, 0);
                    PushSRStack(GRAMMAR_STATEMENT, 5, 2, pNewNode);
                    return 0;
                } else if (m_nTokenType == KEYWORD_DEFAULT) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_DEFAULT, 0, 0);
                    PushSRStack(GRAMMAR_STATEMENT, 12, 2, pNewNode);
                    return 0;
                } else if (m_nTokenType == KEYWORD_CASE) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CASE, 0, 0);
                    PushSRStack(GRAMMAR_STATEMENT, 13, 3, pNewNode);
                    PushSRStack(GRAMMAR_CONDITIONAL_EXPRESSION, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == KEYWORD_BREAK) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_BREAK, 0, 0);
                    PushSRStack(GRAMMAR_STATEMENT, 14, 2, pNewNode);
                    return 0;
                } else if (m_nTokenType == KEYWORD_CONTINUE) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CONTINUE, 0, 0);
                    PushSRStack(GRAMMAR_STATEMENT, 15, 2, pNewNode);
                    return 0;
                } else if (m_nTokenType == TOKEN_VOID_IDENTIFIER) {
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_ACTION_ID, 0, 0);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode2->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_ACTION, 0, pNewNode2);
                    PushSRStack(GRAMMAR_STATEMENT, 2, 2, pNewNode);
                    return 0;
                } else if (m_nTokenType == KEYWORD_IF) {
                    PushSRStack(GRAMMAR_STATEMENT, 3, 2, 0);
                    return 0;
                } else if (m_nTokenType == KEYWORD_ELSE) {
                    return -SCRIPT_ERROR_ELSE_WITHOUT_IF_STATEMENT;
                } else if (m_nTokenType == KEYWORD_WHILE) {
                    PushSRStack(GRAMMAR_STATEMENT, 7, 2, 0);
                    return 0;
                } else if (m_nTokenType == KEYWORD_DO) {
                    PushSRStack(GRAMMAR_STATEMENT, 8, 2, 0);
                    PushSRStack(GRAMMAR_STATEMENT, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == KEYWORD_FOR) {
                    PushSRStack(GRAMMAR_STATEMENT, 9, 2, 0);
                    return 0;
                } else if (m_nTokenType == KEYWORD_INT ||
                         m_nTokenType == KEYWORD_FLOAT ||
                         m_nTokenType == KEYWORD_STRING ||
                         m_nTokenType == KEYWORD_OBJECT ||
                         m_nTokenType == KEYWORD_STRUCT ||
                         m_nTokenType == KEYWORD_VECTOR ||
                         (m_nTokenType >= KEYWORD_ENGINE_STRUCTURE0 &&
                          m_nTokenType <= KEYWORD_ENGINE_STRUCTURE9)) {
                    PushSRStack(GRAMMAR_STATEMENT, 10, 2, 0);
                    PushSRStack(GRAMMAR_NON_VOID_TYPE_SPECIFIER, 0, 0, 0);
                } else if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_STATEMENT, 11, 2, 0);
                    PushSRStack(GRAMMAR_EXPRESSION, 0, 0, 0);
                }
            }
            if (nSubType == 1 && nLocation == 2) {
                if (m_nTokenType == TOKEN_RIGHT_BRACE) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_COMPOUND_STATEMENT, pReturnNode, 0);
                    PushSRStack(GRAMMAR_STATEMENT, 1, 3, pNewNode);
                } else {
                    return -SCRIPT_ERROR_UNEXPECTED_END_COMPOUND_STATEMENT;
                }
            }
            if (nSubType == 1 && nLocation == 3) {
                if (m_nTokenType == TOKEN_RIGHT_BRACE) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_UNEXPECTED_END_COMPOUND_STATEMENT;
                }
            }
            if (nSubType == 2 && nLocation == 2) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    PushSRStack(GRAMMAR_STATEMENT, 2, 3, pNode);
                    PushSRStack(GRAMMAR_ARGUMENT_LIST, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_LEFT_BRACKET_ON_ARG_LIST;
                }
            }
            if (nSubType == 2 && nLocation == 3) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    pNode->m_pLeft = pReturnNode;
                    PushSRStack(GRAMMAR_STATEMENT, 2, 4, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_RIGHT_BRACKET_ON_ARG_LIST;
                }
            }
            if (nSubType == 2 && nLocation == 4) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_EXPRESSION;
                }
            }
            if (nSubType == 3 && nLocation == 2) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    PushSRStack(GRAMMAR_STATEMENT, 3, 3, 0);
                    PushSRStack(GRAMMAR_BOOLEAN_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_LEFT_BRACKET_ON_EXPRESSION;
                }
            }
            if (nSubType == 3 && nLocation == 3) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_IF_CONDITION, pReturnNode, 0);
                    CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_IF_CHOICE, 0, 0);
                    CScriptParseTreeNode* pNewNode1 = CreateScriptParseTreeNode(NODE_IF_BLOCK, pNewNode2, pNewNode3);
                    PushSRStack(GRAMMAR_STATEMENT, 3, 5, pNewNode1);
                    PushSRStack(GRAMMAR_STATEMENT, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_RIGHT_BRACKET_ON_EXPRESSION;
                }
            }
            if (nSubType == 3 && nLocation == 5) {
                if (pReturnNode == 0) {
                    return -SCRIPT_ERROR_UNEXPECTED_CHARACTER;
                }
                CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_STATEMENT, pReturnNode, 0);
                pNode->m_pRight->m_pLeft = pNewNode2;
                if (m_nTokenType == KEYWORD_ELSE) {
                    PushSRStack(GRAMMAR_STATEMENT, 3, 7, pNode);
                    PushSRStack(GRAMMAR_STATEMENT, 0, 0, 0);
                    return 0;
                } else {
                    ModifySRStackReturnTree(pNode);
                }
            }
            if (nSubType == 3 && nLocation == 7) {
                CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_STATEMENT, pReturnNode, 0);
                pNode->m_pRight->m_pRight = pNewNode2;
                ModifySRStackReturnTree(pNode);
            }
            if (nSubType == 5 && nLocation == 2) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    PushSRStack(GRAMMAR_STATEMENT, 5, 4, pNode);
                    PushSRStack(GRAMMAR_BOOLEAN_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_LEFT_BRACKET_ON_EXPRESSION;
                }
            }
            if (nSubType == 5 && nLocation == 4) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_SWITCH_CONDITION, pReturnNode, 0);
                    pNode->m_pLeft = pNewNode;
                    PushSRStack(GRAMMAR_STATEMENT, 5, 5, pNode);
                    PushSRStack(GRAMMAR_STATEMENT, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_RIGHT_BRACKET_ON_EXPRESSION;
                }
            }
            if (nSubType == 5 && nLocation == 5) {
                CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_STATEMENT, pReturnNode, 0);
                pNode->m_pRight = pNewNode;
                ModifySRStackReturnTree(pNode);
            }
            if (nSubType == 6 && nLocation == 2) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_STATEMENT, 6, 3, pNode);
                    PushSRStack(GRAMMAR_NON_VOID_EXPRESSION, 0, 0, 0);
                }
            }
            if (nSubType == 6 && nLocation == 3) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    pNode->m_pRight = pReturnNode;
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_RETURN_STATEMENT;
                }
            }
            if (nSubType == 7 && nLocation == 2) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    PushSRStack(GRAMMAR_STATEMENT, 7, 3, 0);
                    PushSRStack(GRAMMAR_BOOLEAN_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_LEFT_BRACKET_ON_EXPRESSION;
                }
            }
            if (nSubType == 7 && nLocation == 3) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_WHILE_CONDITION, pReturnNode, 0);
                    CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_WHILE_CHOICE, 0, 0);
                    CScriptParseTreeNode* pNewNode1 = CreateScriptParseTreeNode(NODE_WHILE_BLOCK, pNewNode2, pNewNode3);
                    PushSRStack(GRAMMAR_STATEMENT, 7, 5, pNewNode1);
                    PushSRStack(GRAMMAR_STATEMENT, 0, 0, 0);
                    return 0;
                } else {
                    if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                        if (pReturnNode != 0 && pReturnNode->m_pLeft != 0) {
                            if (pReturnNode->m_pLeft->m_nType == NODE_VARIABLE) {
                                m_sUndefinedIdentifier = pReturnNode->m_pLeft->m_sName;
                                return -SCRIPT_ERROR_UNDEFINED_IDENTIFIER;
                            }
                        }
                    }
                    return -SCRIPT_ERROR_NO_RIGHT_BRACKET_ON_EXPRESSION;
                }
            }
            if (nSubType == 7 && nLocation == 5) {
                CScriptParseTreeNode* pNewNode4 = CreateScriptParseTreeNode(NODE_CONTINUE_TARGET, 0, 0);
                CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_STATEMENT, pNewNode4, 0);
                CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_STATEMENT, pReturnNode, pNewNode3);
                pNode->m_pRight->m_pLeft = pNewNode2;
                ModifySRStackReturnTree(pNode);
            }
            if (nSubType == 8 && nLocation == 2) {
                if (m_nTokenType == KEYWORD_WHILE) {
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_STATEMENT, pReturnNode, 0);
                    CScriptParseTreeNode* pNewNode1 = CreateScriptParseTreeNode(NODE_DOWHILE_CONDITION, 0, 0);
                    CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_DOWHILE_BLOCK, pNewNode2, pNewNode1);
                    PushSRStack(GRAMMAR_STATEMENT, 8, 3, pNewNode3);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_WHILE_AFTER_DO_KEYWORD;
                }
            }
            if (nSubType == 8 && nLocation == 3) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    PushSRStack(GRAMMAR_STATEMENT, 8, 5, pNode);
                    PushSRStack(GRAMMAR_BOOLEAN_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_LEFT_BRACKET_ON_EXPRESSION;
                }
            }
            if (nSubType == 8 && nLocation == 5) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    pNode->m_pRight->m_pLeft = pReturnNode;
                    PushSRStack(GRAMMAR_STATEMENT, 8, 6, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_RIGHT_BRACKET_ON_EXPRESSION;
                }
            }
            if (nSubType == 8 && nLocation == 6) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_EXPRESSION;
                }
            }
            if (nSubType == 9 && nLocation == 2) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    CScriptParseTreeNode* pNewNode8 = CreateScriptParseTreeNode(NODE_CONTINUE_TARGET, 0, 0);
                    CScriptParseTreeNode* pNewNode9 = CreateScriptParseTreeNode(NODE_STATEMENT, 0, 0);
                    CScriptParseTreeNode* pNewNode1 = CreateScriptParseTreeNode(NODE_STATEMENT, 0, 0);
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_STATEMENT, pNewNode8, pNewNode9);
                    CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_WHILE_CHOICE, pNewNode1, pNewNode2);
                    CScriptParseTreeNode* pNewNode4 = CreateScriptParseTreeNode(NODE_WHILE_CONDITION, 0, 0);
                    CScriptParseTreeNode* pNewNode5 = CreateScriptParseTreeNode(NODE_WHILE_BLOCK, pNewNode4, pNewNode3);
                    CScriptParseTreeNode* pNewNode6 = CreateScriptParseTreeNode(NODE_STATEMENT, pNewNode5, 0);
                    CScriptParseTreeNode* pNewNode7 = CreateScriptParseTreeNode(NODE_STATEMENT, 0, pNewNode6);
                    PushSRStack(GRAMMAR_STATEMENT, 9, 3, pNewNode7);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_LEFT_BRACKET_ON_EXPRESSION;
                }
            }
            if (nSubType == 9 && nLocation == 3) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    PushSRStack(GRAMMAR_STATEMENT, 9, 5, pNode);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_STATEMENT, 9, 4, pNode);
                    PushSRStack(GRAMMAR_BOOLEAN_EXPRESSION, 0, 0, 0);
                }
            }
            if (nSubType == 9 && nLocation == 4) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    pNode->m_pLeft = pReturnNode;
                    PushSRStack(GRAMMAR_STATEMENT, 9, 5, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_EXPRESSION;
                }
            }
            if (nSubType == 9 && nLocation == 5) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_CONSTANT_INTEGER, 0, 0);
                    pNewNode->m_nValue = 1;
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_NON_VOID_EXPRESSION, pNewNode, 0);
                    CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_INTEGER_EXPRESSION, pNewNode2, 0);
                    pNode->m_pRight->m_pLeft->m_pLeft->m_pLeft = pNewNode3;
                    PushSRStack(GRAMMAR_STATEMENT, 9, 7, pNode);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_STATEMENT, 9, 6, pNode);
                    PushSRStack(GRAMMAR_BOOLEAN_EXPRESSION, 0, 0, 0);
                }
            }
            if (nSubType == 9 && nLocation == 6) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    pNode->m_pRight->m_pLeft->m_pLeft->m_pLeft = pReturnNode;
                    PushSRStack(GRAMMAR_STATEMENT, 9, 7, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_EXPRESSION;
                }
            }
            if (nSubType == 9 && nLocation == 7) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    PushSRStack(GRAMMAR_STATEMENT, 9, 9, pNode);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_STATEMENT, 9, 8, pNode);
                    PushSRStack(GRAMMAR_BOOLEAN_EXPRESSION, 0, 0, 0);
                }
            }
            if (nSubType == 9 && nLocation == 8) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    pNode->m_pRight->m_pLeft->m_pRight->m_pRight->m_pRight->m_pLeft = pReturnNode;
                    PushSRStack(GRAMMAR_STATEMENT, 9, 9, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_EXPRESSION;
                }
            }
            if (nSubType == 9 && nLocation == 9) {
                PushSRStack(GRAMMAR_STATEMENT, 9, 10, pNode);
                PushSRStack(GRAMMAR_STATEMENT, 0, 0, 0);
            }
            if (nSubType == 9 && nLocation == 10) {
                pNode->m_pRight->m_pLeft->m_pRight->m_pLeft->m_pLeft = pReturnNode;
                ModifySRStackReturnTree(pNode);
            }
            if (nSubType == 10 && nLocation == 2) {
                CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_DECLARATION, pReturnNode, 0);
                CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_STATEMENT, pNewNode, 0);
                CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_STATEMENT_LIST, pNewNode2, 0);
                PushSRStack(GRAMMAR_STATEMENT, 10, 3, pNewNode3);
                PushSRStack(GRAMMAR_VARIABLE_DECLARATOR, 0, 0, pNewNode2);
            }
            if (nSubType == 10 && nLocation == 3) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_EXPRESSION;
                }
            }
            if (nSubType == 11 && nLocation == 2) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pReturnNode);
                    return 0;
                } else {
                    if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                        if (pReturnNode != 0) {
                            if (pReturnNode->m_nType == NODE_VARIABLE) {
                                m_sUndefinedIdentifier = pReturnNode->m_sName;
                                return -SCRIPT_ERROR_UNDEFINED_IDENTIFIER;
                            }
                        }
                    }
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_EXPRESSION;
                }
            }
            if (nSubType == 12 && nLocation == 2) {
                if (m_nTokenType == TOKEN_COLON) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_COLON_AFTER_DEFAULT_LABEL;
                }
            }
            if (nSubType == 13 && nLocation == 3) {
                if (m_nTokenType == TOKEN_COLON) {
                    pNode->m_pLeft = pReturnNode;
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_COLON_AFTER_CASE_LABEL;
                }
            }
            if ((nSubType == 14 && nLocation == 2) ||
                (nSubType == 15 && nLocation == 2)) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_STATEMENT;
                }
            }
            break;

        case GRAMMAR_STATEMENT_LIST:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_RIGHT_BRACE) {
                    ModifySRStackReturnTree(0);
                } else {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_STATEMENT, 0, 0);
                    if (pNode != 0) {
                        pNode->m_pRight = pNewNode;
                    }
                    PushSRStack(GRAMMAR_STATEMENT_LIST, 1, 1, pNewNode);
                    PushSRStack(GRAMMAR_STATEMENT, 0, 0, 0);
                }
            }
            if (nSubType == 1 && nLocation == 1) {
                pNode->m_pLeft = pReturnNode;
                PushSRStack(GRAMMAR_STATEMENT_LIST, 1, 2, pNode);
                PushSRStack(GRAMMAR_STATEMENT_LIST, 0, 0, pNode);
            }
            if (nSubType == 1 && nLocation == 2) {
                ModifySRStackReturnTree(pNode);
            }
            break;

        case GRAMMAR_COMPOUND_STATEMENT_BODY:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_RIGHT_BRACE) {
                    ModifySRStackReturnTree(pNode);
                } else {
                    PushSRStack(GRAMMAR_COMPOUND_STATEMENT_BODY, 2, 1, 0);
                    PushSRStack(GRAMMAR_STATEMENT_LIST, 0, 0, 0);
                }
            }
            if (nSubType == 2 && nLocation == 1) {
                CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_STATEMENT_LIST, pReturnNode, 0);
                ModifySRStackReturnTree(pNewNode);
            }
            break;

        case GRAMMAR_FIELD_LIST_TAIL:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pNode);
                } else if (m_nTokenType == TOKEN_COMMA) {
                    PushSRStack(GRAMMAR_FIELD_LIST, 0, 0, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_VARIABLE_LIST;
                }
            } else {
                return -SCRIPT_ERROR_PARSING_VARIABLE_LIST;
            }
            break;

        case GRAMMAR_FIELD_LIST:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_VARIABLE) {
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_VARIABLE, 0, 0);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode2->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_VARIABLE_LIST, pNewNode2, 0);
                    if (pNode != 0) {
                        pNode->m_pRight = pNewNode;
                    }
                    PushSRStack(GRAMMAR_FIELD_LIST, 1, 2, pNewNode);
                    PushSRStack(GRAMMAR_FIELD_LIST_TAIL, 0, 0, pNewNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_PARSING_VARIABLE_LIST;
                }
            } else if (nSubType == 1 && nLocation == 2) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    ModifySRStackReturnTree(pNode);
                } else {
                    return -SCRIPT_ERROR_PARSING_VARIABLE_LIST;
                }
            }
            break;

        case GRAMMAR_STRUCTURE_BODY:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == KEYWORD_INT ||
                    m_nTokenType == KEYWORD_FLOAT ||
                    m_nTokenType == KEYWORD_STRING ||
                    m_nTokenType == KEYWORD_OBJECT ||
                    m_nTokenType == KEYWORD_STRUCT ||
                    m_nTokenType == KEYWORD_VECTOR ||
                    (m_nTokenType >= KEYWORD_ENGINE_STRUCTURE0 &&
                     m_nTokenType <= KEYWORD_ENGINE_STRUCTURE9)) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_STATEMENT, 0, 0);
                    PushSRStack(GRAMMAR_STRUCTURE_BODY, 2, 2, pNewNode);
                    PushSRStack(GRAMMAR_NON_VOID_TYPE_SPECIFIER, 0, 0, 0);
                } else if (m_nTokenType == TOKEN_RIGHT_BRACE) {
                    ModifySRStackReturnTree(pNode);
                } else {
                    return -SCRIPT_ERROR_BAD_TYPE_SPECIFIER;
                }
            }
            if (nSubType == 2 && nLocation == 2) {
                CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_DECLARATION, pReturnNode, 0);
                pNode->m_pLeft = pNewNode;
                PushSRStack(GRAMMAR_STRUCTURE_BODY, 2, 3, pNode);
                PushSRStack(GRAMMAR_FIELD_LIST, 0, 0, 0);
            }
            if (nSubType == 2 && nLocation == 3) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    pNode->m_pLeft->m_pRight = pReturnNode;
                    PushSRStack(GRAMMAR_STRUCTURE_BODY, 2, 4, pNode);
                    PushSRStack(GRAMMAR_STRUCTURE_BODY, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_EXPRESSION;
                }
            }
            if (nSubType == 2 && nLocation == 4) {
                pNode->m_pRight = pReturnNode;
                ModifySRStackReturnTree(pNode);
            }
            break;

        case GRAMMAR_PARAMETER_LIST_TAIL:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    ModifySRStackReturnTree(0);
                } else if (m_nTokenType == TOKEN_COMMA) {
                    PushSRStack(GRAMMAR_PARAMETER_LIST, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER;
                }
            }
            break;

        case GRAMMAR_PARAMETER_LIST:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType != TOKEN_RIGHT_BRACKET) {
                    PushSRStack(GRAMMAR_PARAMETER_LIST, 1, 2, 0);
                    PushSRStack(GRAMMAR_NON_VOID_TYPE_SPECIFIER, 0, 0, 0);
                }
            }
            if (nSubType == 1 && nLocation == 2) {
                if (m_nTokenType == TOKEN_VARIABLE) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_FUNCTION_PARAMETER_NAME, 0, pReturnNode);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    PushSRStack(GRAMMAR_PARAMETER_LIST, 1, 3, pNewNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_BAD_VARIABLE_NAME;
                }
            } else if (nSubType == 1 && nLocation == 3) {
                if (m_nTokenType == TOKEN_ASSIGN) {
                    PushSRStack(GRAMMAR_PARAMETER_LIST, 2, 4, pNode);
                    PushSRStack(GRAMMAR_PRIMARY_EXPRESSION, 0, 0, 0);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_PARAMETER_LIST, 0, 1, pNode);
                    PushSRStack(GRAMMAR_PARAMETER_LIST_TAIL, 0, 0, 0);
                }
            } else if (nSubType == 2 && nLocation == 4) {
                pNode->m_pRight->m_pRight = pReturnNode;
                PushSRStack(GRAMMAR_PARAMETER_LIST, 0, 1, pNode);
                PushSRStack(GRAMMAR_PARAMETER_LIST_TAIL, 0, 0, 0);
            }
            if (nSubType == 0 && nLocation == 1) {
                pNode->m_pLeft = pReturnNode;
                ModifySRStackReturnTree(pNode);
            }
            break;

        case GRAMMAR_END_OF_PROGRAM:
            if (nSubType == 0 && nLocation == 0) {
                if (m_nTokenType == TOKEN_END_OF_SOURCE) {
                    PushSRStack(GRAMMAR_END_OF_PROGRAM, 1, 1, pReturnNode);
                    ModifySRStackReturnTree(pReturnNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_AFTER_END_COMPOUND_STATEMENT;
                }
            }
            if (nSubType == 1 && nLocation == 1) {
                ModifySRStackReturnTree(pReturnNode);
            }
            break;

        case GRAMMAR_FUNCTIONAL_UNIT:
            if (nSubType == 0 && nLocation == 0) {
                PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 0, 2, 0);
                PushSRStack(GRAMMAR_TYPE_SPECIFIER, 0, 0, 0);
            }
            if (nSubType == 0 && nLocation == 2) {
                if (pReturnNode->m_nType == NODE_TYPE_STRUCT &&
                    m_nTokenType == TOKEN_LEFT_BRACE) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_STRUCTURE_DEFINITION, pReturnNode, 0);
                    PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 3, 4, pNewNode);
                    PushSRStack(GRAMMAR_STRUCTURE_BODY, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_VARIABLE ||
                         m_nTokenType == TOKEN_INTEGER_IDENTIFIER ||
                         m_nTokenType == TOKEN_FLOAT_IDENTIFIER ||
                         m_nTokenType == TOKEN_STRING_IDENTIFIER ||
                         m_nTokenType == TOKEN_OBJECT_IDENTIFIER ||
                         m_nTokenType == TOKEN_STRUCTURE_IDENTIFIER ||
                         m_nTokenType == TOKEN_VOID_IDENTIFIER ||
                         (m_nTokenType >= TOKEN_ENGINE_STRUCTURE0_IDENTIFIER &&
                          m_nTokenType <= TOKEN_ENGINE_STRUCTURE9_IDENTIFIER)) {
                    CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_FUNCTION_IDENTIFIER, pReturnNode, 0);
                    m_szTokenText[m_nTokenLength] = 0;
                    pNewNode->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                    CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_FUNCTION_DECLARATION, pNewNode, 0);
                    CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_FUNCTION, pNewNode2, 0);
                    PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 0, 3, pNewNode3);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_FUNCTION_DEFINITION_MISSING_NAME;
                }
            }
            if (nSubType == 0 && nLocation == 3) {
                if (m_nTokenType == TOKEN_LEFT_BRACKET) {
                    PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 0, 5, pNode);
                    PushSRStack(GRAMMAR_PARAMETER_LIST, 0, 0, 0);
                    return 0;
                } else if (m_nTokenType == TOKEN_SEMICOLON ||
                         m_nTokenType == TOKEN_COMMA ||
                         m_nTokenType == TOKEN_ASSIGN) {
                    PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 4, 0, pNode);
                } else {
                    return -SCRIPT_ERROR_FUNCTION_DEFINITION_MISSING_PARAMETER_LIST;
                }
            }
            if (nSubType == 0 && nLocation == 5) {
                if (m_nTokenType == TOKEN_RIGHT_BRACKET) {
                    pNode->m_pLeft->m_pRight = pReturnNode;
                    PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 0, 6, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_MALFORMED_PARAMETER_LIST;
                }
            }
            if (nSubType == 0 && nLocation == 6) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    int nReturnValue = AddUserDefinedIdentifier(pNode, 0);
                    ModifySRStackReturnTree(pNode);
                    return nReturnValue;
                } else if (m_nTokenType == TOKEN_LEFT_BRACE) {
                    int nReturnValue = AddUserDefinedIdentifier(pNode, 1);
                    if (nReturnValue < 0) {
                        return nReturnValue;
                    }
                    PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 2, 8, pNode);
                    PushSRStack(GRAMMAR_STATEMENT, 1, 2, 0);
                    PushSRStack(GRAMMAR_COMPOUND_STATEMENT_BODY, 0, 0, 0);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER;
                }
            }
            if (nSubType == 2 && nLocation == 8) {
                pNode->m_pRight = pReturnNode;
                ModifySRStackReturnTree(pNode);
            }
            if (nSubType == 3 && nLocation == 4) {
                if (m_nTokenType == TOKEN_RIGHT_BRACE) {
                    pNode->m_pRight = pReturnNode;
                    PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 3, 5, pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_BAD_TYPE_SPECIFIER;
                }
            }
            if (nSubType == 3 && nLocation == 5) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    AddToGlobalVariableList(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_STRUCTURE;
                }
            }
            if (nSubType == 4 && nLocation == 0) {
                CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_DECLARATION, 0, 0);
                CScriptParseTreeNode* pNewNode2 = CreateScriptParseTreeNode(NODE_STATEMENT, pNewNode, 0);
                CScriptParseTreeNode* pNewNode3 = CreateScriptParseTreeNode(NODE_STATEMENT_LIST, pNewNode2, 0);
                PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 4, 3, pNewNode3);
                pNewNode->m_pLeft = pNode->m_pLeft->m_pLeft->m_pLeft;
                pNode->m_pLeft->m_pLeft->m_pLeft = 0;
                if (pNewNode->m_pLeft->m_nType == NODE_TYPE_VOID) {
                    return -SCRIPT_ERROR_INVALID_DECLARATION_TYPE;
                }
                pNewNode->m_sName = pNode->m_pLeft->m_pLeft->m_sName;
                int nSavedToken = m_nTokenType;
                m_nTokenType = TOKEN_IDENTIFIER;
                m_nTokenLength = pNewNode->m_sName.GetLength();
                memcpy(m_szTokenText, pNewNode->m_sName.CStr(), m_nTokenLength);  // idiom-exempt: runtime length (token length)
                int nReturnValue = TestIdentifierToken();
                if (nReturnValue != 0) {
                    return nReturnValue;
                }
                if (m_nTokenType != TOKEN_VARIABLE) {
                    return -SCRIPT_ERROR_PARSING_VARIABLE_LIST;
                }
                CScriptParseTreeNode* pNewNode5 = CreateScriptParseTreeNode(NODE_VARIABLE, 0, 0);
                m_szTokenText[m_nTokenLength] = 0;
                pNewNode5->m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
                CScriptParseTreeNode* pNewNode6 = CreateScriptParseTreeNode(NODE_VARIABLE_LIST, pNewNode5, 0);
                pNewNode->m_pRight = pNewNode6;
                PushSRStack(GRAMMAR_VARIABLE_DECLARATOR, 1, 2, pNewNode2);
                m_nTokenType = nSavedToken;
                delete pNode->m_pLeft->m_pLeft;
                delete pNode->m_pLeft;
                delete pNode;
            }
            if (nSubType == 4 && nLocation == 3) {
                if (m_nTokenType == TOKEN_SEMICOLON) {
                    AddToGlobalVariableList(pNode);
                    return 0;
                } else {
                    return -SCRIPT_ERROR_NO_SEMICOLON_AFTER_EXPRESSION;
                }
            }
            break;

        case GRAMMAR_PROGRAM:
            if (nSubType == 0 && nLocation == 0) {
                if (pNode == 0 && m_nIncludeFileDepth <= 1) {
                    PushSRStack(GRAMMAR_END_OF_PROGRAM, 0, 0, 0);
                }
                if (m_nTokenType == TOKEN_END_OF_SOURCE) {
                    ModifySRStackReturnTree(0);
                    if (m_nIncludeFileDepth > 1) {
                        return 0;
                    }
                } else if (m_nTokenType == KEYWORD_INCLUDE) {
                    PushSRStack(GRAMMAR_PROGRAM, 3, 1, pNode);
                    return 0;
                } else {
                    PushSRStack(GRAMMAR_PROGRAM, 1, 2, 0);
                    PushSRStack(GRAMMAR_FUNCTIONAL_UNIT, 0, 0, 0);
                }
            }
            if (nSubType == 1 && nLocation == 2) {
                CScriptParseTreeNode* pNewNode = CreateScriptParseTreeNode(NODE_FUNCTIONAL_UNIT, pReturnNode, 0);
                PushSRStack(GRAMMAR_PROGRAM, 1, 3, pNewNode);
                PushSRStack(GRAMMAR_PROGRAM, 0, 0, pNewNode);
            }
            if (nSubType == 1 && nLocation == 3) {
                pNode->m_pRight = pReturnNode;
                ModifySRStackReturnTree(pNode);
            }
            if (nSubType == 3 && nLocation == 1) {
                if (m_nTokenType == TOKEN_STRING) {
                    CExoString sFile;
                    PushSRStack(GRAMMAR_PROGRAM, 3, 2, pNode);
                    PushSRStack(GRAMMAR_PROGRAM, 0, 0, pNode);
                    m_szTokenText[m_nTokenLength] = 0;
                    sFile.Format(const_cast<char*>("%s"), m_szTokenText);
                    TokenInitialize();
                    return CompileFile(sFile);
                }
            }
            if (nSubType == 3 && nLocation == 2) {
                CScriptParseTreeNode* pRunnerNode;
                CScriptParseTreeNode* pNextNode;
                CScriptParseTreeNode* pLastNode;
                pLastNode = 0;
                pRunnerNode = pReturnNode;
                while (pRunnerNode != 0) {
                    PushSRStack(GRAMMAR_PROGRAM, 1, 3, pRunnerNode);
                    pLastNode = pRunnerNode;
                    pNextNode = pRunnerNode->m_pRight;
                    pRunnerNode->m_pRight = 0;
                    pRunnerNode = pNextNode;
                }
                if (pLastNode == 0) {
                    PushSRStack(GRAMMAR_PROGRAM, 0, 0, pNode);
                } else {
                    PushSRStack(GRAMMAR_PROGRAM, 0, 0, pLastNode);
                }
            }
            break;
        default:
            return -SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER;
        }
    }
    return 0;
}

int CScriptCompilerInternal::AddUserDefinedIdentifier(CScriptParseTreeNode* pNode, int nFlags)
{
    m_pIdentifierList[m_nIdentifierCount].m_sName = pNode->m_pLeft->m_pLeft->m_sName;
#if KOTOR1
    m_pIdentifierList[m_nIdentifierCount].m_nNameLength = pNode->m_pLeft->m_pLeft->m_sName.GetLength();
#else
    m_pIdentifierList[m_nIdentifierCount].m_nNameLength =
        pNode->m_pLeft->m_pLeft->m_sName.GetLength();
#endif
    m_pIdentifierList[m_nIdentifierCount].m_nIdentifierType = IDENTIFIER_TYPE_FUNCTION;

    int nDeclType = pNode->m_pLeft->m_pLeft->m_pLeft->m_nType;
    if (nDeclType == NODE_TYPE_INT) {
        m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_INTEGER_IDENTIFIER;
    } else if (nDeclType == NODE_TYPE_OBJECT) {
        m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_OBJECT_IDENTIFIER;
    } else if (nDeclType == NODE_TYPE_FLOAT) {
        m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_FLOAT_IDENTIFIER;
    } else if (nDeclType == NODE_TYPE_STRING) {
        m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_STRING_IDENTIFIER;
    } else if (nDeclType == NODE_TYPE_VOID) {
        m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_VOID_IDENTIFIER;
    } else if (nDeclType == NODE_TYPE_STRUCT) {
        m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_STRUCTURE_IDENTIFIER;
        m_pIdentifierList[m_nIdentifierCount].m_sReturnStructureName = pNode->m_pLeft->m_pLeft->m_pLeft->m_sName;
    } else if (nDeclType >= NODE_TYPE_ENGINE_STRUCTURE0 && nDeclType <= NODE_TYPE_ENGINE_STRUCTURE0 + 9) {
        m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + (nDeclType - NODE_TYPE_ENGINE_STRUCTURE0);
    } else {
        return -SCRIPT_ERROR_PARSING_FUNCTION_DECLARATION;
    }
    m_pIdentifierList[m_nIdentifierCount].m_nActionId = -1;

    CScriptParseTreeNode* pParam = pNode->m_pLeft->m_pRight;
    int nParamCount = 0;
    while (pParam != 0) {
        ++nParamCount;
        pParam = pParam->m_pLeft;
    }
    while (nParamCount > m_pIdentifierList[m_nIdentifierCount].m_nParameterSpace) {
        int nRet = m_pIdentifierList[m_nIdentifierCount].ExpandParameterSpace();
        if (nRet < 0)
            return nRet;
    }

    pParam = pNode->m_pLeft->m_pRight;
    if (pParam == 0) {
        m_pIdentifierList[m_nIdentifierCount].m_nParameterCount = 0;
        m_pIdentifierList[m_nIdentifierCount].m_nNonOptionalParameterCount = 0;
    } else {
        int nIndex = 0;
        int nState = 0;
        while (pParam != 0) {
            int nParamType = pParam->m_pRight->m_nType;
            char cType;
            if (nParamType == NODE_TYPE_INT) {
                cType = KEYWORD_INT;
            } else if (nParamType == NODE_TYPE_OBJECT) {
                cType = KEYWORD_OBJECT;
            } else if (nParamType == NODE_TYPE_FLOAT) {
                cType = KEYWORD_FLOAT;
            } else if (nParamType == NODE_TYPE_STRING) {
                cType = KEYWORD_STRING;
            } else if (nParamType == NODE_TYPE_VOID) {
                cType = KEYWORD_VOID;
            } else if (nParamType == NODE_TYPE_STRUCT) {
                cType = KEYWORD_STRUCT;
            } else if (nParamType >= NODE_TYPE_ENGINE_STRUCTURE0 && nParamType <= NODE_TYPE_ENGINE_STRUCTURE0 + 9) {
                cType = static_cast<char>(KEYWORD_ENGINE_STRUCTURE0 + (nParamType - NODE_TYPE_ENGINE_STRUCTURE0));
            } else {
                return -SCRIPT_ERROR_PARSING_FUNCTION_DECLARATION;
            }
            m_pIdentifierList[m_nIdentifierCount].m_pParameterTypes[nIndex] = cType;
            m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterFlags[nIndex] = 0;
            if (nState == 1 && pParam->m_pRight->m_pRight == 0)
                return -SCRIPT_ERROR_NON_OPTIONAL_PARAMETER_CANNOT_FOLLOW_OPTIONAL_PARAMETER;
            if (cType == KEYWORD_STRUCT) {
                m_pIdentifierList[m_nIdentifierCount].m_pParameterStructureNames[nIndex] = pParam->m_pRight->m_sName;
                if (pParam->m_pRight->m_pRight != 0 && pParam->m_pRight->m_sName != "vector")
                    return -SCRIPT_ERROR_TYPE_DOES_NOT_HAVE_AN_OPTIONAL_PARAMETER;
                if (pParam->m_pRight->m_pRight != 0 && pParam->m_pRight->m_sName == "vector") {
                    CScriptParseTreeNode* pSub = pParam->m_pRight->m_pRight;
                    if (pSub->m_nType != NODE_CONSTANT_VECTOR) {
                        pParam->m_pRight->m_pRight = 0;
                        delete pSub;
                        return -SCRIPT_ERROR_NON_CONSTANT_IN_FUNCTION_DECLARATION;
                    }
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterFlags[nIndex] = 1;
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterVectorData[nIndex * 3] = pParam->m_pRight->m_pRight->m_fVectorX;
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterVectorData[nIndex * 3 + 1] = pParam->m_pRight->m_pRight->m_fVectorY;
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterVectorData[nIndex * 3 + 2] = pParam->m_pRight->m_pRight->m_fVectorZ;
                    nState = 1;
                    pParam->m_pRight->m_pRight = 0;
                    delete pSub;
                }
            } else if (cType == KEYWORD_INT) {
                if (pParam->m_pRight->m_pRight != 0) {
                    CScriptParseTreeNode* pSub = pParam->m_pRight->m_pRight;
                    if (pSub->m_nType != NODE_CONSTANT_INTEGER) {
                        pParam->m_pRight->m_pRight = 0;
                        delete pSub;
                        return -SCRIPT_ERROR_NON_CONSTANT_IN_FUNCTION_DECLARATION;
                    }
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterFlags[nIndex] = 1;
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterIntegerData[nIndex] = pParam->m_pRight->m_pRight->m_nValue;
                    nState = 1;
                    pParam->m_pRight->m_pRight = 0;
                    delete pSub;
                }
            } else if (cType == KEYWORD_OBJECT) {
                if (pParam->m_pRight->m_pRight != 0) {
                    CScriptParseTreeNode* pSub = pParam->m_pRight->m_pRight;
                    if (pSub->m_nType != NODE_CONSTANT_OBJECT) {
                        pParam->m_pRight->m_pRight = 0;
                        delete pSub;
                        return -SCRIPT_ERROR_NON_CONSTANT_IN_FUNCTION_DECLARATION;
                    }
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterFlags[nIndex] = 1;
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterObjectData[nIndex] = pParam->m_pRight->m_pRight->m_nValue;
                    nState = 1;
                    pParam->m_pRight->m_pRight = 0;
                    delete pSub;
                }
            } else if (cType == KEYWORD_FLOAT) {
                if (pParam->m_pRight->m_pRight != 0) {
                    CScriptParseTreeNode* pSub = pParam->m_pRight->m_pRight;
                    if (pSub->m_nType != NODE_CONSTANT_FLOAT) {
                        pParam->m_pRight->m_pRight = 0;
                        delete pSub;
                        return -SCRIPT_ERROR_NON_CONSTANT_IN_FUNCTION_DECLARATION;
                    }
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterFlags[nIndex] = 1;
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterFloatData[nIndex] = pParam->m_pRight->m_pRight->m_fValue;
                    nState = 1;
                    pParam->m_pRight->m_pRight = 0;
                    delete pSub;
                }
            } else if (cType == KEYWORD_STRING) {
                if (pParam->m_pRight->m_pRight != 0) {
                    CScriptParseTreeNode* pSub = pParam->m_pRight->m_pRight;
                    if (pSub->m_nType != NODE_CONSTANT_STRING) {
                        pParam->m_pRight->m_pRight = 0;
                        delete pSub;
                        return -SCRIPT_ERROR_NON_CONSTANT_IN_FUNCTION_DECLARATION;
                    }
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterFlags[nIndex] = 1;
                    m_pIdentifierList[m_nIdentifierCount].m_pOptionalParameterStringData[nIndex] = pParam->m_pRight->m_pRight->m_sName;
                    nState = 1;
                    pParam->m_pRight->m_pRight = 0;
                    delete pSub;
                }
            } else if (cType == KEYWORD_VOID || (cType >= KEYWORD_ENGINE_STRUCTURE0 && cType <= KEYWORD_ENGINE_STRUCTURE0 + 9)) {
                if (pParam->m_pRight->m_pRight != 0)
                    return -SCRIPT_ERROR_TYPE_DOES_NOT_HAVE_AN_OPTIONAL_PARAMETER;
            }
            nIndex++;
            m_pIdentifierList[m_nIdentifierCount].m_nParameterCount = nIndex;
            if (nState == 0)
                m_pIdentifierList[m_nIdentifierCount].m_nNonOptionalParameterCount = nIndex;
            pParam = pParam->m_pLeft;
        }
    }

    int nDuplicate = 0;
    for (int i = 0; i < m_nIdentifierCount; i++) {
        if (m_pIdentifierList[i].m_nNameLength == m_pIdentifierList[m_nIdentifierCount].m_nNameLength &&
            m_pIdentifierList[i].m_sName == m_pIdentifierList[m_nIdentifierCount].m_sName) {
            if (m_pIdentifierList[i].m_nParameterCount == m_pIdentifierList[m_nIdentifierCount].m_nParameterCount) {
                int k;
                int nMismatch = 0;
                for (k = 0; k < m_pIdentifierList[i].m_nParameterCount; k++) {
                    if (m_pIdentifierList[i].m_pParameterTypes[k] != m_pIdentifierList[m_nIdentifierCount].m_pParameterTypes[k] ||
                        (m_pIdentifierList[i].m_pParameterTypes[k] == TOKEN_STRUCTURE_IDENTIFIER &&
                         m_pIdentifierList[i].m_pParameterStructureNames[k] !=
                             m_pIdentifierList[m_nIdentifierCount].m_pParameterStructureNames[k]))
                        nMismatch = 1;
                }
                if (nMismatch == 0) {
                    if (nFlags == 1 && m_pIdentifierList[i].m_bImplementationInPlace == 1)
                        return -SCRIPT_ERROR_DUPLICATE_FUNCTION_IMPLEMENTATION;
                    nDuplicate = 1;
                }
            }
            if (nDuplicate == 0)
                return -SCRIPT_ERROR_FUNCTION_IMPLEMENTATION_AND_DEFINITION_DIFFER;
        }
    }

    if (!nDuplicate) {
        int nSlot = m_nIdentifierCount;
        m_pIdentifierList[nSlot].m_bImplementationInPlace = nFlags;
        m_pIdentifierList[nSlot].m_nCodeOffset = -1;
        m_pIdentifierList[nSlot].m_nCodeEnd = -1;
        m_pIdentifierList[nSlot].m_nOutputStart = -1;
        m_pIdentifierList[nSlot].m_nOutputEnd = -1;
        m_nIdentifierCount = nSlot + 1;
        if (nSlot > IDENTIFIER_LIST_COUNT - 2)
            return -SCRIPT_ERROR_IDENTIFIER_LIST_FULL;
    }
    return 0;
}

int CScriptCompilerInternal::AddToGlobalVariableList(CScriptParseTreeNode* pNode)
{
    if (m_pGlobalVariableParseTree == 0)
        m_pGlobalVariableParseTree = CreateScriptParseTreeNode(NODE_GLOBAL_VARIABLES, 0, 0);

    CScriptParseTreeNode* pNew = CreateScriptParseTreeNode(NODE_STATEMENT, pNode, 0);

    CScriptParseTreeNode* pLast = m_pGlobalVariableParseTree;
    CScriptParseTreeNode* pIter = m_pGlobalVariableParseTree;
    do {
        pLast = pIter;
        pIter = pIter->m_pRight;
    } while (pIter != 0);
    pLast->m_pRight = pNew;
    return 0;
}

// Reports a failing ParseSource, then tears the compile down.
int CScriptCompilerInternal::PrintParseSourceError(int nLine, int nError)
{
    K2_UNUSED(nLine);
    STR_RES strRes;
    g_pTlkTable->Fetch(static_cast<unsigned int>(-nError), strRes, CTlkTable::GENDER_MALE);

    CExoString sFile(m_includeFiles[m_nIncludeFileDepth - 1].m_sFileName);
    CExoString sMessage;
    if (nError != -SCRIPT_ERROR_UNDEFINED_IDENTIFIER)
        {
        sMessage.Format(const_cast<char*>("%s"), strRes.text.CStr());
    }
    else
        {
        sMessage.Format(const_cast<char*>("%s (%s)"), strRes.text.CStr(), m_sUndefinedIdentifier.CStr());
    }

    OutputError(nError, sFile, m_nLine, sMessage);
    return CleanUpDuringCompile(nError);
}

// Tears down the scratch state for every path that abandons a compile: releases the parse tree and
// the type/label scratch state.
int CScriptCompilerInternal::CleanUpDuringCompile(int nMode)
{
    DeleteCompileStack();

    --m_nIncludeFileDepth;
    if (m_nIncludeFileDepth >= 1)
        ShutdownIncludeFile(m_nIncludeFileDepth);

    DeleteParseTree(0, m_pGlobalVariableParseTree);
    m_pGlobalVariableParseTree = 0;
    ClearUserDefinedIdentifiers();
    ClearAllSymbolLists();
    return nMode;
}

// Empties the subroutine stack without freeing it.
void CScriptCompilerInternal::DeleteCompileStack()
{
    for (int64_t i = 0; i <= m_nSubroutineStackSize; i++) {
        if (m_pSubroutineStack[i].m_pNode != 0)
            DeleteParseTree(1, m_pSubroutineStack[i].m_pNode);
        if (m_pSubroutineStack[i].m_pReturnNode != 0)
            DeleteParseTree(1, m_pSubroutineStack[i].m_pReturnNode);
    }
}

// Walks the source buffer one character at a time, dispatching each to the ParseCharacter*
// handlers.
int CScriptCompilerInternal::ParseSource(char* pSource, int nLength)
{
    int nLoop;
    if (m_nIdentifierCount == 0)
    {
        int nResult = ParseIdentifierFile();
        if (nResult < 0)
            return nResult;
    }

    int nChar;
    int nNext;
    if (nLength < 1)
        nChar = -1;
    else
        nChar = pSource[0];
    if (nLength < 2)
        nNext = -1;
    else
        nNext = pSource[1];

    int nIndex = 2;
    while (nChar != -1)
    {
        int nResult = ParseNextCharacter(nChar, nNext);
        if (nResult < 0)
            return PrintParseSourceError(nChar, nResult);

        for (nLoop = nResult; nLoop >= 0; nLoop--, nIndex++)
        {
            if (nChar == '\n')
            {
                m_nLine++;
                m_nColumn = 1;
            }
            else
            {
                m_nColumn++;
            }

            nChar = nNext;
            if (nIndex < nLength)
                nNext = pSource[nIndex];
            else
                nNext = -1;
        }
    }

    int nResult = ParseNextCharacter(-1, -1);
    if (nResult < 0)
        return PrintParseSourceError(-1, nResult);
    return 0;
}
