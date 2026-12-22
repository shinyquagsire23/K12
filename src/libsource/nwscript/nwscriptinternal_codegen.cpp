// CScriptCompilerInternal's code generator: the parse-tree walk that emits NCS, label resolution,
// the final code buffer, and the symbol tables the walk keeps.

#include <string.h>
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

enum { SYMBOL_LIST_GROWTH = 32 };

// The code buffer starts at CODE_BUFFER_SIZE bytes and grows by as much whenever a statement leaves
// less than CODE_BUFFER_SLACK bytes free.
enum { CODE_BUFFER_SIZE = 256 * 1024 };
enum { CODE_BUFFER_SLACK = 200 };

// The symbolic listing (m_bCompileSymbolicOutput): each instruction line opens with its byte
// offset, "  %08x   ", and the header line is "NCS V1.0T %08x\n".
enum { SYMBOLIC_ADDRESS_WIDTH = 13 };
enum { SYMBOLIC_HEADER_SIZE = 20 };

// Runs the codegen pass: loads the finished expression tree, then runs loader, emit, label resolve
// and relocate, and tears the compile down.
int CScriptCompilerInternal::GenerateFinalCodeFromParseTree()
{
    int nType;
    int nSubType;
    int nLocation;
    CScriptParseTreeNode* pNode;
    CScriptParseTreeNode* pReturnNode;

    PopSRStack(&nType, &nSubType, &nLocation, &pNode, &pReturnNode);

    m_bGeneratingFinalCode = 1;
    int nResult = InstallLoader();

    CScriptParseTreeNode* pTree = InsertGlobalVariablesInParseTree(pReturnNode);

    if (nResult < 0)
        OutputWalkTreeError(nResult, 0);
    else
        nResult = WalkParseTree(pTree);
    if (nResult < 0)
        return CleanUpAfterCompile(nResult, pTree);
    if (m_bCompileSymbolicOutput != 0) {
        return CleanUpAfterCompile(0, pTree);
    }
    nResult = DetermineLocationOfCode();
    if (nResult >= 0)
        nResult = ResolveLabels();
    if (nResult >= 0) {
        WriteResolvedOutput();
        return CleanUpAfterCompile(0, pTree);
    }
    return CleanUpAfterCompile(nResult, pTree);
}

// Emits the load stub the VM calls: locate the entry point, reserve the #loader slot for the stub
// itself, then emit the jump to the user's body and the return.
int CScriptCompilerInternal::InstallLoader()
{
    int nLoaderIndex;
    if (m_bCompileConditionalFile == 0)
    {
        nLoaderIndex = GetIdentifierByName(CExoString("main"));
        if (nLoaderIndex < 0)
            return -SCRIPT_ERROR_NO_FUNCTION_MAIN_IN_SCRIPT;
        if (m_pIdentifierList[nLoaderIndex].m_nReturnType != TOKEN_VOID_IDENTIFIER)
        {
            if (m_pIdentifierList[nLoaderIndex].m_nReturnType != TOKEN_INTEGER_IDENTIFIER)
                return -SCRIPT_ERROR_FUNCTION_MAIN_MUST_HAVE_A_VOID_RETURN_VALUE;
            if (m_bConditionalCompile != 1)
                return -SCRIPT_ERROR_FUNCTION_MAIN_MUST_HAVE_A_VOID_RETURN_VALUE;
        }
        if (m_pIdentifierList[nLoaderIndex].m_nParameterCount != 0)
            return -SCRIPT_ERROR_FUNCTION_MAIN_MUST_HAVE_NO_PARAMETERS;
    }
    else
    {
        nLoaderIndex = GetIdentifierByName(CExoString("StartingConditional"));
        if (nLoaderIndex < 0)
            return -SCRIPT_ERROR_NO_FUNCTION_STARTING_CONDITIONAL_IN_SCRIPT;
        if (m_pIdentifierList[nLoaderIndex].m_nReturnType != TOKEN_INTEGER_IDENTIFIER)
            return -SCRIPT_ERROR_FUNCTION_STARTING_CONDITIONAL_MUST_HAVE_AN_INT_RETURN_VALUE;
        if (m_pIdentifierList[nLoaderIndex].m_nParameterCount != 0)
            return -SCRIPT_ERROR_FUNCTION_STARTING_CONDITIONAL_MUST_HAVE_NO_PARAMETERS;
    }

    CScriptParseTreeNode* pGlobalVariables = m_pGlobalVariableParseTree;
    m_pIdentifierList[m_nIdentifierCount].m_sName = "#loader";
    m_pIdentifierList[m_nIdentifierCount].m_nNameLength = 7;
    m_pIdentifierList[m_nIdentifierCount].m_nCodeOffset = m_nBinaryCodeOffset;
    m_pIdentifierList[m_nIdentifierCount].m_nOutputStart = -1;
    m_pIdentifierList[m_nIdentifierCount].m_nOutputEnd = -1;

    if (m_pIdentifierList[nLoaderIndex].m_nReturnType == TOKEN_INTEGER_IDENTIFIER)
    {
        m_nVarStackTop++;
        m_nVarStackRecursionLevel++;
        m_nGlobalVariableCount++;
        m_pVarStackList[m_nVarStackTop].m_sName = "#retval";
        m_pVarStackList[m_nVarStackTop].m_nType = KEYWORD_INT;
        m_pVarStackList[m_nVarStackTop].m_nRecursionLevel = m_nVarStackRecursionLevel;
        m_pVarStackList[m_nVarStackTop].m_nRunTimeLocation = m_nStackCurrentDepth * 4;
        AddVariableToStack(KEYWORD_INT, CExoString(""), 1);
        m_nStackCurrentDepth--;
    }

    if (m_bCompileSymbolicOutput == 0)
    {
        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JSR;
        m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;

        CExoString sLoaderSymbol;
        if (pGlobalVariables != 0)
            sLoaderSymbol.Format(const_cast<char*>("FE_#globals"));
        else if (m_bCompileConditionalFile == 1)
            sLoaderSymbol.Format(const_cast<char*>("FE_StartingConditional"));
        else
            sLoaderSymbol.Format(const_cast<char*>("FE_main"));

        AddSymbolToQueryList(sLoaderSymbol, m_nCompiledCodeLocation + 2);
        m_nCompiledCodeLocation += 6;
    }
    else
    {
        PrintBinaryAddress();
        if (pGlobalVariables != 0)
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JSR FE_#globals\n");
            m_nCompiledCodeLocation += 29;
        }
        else if (m_bCompileConditionalFile == 0)
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JSR FE_main\n");
            m_nCompiledCodeLocation += 25;
        }
        else
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JSR FE_StartingConditional\n");
            m_nCompiledCodeLocation += 40;
        }
    }
    m_nBinaryCodeOffset += 6;

    if (m_bCompileSymbolicOutput != 0)
    {
        PrintBinaryAddress();
        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RETN\n");
        m_nCompiledCodeLocation += 18;
    }
    else
    {
        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_RETN;
        m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
        m_nCompiledCodeLocation += 2;
    }
    m_nBinaryCodeOffset += 2;

    m_pIdentifierList[m_nIdentifierCount].m_nCodeEnd = m_nBinaryCodeOffset;
    if (m_nIdentifierCount++ >= IDENTIFIER_LIST_COUNT - 1)
        return OutputWalkTreeError(-SCRIPT_ERROR_IDENTIFIER_LIST_FULL, 0);
    return 0;
}

// Wraps the pending global-variable query node in a NODE_FUNCTIONAL_UNIT node and returns the
// node to carry on with.
CScriptParseTreeNode* CScriptCompilerInternal::InsertGlobalVariablesInParseTree(CScriptParseTreeNode* pNode)
{
    if (m_pGlobalVariableParseTree != 0) {
        CScriptParseTreeNode* pQuery = CreateScriptParseTreeNode(NODE_FUNCTIONAL_UNIT, m_pGlobalVariableParseTree, pNode);
        m_pGlobalVariableParseTree = 0;
        return pQuery;
    }
    return pNode;
}

// Emits code in a recursive walk: pre, left, in, right, post.
int CScriptCompilerInternal::WalkParseTree(CScriptParseTreeNode* pNode)
{
    if (pNode == 0)
        return 0;

    int nRet = PreVisitGenerateCode(pNode);
    if (nRet == 0) {
        nRet = WalkParseTree(pNode->m_pLeft);
        if (nRet == 0) {
            nRet = InVisitGenerateCode(pNode);
            if (nRet == 0) {
                nRet = WalkParseTree(pNode->m_pRight);
                if (nRet == 0)
                    nRet = PostVisitGenerateCode(pNode);
            }
        }
    }
    if (nRet >= 0) {
        int nCodeLen = m_nCompiledCodeLocation;
        if (nCodeLen >= m_nCompiledCodeSize - CODE_BUFFER_SLACK) {
            m_nCompiledCodeSize += CODE_BUFFER_SIZE;
            char* pNewCode = new char[m_nCompiledCodeSize];
            memcpy(pNewCode, m_pCompiledCode, nCodeLen);  // idiom-exempt: runtime length (compiled-code length)
            delete[] m_pCompiledCode;
            m_pCompiledCode = pNewCode;
            return OutputWalkTreeError(-SCRIPT_ERROR_SCRIPT_TOO_LARGE, pNode);
        }
        return 0;
    }
    return nRet & (nRet >> 31);
}

// Reports a codegen failure, formatted with the source position of the failing node.
int CScriptCompilerInternal::OutputWalkTreeError(int nError, CScriptParseTreeNode* pNode)
{
    STR_RES strRes;
    g_pTlkTable->Fetch(static_cast<unsigned int>(-nError), strRes, CTlkTable::GENDER_MALE);

    CExoString sFile(m_includeFiles[m_nIncludeFileDepth].m_sFileName);
    int nLine = 0;
    if (pNode != 0)
        nLine = pNode->m_nLine;

    return OutputError(nError, m_includeFiles[m_nIncludeFileDepth].m_sFileName, nLine, strRes.text);
}

int CScriptCompilerInternal::CleanUpAfterCompile(int nMode, CScriptParseTreeNode* pNode)
{
    DeleteParseTree(0, pNode);

    if (nMode < 0) {
        if (m_pCompiledCode != 0) {
            delete[] m_pCompiledCode;
            m_pCompiledCode = 0;
        }
        m_nCompiledCodeLocation = 0;
    }

    DeleteParseTree(0, m_pGlobalVariableParseTree);
    m_pGlobalVariableParseTree = 0;
    ClearUserDefinedIdentifiers();
    ClearAllSymbolLists();
    return nMode;
}

// Walks the identifier table and lays out each live code object in the resolved image.
int CScriptCompilerInternal::DetermineLocationOfCode()
{
    if (m_bOptimizeBinaryCodeLength == 1) {
        m_nResolvedCodeSize = NCS_HEADER_SIZE;
        return ValidateLocationOfIdentifier("#loader");
    }

    m_nResolvedCodeSize = m_nCompiledCodeLocation;

    for (int i = m_nIdentifierBase; i <= m_nIdentifierCount; i++) {
        if (m_pIdentifierList[i].m_nCodeOffset != -1) {
            m_pIdentifierList[i].m_nOutputStart = m_pIdentifierList[i].m_nCodeOffset;
            m_pIdentifierList[i].m_nOutputEnd = m_pIdentifierList[i].m_nCodeEnd;
        }
    }

    return 0;
}

// Runs the second half of label binding: patches every unresolved reference that
// AddSymbolToQueryList recorded.
int CScriptCompilerInternal::ResolveLabels()
{
    CExoString sLabel;

    for (int nQuery = 0; nQuery < m_nSymbolQueryListCount; nQuery++)
    {
        int nOffset = m_pSymbolQueryList[nQuery].m_nCodeLocation;

        int bFound = 0;
        int nIndex K2_UNSET;
        for (int nId = m_nIdentifierBase; nId <= m_nIdentifierCount; nId++)
        {
            if (nOffset >= m_pIdentifierList[nId].m_nCodeOffset &&
                nOffset < m_pIdentifierList[nId].m_nCodeEnd)
            {
                nIndex = nId;
                bFound = 1;
            }
        }

        if (bFound == 0)
            return -SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER;

        if (m_pIdentifierList[nIndex].m_nOutputStart != -1)
        {
            nOffset += m_pIdentifierList[nIndex].m_nOutputStart - m_pIdentifierList[nIndex].m_nCodeOffset;

            int nLabelIndex;
            int bFoundLabel = 0;
            for (nLabelIndex = 0; nLabelIndex < m_nSymbolLabelListCount && bFoundLabel == 0; nLabelIndex++)
            {
                if (m_pSymbolQueryList[nQuery].m_sLabel == m_pSymbolLabelList[nLabelIndex].m_sLabel)
                {
                    int nIdentifier = nIndex;
                    if (m_pSymbolQueryList[nQuery].m_sLabel.Left(2) == "FE"
                        || m_pSymbolQueryList[nQuery].m_sLabel.Left(2) == "FX")
                    {
                        sLabel = m_pSymbolQueryList[nQuery].m_sLabel.Right(m_pSymbolQueryList[nQuery].m_sLabel.GetLength() - 3);
                        nIdentifier = GetIdentifierByName(sLabel);
                        if (nIdentifier < 0)
                            return OutputIdentifierError(sLabel, nIdentifier);
                    }

                    int nTarget = m_pSymbolLabelList[nLabelIndex].m_nCodeLocation
                                + m_pIdentifierList[nIdentifier].m_nOutputStart
                                - m_pIdentifierList[nIdentifier].m_nCodeOffset;

                    int nJmpLength = nTarget - (nOffset - 2);

                    m_pCompiledCode[m_pSymbolQueryList[nQuery].m_nCodeLocation    ] = static_cast<char>(nJmpLength >> 24);
                    m_pCompiledCode[m_pSymbolQueryList[nQuery].m_nCodeLocation + 1] = static_cast<char>(nJmpLength >> 16);
                    m_pCompiledCode[m_pSymbolQueryList[nQuery].m_nCodeLocation + 2] = static_cast<char>(nJmpLength >> 8);
                    m_pCompiledCode[m_pSymbolQueryList[nQuery].m_nCodeLocation + 3] = static_cast<char>(nJmpLength);
                    bFoundLabel = 1;
                }
            }

            if (!bFoundLabel)
            {
                sLabel = m_pSymbolQueryList[nQuery].m_sLabel.Right(m_pSymbolQueryList[nQuery].m_sLabel.GetLength() - 3);
                return OutputIdentifierError(sLabel, -SCRIPT_ERROR_UNDEFINED_IDENTIFIER);
            }
        }
    }

    return 0;
}

// Rebuilds m_pCompiledCode as the final, relocated image.
int CScriptCompilerInternal::WriteResolvedOutput()
{
    int64_t i;
    int64_t nSize = m_nResolvedCodeSize;
    char* pNew = new char[nSize];
    memset(pNew, 0, nSize);  // idiom-exempt: runtime length (a sized image, no array type)

    memcpy(pNew, m_pCompiledCode, 13);  // idiom-exempt: the fixed 13-byte "NCS V1.0"+length prologue has no named type

    for (i = m_nIdentifierBase; i < m_nIdentifierCount; i++) {
        if (m_pIdentifierList[i].m_nOutputStart == -1)
            continue;
        int nLength = m_pIdentifierList[i].m_nOutputEnd - m_pIdentifierList[i].m_nOutputStart;
        memcpy(&pNew[m_pIdentifierList[i].m_nOutputStart],
               &m_pCompiledCode[m_pIdentifierList[i].m_nCodeOffset], nLength);
    }

    if (m_pCompiledCode != 0)
        delete[] m_pCompiledCode;

    m_pCompiledCode = pNew;
    m_nCompiledCodeLocation = m_nResolvedCodeSize;
    m_nCompiledCodeSize = m_nResolvedCodeSize;
    return 0;
}

void CScriptCompilerInternal::InitializeFinalCode()
{
    if (m_pCompiledCode != 0)
        delete[] m_pCompiledCode;

    char* pCode = new char[CODE_BUFFER_SIZE];
    m_pCompiledCode = pCode;
    m_nCompiledCodeSize = CODE_BUFFER_SIZE;
    sprintf(pCode, "NCS V1.0");

    m_nCompiledCodeLocation = m_bCompileSymbolicOutput ? SYMBOLIC_HEADER_SIZE : NCS_HEADER_SIZE;
    m_nBinaryCodeOffset = NCS_HEADER_SIZE;
}

void CScriptCompilerInternal::FinalizeFinalCode()
{
    if (m_bCompileSymbolicOutput)
    {
        sprintf(&m_pCompiledCode[8], "T %08x\n", m_nCompiledCodeLocation);
        m_pCompiledCode[SYMBOLIC_HEADER_SIZE - 1] = '\n';
    }
    else
    {
        m_pCompiledCode[8] = 'B';
        m_pCompiledCode[9]  = static_cast<char>(m_nCompiledCodeLocation >> 24);
        m_pCompiledCode[10] = static_cast<char>(m_nCompiledCodeLocation >> 16);
        m_pCompiledCode[11] = static_cast<char>(m_nCompiledCodeLocation >> 8);
        m_pCompiledCode[12] = static_cast<char>(m_nCompiledCodeLocation);
    }
}

// Flushes the compiled buffer to the output resource and re-scans the resource manager.
int CScriptCompilerInternal::WriteFinalCodeToFile(const CExoString& sFile)
{
    CExoString sName;
    CExoFile* pFile;
    sName.Format(const_cast<char*>("%s:%s"), m_sOutputAlias.CStr(), sFile.CStr());

    if (m_bCompileSymbolicOutput == 0)
        {
        pFile = new CExoFile(sName, RESTYPE_NCS, CExoString("wb"));
    }
    else
        {
        pFile = new CExoFile(sName, RESTYPE_NCS, CExoString("w"));
    }

    if (!(pFile->FileOpened()))
    {
        delete pFile;
        return -SCRIPT_ERROR_UNABLE_TO_OPEN_FILE_FOR_WRITING;
    }
    pFile->Write(m_pCompiledCode, 1, m_nCompiledCodeLocation);
    delete pFile;

    CExoString sDirectory;
    sDirectory.Format(const_cast<char*>("%s:"), m_sOutputAlias.CStr());
    g_pExoResMan->UpdateResourceDirectory(CExoString(sDirectory.CStr()));

    if (m_pCompiledCode != 0)
        delete[] m_pCompiledCode;
    m_pCompiledCode = 0;
    m_nCompiledCodeLocation = 0;
    return 0;
}

// Releases every identifier-table slot above the saved watermark.
void CScriptCompilerInternal::ClearUserDefinedIdentifiers()
{
    for (int i = m_nIdentifierBase; i < m_nIdentifierCount; i++) {
        m_pIdentifierList[i].m_sName = "";
        m_pIdentifierList[i].m_nNameLength = 0;
        m_pIdentifierList[i].m_nIdentifierType = IDENTIFIER_TYPE_CONSTANT;
        m_pIdentifierList[i].m_nReturnType = 0;
        m_pIdentifierList[i].m_bImplementationInPlace = 0;
        m_pIdentifierList[i].m_sReturnStructureName = "";
        m_pIdentifierList[i].m_sStringData = "";
        m_pIdentifierList[i].m_nIntegerData = 0;
        m_pIdentifierList[i].m_fFloatData = 0.0f;
        m_pIdentifierList[i].m_nActionId = -1;
        m_pIdentifierList[i].m_nParameterCount = 0;
        m_pIdentifierList[i].m_nNonOptionalParameterCount = 0;
        m_pIdentifierList[i].m_nParameterSpace = 0;
        if (m_pIdentifierList[i].m_pParameterTypes != 0) {
            delete[] m_pIdentifierList[i].m_pParameterTypes;
            m_pIdentifierList[i].m_pParameterTypes = 0;
        }
        if (m_pIdentifierList[i].m_pParameterStructureNames != 0) {
            delete[] m_pIdentifierList[i].m_pParameterStructureNames;
            m_pIdentifierList[i].m_pParameterStructureNames = 0;
        }
        if (m_pIdentifierList[i].m_pOptionalParameterFlags != 0) {
            delete[] m_pIdentifierList[i].m_pOptionalParameterFlags;
            m_pIdentifierList[i].m_pOptionalParameterFlags = 0;
        }
        if (m_pIdentifierList[i].m_pOptionalParameterIntegerData != 0) {
            delete[] m_pIdentifierList[i].m_pOptionalParameterIntegerData;
            m_pIdentifierList[i].m_pOptionalParameterIntegerData = 0;
        }
        if (m_pIdentifierList[i].m_pOptionalParameterFloatData != 0) {
            delete[] m_pIdentifierList[i].m_pOptionalParameterFloatData;
            m_pIdentifierList[i].m_pOptionalParameterFloatData = 0;
        }
        if (m_pIdentifierList[i].m_pOptionalParameterStringData != 0) {
            delete[] m_pIdentifierList[i].m_pOptionalParameterStringData;
            m_pIdentifierList[i].m_pOptionalParameterStringData = 0;
        }
        if (m_pIdentifierList[i].m_pOptionalParameterObjectData != 0) {
            delete[] m_pIdentifierList[i].m_pOptionalParameterObjectData;
            m_pIdentifierList[i].m_pOptionalParameterObjectData = 0;
        }
        if (m_pIdentifierList[i].m_pOptionalParameterVectorData != 0) {
            delete[] m_pIdentifierList[i].m_pOptionalParameterVectorData;
            m_pIdentifierList[i].m_pOptionalParameterVectorData = 0;
        }
        m_pIdentifierList[i].m_nCodeOffset = -1;
        m_pIdentifierList[i].m_nCodeEnd = -1;
        m_pIdentifierList[i].m_nOutputStart = -1;
        m_pIdentifierList[i].m_nOutputEnd = -1;
    }
    m_nIdentifierCount = m_nIdentifierBase;
}

// Releases both symbol-list arrays.
void CScriptCompilerInternal::ClearAllSymbolLists()
{
    if (m_pSymbolQueryList != 0) {
        delete[] m_pSymbolQueryList;
        m_pSymbolQueryList = 0;
    }
    m_nSymbolQueryListCapacity = 0;
    m_nSymbolQueryListCount = 0;
    if (m_pSymbolLabelList != 0) {
        delete[] m_pSymbolLabelList;
        m_pSymbolLabelList = 0;
    }
    m_nSymbolLabelListCapacity = 0;
    m_nSymbolLabelListCount = 0;
}

// Identifier-table lookup by name; compares the cached name length before the text.
int CScriptCompilerInternal::GetIdentifierByName(const CExoString& sName)
{
    int nNameLength = sName.GetLength();

    for (int64_t i = 0; i <= m_nIdentifierCount; i++) {
        if (m_pIdentifierList[i].m_nNameLength != nNameLength)
            continue;
        if (m_pIdentifierList[i].m_sName == sName)
            return static_cast<int>(i);
    }
    return -SCRIPT_ERROR_UNDEFINED_IDENTIFIER;
}

// Pushes a variable's stack type code onto the type stack and, in symbolic mode, emits its
// declaration line.
void CScriptCompilerInternal::AddVariableToStack(int nType, const CExoString& sName, int nFlags)
{
    if (nType == KEYWORD_INT || nType == KEYWORD_FLOAT || nType == KEYWORD_STRING || nType == KEYWORD_OBJECT ||
        (nType >= KEYWORD_ENGINE_STRUCTURE0 && nType <= KEYWORD_ENGINE_STRUCTURE9))
    {
#ifdef K2_FIX_ENGINE_BUGS
        int nStackType = 0;
#else
        int nStackType;
#endif
        if (nType == KEYWORD_INT)
            nStackType = NCS_TYPE_INTEGER;
        else if (nType == KEYWORD_FLOAT)
            nStackType = NCS_TYPE_FLOAT;
        else if (nType == KEYWORD_STRING)
            nStackType = NCS_TYPE_STRING;
        else if (nType == KEYWORD_OBJECT)
            nStackType = NCS_TYPE_OBJECT;
        else if (nType >= KEYWORD_ENGINE_STRUCTURE0 && nType <= KEYWORD_ENGINE_STRUCTURE9)
            nStackType = nType - (KEYWORD_ENGINE_STRUCTURE0 - NCS_TYPE_ENGINE_STRUCTURE0);

        m_aStackTypes[m_nStackCurrentDepth] = static_cast<char>(nStackType);
        m_nStackCurrentDepth++;

        if (nFlags == 1)
        {
            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_RSADD;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = static_cast<char>(nStackType);
                m_nCompiledCodeLocation += 2;
            }
            else
            {
                PrintBinaryAddress();

                if (nType == KEYWORD_INT)
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDI\n");
                    m_nCompiledCodeLocation += 20;
                }
                else if (nType == KEYWORD_FLOAT)
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDF\n");
                    m_nCompiledCodeLocation += 20;
                }
                else if (nType == KEYWORD_STRING)
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDS\n");
                    m_nCompiledCodeLocation += 20;
                }
                else if (nType == KEYWORD_OBJECT)
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDO\n");
                    m_nCompiledCodeLocation += 20;
                }
                else if (nType >= KEYWORD_ENGINE_STRUCTURE0 && nType <= KEYWORD_ENGINE_STRUCTURE9)
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDP%1d\n",
                            nType - KEYWORD_ENGINE_STRUCTURE0);
                    m_nCompiledCodeLocation += 21;
                }
            }
            m_nBinaryCodeOffset += 2;
        }
    }
    else if (nType == KEYWORD_STRUCT)
    {
        AddStructureToStack(sName, nFlags);
    }
}

int CScriptCompilerInternal::AddSymbolToQueryList(const CExoString& sLabel, int nLocation)
{
    if (m_nSymbolQueryListCapacity == m_nSymbolQueryListCount)
    {
        m_nSymbolQueryListCapacity = m_nSymbolQueryListCapacity + SYMBOL_LIST_GROWTH;
        K2_ASSUME(m_nSymbolQueryListCount < m_nSymbolQueryListCapacity);   // the old capacity was the count
        CScriptCompilerSymbolTableEntry* pNewEntries =
            new CScriptCompilerSymbolTableEntry[m_nSymbolQueryListCapacity];

        if (m_pSymbolQueryList != 0)
        {
            for (int i = 0; i < m_nSymbolQueryListCount; i++)
            {
                pNewEntries[i].m_sLabel = m_pSymbolQueryList[i].m_sLabel;
                pNewEntries[i].m_nCodeLocation = m_pSymbolQueryList[i].m_nCodeLocation;
            }
            delete[] m_pSymbolQueryList;
        }
        m_pSymbolQueryList = pNewEntries;
    }

    K2_ASSUME(m_nSymbolQueryListCount < m_nSymbolQueryListCapacity);   // the count only grows by one, after the capacity passes it
    m_pSymbolQueryList[m_nSymbolQueryListCount].m_sLabel = sLabel;
    m_pSymbolQueryList[m_nSymbolQueryListCount].m_nCodeLocation = nLocation;
    m_nSymbolQueryListCount++;

    return 0;
}

// Appends the width-8 hex form of the current instruction's byte offset.
void CScriptCompilerInternal::PrintBinaryAddress()
{
    sprintf(&m_pCompiledCode[m_nCompiledCodeLocation], "  %08x   ", m_nBinaryCodeOffset);
}

// Reserves this identifier's slice of the resolved image: looks the name up and assigns it a
// location.
int CScriptCompilerInternal::ValidateLocationOfIdentifier(const CExoString& sName)
{
    int64_t j;
    int nIndex = GetIdentifierByName(sName);
    if (nIndex < 0)
        return OutputIdentifierError(sName, nIndex);

    if (m_pIdentifierList[nIndex].m_nOutputStart != -1)
        return 0;

    int nCodeLength = m_pIdentifierList[nIndex].m_nCodeEnd - m_pIdentifierList[nIndex].m_nCodeOffset;
    m_pIdentifierList[nIndex].m_nOutputStart = m_nResolvedCodeSize;
    m_pIdentifierList[nIndex].m_nOutputEnd = m_nResolvedCodeSize + nCodeLength;
    m_nResolvedCodeSize = m_pIdentifierList[nIndex].m_nOutputEnd;

    CExoString sTarget;
    int nResult = 0;
    for (j = 0; j < m_nSymbolQueryListCount; j++) {
        if (m_pSymbolQueryList[j].m_nCodeLocation < m_pIdentifierList[nIndex].m_nCodeOffset)
            continue;
        if (m_pSymbolQueryList[j].m_nCodeLocation >= m_pIdentifierList[nIndex].m_nCodeEnd)
            continue;
        if (!(m_pSymbolQueryList[j].m_sLabel.Left(2) == "FE"))
            continue;

        CExoString& sSymbol = m_pSymbolQueryList[j].m_sLabel;
        sTarget = sSymbol.Right(sSymbol.GetLength() - 3);
        nResult = ValidateLocationOfIdentifier(sTarget);
        if (nResult < 0)
            break;
        nResult = 0;
    }

    return nResult;
}

// Reports an identifier error; the talk-table text is re-formatted as "<text> (<name>)".
int CScriptCompilerInternal::OutputIdentifierError(const CExoString& sName, int nError)
{
    STR_RES strRes;
    g_pTlkTable->Fetch(static_cast<unsigned int>(-nError), strRes, CTlkTable::GENDER_MALE);

    CExoString sFile(m_includeFiles[m_nIncludeFileDepth].m_sFileName);
    CExoString sMessage;
    sMessage.Format(const_cast<char*>("%s (%s)"), strRes.text.CStr(), sName.CStr());

    return OutputError(nError, m_includeFiles[m_nIncludeFileDepth].m_sFileName, 0, sMessage);
}

void CScriptCompilerInternal::InitializeSwitchLabelList()
{
    m_bSwitchHasDefault = 0;
    m_nSwitchLabelCount = 0;
    m_nSwitchLabelCapacity = SWITCH_LABEL_COUNT;
    m_pSwitchLabels = new int[SWITCH_LABEL_COUNT];
}

// Walks the switch body's statement chain collecting its `case` labels into the label table.
int CScriptCompilerInternal::TraverseTreeForSwitchLabels(CScriptParseTreeNode* pNode)
{
    if (pNode == 0 || pNode->m_nType == NODE_SWITCH_BLOCK)
        return 0;

    int nRet = TraverseTreeForSwitchLabels(pNode->m_pLeft);
    if (nRet < 0)
        return nRet;

    if (pNode->m_nType == NODE_DEFAULT)
    {
        if (m_bSwitchHasDefault == 1)
            return OutputWalkTreeError(-SCRIPT_ERROR_MULTIPLE_DEFAULT_STATEMENTS_WITHIN_SWITCH, pNode);
        m_bSwitchHasDefault = 1;
    }
    else if (pNode->m_nType == NODE_CASE)
    {
        int nLabel;
        if (pNode->m_pLeft == 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_CASE_PARAMETER_NOT_A_CONSTANT_INTEGER, pNode);
        if (pNode->m_pLeft->m_nType == NODE_NEGATE)
        {
            if (pNode->m_pLeft->m_pLeft == 0 || pNode->m_pLeft->m_pLeft->m_nType != NODE_CONSTANT_INTEGER)
                return OutputWalkTreeError(-SCRIPT_ERROR_CASE_PARAMETER_NOT_A_CONSTANT_INTEGER, pNode);
            nLabel = -pNode->m_pLeft->m_pLeft->m_nValue;
        }
        else if (pNode->m_pLeft->m_nType == NODE_CONSTANT_INTEGER)
        {
            nLabel = pNode->m_pLeft->m_nValue;
        }
        else
        {
            return OutputWalkTreeError(-SCRIPT_ERROR_CASE_PARAMETER_NOT_A_CONSTANT_INTEGER, pNode);
        }

        for (int i = 0; i < m_nSwitchLabelCount; i++)
        {
            if (m_pSwitchLabels[i] == nLabel)
                return OutputWalkTreeError(-SCRIPT_ERROR_MULTIPLE_CASE_CONSTANT_STATEMENTS_WITHIN_SWITCH, pNode);
        }

        if (m_nSwitchLabelCount >= m_nSwitchLabelCapacity)
        {
            int nNewCapacity = m_nSwitchLabelCapacity * 2;
            int* pNewLabels = new int[nNewCapacity];
            int i = 0;
            if (m_nSwitchLabelCount > i) {
                while (i < m_nSwitchLabelCount)
                {
                    pNewLabels[i] = m_pSwitchLabels[i];
                    i++;
                }
            }
            m_nSwitchLabelCapacity = nNewCapacity;
            if (m_pSwitchLabels != 0)
                delete[] m_pSwitchLabels;
            m_pSwitchLabels = pNewLabels;
        }
        m_pSwitchLabels[m_nSwitchLabelCount] = nLabel;
        m_nSwitchLabelCount = m_nSwitchLabelCount + 1;

        {
            if (m_bCompileSymbolicOutput != 0)
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "CPTOPSP %08x,%04x\n", -4, 4);
                m_nCompiledCodeLocation += 35;
            }
            else
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPTOPSP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STACK_OPERATION;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(-4 >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(-4 >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(-4 >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(-4);
                m_pCompiledCode[m_nCompiledCodeLocation + 6] = 0;
                m_pCompiledCode[m_nCompiledCodeLocation + 7] = 4;
                m_nCompiledCodeLocation += 8;
            }
            m_nBinaryCodeOffset += 8;
        }

        {
            if (m_bCompileSymbolicOutput != 0)
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "CONSTI %08x\n", nLabel);
                m_nCompiledCodeLocation += 29;
            }
            else
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nLabel >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nLabel >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nLabel >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nLabel);
                m_nCompiledCodeLocation += 6;
            }
            m_nBinaryCodeOffset += 6;
        }

        {
            if (m_bCompileSymbolicOutput != 0)
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "EQUALII\n");
                m_nCompiledCodeLocation += 21;
            }
            else
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_EQUAL;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                m_nCompiledCodeLocation += 2;
            }
            m_nBinaryCodeOffset += 2;
        }

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JNZ;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_SC_%08x_%08x"), nLabel, static_cast<int>(m_nSwitchIdentifier));
            AddSymbolToQueryList(sLabel, m_nCompiledCodeLocation + 2);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JNZ _SC_%08x_%08x\n",
                    nLabel, m_nSwitchIdentifier);
            m_nCompiledCodeLocation += 39;
        }
        m_nBinaryCodeOffset += 6;
    }

    nRet = TraverseTreeForSwitchLabels(pNode->m_pRight);
    return nRet < 0 ? nRet : 0;
}

// Emits the tail of a switch: the jump to the default case, then discards the collected
// labels.
void CScriptCompilerInternal::ClearSwitchLabelList()
{
    if (m_bSwitchHasDefault == 1)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_SC_DEFAULT_%08x"), static_cast<int>(m_nSwitchIdentifier));
            AddSymbolToQueryList(sLabel, m_nCompiledCodeLocation + 2);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(&m_pCompiledCode[m_nCompiledCodeLocation] + SYMBOLIC_ADDRESS_WIDTH, "JMP _SC_DEFAULT_%08x\n",
                    static_cast<int>(m_nSwitchIdentifier));
            m_nCompiledCodeLocation += 38;
        }
    }
    else
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_BR_%08x"), static_cast<int>(m_nSwitchIdentifier));
            AddSymbolToQueryList(sLabel, m_nCompiledCodeLocation + 2);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(&m_pCompiledCode[m_nCompiledCodeLocation] + SYMBOLIC_ADDRESS_WIDTH, "JMP _BR_%08x\n",
                    static_cast<int>(m_nSwitchIdentifier));
            m_nCompiledCodeLocation += 30;
        }
    }

    m_nBinaryCodeOffset += 6;
    m_bSwitchHasDefault = 0;
    m_nSwitchLabelCount = 0;
    m_nSwitchLabelCapacity = SWITCH_LABEL_COUNT;
    if (m_pSwitchLabels != 0)
        delete[] m_pSwitchLabels;
    m_pSwitchLabels = 0;
}

// Fresh label table, then walks the switch body to collect and emit its case labels.
int CScriptCompilerInternal::GenerateCodeForSwitchLabels(CScriptParseTreeNode* pNode)
{
    InitializeSwitchLabelList();
    if (pNode != 0) {
        int nRet = TraverseTreeForSwitchLabels(pNode->m_pRight);
        if (nRet < 0)
            return nRet;
    }
    ClearSwitchLabelList();
    return 0;
}

// First leg of the WalkParseTree visitor trio, run before either subtree: pushes the node's type
// onto the type stack, resolves identifier references, and materialises the label
// pseudops whose operands are already known.
int CScriptCompilerInternal::PreVisitGenerateCode(CScriptParseTreeNode* pNode)
{
    if (pNode->m_nType == NODE_COMPOUND_STATEMENT || pNode->m_nType == NODE_STATEMENT ||
        pNode->m_nType == NODE_NON_VOID_EXPRESSION || pNode->m_nType == NODE_INTEGER_EXPRESSION)
    {
        if (pNode->m_nType == NODE_COMPOUND_STATEMENT)
            ++m_nVarStackRecursionLevel;
        pNode->m_nSavedStackDepth = m_nStackCurrentDepth;
    }

    if (pNode->m_nType == NODE_FUNCTION)
    {
        m_bInFunctionImplementation = 0;
        if (pNode->m_pRight != 0)
            m_bInFunctionImplementation = 1;
        if (m_bInFunctionImplementation == 1)
        {
            ++m_nVarStackRecursionLevel;
            m_sFunctionImpName = pNode->m_pLeft->m_pLeft->m_sName;
            int nIdentifier = GetIdentifierByName(m_sFunctionImpName);
            if (nIdentifier < 0)
                return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
            m_pIdentifierList[nIdentifier].m_nCodeOffset = m_nBinaryCodeOffset;
            m_pIdentifierList[nIdentifier].m_nCodeEnd = -1;
            m_pIdentifierList[nIdentifier].m_nOutputStart = -1;
            m_pIdentifierList[nIdentifier].m_nOutputEnd = -1;
            if (m_bCompileSymbolicOutput == 0)
            {
                CExoString sLabel;
                sLabel.Format(const_cast<char*>("FE_%s"), m_sFunctionImpName.CStr());
                AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
            }
            else
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation,
                        "FE_%s:\n", m_sFunctionImpName.CStr());
                m_nCompiledCodeLocation += m_sFunctionImpName.GetLength() + 5;
            }
        }
    }

    if (pNode->m_nType == NODE_GLOBAL_VARIABLES)
    {
        m_bInFunctionImplementation = 0;
        if (pNode->m_pRight != 0)
            m_bInFunctionImplementation = 1;
        if (m_bInFunctionImplementation == 1)
        {
            ++m_nVarStackRecursionLevel;
            if (m_bGlobalVariableDefinition != 0)
                return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
            m_bGlobalVariableDefinition = 1;
            m_pIdentifierList[m_nIdentifierCount].m_sName = "#globals";
            m_pIdentifierList[m_nIdentifierCount].m_nNameLength = 8;
            m_pIdentifierList[m_nIdentifierCount].m_nCodeOffset = m_nBinaryCodeOffset;
            m_pIdentifierList[m_nIdentifierCount].m_nOutputStart = -1;
            m_pIdentifierList[m_nIdentifierCount].m_nOutputEnd = -1;
            if (m_bCompileSymbolicOutput == 0)
            {
                CExoString sLabel;
                sLabel.Format(const_cast<char*>("FE_#globals"));
                AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
            }
            else
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation,
                        "FE_#globals:\n");
                m_nCompiledCodeLocation += 13;
            }
        }
    }

    if (pNode->m_nType == NODE_CASE)
    {
        int nValue;
        if (pNode->m_pLeft == 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_CASE_PARAMETER_NOT_A_CONSTANT_INTEGER, pNode);
        if (pNode->m_pLeft->m_nType == NODE_NEGATE)
        {
            if (pNode->m_pLeft->m_pLeft == 0 || pNode->m_pLeft->m_pLeft->m_nType != NODE_CONSTANT_INTEGER)
                return OutputWalkTreeError(-SCRIPT_ERROR_CASE_PARAMETER_NOT_A_CONSTANT_INTEGER, pNode);
            nValue = -pNode->m_pLeft->m_pLeft->m_nValue;
        }
        else if (pNode->m_pLeft->m_nType == NODE_CONSTANT_INTEGER)
            nValue = pNode->m_pLeft->m_nValue;
        else
            return OutputWalkTreeError(-SCRIPT_ERROR_CASE_PARAMETER_NOT_A_CONSTANT_INTEGER, pNode);
        if (m_bCompileSymbolicOutput == 0)
        {
            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_SC_%08x_%08x"), nValue, m_nSwitchIdentifier);
            AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
        }
        else
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation,
                    "_SC_%08x_%08x:\n", nValue, m_nSwitchIdentifier);
            m_nCompiledCodeLocation += 23;
        }
        if (m_nSwitchStackDepth + 1 != m_nStackCurrentDepth)
            return OutputWalkTreeError(-SCRIPT_ERROR_SKIPPING_DECLARATION_VIA_CASE_STATEMENT_DISALLOWED, pNode);
        return 1;
    }

    if (pNode->m_nType == NODE_STRUCTURE_DEFINITION)
    {
        if (m_nStructureDefinition != 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
        m_nStructureDefinition = 1;
        return 0;
    }

    if (pNode->m_nType == NODE_ACTION_PARAMETER)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_STORE_STATE;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_STORE_STATE_RESUME_OFFSET;
            int nState = m_nGlobalVariableSize;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nState >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nState >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nState >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nState);
            int nStackSize = m_nStackCurrentDepth * 4 - m_nGlobalVariableSize;
            m_pCompiledCode[m_nCompiledCodeLocation + 6] = static_cast<char>(nStackSize >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 7] = static_cast<char>(nStackSize >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 8] = static_cast<char>(nStackSize >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 9] = static_cast<char>(nStackSize);
            m_nCompiledCodeLocation += 10;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "STORE_STATE %08x %08x %08x\n", NCS_STORE_STATE_RESUME_OFFSET, m_nGlobalVariableSize, m_nStackCurrentDepth * 4 - m_nGlobalVariableSize);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 39;
        }
        m_nBinaryCodeOffset += 10;

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            pNode->m_nValue = m_nCompiledCodeLocation;
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "JMP _X%08x\n", m_nCompiledCodeLocation);
            pNode->m_nValue = m_nCompiledCodeLocation;
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 15;
        }
        m_nBinaryCodeOffset += 6;
        return 0;
    }

    if (pNode->m_nType == NODE_ACTION)
    {
        if (pNode->m_pRight != 0)
        {
            for (int i = 0; i < m_nIdentifierCount; i++)
            {
                if (m_pIdentifierList[i].m_sName == pNode->m_pRight->m_sName)
                {
                    pNode->m_pRight->m_nValue = i;
                    if (i >= m_nIdentifierBase)
                    {
                        pNode->m_nValue = 1;
                        int nReturnType;
                        CExoString sStructureName = "";
                        if (m_pIdentifierList[i].m_nReturnType != TOKEN_VOID_IDENTIFIER)
                        {
                            if (m_pIdentifierList[i].m_nReturnType == TOKEN_INTEGER_IDENTIFIER)
                                nReturnType = KEYWORD_INT;
                            else if (m_pIdentifierList[i].m_nReturnType == TOKEN_FLOAT_IDENTIFIER)
                                nReturnType = KEYWORD_FLOAT;
                            else if (m_pIdentifierList[i].m_nReturnType == TOKEN_STRING_IDENTIFIER)
                                nReturnType = KEYWORD_STRING;
                            else if (m_pIdentifierList[i].m_nReturnType == TOKEN_OBJECT_IDENTIFIER)
                                nReturnType = KEYWORD_OBJECT;
                            else if (m_pIdentifierList[i].m_nReturnType == TOKEN_STRUCTURE_IDENTIFIER)
                            {
                                nReturnType = KEYWORD_STRUCT;
                                sStructureName = m_pIdentifierList[i].m_sReturnStructureName;
                            }
                            else if (m_pIdentifierList[i].m_nReturnType >= TOKEN_ENGINE_STRUCTURE0_IDENTIFIER &&
                                     m_pIdentifierList[i].m_nReturnType <= TOKEN_ENGINE_STRUCTURE9_IDENTIFIER)
                                nReturnType = KEYWORD_ENGINE_STRUCTURE0 +
                                              (m_pIdentifierList[i].m_nReturnType - TOKEN_ENGINE_STRUCTURE0_IDENTIFIER);
                            else
                                return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
                            AddVariableToStack(nReturnType, sStructureName, 1);
                        }
                    }
                    else
                    {
                        pNode->m_nValue = 0;
                    }

                    // In the member-access chain each node's left child is the next `.field`, so the chain's
                    // length is the operand's nesting depth.
                    int nParameters = 0;
                    for (CScriptParseTreeNode* pWalk = pNode->m_pLeft; pWalk != 0; pWalk = pWalk->m_pLeft)
                        ++nParameters;
                    int nIdentifier = pNode->m_pRight->m_nValue;
                    if ((nParameters > m_pIdentifierList[nIdentifier].m_nParameterCount) |
                        (nParameters < m_pIdentifierList[nIdentifier].m_nNonOptionalParameterCount))
                        return OutputWalkTreeError(-SCRIPT_ERROR_DECLARATION_DOES_NOT_MATCH_PARAMETERS, pNode);
                    if (nParameters != m_pIdentifierList[nIdentifier].m_nParameterCount)
                    {
                        for (int j = m_pIdentifierList[nIdentifier].m_nParameterCount - 1; j >= nParameters; j--)
                        {
                            if (m_pIdentifierList[nIdentifier].m_pOptionalParameterFlags[j] != 1)
                                return OutputWalkTreeError(-SCRIPT_ERROR_DECLARATION_DOES_NOT_MATCH_PARAMETERS, pNode);
                            if (m_pIdentifierList[nIdentifier].m_pParameterTypes[j] != KEYWORD_INT &&
                                m_pIdentifierList[nIdentifier].m_pParameterTypes[j] != KEYWORD_OBJECT &&
                                m_pIdentifierList[nIdentifier].m_pParameterTypes[j] != KEYWORD_STRING &&
                                m_pIdentifierList[nIdentifier].m_pParameterTypes[j] != KEYWORD_FLOAT &&
                                (m_pIdentifierList[nIdentifier].m_pParameterTypes[j] != KEYWORD_STRUCT ||
                                 m_pIdentifierList[nIdentifier].m_pParameterStructureNames[j] != "vector"))
                                return OutputWalkTreeError(-SCRIPT_ERROR_TYPE_DOES_NOT_HAVE_AN_OPTIONAL_PARAMETER, pNode);

                            if (m_pIdentifierList[nIdentifier].m_pParameterTypes[j] == KEYWORD_INT)
                            {
                                int nValue = m_pIdentifierList[nIdentifier].m_pOptionalParameterIntegerData[j];
                                if (m_bCompileSymbolicOutput == 0)
                                {
                                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
                                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER;
                                    m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nValue >> 24);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nValue >> 16);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nValue >> 8);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nValue);
                                    m_nCompiledCodeLocation += 6;
                                }
                                else
                                {
                                    PrintBinaryAddress();
                                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                            "CONSTI %08x\n", nValue);
                                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 16;
                                }
                                m_nBinaryCodeOffset += 6;
                                m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_INTEGER;
                                ++m_nStackCurrentDepth;
                            }
                            if (m_pIdentifierList[nIdentifier].m_pParameterTypes[j] == KEYWORD_FLOAT)
                            {
                                float fValue = m_pIdentifierList[nIdentifier].m_pOptionalParameterFloatData[j];
                                if (m_bCompileSymbolicOutput == 0)
                                {
                                    int nBits;
                                    __builtin_memcpy(&nBits, &fValue, sizeof(nBits));
                                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
                                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT;
                                    m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nBits >> 24);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nBits >> 16);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nBits >> 8);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nBits);
                                    m_nCompiledCodeLocation += 6;
                                }
                                else
                                {
                                    PrintBinaryAddress();
                                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                            "CONSTF %19.9f\n", fValue);
                                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 27;
                                }
                                m_nBinaryCodeOffset += 6;
                                m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_FLOAT;
                                ++m_nStackCurrentDepth;
                            }
                            if (m_pIdentifierList[nIdentifier].m_pParameterTypes[j] == KEYWORD_STRUCT)
                            {
                                if (m_pIdentifierList[nIdentifier].m_pParameterStructureNames[j] == "vector")
                                {
                                    for (int k = 0; k < 3; k++)
                                    {
                                        float fValue = m_pIdentifierList[nIdentifier].m_pOptionalParameterVectorData[j * 3 + k];
                                        if (m_bCompileSymbolicOutput == 0)
                                        {
                                            int nBits;
                                            __builtin_memcpy(&nBits, &fValue, sizeof(nBits));
                                            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
                                            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT;
                                            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nBits >> 24);
                                            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nBits >> 16);
                                            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nBits >> 8);
                                            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nBits);
                                            m_nCompiledCodeLocation += 6;
                                        }
                                        else
                                        {
                                            PrintBinaryAddress();
                                            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                                    "CONSTF %19.9f\n", fValue);
                                            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 27;
                                        }
                                        m_nBinaryCodeOffset += 6;
                                        m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_FLOAT;
                                        ++m_nStackCurrentDepth;
                                    }
                                }
                            }
                            if (m_pIdentifierList[nIdentifier].m_pParameterTypes[j] == KEYWORD_STRING)
                            {
                                CExoString sValue = m_pIdentifierList[nIdentifier].m_pOptionalParameterStringData[j];
                                int nLength = sValue.GetLength();
                                if (m_bCompileSymbolicOutput == 0)
                                {
                                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
                                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STRING;
                                    m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nLength >> 8);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nLength);
                                    for (int k = 0; k < nLength; k++)
                                        m_pCompiledCode[m_nCompiledCodeLocation + 4 + k] = sValue.CStr()[k];
                                    m_nCompiledCodeLocation += nLength + 4;
                                }
                                else
                                {
                                    PrintBinaryAddress();
                                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                            "CONSTS %04x %s\n", nLength, sValue.CStr());
                                    m_nCompiledCodeLocation += nLength + SYMBOLIC_ADDRESS_WIDTH + 13;
                                }
                                m_nBinaryCodeOffset += nLength + 4;
                                m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_STRING;
                                ++m_nStackCurrentDepth;
                            }
                            if (m_pIdentifierList[nIdentifier].m_pParameterTypes[j] == KEYWORD_OBJECT)
                            {
                                unsigned long long nObject = m_pIdentifierList[nIdentifier].m_pOptionalParameterObjectData[j];
                                if (m_bCompileSymbolicOutput == 0)
                                {
                                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
                                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_OBJECT;
                                    m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(static_cast<unsigned int>(nObject) >> 24);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(static_cast<unsigned int>(nObject) >> 16);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(static_cast<unsigned int>(nObject) >> 8);
                                    m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nObject);
                                    m_nCompiledCodeLocation += 6;
                                }
                                else
                                {
                                    PrintBinaryAddress();
#ifdef K2_FIX_ENGINE_BUGS
                                    const unsigned int nPrinted = static_cast<unsigned int>(nObject);
#else
                                    const unsigned long long nPrinted = nObject;  // sic: a 64-bit id for %x
#endif
#if KOTOR1
                                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                            "CONSTO %081x\n", nPrinted);
#else
                                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                            "CONSTO %08x\n", nPrinted);
#endif
                                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 16;
                                }
                                m_nBinaryCodeOffset += 6;
                                m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_OBJECT;
                                ++m_nStackCurrentDepth;
                            }
                        }
                    }
                    return 0;
                }
            }
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_WHILE_BLOCK)
    {
        pNode->m_nSavedEnclosingState = m_nLoopIdentifier;
        m_nLoopIdentifier = m_nCompiledCodeLocation;
        pNode->m_nValue = m_nCompiledCodeLocation;
        if (m_bCompileSymbolicOutput != 0)
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation,
                    "_W1_%08x:\n", m_nCompiledCodeLocation);
            m_nCompiledCodeLocation += 14;
        }
    }

    if (pNode->m_nType == NODE_SWITCH_BLOCK)
    {
        ++m_nSwitchLevel;
        pNode->m_nCodeStart = m_nSwitchIdentifier;
        pNode->m_nSavedEnclosingState = m_nSwitchStackDepth;
        m_nSwitchIdentifier = m_nCompiledCodeLocation;
        m_nSwitchStackDepth = m_nStackCurrentDepth;
    }

    if (pNode->m_nType == NODE_DOWHILE_BLOCK)
    {
        pNode->m_nSavedEnclosingState = m_nLoopIdentifier;
        m_nLoopIdentifier = m_nCompiledCodeLocation;
        pNode->m_nValue = m_nCompiledCodeLocation;
        if (m_bCompileSymbolicOutput != 0)
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation,
                    "_DW1_%08x:\n", m_nCompiledCodeLocation);
            m_nCompiledCodeLocation += 15;
        }
    }

    if (pNode->m_nType == NODE_IF_CHOICE)
    {
        pNode->m_nValue = m_nCompiledCodeLocation;
        if (m_aStackTypes[m_nStackCurrentDepth - 1] != NCS_TYPE_INTEGER)
            return OutputWalkTreeError(-SCRIPT_ERROR_INTEGER_NOT_AT_TOP_OF_STACK, pNode);
        --m_nStackCurrentDepth;
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JZ;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "JZ _I1_%08x\n", pNode->m_nValue);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 16;
        }
        m_nBinaryCodeOffset += 6;
    }

    if (pNode->m_nType == NODE_CONDITIONAL_CHOICE)
    {
        pNode->m_nValue = m_nCompiledCodeLocation;
        if (m_aStackTypes[m_nStackCurrentDepth - 1] != NCS_TYPE_INTEGER)
            return OutputWalkTreeError(-SCRIPT_ERROR_INTEGER_NOT_AT_TOP_OF_STACK, pNode);
        --m_nStackCurrentDepth;
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JZ;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "JZ _CH1_%08x\n", pNode->m_nValue);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 17;
        }
        m_nBinaryCodeOffset += 6;
    }

    if (pNode->m_nType == NODE_PRE_INCREMENT || pNode->m_nType == NODE_PRE_DECREMENT)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            if (pNode->m_nType == NODE_PRE_INCREMENT)
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_INCISP;
            else
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_DECISP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = 0;
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = 0;
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = 0;
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = 0;
            pNode->m_nCodeStart = m_nCompiledCodeLocation;
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            if (pNode->m_nType == NODE_PRE_INCREMENT)
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "INCISP %08x\n", 0);
            else
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "DECISP %08x\n", 0);
            pNode->m_nCodeStart = m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH;
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 16;
        }
        m_nBinaryCodeOffset += 6;
    }
    return 0;
}

// Files the same entry type as AddSymbolToQueryList, its label-list twin, in the list ResolveLabels
// reads.
int CScriptCompilerInternal::AddSymbolToLabelList(const CExoString& sLabel, int nLocation)
{
    if (m_nSymbolLabelListCapacity == m_nSymbolLabelListCount)
    {
        m_nSymbolLabelListCapacity = m_nSymbolLabelListCapacity + SYMBOL_LIST_GROWTH;
        K2_ASSUME(m_nSymbolLabelListCount < m_nSymbolLabelListCapacity);   // the old capacity was the count
        CScriptCompilerSymbolTableEntry* pNewEntries =
            new CScriptCompilerSymbolTableEntry[m_nSymbolLabelListCapacity];

        if (m_pSymbolLabelList != 0)
        {
            for (int i = 0; i < m_nSymbolLabelListCount; i++)
            {
                pNewEntries[i].m_sLabel = m_pSymbolLabelList[i].m_sLabel;
                pNewEntries[i].m_nCodeLocation = m_pSymbolLabelList[i].m_nCodeLocation;
            }
            delete[] m_pSymbolLabelList;
        }
        m_pSymbolLabelList = pNewEntries;
    }

    K2_ASSUME(m_nSymbolLabelListCount < m_nSymbolLabelListCapacity);   // the count only grows by one, after the capacity passes it
    m_pSymbolLabelList[m_nSymbolLabelListCount].m_sLabel = sLabel;
    m_pSymbolLabelList[m_nSymbolLabelListCount].m_nCodeLocation = nLocation;
    m_nSymbolLabelListCount++;

    return 0;
}

// Middle leg of the WalkParseTree visitor trio, run after the left subtree: emits the NWScript
// instruction for an operator node, either as real bytes or as its printable listing when
// m_bCompileSymbolicOutput is set.
int CScriptCompilerInternal::InVisitGenerateCode(CScriptParseTreeNode* pNode)
{
    int i;
    switch (pNode->m_nType)
    {
    case NODE_STRUCTURE_DEFINITION:
        if (m_nStructureDefinition != 1)
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
        m_nStructureDefinition = 2;
        if (pNode->m_pLeft == 0 || pNode->m_pLeft->m_nType != NODE_TYPE_STRUCT)
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
        for (i = 0; i < m_nStructureCount; i++)
        {
            if (pNode->m_pLeft->m_sName == m_pStructureList[i].m_sName)
                return OutputWalkTreeError(-SCRIPT_ERROR_STRUCTURE_REDEFINED, pNode);
        }
        m_pStructureList[m_nStructureCount].m_sName = pNode->m_pLeft->m_sName;
        m_pStructureList[m_nStructureCount].m_nSize = 0;
        m_pStructureList[m_nStructureCount].m_nFirstField = m_nFieldCount;
        m_pStructureList[m_nStructureCount].m_nLastField = -1;
        m_nStructureDefinitionFieldStart = m_nFieldCount;
        return 0;

    case NODE_ASSIGNMENT:
        if (pNode->m_pRight != 0 && pNode->m_pLeft != 0 &&
            (pNode->m_pRight->m_nType == NODE_STRUCTURE_PART || pNode->m_pRight->m_nType == NODE_VARIABLE))
        {
            m_bAssignmentToVariable = 1;
            return 0;
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_INVALID_PARAMETERS_FOR_ASSIGNMENT, pNode);

    case NODE_WHILE_BLOCK:
        pNode->m_nCodeStart = m_nCompiledCodeLocation;
        if (m_aStackTypes[m_nStackCurrentDepth - 1] != NCS_TYPE_INTEGER)
            return OutputWalkTreeError(-SCRIPT_ERROR_INTEGER_NOT_AT_TOP_OF_STACK, pNode);
        m_nStackCurrentDepth--;
        if (m_bCompileSymbolicOutput != 0)
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JZ _W2_%08x\n",
                    pNode->m_nValue);
            m_nCompiledCodeLocation += 29;
        }
        else
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JZ;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 6;
        }
        m_nBinaryCodeOffset += 6;
        break;

    case NODE_SWITCH_BLOCK:
        return GenerateCodeForSwitchLabels(pNode);

    case NODE_STATEMENT:
        if (pNode->m_pLeft != 0)
        {
            if (pNode->m_pLeft->m_nType == NODE_DECLARATION)
                return 0;
            if (pNode->m_pLeft->m_nType == NODE_STATEMENT_LIST)
            {
                CScriptParseTreeNode* pMid = pNode->m_pLeft->m_pLeft;
                if (pMid != 0 && pMid->m_nType == NODE_STATEMENT)
                {
                    CScriptParseTreeNode* pLeaf = pMid->m_pLeft;
                    if (pLeaf != 0 && pLeaf->m_nType == NODE_DECLARATION)
                        return 0;
                }
            }
        }
        {
            int nDelta = pNode->m_nSavedStackDepth - m_nStackCurrentDepth;
            pNode->m_nValue = nDelta * 4;
            m_nStackCurrentDepth = pNode->m_nSavedStackDepth;
            if (nDelta == 0)
                return 0;

            if (m_bCompileSymbolicOutput != 0)
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "MOVSP %08x\n",
                        pNode->m_nValue);
                m_nCompiledCodeLocation += 28;
            }
            else
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_MOVSP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] =
                    static_cast<char>(pNode->m_nValue >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] =
                    static_cast<char>(pNode->m_nValue >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] =
                    static_cast<char>(pNode->m_nValue >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] =
                    static_cast<char>(pNode->m_nValue);
                m_nCompiledCodeLocation += 6;
            }
            m_nBinaryCodeOffset += 6;
        }
        return 0;
    }

    if (pNode->m_nType == NODE_IF_CHOICE)
    {
        pNode->m_nCodeStart = m_nCompiledCodeLocation;
        if (m_bCompileSymbolicOutput != 0)
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JMP _I2_%08x\n",
                    pNode->m_nValue);
            m_nCompiledCodeLocation += 30;
            sprintf(&m_pCompiledCode[m_nCompiledCodeLocation], "_I1_%08x:\n",
                    pNode->m_nValue);
            m_nCompiledCodeLocation += 14;
        }
        else
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 6;
            // The relative branch operand is patched straight into the 6-byte instruction.
            int nDelta = m_nCompiledCodeLocation - pNode->m_nValue;
            m_pCompiledCode[pNode->m_nValue + 2] = static_cast<char>(nDelta >> 24);
            m_pCompiledCode[pNode->m_nValue + 3] = static_cast<char>(nDelta >> 16);
            m_pCompiledCode[pNode->m_nValue + 4] = static_cast<char>(nDelta >> 8);
            m_pCompiledCode[pNode->m_nValue + 5] = static_cast<char>(nDelta);
        }
        m_nBinaryCodeOffset += 6;
    }

    if (pNode->m_nType == NODE_CONDITIONAL_CHOICE)
    {
        pNode->m_nCodeStart = m_nCompiledCodeLocation;
        if (m_bCompileSymbolicOutput != 0)
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JMP _CH2_%08x\n",
                    pNode->m_nValue);
            m_nCompiledCodeLocation += 31;
            sprintf(&m_pCompiledCode[m_nCompiledCodeLocation], "_CH1_%08x:\n",
                    pNode->m_nValue);
            m_nCompiledCodeLocation += 15;
        }
        else
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 6;
            int nDelta = m_nCompiledCodeLocation - pNode->m_nValue;
            m_pCompiledCode[pNode->m_nValue + 2] = static_cast<char>(nDelta >> 24);
            m_pCompiledCode[pNode->m_nValue + 3] = static_cast<char>(nDelta >> 16);
            m_pCompiledCode[pNode->m_nValue + 4] = static_cast<char>(nDelta >> 8);
            m_pCompiledCode[pNode->m_nValue + 5] = static_cast<char>(nDelta);
        }
        m_nBinaryCodeOffset += 6;

        // A structure-typed operand discards its whole expanded field run off the type stack.
        int nStructSize;
        if (pNode->m_nResultType == KEYWORD_STRUCT)
        {
            nStructSize = GetStructureSize(pNode->m_sResultStructureName);
        }
        else
        {
            nStructSize = 4;
        }
        m_nStackCurrentDepth -= nStructSize >> 2;
    }

    if (pNode->m_nType == NODE_FUNCTION)
    {
        if (m_bInFunctionImplementation == 1)
        {
            pNode->m_nSavedStackDepth = m_nStackCurrentDepth;
            m_nFunctionImpAbortStackPointer = m_nStackCurrentDepth;
        }
        return 0;
    }
    else if (pNode->m_nType == NODE_LOGICAL_AND)
    {
        if (pNode->m_pLeft == 0)
            return 0;

        if (m_bCompileSymbolicOutput != 0)
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "CPTOPSP %08x,%04x\n",
                    -4, 4);
            m_nCompiledCodeLocation += 35;
        }
        else
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPTOPSP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STACK_OPERATION;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(-4 >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(-4 >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(-4 >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(-4);
            m_pCompiledCode[m_nCompiledCodeLocation + 6] = 0;
            m_pCompiledCode[m_nCompiledCodeLocation + 7] = 4;
            m_nCompiledCodeLocation += 8;
        }
        m_nBinaryCodeOffset += 8;

        {
            CExoString sUnused("");
            m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_INTEGER;
            m_nStackCurrentDepth++;
        }

        pNode->m_nValue = m_nCompiledCodeLocation;
        if (m_aStackTypes[m_nStackCurrentDepth - 1] != NCS_TYPE_INTEGER)
            return OutputWalkTreeError(-SCRIPT_ERROR_INTEGER_NOT_AT_TOP_OF_STACK, pNode);
        m_nStackCurrentDepth--;

        if (m_bCompileSymbolicOutput != 0)
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JZ _ILA_%08x\n",
                    pNode->m_nValue);
            m_nCompiledCodeLocation += 30;
        }
        else
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JZ;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 6;
        }
        m_nBinaryCodeOffset += 6;
    }

    if (pNode->m_nType == NODE_LOGICAL_OR)
    {
        if (pNode->m_pLeft == 0)
            return 0;

        if (m_bCompileSymbolicOutput != 0)
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "CPTOPSP %08x,%04x\n",
                    -4, 4);
            m_nCompiledCodeLocation += 35;
        }
        else
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPTOPSP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STACK_OPERATION;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(-4 >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(-4 >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(-4 >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(-4);
            m_pCompiledCode[m_nCompiledCodeLocation + 6] = 0;
            m_pCompiledCode[m_nCompiledCodeLocation + 7] = 4;
            m_nCompiledCodeLocation += 8;
        }
        m_nBinaryCodeOffset += 8;

        {
            CExoString sUnused("");
            m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_INTEGER;
            m_nStackCurrentDepth++;
        }

        if (m_aStackTypes[m_nStackCurrentDepth - 1] != NCS_TYPE_INTEGER)
            return OutputWalkTreeError(-SCRIPT_ERROR_INTEGER_NOT_AT_TOP_OF_STACK, pNode);
        m_nStackCurrentDepth--;

        if (m_bCompileSymbolicOutput != 0)
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JZ _ILO1_%08x\n",
                    m_nCompiledCodeLocation + 66);
            m_nCompiledCodeLocation += 31;
        }
        else
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JZ;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = 0;
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = 0;
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = 0;
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = 20;
            m_nCompiledCodeLocation += 6;
        }
        m_nBinaryCodeOffset += 6;

        if (m_bCompileSymbolicOutput != 0)
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "CPTOPSP %08x,%04x\n",
                    -4, 4);
            m_nCompiledCodeLocation += 35;
        }
        else
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPTOPSP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STACK_OPERATION;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(-4 >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(-4 >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(-4 >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(-4);
            m_pCompiledCode[m_nCompiledCodeLocation + 6] = 0;
            m_pCompiledCode[m_nCompiledCodeLocation + 7] = 4;
            m_nCompiledCodeLocation += 8;
        }
        m_nBinaryCodeOffset += 8;

        pNode->m_nValue = m_nCompiledCodeLocation;

        if (m_bCompileSymbolicOutput != 0)
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JMP _ILO2_%08x\n",
                    pNode->m_nValue);
            m_nCompiledCodeLocation += 32;
            sprintf(&m_pCompiledCode[m_nCompiledCodeLocation], "_ILO1_%08x:\n",
                    pNode->m_nValue);
            m_nCompiledCodeLocation += 16;
        }
        else
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JZ;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 6;
        }
        m_nBinaryCodeOffset += 6;
    }

    if (pNode->m_nType == NODE_STRUCTURE_PART)
    {
        m_bInStructurePart = 1;
        return 0;
    }

    if (pNode->m_nType == NODE_DOWHILE_BLOCK)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_CN_%08x"), static_cast<int>(m_nLoopIdentifier));
            AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
        }
        else
        {
            sprintf(&m_pCompiledCode[m_nCompiledCodeLocation], "_CN_%08x:\n",
                    static_cast<int>(m_nLoopIdentifier));
            m_nCompiledCodeLocation += 14;
        }
    }

    return 0;
}

// Linear search of the built-in type table by name.
int CScriptCompilerInternal::GetStructureSize(const CExoString& sName)
{
    int64_t i;
    for (i = 0; i < m_nStructureCount; i++) {
        if (sName == m_pStructureList[i].m_sName)
            return m_pStructureList[i].m_nSize;
    }
    return 0;
}

// Last leg of the WalkParseTree visitor trio, run after both subtrees: the operators that need
// their operands' types -- arithmetic, comparison, equality, shifts, conversions -- and the
// statement tails, one node type at a time.
int CScriptCompilerInternal::PostVisitGenerateCode(CScriptParseTreeNode* pNode)
{
    int i;

    if (pNode->m_nType == NODE_ASSIGNMENT)
    {
        if (pNode->m_pRight != 0 && pNode->m_pLeft != 0 &&
            pNode->m_pRight->m_nResultType == pNode->m_pLeft->m_nResultType &&
            !(pNode->m_pRight->m_nResultType != KEYWORD_STRUCT &&
              pNode->m_pRight->m_sResultStructureName != pNode->m_pLeft->m_sResultStructureName))
        {
            pNode->m_nResultType = pNode->m_pRight->m_nResultType;
            if (pNode->m_nResultType == KEYWORD_STRUCT)
                pNode->m_sResultStructureName = pNode->m_pLeft->m_sResultStructureName;

            int nStackElementsDown = pNode->m_pRight->m_nValue - (m_nStackCurrentDepth * 4);
            int nSize = 4;
            if (pNode->m_nResultType == KEYWORD_STRUCT)
                nSize = GetStructureSize(pNode->m_sResultStructureName);

            int bOperateOnStackPointer = 1;
            if (pNode->m_pRight->m_nValue < m_nGlobalVariableSize && m_bGlobalVariableDefinition == 0)
            {
                bOperateOnStackPointer = 0;
                nStackElementsDown = pNode->m_pRight->m_nValue - m_nGlobalVariableSize;
            }

            if (m_bCompileSymbolicOutput == 0)
            {
                if (bOperateOnStackPointer == 1)
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPDOWNSP;
                else
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPDOWNBP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STACK_OPERATION;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nStackElementsDown >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nStackElementsDown >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStackElementsDown >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStackElementsDown);
                m_pCompiledCode[m_nCompiledCodeLocation + 6] = static_cast<char>(nSize >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 7] = static_cast<char>(nSize);
                m_nCompiledCodeLocation += 8;
            }
            else
            {
                PrintBinaryAddress();
                if (bOperateOnStackPointer == 1)
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                            "CPDOWNSP %08x,%04x\n", nStackElementsDown, nSize);
                else
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                            "CPDOWNBP %08x,%04x\n", nStackElementsDown, nSize);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 23;
            }
            m_nBinaryCodeOffset += 8;

            m_bAssignmentToVariable = 0;
            return 0;
        }

        return OutputWalkTreeError(-SCRIPT_ERROR_MISMATCHED_TYPES, pNode);
    }

    if (pNode->m_nType == NODE_TYPE_VOID)
        return 0;

    if (pNode->m_nType == NODE_TYPE_INT)
    {
        m_nVarStackVariableType = KEYWORD_INT;
        return 0;
    }

    if (pNode->m_nType == NODE_TYPE_FLOAT)
    {
        m_nVarStackVariableType = KEYWORD_FLOAT;
        return 0;
    }

    if (pNode->m_nType == NODE_TYPE_STRING)
    {
        m_nVarStackVariableType = KEYWORD_STRING;
        return 0;
    }

    if (pNode->m_nType == NODE_TYPE_OBJECT)
    {
        m_nVarStackVariableType = KEYWORD_OBJECT;
        return 0;
    }

    if (pNode->m_nType >= NODE_TYPE_ENGINE_STRUCTURE0 &&
        pNode->m_nType <= NODE_TYPE_ENGINE_STRUCTURE9)
    {
        m_nVarStackVariableType = KEYWORD_ENGINE_STRUCTURE0 +
                                  (pNode->m_nType - NODE_TYPE_ENGINE_STRUCTURE0);
        return 0;
    }

    if (pNode->m_nType == NODE_TYPE_STRUCT)
    {
        if (m_nStructureDefinition != 1)
        {
            m_nVarStackVariableType = KEYWORD_STRUCT;
            m_sVarStackVariableTypeName = pNode->m_sName;
        }
        return 0;
    }

    if (pNode->m_nType == NODE_VARIABLE)
    {
        if (m_nVarStackVariableType != DECLARATION_TYPE_NONE)
        {
            if (m_nStructureDefinition == 0)
            {
                for (i = m_nVarStackTop; i >= 0; --i)
                {
                    if (m_pVarStackList[i].m_sName == pNode->m_sName &&
                        m_pVarStackList[i].m_nRecursionLevel == m_nVarStackRecursionLevel)
                        return OutputWalkTreeError(-SCRIPT_ERROR_VARIABLE_ALREADY_USED_WITHIN_SCOPE, pNode);
                }

                ++m_nVarStackTop;
                if (m_bGlobalVariableDefinition != 0)
                {
                    ++m_nGlobalVariableCount;
                    if (m_nVarStackVariableType == KEYWORD_STRUCT)
                        m_nGlobalVariableSize += GetStructureSize(m_sVarStackVariableTypeName);
                    else
                        m_nGlobalVariableSize += 4;
                }

                m_pVarStackList[m_nVarStackTop].m_sName = pNode->m_sName;
                m_pVarStackList[m_nVarStackTop].m_nType = m_nVarStackVariableType;
                if (m_nVarStackVariableType == KEYWORD_STRUCT)
                {
                    m_pVarStackList[m_nVarStackTop].m_sStructureName = m_sVarStackVariableTypeName;

                    int bFoundStructure = 0;
                    for (i = 0; i < m_nStructureCount; ++i)
                    {
                        if (m_sVarStackVariableTypeName == m_pStructureList[i].m_sName)
                            bFoundStructure = 1;
                    }
                    if (bFoundStructure == 0)
                        return OutputWalkTreeError(-SCRIPT_ERROR_UNDEFINED_STRUCTURE, pNode);
                }
                else
                    m_sVarStackVariableTypeName = "";

                m_pVarStackList[m_nVarStackTop].m_nRecursionLevel = m_nVarStackRecursionLevel;
                m_pVarStackList[m_nVarStackTop].m_nRunTimeLocation = m_nStackCurrentDepth * 4;

                AddVariableToStack(m_nVarStackVariableType, m_sVarStackVariableTypeName, 1);
            }
            else
            {
                for (i = m_nStructureDefinitionFieldStart; i < m_nFieldCount; ++i)
                {
                    if (m_pStructureFieldList[i].m_sName == pNode->m_sName)
                        return OutputWalkTreeError(-SCRIPT_ERROR_VARIABLE_USED_TWICE_IN_SAME_STRUCTURE, pNode);
                }

                m_pStructureFieldList[m_nFieldCount].m_nType = static_cast<unsigned char>(m_nVarStackVariableType);
                if (m_nVarStackVariableType == KEYWORD_STRUCT)
                    m_pStructureFieldList[m_nFieldCount].m_sStructureName = m_sVarStackVariableTypeName;
                m_pStructureFieldList[m_nFieldCount].m_sName = pNode->m_sName;
                m_pStructureFieldList[m_nFieldCount].m_nOffset = 0;
                ++m_nFieldCount;
            }
        }
        else
        {
            if (m_bInStructurePart == 1)
                return 0;

            for (i = m_nVarStackTop; i >= 0; --i)
            {
                if (m_pVarStackList[i].m_sName == pNode->m_sName)
                {
                    pNode->m_sName = "";

                    pNode->m_nResultType = m_pVarStackList[i].m_nType;
                    if (pNode->m_nResultType == KEYWORD_STRUCT)
                        pNode->m_sResultStructureName = m_pVarStackList[i].m_sStructureName;
                    else
                        pNode->m_sResultStructureName = "";

                    pNode->m_nValue = m_pVarStackList[i].m_nRunTimeLocation;

                    if (m_bAssignmentToVariable == 0)
                    {
                        int nStackElementsDown = pNode->m_nValue - (m_nStackCurrentDepth * 4);
                        int nSize = 4;
                        if (pNode->m_nResultType == KEYWORD_STRUCT)
                            nSize = GetStructureSize(pNode->m_sResultStructureName);

                        int bOperateOnStackPointer = 1;
                        if (pNode->m_nValue < m_nGlobalVariableSize && m_bGlobalVariableDefinition == 0)
                        {
                            bOperateOnStackPointer = 0;
                            nStackElementsDown = pNode->m_nValue - m_nGlobalVariableSize;
                        }

                        if (m_bCompileSymbolicOutput == 0)
                        {
                            if (bOperateOnStackPointer == 1)
                                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPTOPSP;
                            else
                                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPTOPBP;
                            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STACK_OPERATION;
                            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nStackElementsDown >> 24);
                            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nStackElementsDown >> 16);
                            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStackElementsDown >> 8);
                            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStackElementsDown);
                            m_pCompiledCode[m_nCompiledCodeLocation + 6] = static_cast<char>(nSize >> 8);
                            m_pCompiledCode[m_nCompiledCodeLocation + 7] = static_cast<char>(nSize);
                            m_nCompiledCodeLocation += 8;
                        }
                        else
                        {
                            PrintBinaryAddress();
                            if (bOperateOnStackPointer == 1)
                                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                        "CPTOPSP %08x,%04x\n", nStackElementsDown, nSize);
                            else
                                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                        "CPTOPBP %08x,%04x\n", nStackElementsDown, nSize);
                            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 22;
                        }
                        m_nBinaryCodeOffset += 8;

                        AddVariableToStack(pNode->m_nResultType, pNode->m_sResultStructureName, 0);
                    }

                    return 0;
                }
            }

            return OutputWalkTreeError(-SCRIPT_ERROR_VARIABLE_DEFINED_WITHOUT_TYPE, pNode);
        }

        return 0;
    }

    if (pNode->m_nType == NODE_CONSTANT_INTEGER)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(pNode->m_nValue >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(pNode->m_nValue >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(pNode->m_nValue >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(pNode->m_nValue);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "CONSTI %08x\n", pNode->m_nValue);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 16;
        }
        m_nBinaryCodeOffset += 6;

        pNode->m_nResultType = KEYWORD_INT;
        m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_INTEGER;
        ++m_nStackCurrentDepth;
        return 0;
    }

    if (pNode->m_nType == NODE_CONSTANT_OBJECT)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_OBJECT;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(pNode->m_nValue >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(pNode->m_nValue >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(pNode->m_nValue >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(pNode->m_nValue);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "CONSTO %08x\n", pNode->m_nValue);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 16;
        }
        m_nBinaryCodeOffset += 6;

        pNode->m_nResultType = KEYWORD_OBJECT;
        m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_OBJECT;
        ++m_nStackCurrentDepth;
        return 0;
    }

    if (pNode->m_nType == NODE_CONSTANT_FLOAT)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(*reinterpret_cast<int*>(&pNode->m_fValue) >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(*reinterpret_cast<int*>(&pNode->m_fValue) >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(*reinterpret_cast<int*>(&pNode->m_fValue) >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(*reinterpret_cast<int*>(&pNode->m_fValue));
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "CONSTF %19.9f\n", pNode->m_fValue);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 27;
        }
        m_nBinaryCodeOffset += 6;

        pNode->m_nResultType = KEYWORD_FLOAT;
        m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_FLOAT;
        ++m_nStackCurrentDepth;
        return 0;
    }

    if (pNode->m_nType == NODE_CONSTANT_VECTOR)
    {
        for (i = 0; i < 3; ++i)
        {
            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(reinterpret_cast<int*>(&pNode->m_fVectorX)[i] >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(reinterpret_cast<int*>(&pNode->m_fVectorX)[i] >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(reinterpret_cast<int*>(&pNode->m_fVectorX)[i] >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(reinterpret_cast<int*>(&pNode->m_fVectorX)[i]);
                m_nCompiledCodeLocation += 6;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "CONSTF %19.9f\n", pNode->m_fValue);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 27;
            }
            m_nBinaryCodeOffset += 6;

            m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_FLOAT;
            ++m_nStackCurrentDepth;
        }

        pNode->m_nResultType = KEYWORD_STRUCT;
        pNode->m_sResultStructureName = "vector";
        return 0;
    }

    if (pNode->m_nType == NODE_CONSTANT_STRING)
    {
        int nLength = pNode->m_sName.GetLength();

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CONST;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STRING;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nLength >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nLength);
            for (i = 0; i < nLength; ++i)
                m_pCompiledCode[m_nCompiledCodeLocation + 4 + i] = pNode->m_sName.CStr()[i];
            m_nCompiledCodeLocation += nLength + 4;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "CONSTS %04x %s\n", nLength, pNode->m_sName.CStr());
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + nLength + 13;
        }
        m_nBinaryCodeOffset += nLength + 4;

        pNode->m_nResultType = KEYWORD_STRING;
        m_aStackTypes[m_nStackCurrentDepth] = NCS_TYPE_STRING;
        ++m_nStackCurrentDepth;
        return 0;
    }

    if (pNode->m_nType == NODE_DECLARATION)
    {
        m_nVarStackVariableType = DECLARATION_TYPE_NONE;
        pNode->m_nResultType = 0;
        return 0;
    }

    if (pNode->m_nType == NODE_VARIABLE_LIST ||
        pNode->m_nType == NODE_STATEMENT_LIST)
    {
        pNode->m_nResultType = 0;
        return 0;
    }

    if (pNode->m_nType == NODE_ACTION_ARG_LIST)
    {
        if (pNode->m_pRight != 0)
        {
            pNode->m_nResultType = pNode->m_pRight->m_nResultType;
            if (pNode->m_nResultType == KEYWORD_STRUCT)
                pNode->m_sResultStructureName = pNode->m_pRight->m_sResultStructureName;
        }
        return 0;
    }

    if (pNode->m_nType == NODE_ACTION_PARAMETER)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_RETN;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 2;

            int nJmpLength = m_nCompiledCodeLocation - pNode->m_nValue;
            m_pCompiledCode[pNode->m_nValue + 2] = static_cast<char>(nJmpLength >> 24);
            m_pCompiledCode[pNode->m_nValue + 3] = static_cast<char>(nJmpLength >> 16);
            m_pCompiledCode[pNode->m_nValue + 4] = static_cast<char>(nJmpLength >> 8);
            m_pCompiledCode[pNode->m_nValue + 5] = static_cast<char>(nJmpLength);
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RETN\n");
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 5;
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_X%08x:\n", pNode->m_nValue);
            m_nCompiledCodeLocation += 12;
        }
        m_nBinaryCodeOffset += 2;

        if (pNode->m_pLeft != 0)
            pNode->m_nResultType = KEYWORD_ACTION;
        return 0;
    }

    if (pNode->m_nType == NODE_ACTION_ID)
    {
        pNode->m_nValue = GetIdentifierByName(pNode->m_sName);
        if (pNode->m_nValue < 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
        return 0;
    }

    if (pNode->m_nType == NODE_ACTION)
    {
        if (pNode->m_pRight == 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);

        CScriptParseTreeNode* pArgument = pNode->m_pLeft;
        int nParameters = 0;

        while (pArgument != 0)
        {
            if (pArgument->m_nResultType != KEYWORD_INT &&
                pArgument->m_nResultType != KEYWORD_ACTION &&
                pArgument->m_nResultType != KEYWORD_OBJECT &&
                pArgument->m_nResultType != KEYWORD_STRING &&
                pArgument->m_nResultType != KEYWORD_FLOAT &&
                pArgument->m_nResultType != KEYWORD_STRUCT &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 1 &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 2 &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 3 &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 4 &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 5 &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 6 &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 7 &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 8 &&
                pArgument->m_nResultType != KEYWORD_ENGINE_STRUCTURE9)
                return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);

            m_aArgumentTypes[nParameters] = static_cast<unsigned char>(pArgument->m_nResultType);
            if (pArgument->m_nResultType == KEYWORD_STRUCT)
            {
                m_aArgumentStructureNames[nParameters] = pArgument->m_sResultStructureName;
                m_nStackCurrentDepth -= GetStructureSize(pArgument->m_sResultStructureName) >> 2;
            }
            else if (pArgument->m_nResultType != KEYWORD_ACTION)
                --m_nStackCurrentDepth;

            ++nParameters;
            pArgument = pArgument->m_pLeft;
        }

        int nIdentifier = pNode->m_pRight->m_nValue;
        int bMatch = 1;

        if (nParameters > m_pIdentifierList[nIdentifier].m_nParameterCount)
            bMatch = 0;
        if (nParameters < m_pIdentifierList[nIdentifier].m_nNonOptionalParameterCount)
            bMatch = 0;

        for (i = 0; i < nParameters; ++i)
        {
            if (m_aArgumentTypes[i] != m_pIdentifierList[nIdentifier].m_pParameterTypes[i] ||
                (m_aArgumentTypes[i] == KEYWORD_STRUCT &&
                 m_aArgumentStructureNames[i] != m_pIdentifierList[nIdentifier].m_pParameterStructureNames[i]))
                bMatch = 0;
        }

        if (bMatch != 1)
            return OutputWalkTreeError(-SCRIPT_ERROR_DECLARATION_DOES_NOT_MATCH_PARAMETERS, pNode);

        if (nParameters < m_pIdentifierList[nIdentifier].m_nParameterCount)
        {
            for (i = nParameters; i < m_pIdentifierList[nIdentifier].m_nParameterCount; ++i)
            {
                if (m_pIdentifierList[nIdentifier].m_pParameterTypes[i] == KEYWORD_STRUCT)
                {
                    m_aArgumentStructureNames[nParameters] = m_pIdentifierList[nIdentifier].m_pParameterStructureNames[i];
                    m_nStackCurrentDepth -= GetStructureSize(m_pIdentifierList[nIdentifier].m_pParameterStructureNames[i]) >> 2;
                }
                else if (m_pIdentifierList[nIdentifier].m_pParameterTypes[i] != KEYWORD_ACTION)
                    --m_nStackCurrentDepth;
            }
        }

        if (m_pIdentifierList[nIdentifier].m_nReturnType != TOKEN_VOID_IDENTIFIER)
        {
            pNode->m_sResultStructureName = "";

            if (m_pIdentifierList[nIdentifier].m_nReturnType == TOKEN_INTEGER_IDENTIFIER)
                pNode->m_nResultType = KEYWORD_INT;
            else if (m_pIdentifierList[nIdentifier].m_nReturnType == TOKEN_FLOAT_IDENTIFIER)
                pNode->m_nResultType = KEYWORD_FLOAT;
            else if (m_pIdentifierList[nIdentifier].m_nReturnType == TOKEN_OBJECT_IDENTIFIER)
                pNode->m_nResultType = KEYWORD_OBJECT;
            else if (m_pIdentifierList[nIdentifier].m_nReturnType == TOKEN_STRING_IDENTIFIER)
                pNode->m_nResultType = KEYWORD_STRING;
            else if (m_pIdentifierList[nIdentifier].m_nReturnType >= TOKEN_ENGINE_STRUCTURE0_IDENTIFIER &&
                     m_pIdentifierList[nIdentifier].m_nReturnType <= TOKEN_ENGINE_STRUCTURE9_IDENTIFIER)
                pNode->m_nResultType = KEYWORD_ENGINE_STRUCTURE0 +
                               (m_pIdentifierList[nIdentifier].m_nReturnType - TOKEN_ENGINE_STRUCTURE0_IDENTIFIER);
            else if (m_pIdentifierList[nIdentifier].m_nReturnType == TOKEN_STRUCTURE_IDENTIFIER)
            {
                pNode->m_nResultType = KEYWORD_STRUCT;
                pNode->m_sResultStructureName = m_pIdentifierList[nIdentifier].m_sReturnStructureName;
            }

            if (pNode->m_nValue == 0)
                AddVariableToStack(pNode->m_nResultType, pNode->m_sResultStructureName, 0);
        }

        if (pNode->m_nValue == 0)
        {
            int nIdentifierOrder = m_pIdentifierList[nIdentifier].m_nActionId;

            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_ACTION;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nIdentifierOrder >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nIdentifierOrder);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(m_pIdentifierList[nIdentifier].m_nParameterCount);
                m_nCompiledCodeLocation += 5;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "ACTION %04x %02x\n", nIdentifierOrder & 0xffff,
                        m_pIdentifierList[nIdentifier].m_nParameterCount & 0xffff);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 15;
            }
            m_nBinaryCodeOffset += 5;
        }
        else
        {
            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JSR;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;

                CExoString sLabel;
                sLabel.Format(const_cast<char*>("FE_%s"), m_pIdentifierList[nIdentifier].m_sName.CStr());
                AddSymbolToQueryList(sLabel, m_nCompiledCodeLocation + 2);
                m_nCompiledCodeLocation += 6;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "JSR FE_%s\n", m_pIdentifierList[nIdentifier].m_sName.CStr());
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH +
                                       m_pIdentifierList[nIdentifier].m_sName.GetLength() + 8;
            }
            m_nBinaryCodeOffset += 6;
        }

        return 0;
    }

    if (pNode->m_nType == NODE_STATEMENT)
        return 0;

    if (pNode->m_nType == NODE_COMPOUND_STATEMENT)
    {
        int nStackAtStart = m_nStackCurrentDepth;

        while (m_nVarStackTop >= 0 &&
               m_pVarStackList[m_nVarStackTop].m_nRecursionLevel == m_nVarStackRecursionLevel)
        {
            if (m_pVarStackList[m_nVarStackTop].m_nType == KEYWORD_STRUCT)
                m_nStackCurrentDepth -= GetStructureSize(m_pVarStackList[m_nVarStackTop].m_sStructureName) >> 2;
            else
                --m_nStackCurrentDepth;
            --m_nVarStackTop;
        }

        --m_nVarStackRecursionLevel;

        int nStackModifier = (m_nStackCurrentDepth - nStackAtStart) * 4;
        if (nStackModifier != 0)
        {
            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_MOVSP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nStackModifier >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nStackModifier >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStackModifier >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStackModifier);
                m_nCompiledCodeLocation += 6;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "MOVSP %08x\n", nStackModifier);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 15;
            }
            m_nBinaryCodeOffset += 6;
        }

        if (pNode->m_nSavedStackDepth != m_nStackCurrentDepth)
            return OutputWalkTreeError(-SCRIPT_ERROR_INCORRECT_VARIABLE_STATE_LEFT_ON_STACK, pNode);
        return 0;
    }

    if (pNode->m_nType == NODE_IF_CONDITION ||
        pNode->m_nType == NODE_CONDITIONAL_CONDITION ||
        pNode->m_nType == NODE_WHILE_CONDITION ||
        pNode->m_nType == NODE_DOWHILE_CONDITION ||
        pNode->m_nType == NODE_SWITCH_CONDITION)
    {
        if (pNode->m_pLeft != 0)
        {
            pNode->m_nResultType = pNode->m_pLeft->m_nResultType;
            if (pNode->m_nResultType == KEYWORD_STRUCT)
                pNode->m_sResultStructureName = pNode->m_pLeft->m_sResultStructureName;
        }

        if (pNode->m_nType == NODE_SWITCH_CONDITION &&
            m_aStackTypes[m_nStackCurrentDepth - 1] != NCS_TYPE_INTEGER)
            return OutputWalkTreeError(-SCRIPT_ERROR_SWITCH_MUST_EVALUATE_TO_AN_INTEGER, pNode);
        return 0;
    }

    if (pNode->m_nType == NODE_SWITCH_BLOCK)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_BR_%08x"), m_nSwitchIdentifier);
            AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
        }
        else
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_BR_%08x:\n", m_nSwitchIdentifier);
            m_nCompiledCodeLocation += 14;
        }

        --m_nSwitchLevel;
        m_nSwitchIdentifier = pNode->m_nCodeStart;
        m_nSwitchStackDepth = pNode->m_nSavedEnclosingState;
        return 0;
    }

    if (pNode->m_nType == NODE_WHILE_BLOCK)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;

            int nJmpLength = pNode->m_nValue - m_nCompiledCodeLocation;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nJmpLength >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nJmpLength >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nJmpLength >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nJmpLength);
            m_nCompiledCodeLocation += 6;

            nJmpLength = m_nCompiledCodeLocation - pNode->m_nCodeStart;
            m_pCompiledCode[pNode->m_nCodeStart + 2] = static_cast<char>(nJmpLength >> 24);
            m_pCompiledCode[pNode->m_nCodeStart + 3] = static_cast<char>(nJmpLength >> 16);
            m_pCompiledCode[pNode->m_nCodeStart + 4] = static_cast<char>(nJmpLength >> 8);
            m_pCompiledCode[pNode->m_nCodeStart + 5] = static_cast<char>(nJmpLength);

            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_BR_%08x"), m_nLoopIdentifier);
            AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "JMP _W1_%08x\n", pNode->m_nValue);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 17;
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_W2_%08x:\n", pNode->m_nValue);
            m_nCompiledCodeLocation += 14;
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_BR_%08x:\n", m_nLoopIdentifier);
            m_nCompiledCodeLocation += 14;
        }
        m_nBinaryCodeOffset += 6;

        pNode->m_nResultType = pNode->m_pLeft->m_nResultType;
        if (pNode->m_nResultType == KEYWORD_STRUCT)
            pNode->m_sResultStructureName = pNode->m_pLeft->m_sResultStructureName;

        m_nLoopIdentifier = pNode->m_nSavedEnclosingState;
        return 0;
    }

    if (pNode->m_nType == NODE_WHILE_CHOICE)
        return 0;

    if (pNode->m_nType == NODE_DOWHILE_BLOCK)
    {
        if (m_aStackTypes[m_nStackCurrentDepth - 1] != NCS_TYPE_INTEGER)
            return OutputWalkTreeError(-SCRIPT_ERROR_INTEGER_NOT_AT_TOP_OF_STACK, pNode);
        --m_nStackCurrentDepth;

        if (m_bCompileSymbolicOutput == 0)
        {
            int nJmpLength = 12;
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JZ;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nJmpLength >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nJmpLength >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nJmpLength >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nJmpLength);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "JZ _DW2_%08x\n", pNode->m_nValue);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 17;
        }
        m_nBinaryCodeOffset += 6;

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;

            int nJmpLength = pNode->m_nValue - m_nCompiledCodeLocation;
            m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nJmpLength >> 24);
            m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nJmpLength >> 16);
            m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nJmpLength >> 8);
            m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nJmpLength);
            m_nCompiledCodeLocation += 6;

            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_BR_%08x"), m_nLoopIdentifier);
            AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "JMP _DW1_%08x\n", pNode->m_nValue);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 18;
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_DW2_%08x:\n", pNode->m_nValue);
            m_nCompiledCodeLocation += 15;
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_BR_%08x:\n", m_nLoopIdentifier);
            m_nCompiledCodeLocation += 14;
        }
        m_nBinaryCodeOffset += 6;

        pNode->m_nResultType = pNode->m_pRight->m_nResultType;
        if (pNode->m_nResultType == KEYWORD_STRUCT)
            pNode->m_sResultStructureName = pNode->m_pRight->m_sResultStructureName;

        m_nLoopIdentifier = pNode->m_nSavedEnclosingState;
        return 0;
    }

    if (pNode->m_nType == NODE_IF_CHOICE)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            int nJmpLength = m_nCompiledCodeLocation - pNode->m_nCodeStart;
            m_pCompiledCode[pNode->m_nCodeStart + 2] = static_cast<char>(nJmpLength >> 24);
            m_pCompiledCode[pNode->m_nCodeStart + 3] = static_cast<char>(nJmpLength >> 16);
            m_pCompiledCode[pNode->m_nCodeStart + 4] = static_cast<char>(nJmpLength >> 8);
            m_pCompiledCode[pNode->m_nCodeStart + 5] = static_cast<char>(nJmpLength);
        }
        else
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_I2_%08x:\n", pNode->m_nValue);
            m_nCompiledCodeLocation += 14;
        }
        return 0;
    }

    if (pNode->m_nType == NODE_IF_BLOCK)
    {
        pNode->m_nResultType = pNode->m_pLeft->m_nResultType;
        return 0;
    }

    if (pNode->m_nType == NODE_CONDITIONAL_CHOICE)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            int nJmpLength = m_nCompiledCodeLocation - pNode->m_nCodeStart;
            m_pCompiledCode[pNode->m_nCodeStart + 2] = static_cast<char>(nJmpLength >> 24);
            m_pCompiledCode[pNode->m_nCodeStart + 3] = static_cast<char>(nJmpLength >> 16);
            m_pCompiledCode[pNode->m_nCodeStart + 4] = static_cast<char>(nJmpLength >> 8);
            m_pCompiledCode[pNode->m_nCodeStart + 5] = static_cast<char>(nJmpLength);
        }
        else
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_CH2_%08x:\n", pNode->m_nValue);
            m_nCompiledCodeLocation += 15;
        }

        if (pNode->m_pLeft->m_nResultType != pNode->m_pRight->m_nResultType ||
            (pNode->m_pLeft->m_nResultType == KEYWORD_STRUCT &&
             pNode->m_pLeft->m_sResultStructureName != pNode->m_pRight->m_sResultStructureName))
            return OutputWalkTreeError(-SCRIPT_ERROR_CONDITIONAL_MUST_HAVE_MATCHING_RETURN_TYPES, pNode);

        pNode->m_nResultType = pNode->m_pLeft->m_nResultType;
        if (pNode->m_nResultType == KEYWORD_STRUCT)
            pNode->m_sResultStructureName = pNode->m_pLeft->m_sResultStructureName;
        return 0;
    }

    if (pNode->m_nType == NODE_CONDITIONAL_BLOCK)
    {
        pNode->m_nResultType = pNode->m_pRight->m_nResultType;
        if (pNode->m_nResultType == KEYWORD_STRUCT)
            pNode->m_sResultStructureName = pNode->m_pRight->m_sResultStructureName;
        return 0;
    }

    if (pNode->m_nType == NODE_NON_VOID_EXPRESSION ||
        pNode->m_nType == NODE_INTEGER_EXPRESSION)
    {
        int nRemovedTokens = m_nStackCurrentDepth - pNode->m_nSavedStackDepth;

        if (nRemovedTokens == 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_VOID_EXPRESSION_WHERE_NON_VOID_REQUIRED, pNode);
        if (nRemovedTokens != 1)
            return OutputWalkTreeError(-SCRIPT_ERROR_INCORRECT_VARIABLE_STATE_LEFT_ON_STACK, pNode);
        if (pNode->m_nType == NODE_INTEGER_EXPRESSION &&
            m_aStackTypes[m_nStackCurrentDepth - 1] != NCS_TYPE_INTEGER)
            return OutputWalkTreeError(-SCRIPT_ERROR_NON_INTEGER_EXPRESSION_WHERE_INTEGER_REQUIRED, pNode);

        pNode->m_nResultType = pNode->m_pLeft->m_nResultType;
        return 0;
    }

    if (pNode->m_nType == NODE_LOGICAL_AND)
    {
        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_LOGANDII;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "LOGANDII\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 9;
                }
                m_nBinaryCodeOffset += 2;

                --m_nStackCurrentDepth;
                pNode->m_nResultType = KEYWORD_INT;

                if (m_bCompileSymbolicOutput == 0)
                {
                    int nJmpLength = m_nCompiledCodeLocation - pNode->m_nValue;
                    m_pCompiledCode[pNode->m_nValue + 2] = static_cast<char>(nJmpLength >> 24);
                    m_pCompiledCode[pNode->m_nValue + 3] = static_cast<char>(nJmpLength >> 16);
                    m_pCompiledCode[pNode->m_nValue + 4] = static_cast<char>(nJmpLength >> 8);
                    m_pCompiledCode[pNode->m_nValue + 5] = static_cast<char>(nJmpLength);
                }
                else
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_ILA_%08x:\n", pNode->m_nValue);
                    m_nCompiledCodeLocation += 15;
                }
                return 0;
            }
            return OutputWalkTreeError(-SCRIPT_ERROR_LOGICAL_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_LOGICAL_OR)
    {
        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                pNode->m_nResultType = KEYWORD_INT;

                if (m_bCompileSymbolicOutput == 0)
                {
                    int nJmpLength = m_nCompiledCodeLocation - pNode->m_nValue;
                    m_pCompiledCode[pNode->m_nValue + 2] = static_cast<char>(nJmpLength >> 24);
                    m_pCompiledCode[pNode->m_nValue + 3] = static_cast<char>(nJmpLength >> 16);
                    m_pCompiledCode[pNode->m_nValue + 4] = static_cast<char>(nJmpLength >> 8);
                    m_pCompiledCode[pNode->m_nValue + 5] = static_cast<char>(nJmpLength);
                }
                else
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_ILO2_%08x:\n", pNode->m_nValue);
                    m_nCompiledCodeLocation += 16;
                }

                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_LOGORII;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "LOGORII\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 8;
                }
                m_nBinaryCodeOffset += 2;

                --m_nStackCurrentDepth;
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }
            return OutputWalkTreeError(-SCRIPT_ERROR_LOGICAL_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_INCLUSIVE_OR)
    {
        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_INCORII;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "INCORII\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 8;
                }
                m_nBinaryCodeOffset += 2;

                --m_nStackCurrentDepth;
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }
            return OutputWalkTreeError(-SCRIPT_ERROR_LOGICAL_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_EXCLUSIVE_OR)
    {
        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_EXCORII;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "EXCORII\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 8;
                }
                m_nBinaryCodeOffset += 2;

                --m_nStackCurrentDepth;
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }
            return OutputWalkTreeError(-SCRIPT_ERROR_LOGICAL_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_BOOLEAN_AND)
    {
        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_BOOLANDII;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "BOOLANDII\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 10;
                }
                m_nBinaryCodeOffset += 2;

                --m_nStackCurrentDepth;
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }
            return OutputWalkTreeError(-SCRIPT_ERROR_LOGICAL_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_EQUAL ||
        pNode->m_nType == NODE_NOT_EQUAL)
    {
        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                int bEqual = pNode->m_nType == NODE_EQUAL;
                if (m_bCompileSymbolicOutput == 0)
                {
                    if (bEqual)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_EQUAL;
                    else
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_NEQUAL;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    if (bEqual)
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "EQUALII\n");
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 8;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "NEQUALII\n");
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 9;
                    }
                }
                m_nBinaryCodeOffset += 2;

                --m_nStackCurrentDepth;
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_FLOAT &&
                pNode->m_pRight->m_nResultType == KEYWORD_FLOAT)
            {
                int bEqual = pNode->m_nType == NODE_EQUAL;
                if (m_bCompileSymbolicOutput == 0)
                {
                    if (bEqual)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_EQUAL;
                    else
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_NEQUAL;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT_FLOAT;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    if (bEqual)
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "EQUALFF\n");
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 8;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "NEQUALFF\n");
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 9;
                    }
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_INT, "", 0);
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_OBJECT &&
                pNode->m_pRight->m_nResultType == KEYWORD_OBJECT)
            {
                int bEqual = pNode->m_nType == NODE_EQUAL;
                if (m_bCompileSymbolicOutput == 0)
                {
                    if (bEqual)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_EQUAL;
                    else
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_NEQUAL;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_OBJECT_OBJECT;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    if (bEqual)
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "EQUALOO\n");
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 8;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "NEQUALOO\n");
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 9;
                    }
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_INT, "", 0);
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_STRING &&
                pNode->m_pRight->m_nResultType == KEYWORD_STRING)
            {
                int bEqual = pNode->m_nType == NODE_EQUAL;
                if (m_bCompileSymbolicOutput == 0)
                {
                    if (bEqual)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_EQUAL;
                    else
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_NEQUAL;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STRING_STRING;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    if (bEqual)
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "EQUALSS\n");
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 8;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "NEQUALSS\n");
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 9;
                    }
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_INT, "", 0);
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType >= KEYWORD_ENGINE_STRUCTURE0 &&
                pNode->m_pLeft->m_nResultType <= KEYWORD_ENGINE_STRUCTURE9 &&
                pNode->m_pRight->m_nResultType == pNode->m_pLeft->m_nResultType)
            {
                unsigned char nEngineStructure = pNode->m_pLeft->m_nResultType - KEYWORD_ENGINE_STRUCTURE0;

                int bEqual = pNode->m_nType == NODE_EQUAL;
                if (m_bCompileSymbolicOutput == 0)
                {
                    if (bEqual)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_EQUAL;
                    else
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_NEQUAL;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = static_cast<char>(NCS_TYPE_ENGINE_STRUCTURE0_PAIR + nEngineStructure);
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    if (bEqual)
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                "EQUALP%1dP%1d\n", nEngineStructure, nEngineStructure);
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 10;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                "NEQUALP%1dP%1d\n", nEngineStructure, nEngineStructure);
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 11;
                    }
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_INT, "", 0);
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_STRUCT &&
                pNode->m_pRight->m_nResultType == KEYWORD_STRUCT &&
                pNode->m_pLeft->m_sResultStructureName == pNode->m_pRight->m_sResultStructureName)
            {
                int nSize = GetStructureSize(pNode->m_pLeft->m_sResultStructureName);

                int bEqual = pNode->m_nType == NODE_EQUAL;
                if (m_bCompileSymbolicOutput == 0)
                {
                    if (bEqual)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_EQUAL;
                    else
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_NEQUAL;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STRUCT_STRUCT;
                    m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nSize >> 8);
                    m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nSize);
                    m_nCompiledCodeLocation += 4;
                }
                else
                {
                    PrintBinaryAddress();
                    if (bEqual)
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                "EQUALTT %04x\n", nSize);
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 13;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                "NEQUALTT %04x\n", nSize);
                        m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 14;
                    }
                }
                m_nBinaryCodeOffset += 4;

                m_nStackCurrentDepth -= nSize >> 1;
                AddVariableToStack(KEYWORD_INT, "", 0);
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            return OutputWalkTreeError(-SCRIPT_ERROR_EQUALITY_TEST_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_GREATER_EQUAL ||
        pNode->m_nType == NODE_GREATER_THAN ||
        pNode->m_nType == NODE_LESS_THAN ||
        pNode->m_nType == NODE_LESS_EQUAL)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            if (pNode->m_nType == NODE_GREATER_EQUAL)
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_GEQ;
            else if (pNode->m_nType == NODE_GREATER_THAN)
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_GT;
            else if (pNode->m_nType == NODE_LESS_THAN)
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_LT;
            else
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_LEQ;
        }
        else
        {
            PrintBinaryAddress();
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH;
            if (pNode->m_nType == NODE_GREATER_EQUAL)
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "GEQ");
                m_nCompiledCodeLocation += 3;
            }
            else if (pNode->m_nType == NODE_GREATER_THAN)
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "GT");
                m_nCompiledCodeLocation += 2;
            }
            else if (pNode->m_nType == NODE_LESS_THAN)
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "LT");
                m_nCompiledCodeLocation += 2;
            }
            else
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "LEQ");
                m_nCompiledCodeLocation += 3;
            }
        }

        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "II\n");
                    m_nCompiledCodeLocation += 3;
                }
                m_nBinaryCodeOffset += 2;

                --m_nStackCurrentDepth;
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_FLOAT &&
                pNode->m_pRight->m_nResultType == KEYWORD_FLOAT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT_FLOAT;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "FF\n");
                    m_nCompiledCodeLocation += 3;
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_INT, "", 0);
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            return OutputWalkTreeError(-SCRIPT_ERROR_COMPARISON_TEST_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_SHIFT_LEFT ||
        pNode->m_nType == NODE_SHIFT_RIGHT ||
        pNode->m_nType == NODE_UNSIGNED_SHIFT_RIGHT)
    {
        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    if (pNode->m_nType == NODE_SHIFT_LEFT)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_SHLEFTII;
                    else if (pNode->m_nType == NODE_SHIFT_RIGHT)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_SHRIGHTII;
                    else
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_USHRIGHTII;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH;

                    if (pNode->m_nType == NODE_SHIFT_LEFT)
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "SHLEFT\n");
                        m_nCompiledCodeLocation += 7;
                    }
                    else if (pNode->m_nType == NODE_GREATER_THAN)
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "SHRIGHT\n");
                        m_nCompiledCodeLocation += 8;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "USHRIGHTII\n");
                        m_nCompiledCodeLocation += 11;
                    }
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_INT, "", 0);
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }
            return OutputWalkTreeError(-SCRIPT_ERROR_SHIFT_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_ADD ||
        pNode->m_nType == NODE_SUBTRACT ||
        pNode->m_nType == NODE_MULTIPLY ||
        pNode->m_nType == NODE_DIVIDE)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            if (pNode->m_nType == NODE_ADD)
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_ADD;
            else if (pNode->m_nType == NODE_SUBTRACT)
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_SUB;
            else if (pNode->m_nType == NODE_MULTIPLY)
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_MUL;
            else
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_DIV;
        }
        else
        {
            PrintBinaryAddress();
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH;
            if (pNode->m_nType == NODE_ADD)
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "ADD");
                m_nCompiledCodeLocation += 3;
            }
            else if (pNode->m_nType == NODE_SUBTRACT)
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "SUB");
                m_nCompiledCodeLocation += 3;
            }
            else if (pNode->m_nType == NODE_MULTIPLY)
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "MUL");
                m_nCompiledCodeLocation += 3;
            }
            else
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "DIV");
                m_nCompiledCodeLocation += 3;
            }
        }

        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "II\n");
                    m_nCompiledCodeLocation += 3;
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_INT, "", 0);
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_FLOAT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_FLOAT;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "IF\n");
                    m_nCompiledCodeLocation += 3;
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_FLOAT, "", 0);
                pNode->m_nResultType = KEYWORD_FLOAT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_FLOAT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "FI\n");
                    m_nCompiledCodeLocation += 3;
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_FLOAT, "", 0);
                pNode->m_nResultType = KEYWORD_FLOAT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_FLOAT &&
                pNode->m_pRight->m_nResultType == KEYWORD_FLOAT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT_FLOAT;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "FF\n");
                    m_nCompiledCodeLocation += 3;
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_FLOAT, "", 0);
                pNode->m_nResultType = KEYWORD_FLOAT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_STRING &&
                pNode->m_pRight->m_nResultType == KEYWORD_STRING)
            {
                if (pNode->m_nType != NODE_ADD)
                    return OutputWalkTreeError(-SCRIPT_ERROR_ARITHMETIC_OPERATION_HAS_INVALID_OPERANDS, pNode);

                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STRING_STRING;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "SS\n");
                    m_nCompiledCodeLocation += 3;
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_STRING, "", 0);
                pNode->m_nResultType = KEYWORD_STRING;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_STRUCT &&
                pNode->m_pRight->m_nResultType == KEYWORD_STRUCT)
            {
                if (pNode->m_pLeft->m_sResultStructureName == "vector" &&
                    pNode->m_pRight->m_sResultStructureName == pNode->m_pLeft->m_sResultStructureName)
                {
                    if (pNode->m_nType == NODE_MULTIPLY ||
                        pNode->m_nType == NODE_DIVIDE)
                        return OutputWalkTreeError(-SCRIPT_ERROR_ARITHMETIC_OPERATION_HAS_INVALID_OPERANDS, pNode);

                    if (m_bCompileSymbolicOutput == 0)
                    {
                        m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_VECTOR_VECTOR;
                        m_nCompiledCodeLocation += 2;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "VV\n");
                        m_nCompiledCodeLocation += 3;
                    }
                    m_nBinaryCodeOffset += 2;

                    m_nStackCurrentDepth -= 6;
                    AddVariableToStack(KEYWORD_STRUCT, "vector", 0);
                    pNode->m_nResultType = KEYWORD_STRUCT;
                    pNode->m_sResultStructureName = pNode->m_pLeft->m_sResultStructureName;
                    return 0;
                }
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_STRUCT &&
                pNode->m_pRight->m_nResultType == KEYWORD_FLOAT)
            {
                if (pNode->m_pLeft->m_sResultStructureName == "vector")
                {
                    if (pNode->m_nType == NODE_ADD ||
                        pNode->m_nType == NODE_SUBTRACT)
                        return OutputWalkTreeError(-SCRIPT_ERROR_ARITHMETIC_OPERATION_HAS_INVALID_OPERANDS, pNode);

                    if (m_bCompileSymbolicOutput == 0)
                    {
                        m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_VECTOR_FLOAT;
                        m_nCompiledCodeLocation += 2;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "VF\n");
                        m_nCompiledCodeLocation += 3;
                    }
                    m_nBinaryCodeOffset += 2;

                    m_nStackCurrentDepth -= 4;
                    AddVariableToStack(KEYWORD_STRUCT, "vector", 0);
                    pNode->m_nResultType = KEYWORD_STRUCT;
                    pNode->m_sResultStructureName = pNode->m_pLeft->m_sResultStructureName;
                    return 0;
                }
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_FLOAT &&
                pNode->m_pRight->m_nResultType == KEYWORD_STRUCT)
            {
                if (pNode->m_pRight->m_sResultStructureName == "vector")
                {
                    if (pNode->m_nType == NODE_ADD ||
                        pNode->m_nType == NODE_SUBTRACT ||
                        pNode->m_nType == NODE_DIVIDE)
                        return OutputWalkTreeError(-SCRIPT_ERROR_ARITHMETIC_OPERATION_HAS_INVALID_OPERANDS, pNode);

                    if (m_bCompileSymbolicOutput == 0)
                    {
                        m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT_VECTOR;
                        m_nCompiledCodeLocation += 2;
                    }
                    else
                    {
                        sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "FV\n");
                        m_nCompiledCodeLocation += 3;
                    }
                    m_nBinaryCodeOffset += 2;

                    m_nStackCurrentDepth -= 4;
                    AddVariableToStack(KEYWORD_STRUCT, "vector", 0);
                    pNode->m_nResultType = KEYWORD_STRUCT;
                    pNode->m_sResultStructureName = pNode->m_pRight->m_sResultStructureName;
                    return 0;
                }
            }

            return OutputWalkTreeError(-SCRIPT_ERROR_ARITHMETIC_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_MODULUS)
    {
        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT &&
                pNode->m_pRight->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_MOD;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "MODII\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 6;
                }
                m_nBinaryCodeOffset += 2;

                m_nStackCurrentDepth -= 2;
                AddVariableToStack(KEYWORD_INT, "", 0);
                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }
            return OutputWalkTreeError(-SCRIPT_ERROR_ARITHMETIC_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_NEGATE)
    {
        if (pNode->m_pLeft != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_NEG;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "NEGI\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 5;
                }
                m_nBinaryCodeOffset += 2;

                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }

            if (pNode->m_pLeft->m_nResultType == KEYWORD_FLOAT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_NEG;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_FLOAT;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "NEGF\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 5;
                }
                m_nBinaryCodeOffset += 2;

                pNode->m_nResultType = KEYWORD_FLOAT;
                return 0;
            }

            return OutputWalkTreeError(-SCRIPT_ERROR_ARITHMETIC_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_ONES_COMPLEMENT)
    {
        if (pNode->m_pLeft != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_COMP;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "COMPI\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 6;
                }
                m_nBinaryCodeOffset += 2;

                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }
            return OutputWalkTreeError(-SCRIPT_ERROR_ARITHMETIC_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_BOOLEAN_NOT)
    {
        if (pNode->m_pLeft != 0)
        {
            if (pNode->m_pLeft->m_nResultType == KEYWORD_INT)
            {
                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_NOTI;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER;
                    m_nCompiledCodeLocation += 2;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "NOTI\n");
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 5;
                }
                m_nBinaryCodeOffset += 2;

                pNode->m_nResultType = KEYWORD_INT;
                return 0;
            }
            return OutputWalkTreeError(-SCRIPT_ERROR_ARITHMETIC_OPERATION_HAS_INVALID_OPERANDS, pNode);
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_STRUCTURE_DEFINITION)
    {
        if (m_nStructureDefinition == 2)
        {
            m_pStructureList[m_nStructureCount].m_nLastField = m_nFieldCount - 1;

            int nTotalSize = 0;
            for (i = m_pStructureList[m_nStructureCount].m_nFirstField;
                 i <= m_pStructureList[m_nStructureCount].m_nLastField;
                 ++i)
            {
                m_pStructureFieldList[i].m_nOffset = nTotalSize;

                if (m_pStructureFieldList[i].m_nType == KEYWORD_STRUCT)
                {
                    for (int j = 0; j < m_nStructureCount; ++j)
                    {
                        if (m_pStructureFieldList[i].m_sStructureName == m_pStructureList[j].m_sName)
                            nTotalSize += m_pStructureList[j].m_nSize;
                    }
                }
                else
                    nTotalSize += 4;
            }

            m_pStructureList[m_nStructureCount].m_nSize = nTotalSize;
            if (nTotalSize != 0)
            {
                m_nStructureDefinition = 0;
                ++m_nStructureCount;
                return 0;
            }
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_STRUCTURE_PART)
    {
        m_bInStructurePart = 0;

        if (pNode->m_pLeft != 0 && pNode->m_pRight != 0)
        {
            if (pNode->m_pLeft->m_nResultType != KEYWORD_STRUCT)
                return OutputWalkTreeError(-SCRIPT_ERROR_LEFT_OF_STRUCTURE_PART_NOT_STRUCTURE, pNode);

            int nField = GetStructureField(pNode->m_pLeft->m_sResultStructureName, pNode->m_pRight->m_sName);
            if (nField < 0)
                return OutputWalkTreeError(nField, pNode);

            pNode->m_nResultType = m_pStructureFieldList[nField].m_nType;
            if (pNode->m_nResultType == KEYWORD_STRUCT)
                pNode->m_sResultStructureName = m_pStructureFieldList[nField].m_sStructureName;

            pNode->m_nValue = pNode->m_pLeft->m_nValue + m_pStructureFieldList[nField].m_nOffset;

            if (m_bAssignmentToVariable == 0)
            {
                int nSizeOriginal = GetStructureSize(pNode->m_pLeft->m_sResultStructureName);
                int nSize = 4;
                if (m_pStructureFieldList[nField].m_nType == KEYWORD_STRUCT)
                    nSize = GetStructureSize(pNode->m_pRight->m_sResultStructureName);
                int nStartComponent = m_pStructureFieldList[nField].m_nOffset;

                if (m_bCompileSymbolicOutput == 0)
                {
                    m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_DESTRUCT;
                    m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STACK_OPERATION;
                    m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nSizeOriginal >> 8);
                    m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nSizeOriginal);
                    m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStartComponent >> 8);
                    m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStartComponent);
                    m_pCompiledCode[m_nCompiledCodeLocation + 6] = static_cast<char>(nSize >> 8);
                    m_pCompiledCode[m_nCompiledCodeLocation + 7] = static_cast<char>(nSize);
                    m_nCompiledCodeLocation += 8;
                }
                else
                {
                    PrintBinaryAddress();
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                            "DESTRUCT %04x,%04x,%04x\n", nSizeOriginal, nStartComponent, nSize);
                    m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 24;
                }
                m_nBinaryCodeOffset += 8;

                int nCutSizeOriginal = nSizeOriginal >> 2;
                int nCutSize = nSize >> 2;
                int nCutStartComponent = nStartComponent >> 2;

                if (nCutSize + nCutStartComponent < nCutSizeOriginal)
                {
                    m_nStackCurrentDepth -= nCutSizeOriginal;
                    m_nStackCurrentDepth += nCutSize + nCutStartComponent;
                }

                for (i = m_nStackCurrentDepth - nCutSize - nCutStartComponent;
                     i < m_nStackCurrentDepth - nCutStartComponent;
                     ++i)
                    m_aStackTypes[i] = m_aStackTypes[i + nCutStartComponent];

                m_nStackCurrentDepth -= nCutStartComponent;
            }
            return 0;
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_FUNCTIONAL_UNIT)
        return 0;

    if (pNode->m_nType == NODE_FUNCTION)
    {
        if (m_bInFunctionImplementation == 0)
            return 0;

        int nReturnValueLevel = m_nGlobalVariableCount;
        if (m_nFunctionImpReturnType != KEYWORD_VOID)
            ++nReturnValueLevel;

        while (m_nVarStackTop >= nReturnValueLevel)
        {
            if (m_pVarStackList[m_nVarStackTop].m_nType == KEYWORD_STRUCT)
                m_nStackCurrentDepth -= GetStructureSize(m_pVarStackList[m_nVarStackTop].m_sStructureName) >> 2;
            else
                --m_nStackCurrentDepth;
            --m_nVarStackTop;
        }

        if (m_bCompileSymbolicOutput == 0)
        {
            CExoString sLabel;
            sLabel.Format(const_cast<char*>("FX_%s"), m_sFunctionImpName.CStr());
            AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
        }
        else
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "FX_%s:\n", m_sFunctionImpName.CStr());
            m_nCompiledCodeLocation += m_sFunctionImpName.GetLength() + 5;
        }

        int nStackModifier = (m_nStackCurrentDepth - pNode->m_nSavedStackDepth) * 4;
        if (nStackModifier != 0)
        {
            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_MOVSP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nStackModifier >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nStackModifier >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStackModifier >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStackModifier);
                m_nCompiledCodeLocation += 6;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "MOVSP %08x\n", nStackModifier);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 15;
            }
            m_nBinaryCodeOffset += 6;
        }

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_RETN;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 2;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RET\n");
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 4;
        }
        m_nBinaryCodeOffset += 2;

        if (m_nFunctionImpReturnType != KEYWORD_VOID)
        {
            if (FoundReturnStatementOnAllBranches(pNode->m_pRight) == 0)
                return OutputWalkTreeError(-SCRIPT_ERROR_NOT_ALL_CONTROL_PATHS_RETURN_A_VALUE, pNode);
        }

        if (nReturnValueLevel != m_nGlobalVariableCount)
        {
            if (m_pVarStackList[m_nVarStackTop].m_nType == KEYWORD_STRUCT)
                m_nStackCurrentDepth -= GetStructureSize(m_pVarStackList[m_nVarStackTop].m_sStructureName) >> 2;
            else
                --m_nStackCurrentDepth;
            --m_nVarStackTop;
        }

        --m_nVarStackRecursionLevel;

        int nIdentifier = GetIdentifierByName(m_sFunctionImpName);
        if (nIdentifier < 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
        m_pIdentifierList[nIdentifier].m_nCodeEnd = m_nBinaryCodeOffset;

        m_bInFunctionImplementation = 0;
        return 0;
    }

    if (pNode->m_nType == NODE_GLOBAL_VARIABLES)
    {
        m_bGlobalVariableDefinition = 0;

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_SAVEBP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 2;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "SAVEBP\n");
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 7;
        }
        m_nBinaryCodeOffset += 2;

        if (m_bCompileConditionalFile == 1)
        {
            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_RSADD;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER;
                m_nCompiledCodeLocation += 2;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDI\n");
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 7;
            }
            m_nBinaryCodeOffset += 2;
        }

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JSR;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;

            CExoString sLabel;
            if (m_bCompileConditionalFile != 0)
                sLabel.Format(const_cast<char*>("FE_StartingConditional"));
            else
                sLabel.Format(const_cast<char*>("FE_main"));
            AddSymbolToQueryList(sLabel, m_nCompiledCodeLocation + 2);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            if (m_bCompileConditionalFile != 0)
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JSR FE_StartingConditional\n");
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 27;
            }
            else
            {
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "JSR FE_main\n");
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 12;
            }
        }
        m_nBinaryCodeOffset += 6;

        if (m_bCompileConditionalFile == 1)
        {
            int nStackElementsDown = -(m_nGlobalVariableSize + 12);
            int nSize = 4;
            if (m_nFunctionImpReturnType == KEYWORD_STRUCT)
                nSize = GetStructureSize(m_sFunctionImpReturnStructureName);

            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPDOWNSP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STACK_OPERATION;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nStackElementsDown >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nStackElementsDown >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStackElementsDown >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStackElementsDown);
                m_pCompiledCode[m_nCompiledCodeLocation + 6] = static_cast<char>(nSize >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 7] = static_cast<char>(nSize);
                m_nCompiledCodeLocation += 8;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "CPDOWNSP %08x,%04x\n", nStackElementsDown, nSize);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 23;
            }
            m_nBinaryCodeOffset += 8;

            int nStackModifier = -4;
            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_MOVSP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nStackModifier >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nStackModifier >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStackModifier >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStackModifier);
                m_nCompiledCodeLocation += 6;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "MOVSP %08x\n", nStackModifier);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 15;
            }
            m_nBinaryCodeOffset += 6;
        }

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_RESTOREBP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 2;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RESTOREBP\n");
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 10;
        }
        m_nBinaryCodeOffset += 2;

        int nStackPointer = -m_nGlobalVariableSize;
        if (nStackPointer != 0)
        {
            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_MOVSP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nStackPointer >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nStackPointer >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStackPointer >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStackPointer);
                m_nCompiledCodeLocation += 6;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "MOVSP %08x\n", nStackPointer);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 15;
            }
            m_nBinaryCodeOffset += 6;
        }

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_RETN;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
            m_nCompiledCodeLocation += 2;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RET\n");
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 4;
        }
        m_nBinaryCodeOffset += 2;

        m_pIdentifierList[m_nIdentifierCount].m_nCodeEnd = m_nBinaryCodeOffset;
        ++m_nIdentifierCount;
        if (m_nIdentifierCount >= IDENTIFIER_LIST_COUNT)
            return OutputWalkTreeError(-SCRIPT_ERROR_IDENTIFIER_LIST_FULL, pNode);
        return 0;
    }

    if (pNode->m_nType == NODE_FUNCTION_IDENTIFIER)
    {
        m_nVarStackVariableType = DECLARATION_TYPE_NONE;
        if (m_bInFunctionImplementation == 0)
            return 0;

        if (pNode->m_pLeft == 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);

        int nTokenType;
        CExoString sTokenStructureName = "";
        if (pNode->m_pLeft->m_nType == NODE_TYPE_STRUCT)
        {
            nTokenType = KEYWORD_STRUCT;
            sTokenStructureName = pNode->m_pLeft->m_sName;
        }
        else if (pNode->m_pLeft->m_nType == NODE_TYPE_INT)
            nTokenType = KEYWORD_INT;
        else if (pNode->m_pLeft->m_nType == NODE_TYPE_FLOAT)
            nTokenType = KEYWORD_FLOAT;
        else if (pNode->m_pLeft->m_nType == NODE_TYPE_STRING)
            nTokenType = KEYWORD_STRING;
        else if (pNode->m_pLeft->m_nType == NODE_TYPE_OBJECT)
            nTokenType = KEYWORD_OBJECT;
        else if (pNode->m_pLeft->m_nType == NODE_TYPE_VOID)
            nTokenType = KEYWORD_VOID;
        else if (pNode->m_pLeft->m_nType >= NODE_TYPE_ENGINE_STRUCTURE0 &&
                 pNode->m_pLeft->m_nType <= NODE_TYPE_ENGINE_STRUCTURE9)
            nTokenType = KEYWORD_ENGINE_STRUCTURE0 +
                         (pNode->m_pLeft->m_nType - NODE_TYPE_ENGINE_STRUCTURE0);
        else
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);

        if (nTokenType != KEYWORD_VOID)
        {
            ++m_nVarStackTop;
            if (m_bGlobalVariableDefinition != 0)
            {
                ++m_nGlobalVariableCount;
                if (nTokenType == KEYWORD_STRUCT)
                    m_nGlobalVariableSize += GetStructureSize(sTokenStructureName);
                else
                    m_nGlobalVariableSize += 4;
            }

            m_pVarStackList[m_nVarStackTop].m_sName = "#retval";
            m_pVarStackList[m_nVarStackTop].m_nType = nTokenType;
            if (nTokenType == KEYWORD_STRUCT)
                m_pVarStackList[m_nVarStackTop].m_sStructureName = sTokenStructureName;
            m_pVarStackList[m_nVarStackTop].m_nRecursionLevel = m_nVarStackRecursionLevel;
            m_pVarStackList[m_nVarStackTop].m_nRunTimeLocation = m_nStackCurrentDepth * 4;

            AddVariableToStack(nTokenType, sTokenStructureName, 0);
        }

        m_nFunctionImpReturnType = nTokenType;
        m_sFunctionImpReturnStructureName = sTokenStructureName;
        return 0;
    }

    if (pNode->m_nType == NODE_FUNCTION_PARAMETER_NAME)
    {
        m_nVarStackVariableType = DECLARATION_TYPE_NONE;
        if (m_bInFunctionImplementation == 0)
            return 0;

        if (pNode->m_pRight == 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);

        for (i = m_nVarStackTop; i >= 0; --i)
        {
            if (m_pVarStackList[i].m_sName == pNode->m_sName &&
                m_pVarStackList[i].m_nRecursionLevel == m_nVarStackRecursionLevel)
                return OutputWalkTreeError(-SCRIPT_ERROR_VARIABLE_ALREADY_USED_WITHIN_SCOPE, pNode);
        }

        int nTokenType;
        CExoString sTokenStructureName = "";
        if (pNode->m_pRight->m_nType == NODE_TYPE_STRUCT)
        {
            nTokenType = KEYWORD_STRUCT;
            sTokenStructureName = pNode->m_pRight->m_sName;
        }
        else if (pNode->m_pRight->m_nType == NODE_TYPE_INT)
            nTokenType = KEYWORD_INT;
        else if (pNode->m_pRight->m_nType == NODE_TYPE_FLOAT)
            nTokenType = KEYWORD_FLOAT;
        else if (pNode->m_pRight->m_nType == NODE_TYPE_STRING)
            nTokenType = KEYWORD_STRING;
        else if (pNode->m_pRight->m_nType == NODE_TYPE_OBJECT)
            nTokenType = KEYWORD_OBJECT;
        else if (pNode->m_pRight->m_nType == NODE_TYPE_VOID)
            nTokenType = KEYWORD_VOID;
        else if (pNode->m_pRight->m_nType >= NODE_TYPE_ENGINE_STRUCTURE0 &&
                 pNode->m_pRight->m_nType <= NODE_TYPE_ENGINE_STRUCTURE9)
            nTokenType = KEYWORD_ENGINE_STRUCTURE0 +
                         (pNode->m_pRight->m_nType - NODE_TYPE_ENGINE_STRUCTURE0);
        else
            return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);

        if (nTokenType != KEYWORD_VOID)
        {
            ++m_nVarStackTop;
            if (m_bGlobalVariableDefinition != 0)
            {
                ++m_nGlobalVariableCount;
                if (nTokenType == KEYWORD_STRUCT)
                    m_nGlobalVariableSize += GetStructureSize(sTokenStructureName);
                else
                    m_nGlobalVariableSize += 4;
            }

            m_pVarStackList[m_nVarStackTop].m_sName = pNode->m_sName;
            m_pVarStackList[m_nVarStackTop].m_nType = nTokenType;
            if (nTokenType == KEYWORD_STRUCT)
                m_pVarStackList[m_nVarStackTop].m_sStructureName = sTokenStructureName;
            m_pVarStackList[m_nVarStackTop].m_nRecursionLevel = m_nVarStackRecursionLevel;
            m_pVarStackList[m_nVarStackTop].m_nRunTimeLocation = m_nStackCurrentDepth * 4;

            AddVariableToStack(nTokenType, sTokenStructureName, 0);
        }
        return 0;
    }

    if (pNode->m_nType == NODE_FUNCTION_DECLARATION)
        return 0;

    if (pNode->m_nType == NODE_RETURN)
    {
        if (m_bInFunctionImplementation == 0)
            return 0;

        if ((m_nFunctionImpReturnType == KEYWORD_VOID && pNode->m_pRight != 0) ||
            (m_nFunctionImpReturnType != KEYWORD_VOID && pNode->m_pRight == 0))
            return OutputWalkTreeError(-SCRIPT_ERROR_RETURN_TYPE_AND_FUNCTION_TYPE_MISMATCHED, pNode);

        if ((m_nFunctionImpReturnType == KEYWORD_INT && pNode->m_pRight->m_nResultType != KEYWORD_INT) ||
            (m_nFunctionImpReturnType == KEYWORD_FLOAT && pNode->m_pRight->m_nResultType != KEYWORD_FLOAT) ||
            (m_nFunctionImpReturnType == KEYWORD_STRING && pNode->m_pRight->m_nResultType != KEYWORD_STRING) ||
            (m_nFunctionImpReturnType == KEYWORD_OBJECT && pNode->m_pRight->m_nResultType != KEYWORD_OBJECT) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE0 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE0) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE0 + 1 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 1) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE0 + 2 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 2) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE0 + 3 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 3) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE0 + 4 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 4) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE0 + 5 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 5) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE0 + 6 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 6) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE0 + 7 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 7) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE0 + 8 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE0 + 8) ||
            (m_nFunctionImpReturnType == KEYWORD_ENGINE_STRUCTURE9 && pNode->m_pRight->m_nResultType != KEYWORD_ENGINE_STRUCTURE9))
            return OutputWalkTreeError(-SCRIPT_ERROR_RETURN_TYPE_AND_FUNCTION_TYPE_MISMATCHED, pNode);

        if ((m_nFunctionImpReturnType == KEYWORD_STRUCT && pNode->m_pRight->m_nResultType != KEYWORD_STRUCT) ||
            (m_nFunctionImpReturnType == KEYWORD_STRUCT && m_sFunctionImpReturnStructureName != pNode->m_pRight->m_sResultStructureName))
            return OutputWalkTreeError(-SCRIPT_ERROR_RETURN_TYPE_AND_FUNCTION_TYPE_MISMATCHED, pNode);

        if (m_nFunctionImpReturnType != KEYWORD_VOID)
        {
            int nStackElementsDown = m_nGlobalVariableSize - (m_nStackCurrentDepth * 4);
            int nSize = 4;
            if (m_nFunctionImpReturnType == KEYWORD_STRUCT)
                nSize = GetStructureSize(m_sFunctionImpReturnStructureName);

            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_CPDOWNSP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_STACK_OPERATION;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nStackElementsDown >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nStackElementsDown >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStackElementsDown >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStackElementsDown);
                m_pCompiledCode[m_nCompiledCodeLocation + 6] = static_cast<char>(nSize >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 7] = static_cast<char>(nSize);
                m_nCompiledCodeLocation += 8;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "CPDOWNSP %08x,%04x\n", nStackElementsDown, nSize);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 23;
            }
            m_nBinaryCodeOffset += 8;
        }

        pNode->m_nValue = (m_nFunctionImpAbortStackPointer - m_nStackCurrentDepth) * 4;
        if (pNode->m_nValue != 0)
        {
            if (m_bCompileSymbolicOutput == 0)
            {
                m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_MOVSP;
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(pNode->m_nValue >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(pNode->m_nValue >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(pNode->m_nValue >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(pNode->m_nValue);
                m_nCompiledCodeLocation += 6;
            }
            else
            {
                PrintBinaryAddress();
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                        "MOVSP %08x\n", pNode->m_nValue);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 15;
            }
            m_nBinaryCodeOffset += 6;
        }

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;

            CExoString sLabel;
            sLabel.Format(const_cast<char*>("FX_%s"), m_sFunctionImpName.CStr());
            AddSymbolToQueryList(sLabel, m_nCompiledCodeLocation + 2);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "JMP FX_%s\n", m_sFunctionImpName.CStr());
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + m_sFunctionImpName.GetLength() + 8;
        }
        m_nBinaryCodeOffset += 6;
        return 0;
    }

    if (pNode->m_nType == NODE_PRE_INCREMENT ||
        pNode->m_nType == NODE_PRE_DECREMENT)
    {
        if (pNode->m_pLeft != 0)
        {
            if (pNode->m_pLeft->m_nResultType != KEYWORD_INT)
                return OutputWalkTreeError(-SCRIPT_ERROR_OPERAND_MUST_BE_AN_INTEGER_LVALUE, pNode);
            if (pNode->m_pLeft->m_nType != NODE_VARIABLE &&
                pNode->m_pLeft->m_nType != NODE_STRUCTURE_PART)
                return OutputWalkTreeError(-SCRIPT_ERROR_OPERAND_MUST_BE_AN_INTEGER_LVALUE, pNode->m_pLeft);

            pNode->m_nResultType = pNode->m_pLeft->m_nResultType;

            int nStackElementsDown = pNode->m_pLeft->m_nValue - (m_nStackCurrentDepth * 4);
            int bOperateOnStackPointer;
            if (pNode->m_pLeft->m_nValue < m_nGlobalVariableSize && m_bGlobalVariableDefinition == 0)
            {
                bOperateOnStackPointer = 0;
                nStackElementsDown = pNode->m_pLeft->m_nValue - m_nGlobalVariableSize;
            }
            else
            {
                bOperateOnStackPointer = 1;
                nStackElementsDown += 4;
            }

            if (m_bCompileSymbolicOutput == 0)
            {
                if (bOperateOnStackPointer == 0)
                {
                    if (pNode->m_nType == NODE_PRE_INCREMENT)
                        m_pCompiledCode[pNode->m_nCodeStart] = NCS_OP_INCIBP;
                    else
                        m_pCompiledCode[pNode->m_nCodeStart] = NCS_OP_DECIBP;
                }
                m_pCompiledCode[pNode->m_nCodeStart + 2] = static_cast<char>(nStackElementsDown >> 24);
                m_pCompiledCode[pNode->m_nCodeStart + 3] = static_cast<char>(nStackElementsDown >> 16);
                m_pCompiledCode[pNode->m_nCodeStart + 4] = static_cast<char>(nStackElementsDown >> 8);
                m_pCompiledCode[pNode->m_nCodeStart + 5] = static_cast<char>(nStackElementsDown);
            }
            else
            {
                if (pNode->m_nType == NODE_PRE_INCREMENT)
                    sprintf(m_pCompiledCode + pNode->m_nCodeStart, "INCI");
                else
                    sprintf(m_pCompiledCode + pNode->m_nCodeStart, "DECI");
                if (bOperateOnStackPointer == 1)
                    sprintf(m_pCompiledCode + pNode->m_nCodeStart + 4, "SP ");
                else
                    sprintf(m_pCompiledCode + pNode->m_nCodeStart + 4, "BP ");
                sprintf(m_pCompiledCode + pNode->m_nCodeStart + 7, "%08x\n", nStackElementsDown);
                m_pCompiledCode[pNode->m_nCodeStart + 16] = ' ';
            }
            return 0;
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_POST_INCREMENT ||
        pNode->m_nType == NODE_POST_DECREMENT)
    {
        if (pNode->m_pLeft != 0)
        {
            if (pNode->m_pLeft->m_nResultType != KEYWORD_INT)
                return OutputWalkTreeError(-SCRIPT_ERROR_OPERAND_MUST_BE_AN_INTEGER_LVALUE, pNode);
            if (pNode->m_pLeft->m_nType != NODE_VARIABLE &&
                pNode->m_pLeft->m_nType != NODE_STRUCTURE_PART)
                return OutputWalkTreeError(-SCRIPT_ERROR_OPERAND_MUST_BE_AN_INTEGER_LVALUE, pNode->m_pLeft);

            pNode->m_nResultType = pNode->m_pLeft->m_nResultType;

            int nStackElementsDown = pNode->m_pLeft->m_nValue - (m_nStackCurrentDepth * 4);
            int bOperateOnStackPointer = 1;
            if (pNode->m_pLeft->m_nValue < m_nGlobalVariableSize && m_bGlobalVariableDefinition == 0)
            {
                bOperateOnStackPointer = 0;
                nStackElementsDown = pNode->m_pLeft->m_nValue - m_nGlobalVariableSize;
            }

            if (m_bCompileSymbolicOutput == 0)
            {
                if (pNode->m_nType == NODE_POST_INCREMENT)
                {
                    if (bOperateOnStackPointer == 1)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_INCISP;
                    else
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_INCIBP;
                }
                else
                {
                    if (bOperateOnStackPointer == 1)
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_DECISP;
                    else
                        m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_DECIBP;
                }
                m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_INTEGER;
                m_pCompiledCode[m_nCompiledCodeLocation + 2] = static_cast<char>(nStackElementsDown >> 24);
                m_pCompiledCode[m_nCompiledCodeLocation + 3] = static_cast<char>(nStackElementsDown >> 16);
                m_pCompiledCode[m_nCompiledCodeLocation + 4] = static_cast<char>(nStackElementsDown >> 8);
                m_pCompiledCode[m_nCompiledCodeLocation + 5] = static_cast<char>(nStackElementsDown);
                m_nCompiledCodeLocation += 6;
            }
            else
            {
                PrintBinaryAddress();
                if (pNode->m_nType == NODE_POST_INCREMENT)
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "INCI");
                else
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "DECI");
                if (bOperateOnStackPointer == 1)
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH + 4, "SP ");
                else
                    sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH + 4, "BP ");
                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH + 7,
                        "%08x\n", nStackElementsDown);
                m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 16;
            }
            m_nBinaryCodeOffset += 6;
            return 0;
        }
        return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_STATE_IN_COMPILER, pNode);
    }

    if (pNode->m_nType == NODE_CASE)
        return 0;

    if (pNode->m_nType == NODE_DEFAULT)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_SC_DEFAULT_%08x"), m_nSwitchIdentifier);
            AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
        }
        else
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_SC_DEFAULT_%08x:\n", m_nSwitchIdentifier);
            m_nCompiledCodeLocation += 22;
        }

        if (m_nSwitchStackDepth + 1 != m_nStackCurrentDepth)
            return OutputWalkTreeError(-SCRIPT_ERROR_SKIPPING_DECLARATION_VIA_DEFAULT_STATEMENT_DISALLOWED, pNode);
        return 0;
    }

    if (pNode->m_nType == NODE_BREAK)
    {
        int nIdentifierBreak;
        if (m_nSwitchIdentifier > m_nLoopIdentifier)
            nIdentifierBreak = m_nSwitchIdentifier;
        else
            nIdentifierBreak = m_nLoopIdentifier;

        if (nIdentifierBreak == 0)
            return OutputWalkTreeError(-SCRIPT_ERROR_BREAK_OUTSIDE_OF_LOOP_OR_CASE_STATEMENT, pNode);

        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;

            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_BR_%08x"), nIdentifierBreak);
            AddSymbolToQueryList(sLabel, m_nCompiledCodeLocation + 2);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "JMP _BR_%08x\n", nIdentifierBreak);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 17;
        }
        m_nBinaryCodeOffset += 6;
        return 0;
    }

    if (pNode->m_nType == NODE_CONTINUE)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_JMP;
            m_pCompiledCode[m_nCompiledCodeLocation + 1] = NCS_TYPE_NONE;

            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_CN_%08x"), m_nLoopIdentifier);
            AddSymbolToQueryList(sLabel, m_nCompiledCodeLocation + 2);
            m_nCompiledCodeLocation += 6;
        }
        else
        {
            PrintBinaryAddress();
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                    "JMP _CN_%08x\n", m_nLoopIdentifier);
            m_nCompiledCodeLocation += SYMBOLIC_ADDRESS_WIDTH + 17;
        }
        m_nBinaryCodeOffset += 6;
        return 0;
    }

    if (pNode->m_nType == NODE_CONTINUE_TARGET)
    {
        if (m_bCompileSymbolicOutput == 0)
        {
            CExoString sLabel;
            sLabel.Format(const_cast<char*>("_CN_%08x"), m_nLoopIdentifier);
            AddSymbolToLabelList(sLabel, m_nCompiledCodeLocation);
        }
        else
        {
            sprintf(m_pCompiledCode + m_nCompiledCodeLocation, "_CN_%08x:\n", m_nLoopIdentifier);
            m_nCompiledCodeLocation += 14;
        }
        return 0;
    }

    return OutputWalkTreeError(-SCRIPT_ERROR_UNKNOWN_OPERATION_IN_SEMANTIC_CHECK, pNode);
}

// Looks a field up in the built-in type table: finds the type by name, then the field inside it.
int CScriptCompilerInternal::GetStructureField(const CExoString& sStructureName,
                                               const CExoString& sFieldName)
{
    for (int i = 0; i < m_nStructureCount; ++i) {
        if (sStructureName == m_pStructureList[i].m_sName) {
            for (int j = m_pStructureList[i].m_nFirstField; j <= m_pStructureList[i].m_nLastField; ++j) {
                if (sFieldName == m_pStructureFieldList[j].m_sName)
                    return j;
            }
            return -SCRIPT_ERROR_UNDEFINED_FIELD_IN_STRUCTURE;
        }
    }
    return -SCRIPT_ERROR_UNDEFINED_STRUCTURE;
}

// Does this if/else subtree return on every path? Recursive over the parse tree.
int CScriptCompilerInternal::FoundReturnStatementOnAllBranches(CScriptParseTreeNode* pNode)
{
    if (pNode == 0)
        return 0;

    switch (pNode->m_nType) {
    case NODE_IF_CHOICE:
        if (FoundReturnStatementOnAllBranches(pNode->m_pLeft) != 1)
            break;
        if (FoundReturnStatementOnAllBranches(pNode->m_pRight) != 1)
            break;
        return 1;
    case NODE_COMPOUND_STATEMENT:
    case NODE_STATEMENT:
    case NODE_STATEMENT_LIST:
    case NODE_IF_BLOCK:
        if (FoundReturnStatementOnAllBranches(pNode->m_pLeft) == 1)
            return 1;
        return FoundReturnStatementOnAllBranches(pNode->m_pRight) == 1;
    case NODE_RETURN:
        return 1;
    }
    return 0;
}

// Pushes every field of the named structure onto the type stack.
void CScriptCompilerInternal::AddStructureToStack(const CExoString& sName, int nFlags)
{
    int j;
    int i;
    int nStackType;
    for (i = 0; i < m_nStructureCount; i++)
    {
        if (sName == m_pStructureList[i].m_sName)
        {
            for (j = m_pStructureList[i].m_nFirstField; j <= m_pStructureList[i].m_nLastField; j++)
            {
                int nType = m_pStructureFieldList[j].m_nType;

                if (nType == KEYWORD_INT || nType == KEYWORD_FLOAT || nType == KEYWORD_STRING || nType == KEYWORD_OBJECT ||
                    (nType >= KEYWORD_ENGINE_STRUCTURE0 && nType <= KEYWORD_ENGINE_STRUCTURE9))
                {
                    if (nType == KEYWORD_INT)
                        nStackType = NCS_TYPE_INTEGER;
                    else if (nType == KEYWORD_FLOAT)
                        nStackType = NCS_TYPE_FLOAT;
                    else if (nType == KEYWORD_STRING)
                        nStackType = NCS_TYPE_STRING;
                    else if (nType == KEYWORD_OBJECT)
                        nStackType = NCS_TYPE_OBJECT;
                    else if (nType >= KEYWORD_ENGINE_STRUCTURE0 && nType <= KEYWORD_ENGINE_STRUCTURE9)
                        nStackType = nType - (KEYWORD_ENGINE_STRUCTURE0 - NCS_TYPE_ENGINE_STRUCTURE0);

                    m_aStackTypes[m_nStackCurrentDepth] = static_cast<char>(nStackType);
                    m_nStackCurrentDepth++;

                    if (nFlags == 1)
                    {
                        if (m_bCompileSymbolicOutput != 0)
                        {
                            PrintBinaryAddress();

                            if (nType == KEYWORD_INT)
                            {
                                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDI\n");
                                m_nCompiledCodeLocation += 20;
                            }
                            else if (nType == KEYWORD_FLOAT)
                            {
                                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDF\n");
                                m_nCompiledCodeLocation += 20;
                            }
                            else if (nType == KEYWORD_STRING)
                            {
                                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDS\n");
                                m_nCompiledCodeLocation += 20;
                            }
                            else if (nType == KEYWORD_OBJECT)
                            {
                                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH, "RSADDO\n");
                                m_nCompiledCodeLocation += 20;
                            }
                            else if (nType >= KEYWORD_ENGINE_STRUCTURE0 && nType <= KEYWORD_ENGINE_STRUCTURE9)
                            {
                                sprintf(m_pCompiledCode + m_nCompiledCodeLocation + SYMBOLIC_ADDRESS_WIDTH,
                                        "RSADDP%1d\n", nType - KEYWORD_ENGINE_STRUCTURE0);
                                m_nCompiledCodeLocation += 21;
                            }
                        }
                        else
                        {
                            m_pCompiledCode[m_nCompiledCodeLocation] = NCS_OP_RSADD;
                            m_pCompiledCode[m_nCompiledCodeLocation + 1] = static_cast<char>(nStackType);
                            m_nCompiledCodeLocation += 2;
                        }
                        m_nBinaryCodeOffset += 2;
                    }
                }
                else if (nType == KEYWORD_STRUCT)
                {
                    AddStructureToStack(m_pStructureFieldList[j].m_sStructureName, nFlags);
                }
            }
        }
    }
}
