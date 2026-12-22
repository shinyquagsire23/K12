// CScriptCompilerInternal's identifier file: reading nwscript.nss into the engine's action and
// constant table.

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

int CScriptCompilerInternal::GenerateIdentifierList()
{
    if (m_nTokenType == KEYWORD_INT ||
        m_nTokenType == KEYWORD_ACTION ||
        m_nTokenType == KEYWORD_OBJECT ||
        m_nTokenType == KEYWORD_STRING ||
        m_nTokenType == KEYWORD_FLOAT ||
        m_nTokenType == KEYWORD_VECTOR ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 0 ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 1 ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 2 ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 3 ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 4 ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 5 ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 6 ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 7 ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 8 ||
        m_nTokenType == KEYWORD_ENGINE_STRUCTURE0 + 9 ||
        m_nTokenType == KEYWORD_VOID)
    {
        if (m_nIdentifierListState == IDLIST_IDLE)
        {
            m_nIdentifierListState = IDLIST_RETURN_TYPE;
            m_nIdentifierListReturnType = m_nTokenType;
            return 0;
        }
        else if (m_nIdentifierListState == IDLIST_PARAMETERS)
        {
            int nValue = m_pIdentifierList[m_nIdentifierCount - 1].m_nParameterCount;

            if (nValue == m_pIdentifierList[m_nIdentifierCount - 1].m_nParameterSpace)
            {
                int nReturnValue = m_pIdentifierList[m_nIdentifierCount - 1].ExpandParameterSpace();
                if (nReturnValue < 0)
                {
                    return nReturnValue;
                }
            }

            m_pIdentifierList[m_nIdentifierCount - 1].m_pParameterTypes[nValue] = static_cast<char>(m_nTokenType);

            if (m_nTokenType == KEYWORD_VECTOR)
            {
                m_pIdentifierList[m_nIdentifierCount - 1].m_pParameterTypes[nValue] = static_cast<char>(KEYWORD_STRUCT);
                m_pIdentifierList[m_nIdentifierCount - 1].m_pParameterStructureNames[nValue] = "vector";
            }

            m_pIdentifierList[m_nIdentifierCount - 1].m_pOptionalParameterFlags[nValue] = 0;
            m_pIdentifierList[m_nIdentifierCount - 1].m_nParameterCount = nValue + 1;
            return 0;
        }
        else
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }
    }

    if (m_nTokenType == KEYWORD_DEFINE)
    {
        if (m_nIdentifierListState == IDLIST_IDLE)
        {
            m_nIdentifierListState = IDLIST_DEFINE;
            return 0;
        }
        else
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }
    }

    if (m_nTokenType == KEYWORD_ENGINE_NUM_STRUCTURES)
    {
        if (m_nIdentifierListState == IDLIST_DEFINE)
        {
            m_nIdentifierListState = IDLIST_ENGINE_NUM_STRUCTURES;
            return 0;
        }
        else
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }
    }

    if (m_nTokenType == KEYWORD_ENGINE_STRUCTURE)
    {
        if (m_nIdentifierListState == IDLIST_DEFINE)
        {
            m_nIdentifierListState = IDLIST_ENGINE_STRUCTURE;

            m_nIdentifierListEngineStructure = static_cast<int>(m_szTokenText[17] - '0');

            if (m_nIdentifierListEngineStructure < 0 ||
                m_nIdentifierListEngineStructure >= ENGINE_STRUCTURE_COUNT)
            {
                return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
            }
            return 0;
        }
        else
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }
    }

    if (m_nTokenType == TOKEN_ASSIGN)
    {
        if (m_nIdentifierListState == IDLIST_NAME)
        {
            m_nIdentifierListState = IDLIST_CONSTANT_VALUE;
            m_pIdentifierList[m_nIdentifierCount - 1].m_nIdentifierType = IDENTIFIER_TYPE_CONSTANT;
            return 0;
        }
        else if (m_nIdentifierListState == IDLIST_PARAMETERS)
        {
            m_nIdentifierListState = IDLIST_PARAMETER_DEFAULT;
            return 0;
        }
        else
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }
    }

    if (m_nTokenType == TOKEN_VARIABLE)
    {
        if (m_nIdentifierListState == IDLIST_ENGINE_STRUCTURE)
        {
            m_pEngineStructureValid[m_nIdentifierListEngineStructure] = 1;
            m_szTokenText[m_nTokenLength] = 0;
            m_pEngineStructureNames[m_nIdentifierListEngineStructure].Format(const_cast<char*>("%s"), m_szTokenText);

            m_nIdentifierListState = IDLIST_IDLE;
            return 0;
        }

        if (m_nIdentifierListState == IDLIST_RETURN_TYPE)
        {
            m_nIdentifierListState = IDLIST_NAME;
            m_pIdentifierList[m_nIdentifierCount].m_nIdentifierType = IDENTIFIER_TYPE_FUNCTION;

            if (m_nIdentifierListReturnType == KEYWORD_INT)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_INTEGER_IDENTIFIER;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_OBJECT)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_OBJECT_IDENTIFIER;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_FLOAT)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_FLOAT_IDENTIFIER;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_STRING)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_STRING_IDENTIFIER;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 0)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 0;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 1)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 1;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 2)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 2;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 3)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 3;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 4)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 4;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 5)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 5;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 6)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 6;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 7)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 7;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 8)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 8;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_ENGINE_STRUCTURE0 + 9)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_ENGINE_STRUCTURE0_IDENTIFIER + 9;
            }
            else if (m_nIdentifierListReturnType == KEYWORD_VECTOR)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_STRUCTURE_IDENTIFIER;
                m_pIdentifierList[m_nIdentifierCount].m_sReturnStructureName = "vector";
            }
            else if (m_nIdentifierListReturnType == KEYWORD_VOID)
            {
                m_pIdentifierList[m_nIdentifierCount].m_nReturnType = TOKEN_VOID_IDENTIFIER;
            }
            else
            {
                return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
            }

            m_szTokenText[m_nTokenLength] = 0;
            m_pIdentifierList[m_nIdentifierCount].m_sName.Format(const_cast<char*>("%s"), m_szTokenText);
            m_pIdentifierList[m_nIdentifierCount].m_nNameLength = m_nTokenLength;

            m_pIdentifierList[m_nIdentifierCount].m_nCodeOffset = -1;
            m_pIdentifierList[m_nIdentifierCount].m_nCodeEnd = -1;
            m_pIdentifierList[m_nIdentifierCount].m_nOutputStart = -1;
            m_pIdentifierList[m_nIdentifierCount].m_nOutputEnd = -1;

            ++m_nIdentifierCount;
            if (m_nIdentifierCount >= IDENTIFIER_LIST_COUNT)
            {
                return -SCRIPT_ERROR_IDENTIFIER_LIST_FULL;
            }

            return 0;
        }
        else if (m_nIdentifierListState != IDLIST_PARAMETERS)
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }

        return 0;
    }

    if (m_nTokenType == TOKEN_END_OF_SOURCE)
    {
        return 0;
    }

    if (m_nTokenType == TOKEN_MINUS)
    {
        if (m_nIdentifierListState == IDLIST_CONSTANT_VALUE)
        {
            m_pIdentifierList[m_nIdentifierCount - 1].m_nIntegerData = -1;
        }
        if (m_nIdentifierListState == IDLIST_PARAMETER_DEFAULT)
        {
            m_pIdentifierList[m_nIdentifierCount - 1].m_nIntegerData = -1;
        }
        return 0;
    }

    int nCount;

    if (m_nTokenType == TOKEN_NUMBER)
    {
        if (m_nIdentifierListState == IDLIST_ENGINE_NUM_STRUCTURES)
        {
            int nValue = 0;
            for (nCount = 0; nCount < m_nTokenLength; ++nCount)
            {
                nValue = nValue * 10 + (m_szTokenText[nCount] - '0');
            }

            if (nValue >= ENGINE_STRUCTURE_COUNT)
            {
                nValue = ENGINE_STRUCTURE_COUNT;
            }

            if (nValue < 0)
            {
                nValue = 1;
            }

            m_nEngineStructureCount = nValue;

            if (m_pEngineStructureValid != NULL)
            {
                delete[] m_pEngineStructureValid;
            }

            m_pEngineStructureValid = new int[nValue];
            for (int nStructure = 0; nStructure < nValue; ++nStructure)
            {
                m_pEngineStructureValid[nStructure] = 0;
            }

            if (m_pEngineStructureNames != NULL)
            {
                delete[] m_pEngineStructureNames;
            }
            m_pEngineStructureNames = new CExoString[nValue];

            m_nIdentifierListState = IDLIST_IDLE;
            return 0;
        }

        if (m_bCompileIdentifierConstants == 0 &&
            m_nIdentifierListState == IDLIST_CONSTANT_VALUE)
        {
            return 0;
        }

        int nLoc = m_nIdentifierCount - 1;

        if (m_nIdentifierListState == IDLIST_CONSTANT_VALUE)
        {
            m_nIdentifierListState = IDLIST_CONSTANT_DONE;

            if (m_pIdentifierList[nLoc].m_nReturnType != TOKEN_INTEGER_IDENTIFIER ||
                m_pIdentifierList[nLoc].m_nIdentifierType != IDENTIFIER_TYPE_CONSTANT)
            {
                return -SCRIPT_ERROR_NON_INTEGER_ID_FOR_INTEGER_CONSTANT;
            }
        }
        else if (m_nIdentifierListState != IDLIST_PARAMETER_DEFAULT)
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }

        int nSign = 1;
        if (m_pIdentifierList[nLoc].m_nIntegerData == -1)
        {
            m_pIdentifierList[nLoc].m_nIntegerData = 0;
            nSign = -1;
        }

        nCount = 0;
        if (m_szTokenText[nCount] == '-')
        {
            nSign *= -1;
            ++nCount;
        }

        int nValue = 0;
        for (; nCount < m_nTokenLength; ++nCount)
        {
            nValue = nValue * 10 + (m_szTokenText[nCount] - '0');
        }

        if (m_nIdentifierListState == IDLIST_CONSTANT_DONE)
        {
            m_pIdentifierList[nLoc].m_nIntegerData = nSign * nValue;
            m_szTokenText[m_nTokenLength] = 0;

            if (nSign == -1)
            {
                m_pIdentifierList[nLoc].m_sStringData.Format(const_cast<char*>("-%s"), m_szTokenText);
            }
            else
            {
                m_pIdentifierList[nLoc].m_sStringData.Format(const_cast<char*>("%s"), m_szTokenText);
            }
        }
        else if (m_nIdentifierListState == IDLIST_PARAMETER_DEFAULT)
        {
            m_nIdentifierListState = IDLIST_PARAMETERS;
            int nLoc2 = m_pIdentifierList[nLoc].m_nParameterCount - 1;
            m_pIdentifierList[nLoc].m_pOptionalParameterFlags[nLoc2] = 1;
            m_pIdentifierList[nLoc].m_pOptionalParameterIntegerData[nLoc2] = nSign * nValue;
        }

        return 0;
    }

    if (m_nTokenType == TOKEN_FLOAT)
    {
        if (m_bCompileIdentifierConstants == 0 &&
            m_nIdentifierListState == IDLIST_CONSTANT_VALUE)
        {
            return 0;
        }

        int nLoc = m_nIdentifierCount - 1;

        if (m_nIdentifierListState == IDLIST_CONSTANT_VALUE)
        {
            m_nIdentifierListState = IDLIST_CONSTANT_DONE;

            if (m_pIdentifierList[nLoc].m_nReturnType != TOKEN_FLOAT_IDENTIFIER ||
                m_pIdentifierList[nLoc].m_nIdentifierType != IDENTIFIER_TYPE_CONSTANT)
            {
                return -SCRIPT_ERROR_NON_FLOAT_ID_FOR_FLOAT_CONSTANT;
            }
        }
        else if (m_nIdentifierListState != IDLIST_PARAMETER_VECTOR &&
                 m_nIdentifierListState != IDLIST_CONSTANT_VECTOR &&
                 m_nIdentifierListState != IDLIST_PARAMETER_DEFAULT)
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }

        float fSign = 1.0f;
        if (m_pIdentifierList[nLoc].m_nIntegerData == -1)
        {
            m_pIdentifierList[nLoc].m_nIntegerData = 0;
            fSign = -1.0f;
        }

        float fValue = ParseFloatFromTokenString();

        if (m_nIdentifierListState == IDLIST_CONSTANT_DONE)
        {
            m_pIdentifierList[nLoc].m_fFloatData = fSign * fValue;
            m_szTokenText[m_nTokenLength] = 0;

            if (fSign < 0.0f)
            {
                m_pIdentifierList[nLoc].m_sStringData.Format(const_cast<char*>("-%s"), m_szTokenText);
            }
            else
            {
                m_pIdentifierList[nLoc].m_sStringData.Format(const_cast<char*>("%s"), m_szTokenText);
            }
        }
        else if (m_nIdentifierListState == IDLIST_PARAMETER_DEFAULT)
        {
            m_nIdentifierListState = IDLIST_PARAMETERS;
            int nLoc2 = m_pIdentifierList[nLoc].m_nParameterCount - 1;
            m_pIdentifierList[nLoc].m_pOptionalParameterFlags[nLoc2] = 1;
            static_cast<float*>(m_pIdentifierList[nLoc].m_pOptionalParameterFloatData)[nLoc2] = fSign * fValue;
        }
        else if (m_nIdentifierListState == IDLIST_CONSTANT_VECTOR)
        {
            m_pIdentifierList[nLoc].m_fVectorData[m_nIdentifierListVectorComponent] = fSign * fValue;
        }
        else if (m_nIdentifierListState == IDLIST_PARAMETER_VECTOR)
        {
            int nLoc2 = m_pIdentifierList[nLoc].m_nParameterCount - 1;
            m_pIdentifierList[nLoc].m_pOptionalParameterFlags[nLoc2] = 1;
            static_cast<float*>(m_pIdentifierList[nLoc].m_pOptionalParameterVectorData)[nLoc2 * 3 + m_nIdentifierListVectorComponent] = fSign * fValue;
        }

        return 0;
    }

    if (m_nTokenType == TOKEN_STRING)
    {
        if (m_bCompileIdentifierConstants == 0 &&
            m_nIdentifierListState == IDLIST_CONSTANT_VALUE)
        {
            return 0;
        }

        int nLoc = m_nIdentifierCount - 1;

        if (m_nIdentifierListState == IDLIST_CONSTANT_VALUE)
        {
            m_nIdentifierListState = IDLIST_CONSTANT_DONE;

            if (m_pIdentifierList[nLoc].m_nReturnType != TOKEN_STRING_IDENTIFIER ||
                m_pIdentifierList[nLoc].m_nIdentifierType != IDENTIFIER_TYPE_CONSTANT)
            {
                return -SCRIPT_ERROR_NON_STRING_ID_FOR_STRING_CONSTANT;
            }
        }
        else if (m_nIdentifierListState != IDLIST_PARAMETER_DEFAULT)
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }

        if (m_nIdentifierListState == IDLIST_CONSTANT_DONE)
        {
            m_szTokenText[m_nTokenLength] = 0;
            m_pIdentifierList[nLoc].m_sStringData.Format(const_cast<char*>("%s"), m_szTokenText);
        }
        else if (m_nIdentifierListState == IDLIST_PARAMETER_DEFAULT)
        {
            m_nIdentifierListState = IDLIST_PARAMETERS;
            int nLoc2 = m_pIdentifierList[nLoc].m_nParameterCount - 1;
            m_pIdentifierList[nLoc].m_pOptionalParameterFlags[nLoc2] = 1;
            m_szTokenText[m_nTokenLength] = 0;
            m_pIdentifierList[nLoc].m_pOptionalParameterStringData[nLoc2].Format(const_cast<char*>("%s"), m_szTokenText);
        }
        return 0;
    }

    if (m_nTokenType == KEYWORD_OBJECT_SELF)
    {
        if (m_nIdentifierListState != IDLIST_PARAMETER_DEFAULT)
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }

        m_nIdentifierListState = IDLIST_PARAMETERS;
        int nLoc = m_nIdentifierCount - 1;
        int nLoc2 = m_pIdentifierList[nLoc].m_nParameterCount - 1;
        m_pIdentifierList[nLoc].m_pOptionalParameterFlags[nLoc2] = 1;
        m_pIdentifierList[nLoc].m_pOptionalParameterObjectData[nLoc2] = 0;
        return 0;
    }

    if (m_nTokenType == KEYWORD_OBJECT_INVALID)
    {
        if (m_nIdentifierListState != IDLIST_PARAMETER_DEFAULT)
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }

        m_nIdentifierListState = IDLIST_PARAMETERS;
        int nLoc = m_nIdentifierCount - 1;
        int nLoc2 = m_pIdentifierList[nLoc].m_nParameterCount - 1;
        m_pIdentifierList[nLoc].m_pOptionalParameterFlags[nLoc2] = 1;
        m_pIdentifierList[nLoc].m_pOptionalParameterObjectData[nLoc2] = 1;
        return 0;
    }

    if (m_nTokenType == TOKEN_LEFT_SQUARE)
    {
        if (m_nIdentifierListState != IDLIST_PARAMETER_DEFAULT &&
            m_nIdentifierListState != IDLIST_CONSTANT_VALUE)
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }

        m_nIdentifierListVectorComponent = 0;
        if (m_nIdentifierListState == IDLIST_CONSTANT_VALUE)
        {
            m_nIdentifierListState = IDLIST_CONSTANT_VECTOR;
        }
        else
        {
            m_nIdentifierListState = IDLIST_PARAMETER_VECTOR;
        }

        int nLoc = m_nIdentifierCount - 1;
        int nLoc2 = m_pIdentifierList[nLoc].m_nParameterCount - 1;
        m_pIdentifierList[nLoc].m_pOptionalParameterFlags[nLoc2] = 1;
        for (int nLoc3 = 0; nLoc3 < 3; ++nLoc3)
        {
            static_cast<float*>(m_pIdentifierList[nLoc].m_pOptionalParameterVectorData)[nLoc2 * 3 + nLoc3] = 0.0f;
        }
        return 0;
    }

    if (m_nTokenType == TOKEN_RIGHT_SQUARE)
    {
        if (m_nIdentifierListState != IDLIST_PARAMETER_VECTOR &&
            m_nIdentifierListState != IDLIST_CONSTANT_VECTOR)
        {
            return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
        }

        m_nIdentifierListVectorComponent = 0;
        if (m_nIdentifierListState == IDLIST_PARAMETER_VECTOR)
        {
            m_nIdentifierListState = IDLIST_PARAMETERS;
        }
        else
        {
            m_nIdentifierListState = IDLIST_CONSTANT_DONE;
        }

        return 0;
    }

    if (m_nTokenType == TOKEN_SEMICOLON)
    {
        if (m_nIdentifierListState == IDLIST_PARAMETERS)
        {
            int nLoc = m_nIdentifierCount - 1;
            int nLoc2 = m_pIdentifierList[nLoc].m_nParameterCount - 1;

            m_pIdentifierList[nLoc].m_nActionId = m_nNextActionId;
            ++m_nNextActionId;
            m_pIdentifierList[nLoc].m_bImplementationInPlace = 1;

            m_pIdentifierList[nLoc].m_nNonOptionalParameterCount = 0;
            for (int nParameter = nLoc2;
                 nParameter >= 0 && m_pIdentifierList[nLoc].m_nNonOptionalParameterCount == 0;
                 --nParameter)
            {
                if (m_pIdentifierList[nLoc].m_pOptionalParameterFlags[nParameter] == 0)
                {
                    m_pIdentifierList[nLoc].m_nNonOptionalParameterCount = nParameter + 1;
                }
            }
        }
        ++m_nIdentifierBase;

        m_nIdentifierListState = IDLIST_IDLE;
        return 0;
    }

    if (m_nTokenType == TOKEN_LEFT_BRACKET)
    {
        if (m_nIdentifierListState == IDLIST_NAME)
        {
            m_nIdentifierListState = IDLIST_PARAMETERS;
            return 0;
        }
    }

    if (m_nTokenType == TOKEN_RIGHT_BRACKET ||
        m_nTokenType == TOKEN_COMMA)
    {
        return 0;
    }

    return -SCRIPT_ERROR_PARSING_IDENTIFIER_LIST;
}
// Reports a parse failure of the identifier-specification file, with the failing line.
int CScriptCompilerInternal::PrintParseIdentifierFileError(int nLine, int nError)
{
    K2_UNUSED(nLine);
    STR_RES strRes;
    g_pTlkTable->Fetch(static_cast<unsigned int>(-nError), strRes, CTlkTable::GENDER_MALE);

    CExoString sFile(m_includeFiles[0].m_sFileName);
    OutputError(nError, sFile, m_nLine, strRes.text);
    m_includeFiles[0].m_script.UnloadScript();
    return nError;
}

// Loads the identifier-specification script into include level 0 and pumps it through the
// tokenizer.
int CScriptCompilerInternal::ParseIdentifierFile()
{
    int nLoop;
    m_nNextActionId = 0;

    char* pSourceText;
    unsigned int nSize;
    int nResult = m_includeFiles[0].m_script.LoadScript(m_sSourceFile.CStr(), &pSourceText, &nSize);
    if (nResult < 0)
        return PrintParseIdentifierFileError(m_nLine, nResult);

    int nNext;
    int nChar;
    if (nSize < 1)
        nChar = -1;
    else
        nChar = pSourceText[0];
    if (nSize < 2)
        nNext = -1;
    else
        nNext = pSourceText[1];

    unsigned int nIndex = 2;
    while (nChar != -1)
    {
        nResult = ParseNextCharacter(nChar, nNext);
        if (nResult < 0)
        {
            m_includeFiles[0].m_script.UnloadScript();
            return PrintParseIdentifierFileError(m_nLine, nResult);
        }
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
            if (nIndex < nSize)
                nNext = pSourceText[nIndex];
            else
                nNext = -1;
        }
    }

    nResult = ParseNextCharacter(-1, -1);
    m_includeFiles[0].m_script.UnloadScript();
    if (nResult < 0)
        return PrintParseIdentifierFileError(m_nLine, nResult);
    return 0;
}
