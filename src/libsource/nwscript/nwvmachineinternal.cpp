// The NWScript VM, CVirtualMachineInternal, and the operand stack it runs on.
//
// The script-situation array (m_aScriptSituations[8]) is the spine of this file. The VM's own
// constructor and destructor walk it, DeleteScript folded in at each step.

#include "k2stdint.h"
#include "nwvmachineinternal.h"
#include "nwscriptinternal.h"
#include "Vector.h"
#include "resgff.h"
#include "gameobjectarray.h"

#include <string.h>
#include "exostringinline.h"

// The big-endian operands of a compiled instruction, at byte n of the code.
#define SCRIPT_CODE_INTEGER(n) (((pCode[n] << 24) & 0xff000000) + ((pCode[(n) + 1] << 16) & 0x00ff0000) + \
    ((pCode[(n) + 2] << 8) & 0x0000ff00) + (pCode[(n) + 3] & 0x000000ff))
#define SCRIPT_CODE_SHORT(n) (static_cast<short>(((pCode[n] << 8) & 0xff00) + (pCode[(n) + 1] & 0x00ff)))

// A stack cell seen as an integer. The images' copies move the cells as integers although the array is typed void*,
// so the host compilers are told that the two views overlap.
#if defined(__ANDROID__)
typedef intptr_t StackCell;
#else
typedef intptr_t StackCell __attribute__((may_alias));
#endif

enum { SCRIPT_SITUATION_COUNT = 8 };        // m_aScriptSituations
enum { INSTRUCTION_PTR_STACK_SIZE = 128 };  // m_anInstructionPtrs

// One run of ExecuteCode may execute at most this many instructions.
enum { MAX_INSTRUCTIONS = 131071 };

// CopyFromStack copies at most this many cells from each side of the frame, and gives the copy
// STACK_COPY_HEADROOM spare cells.
enum { MAX_STACK_COPY_CELLS = 65536 };
enum { STACK_COPY_HEADROOM = 16 };

CVirtualMachineInternal::CVirtualMachineInternal()
{
    m_nSituationCount = -1;
    m_pCmdImplementer = 0;
    m_sStack.ClearStack();
    m_sStack.m_pOwner = this;
}

CVirtualMachineInternal::~CVirtualMachineInternal()
{
    for (int i = 0; i < SCRIPT_SITUATION_COUNT; i++)
        DeleteScript(&m_aScriptSituations[i]);
}
int CVirtualMachineInternal::DeleteScript(CVirtualMachineScript* pScript)
{
    CVirtualMachineStack* pStack = pScript->m_pStack;
    if (pStack != 0) {
        delete pStack;
        pScript->m_pStack = 0;
    }
    if (pScript->m_sData != 0) {
        delete[] pScript->m_sData;
        pScript->m_sData = 0;
    }
    pScript->m_nStackSize = 0;
    pScript->m_nInstructionPtr = NCS_HEADER_SIZE;
    pScript->m_nSecondaryPtr = 0;
    pScript->m_nDataSize = 0;
    pScript->m_nCRC = 0;
    return 1;
}

void CVirtualMachineInternal::DeleteScriptSituation(CVirtualMachineScript* pSituation)
{
    delete pSituation;
}

void CVirtualMachineInternal::InitializeScript(CVirtualMachineScript* pScript, char* pData, int nSize)
{
    pScript->m_nSituationIndex = 0;
    pScript->m_pStack = 0;
    pScript->m_nStackSize = 0;
    pScript->m_nInstructionPtr = NCS_HEADER_SIZE;
    pScript->m_nSecondaryPtr = 0;
    pScript->m_nDataSize = nSize;
    pScript->m_sData = new char[nSize];
    memcpy(pScript->m_sData, pData, nSize);  // idiom-exempt: a runtime byte count, not a sizeof
    pScript->m_nCRC = 0;
}

// Moves a caller-owned script situation into the array's next free slot and empties the
// source (the stack and image pointers are handed over, not copied). Returns
// -SCRIPT_ERROR_TOO_MANY_LEVELS_OF_RECURSION when the array is full.
int CVirtualMachineInternal::SetUpScriptSituation(CVirtualMachineScript* pSituation)
{
    int nSituationIndex;
    if (pSituation->m_sData == 0) {
        int nResult = ReadScriptFile(&pSituation->m_sName);
        if (nResult != 0)
            return nResult;
        nSituationIndex = 0;
    } else {
        nSituationIndex = pSituation->m_nSituationIndex;
        int nOld = m_nSituationCount;
        m_nSituationCount = nOld + 1;
        if (nOld > SCRIPT_SITUATION_COUNT - 2) {
            m_nSituationCount = nOld;
            return -SCRIPT_ERROR_TOO_MANY_LEVELS_OF_RECURSION;
        }
    }
    m_aScriptSituations[m_nSituationCount].m_nSituationIndex = nSituationIndex;
    m_aScriptSituations[m_nSituationCount].m_sName = pSituation->m_sName;
    m_aScriptSituations[m_nSituationCount].m_pStack = pSituation->m_pStack;
    m_aScriptSituations[m_nSituationCount].m_nStackSize = pSituation->m_nStackSize;
    m_aScriptSituations[m_nSituationCount].m_nInstructionPtr = pSituation->m_nInstructionPtr;
    m_aScriptSituations[m_nSituationCount].m_nSecondaryPtr = pSituation->m_nSecondaryPtr;
    m_aScriptSituations[m_nSituationCount].m_nCRC = pSituation->m_nCRC;
    if (pSituation->m_sData != 0) {
        m_aScriptSituations[m_nSituationCount].m_sData = pSituation->m_sData;
        m_aScriptSituations[m_nSituationCount].m_nDataSize = pSituation->m_nDataSize;
    }
    pSituation->m_pStack = 0;
    pSituation->m_sData = 0;
    return 0;
}

// Compiles the named script into the next situation slot and runs it, holding the stack
// pointer the script must return to.
int CVirtualMachineInternal::RunScript(CExoString* pScriptName, unsigned long long objectId,
                                       int nParam)
{
    if (pScriptName == 0 || pScriptName->IsEmpty() == 1)
        return 0;

    // -1 is "no situation live": the very first entry re-seats the embedding VM's own stack.
    if (m_nSituationCount == -1) {
        m_sStack.ClearStack();
        m_sStack.m_pOwner = this;
        m_nInstructionsExecuted = 0;
        m_nInstructionPtr = 0;
    }

    if (ReadScriptFile(pScriptName) == 0) {
        K2_ASSUME(m_nSituationCount >= 0 && m_nSituationCount < SCRIPT_SITUATION_COUNT);   // ReadScriptFile pushed a slot, refusing an 8th
        m_aScriptSituations[m_nSituationCount].m_nCRC = 0;
        m_anScriptParam[m_nSituationCount] = nParam;
        m_anScriptOid[m_nSituationCount] = objectId;
        if (m_pCmdImplementer != 0) {
            m_pCmdImplementer->RunScriptCallback(*pScriptName);
            m_pCmdImplementer->m_nScriptRunArg = m_anScriptParam[m_nSituationCount];
            m_pCmdImplementer->m_oidSelf = m_anScriptOid[m_nSituationCount];
        }

        int nSpBefore = static_cast<int>(m_sStack.m_nStackPointer);
        int nResult = RunScriptFile(0);
        DeleteScript(&m_aScriptSituations[m_nSituationCount]);
        m_nSituationCount--;
        // Restore the frame the script was entered with, now that the finished one is gone.
        if (m_nSituationCount != -1 && m_pCmdImplementer != 0) {
            K2_ASSUME(m_nSituationCount >= 0 && m_nSituationCount < SCRIPT_SITUATION_COUNT - 1);   // the popped slot was 1..7
            m_pCmdImplementer->m_nScriptRunArg = m_anScriptParam[m_nSituationCount];
            m_pCmdImplementer->m_oidSelf = m_anScriptOid[m_nSituationCount];
        }
        if (nResult == 0) {
            if (m_nSituationCount != -1)
                pScriptName->CStr();
            // Exactly one value left above where the script started is its return value; a stack
            // that came back level means it produced nothing, and anything else is a runaway,
            // trimmed away without being read.
            if (static_cast<int>(m_sStack.m_nStackPointer) == nSpBefore + 1) {
                if (m_sStack.m_pTypeData[nSpBefore] == NCS_TYPE_INTEGER) {
                    m_nReturnValueType = NCS_TYPE_INTEGER;
                    m_pReturnValue = m_sStack.m_pValueData[nSpBefore];
                }
                m_sStack.SetStackPointer(nSpBefore);
                if (m_nSituationCount == -1)
                    m_sStack.ClearStack();
                return 1;
            }
            if (static_cast<int>(m_sStack.m_nStackPointer) == nSpBefore) {
                if (m_nSituationCount == -1)
                    m_sStack.ClearStack();
                return 1;
            }
            m_sStack.SetStackPointer(nSpBefore);
            if (m_nSituationCount == -1)
                m_sStack.ClearStack();
            return 0;
        }
        if (m_nSituationCount != -1)
            pScriptName->CStr();
        return 0;
    }
    if (m_nSituationCount != -1)
        pScriptName->CStr();
    return 0;
}

// Runs one saved situation: re-seats the operand stack from the situation's own saved copy,
// publishes the (oid, param) pair to the command implementer, then executes the
// image at the new slot.
int CVirtualMachineInternal::RunScriptSituation(CVirtualMachineScript* pSituation,
                                                unsigned long long objectId, int nParam)
{
    m_sStack.ClearStack();
    m_sStack.m_nStackPointer = pSituation->m_pStack->m_nStackPointer;
    m_sStack.m_nCapacity = pSituation->m_pStack->m_nCapacity;
    m_sStack.m_pOwner = this;
    m_sStack.CopyFromStack(pSituation->m_pStack, 0, 0);
    if (pSituation->m_pStack != 0) {
        delete pSituation->m_pStack;
        pSituation->m_pStack = 0;
    }
    m_nInstructionPtr = 0;
    m_nInstructionsExecuted = 0;

    if (SetUpScriptSituation(pSituation) != 0) {
        delete pSituation;
        return 0;
    }
    // m_nCRC is the slot's "already torn down" flag: DeleteScript just cleared it, so a set flag
    // means SetUpScriptSituation only bumped the counter and wrote nothing usable -- undo the slot.
    if (m_aScriptSituations[m_nSituationCount].m_nCRC != 0) {
        DeleteScript(&m_aScriptSituations[m_nSituationCount]);
        m_nSituationCount--;
        delete pSituation;
        return 0;
    }

    m_anScriptParam[m_nSituationCount] = nParam;
    m_anScriptOid[m_nSituationCount] = objectId;
    if (m_pCmdImplementer != 0) {
        m_pCmdImplementer->m_nScriptRunArg = m_anScriptParam[m_nSituationCount];
        m_pCmdImplementer->m_oidSelf = m_anScriptOid[m_nSituationCount];
    }

    // m_nInstructionPtr, not m_nDataSize: the situation's own image address is what RunScriptFile reads.
    int nResult = RunScriptFile(pSituation->m_nInstructionPtr);
    DeleteScript(&m_aScriptSituations[m_nSituationCount]);
    m_nSituationCount--;
    delete pSituation;
    return nResult == 0;
}

// Interprets NWScript bytecode in one loop over the opcode stream, each arm reading its operands
// off m_sStack, doing its operation, and advancing *pnOffset by the opcode's own encoded length.
//
// The operand stack's cells are 8 bytes with a type tag byte per cell (m_pTypeData): one of the
// single NCS types, NCS_TYPE_INTEGER ... NCS_TYPE_OBJECT (a string cell owns a heap CExoString) or
// an engine structure owned by m_pCmdImplementer. A binary operator's type byte (nType) names the
// operand pair instead, NCS_TYPE_INTEGER_INTEGER and on.
//
// Returns 0, or a negated SCRIPT_ERROR_* strref. SCRIPT_ERROR_INVALID_AUX_CODE is a type byte the
// opcode does not take; SCRIPT_ERROR_STACK_OVERFLOW also covers a missing command implementer and a
// full instruction-pointer table; SCRIPT_ERROR_STACK_UNDERFLOW also covers a bad frame pointer.
int CVirtualMachineInternal::ExecuteCode(int* pnOffset, char* pCode, int nSize)
{
    for (;;)
    {
        if (*pnOffset == -1)
        {
            break;
        }
        if (*pnOffset + 1 >= nSize)
        {
            return -SCRIPT_ERROR_IP_OUT_OF_CODE_SEGMENT;
        }
        if (++m_nInstructionsExecuted > MAX_INSTRUCTIONS)
        {
            return -SCRIPT_ERROR_TOO_MANY_INSTRUCTIONS;
        }
        unsigned char nOpcode = pCode[*pnOffset];
        unsigned char nType = pCode[*pnOffset + 1];

        switch (nOpcode)
        {
        // Copy cells from the top of the stack down into the frame.
        case NCS_OP_CPDOWNSP:
        case NCS_OP_CPDOWNBP:
            {
                int nOffset = SCRIPT_CODE_INTEGER(*pnOffset + 2);
                short nCount = SCRIPT_CODE_SHORT(*pnOffset + 6);
                int nDestination K2_UNSET;
                if (nOpcode == NCS_OP_CPDOWNSP)
                {
                    nDestination = static_cast<int>(m_sStack.m_nStackPointer) - (-nOffset >> 2);
                }
                else if (nOpcode == NCS_OP_CPDOWNBP)
                {
                    nDestination = static_cast<int>(m_sStack.m_nBasePointer) - (-nOffset >> 2);
                }
                nCount >>= 2;
                if (nDestination < 0)
                {
                    return -SCRIPT_ERROR_STACK_UNDERFLOW;
                }
                for (int i = 0; i < nCount; ++i)
                {
                    m_sStack.AssignLocationToLocation(static_cast<int>(m_sStack.m_nStackPointer) + i - nCount, nDestination + i);
                }
                *pnOffset += 8;
            }
            break;
        // Reserve one cell and seed it with the type's zero.
        case NCS_OP_RSADD:
            if (nType == NCS_TYPE_INTEGER)
            {
                if (!StackPushInteger(0)) return -SCRIPT_ERROR_STACK_OVERFLOW;
            }
            else if (nType == NCS_TYPE_FLOAT)
            {
                if (!StackPushFloat(0.0f)) return -SCRIPT_ERROR_STACK_OVERFLOW;
            }
            else if (nType == NCS_TYPE_STRING)
            {
                CExoString sValue("");
                if (!StackPushString(sValue)) return -SCRIPT_ERROR_STACK_OVERFLOW;
            }
            else if (nType == NCS_TYPE_OBJECT)
            {
                if (!StackPushObject(OBJECT_INVALID)) return -SCRIPT_ERROR_STACK_OVERFLOW;
            }
            else if (nType >= NCS_TYPE_ENGINE_STRUCTURE0 && nType <= NCS_TYPE_ENGINE_STRUCTURE9)
            {
                if (!StackPushEngineStructure(nType - NCS_TYPE_ENGINE_STRUCTURE0, 0)) return -SCRIPT_ERROR_STACK_OVERFLOW;
            }
            else return -SCRIPT_ERROR_INVALID_AUX_CODE;
            *pnOffset += 2;
            break;
        // Copy cells of the frame onto the top of the stack.
        case NCS_OP_CPTOPSP:
        case NCS_OP_CPTOPBP:
            {
                int nOffset = SCRIPT_CODE_INTEGER(*pnOffset + 2);
                short nCount = SCRIPT_CODE_SHORT(*pnOffset + 6);
                int nSource K2_UNSET;
                if (nOpcode == NCS_OP_CPTOPSP)
                {
                    nSource = static_cast<int>(m_sStack.m_nStackPointer) - (-nOffset >> 2);
                }
                else if (nOpcode == NCS_OP_CPTOPBP)
                {
                    nSource = static_cast<int>(m_sStack.m_nBasePointer) - (-nOffset >> 2);
                }
                nCount >>= 2;
                if (nSource < 0) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nDestination = static_cast<int>(m_sStack.m_nStackPointer);
                for (int i = 0; i < nCount; ++i)
                {
                    m_sStack.AssignLocationToLocation(nSource + i, nDestination + i);
                }
                *pnOffset += 8;
            }
            break;
        // A literal baked into the instruction, typed by nType.
        case NCS_OP_CONST:
            if (nType == NCS_TYPE_INTEGER)
            {
                int nValue = SCRIPT_CODE_INTEGER(*pnOffset + 2);
                if (!StackPushInteger(nValue)) return -SCRIPT_ERROR_STACK_OVERFLOW;
                *pnOffset += 6;
            }
            else if (nType == NCS_TYPE_OBJECT)
            {
                int nObject = SCRIPT_CODE_INTEGER(*pnOffset + 2);
                unsigned long long oidObject = OBJECT_INVALID;
                // A zero id means "this situation's object"; every other value pushes OBJECT_INVALID.
                if (nObject == 0 &&
                         m_anScriptParam[m_nSituationCount] == 1)
                {
                    oidObject = m_anScriptOid[m_nSituationCount];
                }
                if (!StackPushObject(oidObject)) return -SCRIPT_ERROR_STACK_OVERFLOW;
                *pnOffset += 6;
            }
            else if (nType == NCS_TYPE_FLOAT)
            {
                int nBits = SCRIPT_CODE_INTEGER(*pnOffset + 2);
                if (!StackPushFloat(*reinterpret_cast<float*>(&nBits))) return -SCRIPT_ERROR_STACK_OVERFLOW;
                *pnOffset += 6;
            }
            else if (nType == NCS_TYPE_STRING)
            {
                int i = 0;
                CExoString sValue;
                short nCount = SCRIPT_CODE_SHORT(*pnOffset + 2);
                char* sText = new char[nCount + 1];
                for (i = 0; i < nCount; ++i)
                {
                    sText[i] = pCode[*pnOffset + i + 4];
                }
                sText[nCount] = 0;
                sValue.Format(const_cast<char*>("%s"), sText);
                delete[] sText;
                if (!StackPushString(sValue)) return -SCRIPT_ERROR_STACK_OVERFLOW;
                *pnOffset += i + 4;
            }
            else
            {
                return -SCRIPT_ERROR_INVALID_AUX_CODE;
            }
            break;
        // Hand the command to the implementer.
        case NCS_OP_ACTION:
            {
                if (!m_pCmdImplementer) return -SCRIPT_ERROR_COMMAND_IMPLEMENTER_NOT_SET;
                unsigned char nArguments = pCode[*pnOffset + 4];
                short nCommand = SCRIPT_CODE_SHORT(*pnOffset + 2);
                int nResult = m_pCmdImplementer->ExecuteCommand(nCommand, nArguments);
                if (nResult < 0) return nResult;
                *pnOffset += 5;
            }
            break;
        case NCS_OP_LOGANDII:
            {
                if (nType != NCS_TYPE_INTEGER_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nLeft && nRight) StackPushInteger(1);
                else StackPushInteger(0);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_LOGORII:
            {
                if (nType != NCS_TYPE_INTEGER_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nLeft || nRight) StackPushInteger(1);
                else StackPushInteger(0);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_INCORII:
            {
                if (nType != NCS_TYPE_INTEGER_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                StackPushInteger(nLeft | nRight);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_EXCORII:
            {
                if (nType != NCS_TYPE_INTEGER_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                StackPushInteger(nLeft ^ nRight);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_BOOLANDII:
            {
                if (nType != NCS_TYPE_INTEGER_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                StackPushInteger(nLeft & nRight);
                *pnOffset += 2;
            }
            break;
        // Compare nCount cell pairs. CompareNoCase returns 1 when the strings are equal.
        case NCS_OP_EQUAL:
        case NCS_OP_NEQUAL:
            {
                if (!(nType == NCS_TYPE_INTEGER_INTEGER || nType == NCS_TYPE_FLOAT_FLOAT ||
                      nType == NCS_TYPE_OBJECT_OBJECT || nType == NCS_TYPE_STRING_STRING ||
                      nType == NCS_TYPE_STRUCT_STRUCT ||
                      (nType >= NCS_TYPE_ENGINE_STRUCTURE0_PAIR && nType <= NCS_TYPE_ENGINE_STRUCTURE9_PAIR)))
                    return -SCRIPT_ERROR_INVALID_AUX_CODE;
                short nCount = 4;
                if (nType == NCS_TYPE_STRUCT_STRUCT)
                {
                    nCount = SCRIPT_CODE_SHORT(*pnOffset + 2);
                }
                int nTop = static_cast<int>(m_sStack.m_nStackPointer);
                int bEqual = 1;
                if (nTop < (nCount >> 1)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                nCount >>= 2;
                for (int i = 0; i < nCount; ++i)
                {
                    --nTop;
                    int nValueType = m_sStack.m_pTypeData[nTop];
                    if (nValueType == NCS_TYPE_INTEGER || nValueType == NCS_TYPE_FLOAT ||
                        nValueType == NCS_TYPE_OBJECT)
                    {
                        if (m_sStack.m_pValueData[nTop] !=
                            m_sStack.m_pValueData[nTop - nCount]) bEqual = 0;
                    }
                    else if (nValueType == NCS_TYPE_STRING)
                    {
                        CExoString* pRight = static_cast<CExoString*>(m_sStack.m_pValueData[nTop]);
                        CExoString* pLeft = static_cast<CExoString*>(m_sStack.m_pValueData[nTop - nCount]);
                        if (!pRight->CompareNoCase(*pLeft)) bEqual = 0;
                    }
                    else
                    {
                        if (nValueType < NCS_TYPE_ENGINE_STRUCTURE0 || nValueType > NCS_TYPE_ENGINE_STRUCTURE9)
                            return -SCRIPT_ERROR_UNKNOWN_TYPE_ON_RUN_TIME_STACK;
                        void* pRight = m_sStack.m_pValueData[nTop];
                        void* pLeft = m_sStack.m_pValueData[nTop - nCount];
                        if (!m_pCmdImplementer) return -SCRIPT_ERROR_COMMAND_IMPLEMENTER_NOT_SET;
                        if (!m_pCmdImplementer->GetEqualGameDefinedStructure(
                            nValueType - NCS_TYPE_ENGINE_STRUCTURE0, pRight, pLeft)) bEqual = 0;
                    }
                }
                m_sStack.SetStackPointer(static_cast<int>(m_sStack.m_nStackPointer) - 2 * nCount);
                StackPushInteger(nOpcode == NCS_OP_EQUAL ? bEqual : !bEqual);
                if (nType == NCS_TYPE_STRUCT_STRUCT) *pnOffset += 4;
                else *pnOffset += 2;
            }
            break;
        case NCS_OP_GEQ:
        case NCS_OP_GT:
        case NCS_OP_LT:
        case NCS_OP_LEQ:
            {
                if (nType == NCS_TYPE_INTEGER_INTEGER)
                {
                    int nRight;
                    if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                    int nLeft;
                    if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                    if ((nOpcode == NCS_OP_GEQ && nLeft >= nRight) ||
                        (nOpcode == NCS_OP_LEQ && nLeft <= nRight) ||
                        (nOpcode == NCS_OP_GT && nLeft > nRight) ||
                        (nOpcode == NCS_OP_LT && nLeft < nRight))
                    {
                        StackPushInteger(1);
                    }
                    else
                    {
                        StackPushInteger(0);
                    }
                    *pnOffset += 2;
                }
                else if (nType == NCS_TYPE_FLOAT_FLOAT)
                {
                    float fRight;
                    if (!StackPopFloat(&fRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                    float fLeft;
                    if (!StackPopFloat(&fLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                    if ((nOpcode == NCS_OP_GEQ && fLeft >= fRight) ||
                        (nOpcode == NCS_OP_LEQ && fLeft <= fRight) ||
                        (nOpcode == NCS_OP_GT && fLeft > fRight) ||
                        (nOpcode == NCS_OP_LT && fLeft < fRight))
                    {
                        StackPushInteger(1);
                    }
                    else
                    {
                        StackPushInteger(0);
                    }
                    *pnOffset += 2;
                }
                else return -SCRIPT_ERROR_INVALID_AUX_CODE;
            }
            break;
        case NCS_OP_SHLEFTII:
            {
                if (nType != NCS_TYPE_INTEGER_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                StackPushInteger(nLeft << nRight);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_SHRIGHTII:
            {
                if (nType != NCS_TYPE_INTEGER_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nLeft < 0)
                    StackPushInteger(-(-nLeft >> nRight));
                else
                    StackPushInteger(nLeft >> nRight);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_USHRIGHTII:
            {
                if (nType != NCS_TYPE_INTEGER_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                StackPushInteger(nLeft >> nRight);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_ADD:
        case NCS_OP_SUB:
        case NCS_OP_MUL:
        case NCS_OP_DIV:
            if (nType == NCS_TYPE_INTEGER_INTEGER)
            {
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nOpcode == NCS_OP_ADD)
                {
                    StackPushInteger(nLeft + nRight);
                }
                else if (nOpcode == NCS_OP_SUB)
                {
                    StackPushInteger(nLeft - nRight);
                }
                else if (nOpcode == NCS_OP_MUL)
                {
                    StackPushInteger(nLeft * nRight);
                }
                else
                {
                    if (nRight == 0) return -SCRIPT_ERROR_DIVIDE_BY_ZERO;
                    StackPushInteger(nLeft / nRight);
                }
                *pnOffset += 2;
            }
            else if (nType == NCS_TYPE_INTEGER_FLOAT || nType == NCS_TYPE_FLOAT_INTEGER ||
                     nType == NCS_TYPE_FLOAT_FLOAT)
            {
                float fRight;
                int nRight;
                if (nType == NCS_TYPE_FLOAT_INTEGER)
                {
                    if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                    fRight = static_cast<float>(nRight);
                }
                else if (!StackPopFloat(&fRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                float fLeft;
                int nLeft;
                if (nType == NCS_TYPE_INTEGER_FLOAT)
                {
                    if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                    fLeft = static_cast<float>(nLeft);
                }
                else if (!StackPopFloat(&fLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nOpcode == NCS_OP_ADD)
                {
                    StackPushFloat(fLeft + fRight);
                }
                else if (nOpcode == NCS_OP_SUB)
                {
                    StackPushFloat(fLeft - fRight);
                }
                else if (nOpcode == NCS_OP_MUL)
                {
                    StackPushFloat(fLeft * fRight);
                }
                else
                {
                    if (fRight == 0.0f) return -SCRIPT_ERROR_DIVIDE_BY_ZERO;
                    StackPushFloat(fLeft / fRight);
                }
                *pnOffset += 2;
            }
            else if (nType == NCS_TYPE_STRING_STRING)
            {
                CExoString sRight;
                if (!StackPopString(&sRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                CExoString sLeft;
                if (!StackPopString(&sLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nOpcode == NCS_OP_ADD) StackPushString(sLeft + sRight);
                *pnOffset += 2;
            }
            else if (nType == NCS_TYPE_VECTOR_VECTOR)
            {
                Vector vRight;
                if (!StackPopVector(&vRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                Vector vLeft;
                if (!StackPopVector(&vLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nOpcode == NCS_OP_ADD) StackPushVector(vLeft + vRight);
                else if (nOpcode == NCS_OP_SUB) StackPushVector(vLeft - vRight);
                *pnOffset += 2;
            }
            else if (nType == NCS_TYPE_VECTOR_FLOAT || nType == NCS_TYPE_FLOAT_VECTOR)
            {
                float fValue K2_UNSET;
                Vector vValue;
                if (nType == NCS_TYPE_VECTOR_FLOAT)
                {
                    if (!StackPopFloat(&fValue) || !StackPopVector(&vValue)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                }
                else if (nType == NCS_TYPE_FLOAT_VECTOR)
                {
                    if (!StackPopVector(&vValue) || !StackPopFloat(&fValue)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                }
                if (nOpcode == NCS_OP_MUL) StackPushVector(vValue * fValue);
                else if (nOpcode == NCS_OP_DIV)
                {
                    if (fValue == 0.0f) return -SCRIPT_ERROR_DIVIDE_BY_ZERO;
                    StackPushVector(vValue / fValue);
                }
                *pnOffset += 2;
            }
            else return -SCRIPT_ERROR_INVALID_AUX_CODE;
            break;
        case NCS_OP_MOD:
            {
                if (nType != NCS_TYPE_INTEGER_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nRight;
                if (!StackPopInteger(&nRight)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                int nLeft;
                if (!StackPopInteger(&nLeft)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nRight == 0) return -SCRIPT_ERROR_DIVIDE_BY_ZERO;
                StackPushInteger(nLeft % nRight);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_NEG:
            if (nType == NCS_TYPE_INTEGER)
            {
                int nValue;
                if (!StackPopInteger(&nValue)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                StackPushInteger(-nValue);
                *pnOffset += 2;
            }
            else if (nType == NCS_TYPE_FLOAT)
            {
                float fValue;
                if (!StackPopFloat(&fValue)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                StackPushFloat(-fValue);
                *pnOffset += 2;
            }
            else return -SCRIPT_ERROR_INVALID_AUX_CODE;
            break;
        case NCS_OP_COMP:
            {
                if (nType != NCS_TYPE_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nValue;
                if (!StackPopInteger(&nValue)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                StackPushInteger(~nValue);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_NOTI:
            {
                if (nType != NCS_TYPE_INTEGER) return -SCRIPT_ERROR_INVALID_AUX_CODE;
                int nValue;
                if (!StackPopInteger(&nValue)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                StackPushInteger(nValue == 0);
                *pnOffset += 2;
            }
            break;
        case NCS_OP_MOVSP:
            {
                int nOffset = SCRIPT_CODE_INTEGER(*pnOffset + 2);
                m_sStack.SetStackPointer(static_cast<int>(m_sStack.m_nStackPointer) - (-nOffset >> 2));
                *pnOffset += 6;
            }
            break;
        // Record the situation breadcrumb.
        case NCS_OP_STORE_STATEALL:
            m_nSavedInstructionPtr = *pnOffset + nType;
            m_nStackSizeToSave = 0;
            m_nBaseStackSizeToSave = 0;
            *pnOffset += 2;
            break;
        case NCS_OP_STORE_STATE:
            {
                m_nSavedInstructionPtr = *pnOffset + nType;
                int nBaseStackSize = SCRIPT_CODE_INTEGER(*pnOffset + 2);
                int nStackSize = SCRIPT_CODE_INTEGER(*pnOffset + 6);
                m_nBaseStackSizeToSave = nBaseStackSize;
                m_nStackSizeToSave = nStackSize;
                *pnOffset += 10;
            }
            break;
        case NCS_OP_JZ:
            {
                int nValue;
                if (!StackPopInteger(&nValue)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nValue == 0)
                {
                    *pnOffset += SCRIPT_CODE_INTEGER(*pnOffset + 2);
                }
                else *pnOffset += 6;
            }
            break;
        case NCS_OP_JNZ:
            {
                int nValue;
                if (!StackPopInteger(&nValue)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nValue != 0)
                {
                    *pnOffset += SCRIPT_CODE_INTEGER(*pnOffset + 2);
                }
                else *pnOffset += 6;
            }
            break;
        case NCS_OP_JMP:
            *pnOffset += SCRIPT_CODE_INTEGER(*pnOffset + 2);
            break;
        // Push the return offset, then jump.
        case NCS_OP_JSR:
            {
                int nOffset = SCRIPT_CODE_INTEGER(*pnOffset + 2);
                *pnOffset += 6;
                if (!PushInstructionPtr(*pnOffset)) return -SCRIPT_ERROR_STACK_OVERFLOW;
                *pnOffset += nOffset - 6;
            }
            break;
        case NCS_OP_RETN:
            if (!PopInstructionPtr(pnOffset)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
            break;
        // Drop nCount cells off the top, keeping nSavedSize of them from nOffset on.
        case NCS_OP_DESTRUCT:
            {
                short nCount = SCRIPT_CODE_SHORT(*pnOffset + 2);
                short nOffset = SCRIPT_CODE_SHORT(*pnOffset + 4);
                short nSavedSize = SCRIPT_CODE_SHORT(*pnOffset + 6);
                nCount >>= 2;
                nOffset >>= 2;
                nSavedSize >>= 2;
                int nTop = static_cast<int>(m_sStack.m_nStackPointer);
                if (nOffset + nSavedSize < nCount)
                {
                    nTop = nTop - nCount + (nOffset + nSavedSize);
                    m_sStack.SetStackPointer(nTop);
                }
                for (int i = nTop - (nOffset + nSavedSize); i < nTop - nOffset; ++i)
                {
                    m_sStack.AssignLocationToLocation(i + nOffset, i);
                }
                if (nOffset > 0)
                    m_sStack.SetStackPointer(static_cast<int>(m_sStack.m_nStackPointer) - nOffset);
                *pnOffset += 8;
            }
            break;
        // A non-integer cell, or a stack with no owner, is a silent no-op that still advances *pnOffset.
        case NCS_OP_DECISP:
        case NCS_OP_INCISP:
        case NCS_OP_DECIBP:
        case NCS_OP_INCIBP:
            if (nType == NCS_TYPE_INTEGER)
            {
                int nOffset = SCRIPT_CODE_INTEGER(*pnOffset + 2);
                int nLocation K2_UNSET;
                if (nOpcode == NCS_OP_INCISP || nOpcode == NCS_OP_DECISP)
                {
                    nLocation = static_cast<int>(m_sStack.m_nStackPointer) - (-nOffset >> 2);
                }
                else if (nOpcode == NCS_OP_INCIBP || nOpcode == NCS_OP_DECIBP)
                {
                    nLocation = static_cast<int>(m_sStack.m_nBasePointer) - (-nOffset >> 2);
                }
                if (nLocation < 0) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                if (nOpcode == NCS_OP_INCISP || nOpcode == NCS_OP_INCIBP)
                {
                    m_sStack.ModifyIntegerAtLocation(nLocation, 1);
                }
                else
                {
                    m_sStack.ModifyIntegerAtLocation(nLocation, -1);
                }
            }
            *pnOffset += 6;
            break;
        case NCS_OP_SAVEBP:
            {
                int nStackPointer = static_cast<int>(m_sStack.m_nStackPointer);
                StackPushInteger(static_cast<int>(m_sStack.m_nBasePointer));
                m_sStack.m_nBasePointer = nStackPointer;
                *pnOffset += 2;
            }
            break;
        case NCS_OP_RESTOREBP:
            {
                int nBasePointer;
                if (!StackPopInteger(&nBasePointer)) return -SCRIPT_ERROR_STACK_UNDERFLOW;
                m_sStack.m_nBasePointer = nBasePointer;
                *pnOffset += 2;
            }
            break;
        default:
            return -SCRIPT_ERROR_INVALID_OP_CODE;
        }
    }
    return 0;
}

// Restores the saved stack pointer on both exits. SetStackPointer only ever lowers the
// pointer, so a script that popped below the saved depth has to be raised back explicitly.
int CVirtualMachineInternal::RunScriptFile(int nArg)
{
    int nSavedInstructionPtr = m_nInstructionPtr;
    int nSavedSp;
    m_nReturnValueType = 0;
    m_pReturnValue = 0;
    unsigned long long nSavedStackPointer = m_sStack.m_nStackPointer;
    m_anInstructionPtrs[m_nInstructionPtr] = -1;
    m_nInstructionPtr = m_nInstructionPtr + 1;

    int nArgLocal = nArg;
    int nResult = ExecuteCode(&nArgLocal, m_aScriptSituations[m_nSituationCount].m_sData,
                              m_aScriptSituations[m_nSituationCount].m_nDataSize);
    if (nResult < 0 || nSavedInstructionPtr != m_nInstructionPtr) {
        CExoString sName(m_aScriptSituations[m_nSituationCount].m_sName.CStr());
        m_pCmdImplementer->ReportError(sName, -nResult);
        nSavedSp = static_cast<int>(nSavedStackPointer);
        if (m_sStack.m_nStackPointer > static_cast<CVirtualMachineStack::StackIndex>(nSavedSp))
            m_sStack.SetStackPointer(nSavedSp);
        else
            m_sStack.m_nStackPointer = nSavedSp;
        m_nInstructionPtr = nSavedInstructionPtr;
    }
    return nResult;
}

// The VM's own return-value slot; its type tag reads NCS_TYPE_INTEGER once a script has produced
// a value.
int CVirtualMachineInternal::GetRunScriptReturnValue(int* pnValue, void** ppUnk)
{
    if (m_nReturnValueType == NCS_TYPE_INTEGER) {
        *pnValue = m_nReturnValueType;
        *ppUnk = m_pReturnValue;
        return 1;
    }
    return 0;
}

// The pushed-instruction-offset table behind the call/return handling.
int CVirtualMachineInternal::PushInstructionPtr(int nValue)
{
    m_anInstructionPtrs[m_nInstructionPtr] = nValue;
    int nOld = m_nInstructionPtr;
    m_nInstructionPtr = nOld + 1;
    return nOld < INSTRUCTION_PTR_STACK_SIZE - 1;
}

// In the StackPush* family, AddToTopOfStack reserves the cell and writes its type tag, then the
// caller fills the 8-byte value cell at m_nStackPointer - 1.
int CVirtualMachineInternal::StackPushInteger(int nValue)
{
    m_sStack.AddToTopOfStack(NCS_TYPE_INTEGER);
    int nTop = static_cast<int>(m_sStack.m_nStackPointer) - 1;
    m_sStack.m_pValueData[nTop] = reinterpret_cast<void*>(static_cast<intptr_t>(nValue));
    return 1;
}

int CVirtualMachineInternal::StackPushFloat(float fValue)
{
    m_sStack.AddToTopOfStack(NCS_TYPE_FLOAT);
    int nTop = static_cast<int>(m_sStack.m_nStackPointer) - 1;
    m_sStack.m_pValueData[nTop] = reinterpret_cast<void*>(static_cast<intptr_t>(*reinterpret_cast<int*>(&fValue)));
    return 1;
}

int CVirtualMachineInternal::StackPushString(const CExoString& sValue)
{
    CExoString* pCopy = new CExoString(sValue.CStr());
    m_sStack.AddToTopOfStack(NCS_TYPE_STRING);
    int nTop = static_cast<int>(m_sStack.m_nStackPointer) - 1;
    m_sStack.m_pValueData[nTop] = pCopy;
    return 1;
}

// Pushing x, y, z leaves z on top, so the pop reads z first, then y, then x.
int CVirtualMachineInternal::StackPushVector(Vector vValue)
{
    StackPushFloat(vValue.x);
    StackPushFloat(vValue.y);
    StackPushFloat(vValue.z);
    return 1;
}

int CVirtualMachineInternal::StackPushObject(unsigned long long oid)
{
    m_sStack.AddToTopOfStack(NCS_TYPE_OBJECT);
    int nTop = static_cast<int>(m_sStack.m_nStackPointer) - 1;
    m_sStack.m_pValueData[nTop] = reinterpret_cast<void*>(static_cast<intptr_t>(static_cast<int>(oid)));
    return 1;
}

int CVirtualMachineInternal::StackPushEngineStructure(int nType, void* pValue)
{
    // nType is the structure's index; its cell tag is NCS_TYPE_ENGINE_STRUCTURE0 + nType, the
    // range AddToTopOfStack registers a DestroyGameDefinedStructure cleanup for.
    if (m_pCmdImplementer == 0)
        return 0;
    void* pCopy = m_pCmdImplementer->CopyGameDefinedStructure(nType, pValue);
    m_sStack.AddToTopOfStack(nType + NCS_TYPE_ENGINE_STRUCTURE0);
    int nTop = static_cast<int>(m_sStack.m_nStackPointer) - 1;
    m_sStack.m_pValueData[nTop] = pCopy;
    return 1;
}

void CVirtualMachineInternal::SetCommandImplementer(CVirtualMachineCmdImplementer* p)
{
    m_pCmdImplementer = p;
    if (p != 0)
        p->InitializeCommands();
}

// CVirtualMachineStack's own methods, next to the VM that owns one by value. The StackPop* family
// folds the cleanup loop of SetStackPointer into each body; the int-returning accessors truncate
// the stack's 64-bit counters.
int CVirtualMachineStack::GetStackPointer()
{
    return static_cast<int>(m_nStackPointer);
}

int CVirtualMachineStack::GetBasePointer()
{
    return static_cast<int>(m_nBasePointer);
}

void CVirtualMachineStack::SetBasePointer(int nBase)
{
    m_nBasePointer = nBase;
}

void CVirtualMachineStack::InitializeStack()
{
    ClearStack();
}

CVirtualMachineStack::CVirtualMachineStack()
    : m_nStackPointer(0), m_nBasePointer(0), m_nCapacity(0), m_pTypeData(0), m_pValueData(0)
{
}

CVirtualMachineStack::~CVirtualMachineStack()
{
    ClearStack();
}

void CVirtualMachineStack::ClearStack()
{
    if (m_pTypeData != 0 && m_pValueData != 0) {
        for (int i = static_cast<int>(m_nStackPointer - 1); i >= 0; i--) {
            if (m_pTypeData[i] == NCS_TYPE_STRING) {
                CExoString* pString = static_cast<CExoString*>(m_pValueData[i]);
                if (pString != 0)
                    delete pString;
            } else if (m_pTypeData[i] >= NCS_TYPE_ENGINE_STRUCTURE0 && m_pTypeData[i] <= NCS_TYPE_ENGINE_STRUCTURE9) {
                m_pOwner->m_pCmdImplementer->DestroyGameDefinedStructure(m_pTypeData[i] - NCS_TYPE_ENGINE_STRUCTURE0,
                                                                         m_pValueData[i]);
            }
            *reinterpret_cast<int64_t*>(&m_pValueData[i]) = 0;
        }
    }
    m_nStackPointer = 0;
    m_nBasePointer = 0;
    m_nCapacity = 0;
    if (m_pTypeData != 0) {
        delete[] m_pTypeData;
        m_pTypeData = 0;
    }
    if (m_pValueData != 0) {
        delete[] m_pValueData;
        m_pValueData = 0;
    }
}

// Re-seeds this stack as a slice copy of pFrom. Both cell arrays are reallocated, the base and
// top regions are copied across, and every cell whose payload is owned (a heap CExoString, or
// an engine structure) is deep-copied so the two stacks share no allocation.
//
// The two bounds are the saved situation's own entry counts, scaled down. They arrive as byte
// sizes, so an entry count is `bound >> 2`. When both scale to zero the slice degenerates to
// everything pFrom currently holds.
void CVirtualMachineStack::CopyFromStack(CVirtualMachineStack* pFrom, int nTopBound, int nBaseBound)
{
    int i;
    ClearStack();
#ifdef K2_FIX_ENGINE_BUGS
    if (m_pTypeData != 0)
        delete[] m_pTypeData;
    if (m_pValueData != 0)
        delete[] m_pValueData;
#else
    if (m_pTypeData != 0)
        delete m_pTypeData;
    if (m_pValueData != 0)
        delete m_pValueData;
#endif
    m_pTypeData = 0;
    m_pValueData = 0;
    m_nStackPointer = 0;
    m_nBasePointer = 0;
    m_nCapacity = 0;

    int nTop = nTopBound >> 2;
    int nBase = nBaseBound >> 2;
    if (nTop == 0 && nBase == 0) {
        nTop = static_cast<int>(pFrom->m_nStackPointer) - static_cast<int>(pFrom->m_nBasePointer);
        nBase = static_cast<int>(pFrom->m_nBasePointer);
    }
    if (nBase > MAX_STACK_COPY_CELLS)
        nBase = MAX_STACK_COPY_CELLS;
    if (nBase < 0)
        nBase = 0;
    if (pFrom->m_nBasePointer < static_cast<StackIndex>(nBase))
        nBase = static_cast<int>(pFrom->m_nBasePointer);
    if (nTop > MAX_STACK_COPY_CELLS)
        nTop = MAX_STACK_COPY_CELLS;
    if (nTop < 0)
        nTop = 0;
#ifdef K2_FIX_ENGINE_BUGS
    if (static_cast<uint64_t>(nTop) > pFrom->m_nStackPointer)
        nTop = static_cast<int>(pFrom->m_nStackPointer);
#else
    if (pFrom->m_nBasePointer < static_cast<StackIndex>(nBase))
        nBase = static_cast<int>(pFrom->m_nBasePointer);
#endif

    int nCapacity = nBase + nTop;
    if (nCapacity == 0)
        return;
    m_pTypeData = new char[nCapacity + STACK_COPY_HEADROOM];
    m_pValueData = new void*[nCapacity + STACK_COPY_HEADROOM];
    m_nCapacity = nCapacity + STACK_COPY_HEADROOM;
    m_nStackPointer = nCapacity;
    m_nBasePointer = nBase;

    memcpy(&m_pTypeData[nBase], &pFrom->m_pTypeData[pFrom->m_nStackPointer - nTop], nTop);  // idiom-exempt: a runtime entry count, not a sizeof
    memcpy(m_pTypeData, &pFrom->m_pTypeData[pFrom->m_nBasePointer - nBase], nBase);  // idiom-exempt: a runtime entry count, not a sizeof

    for (i = 0; i < nBase; i++) {
        int64_t nSrc = pFrom->m_nBasePointer - nBase + i;
        if (static_cast<unsigned char>(m_pTypeData[i]) == NCS_TYPE_STRING) {
            CExoString* pSrc = reinterpret_cast<CExoString*>(reinterpret_cast<StackCell*>(pFrom->m_pValueData)[nSrc]);
            CExoString* pNew = new CExoString();
            *pNew = *pSrc;
            reinterpret_cast<StackCell*>(m_pValueData)[i] = reinterpret_cast<intptr_t>(pNew);
        } else if (static_cast<unsigned char>(m_pTypeData[i]) >= NCS_TYPE_ENGINE_STRUCTURE0 && static_cast<unsigned char>(m_pTypeData[i]) <= NCS_TYPE_ENGINE_STRUCTURE9) {
            reinterpret_cast<StackCell*>(m_pValueData)[i] = reinterpret_cast<intptr_t>(m_pOwner->m_pCmdImplementer->CopyGameDefinedStructure(
                pFrom->m_pTypeData[nSrc] - NCS_TYPE_ENGINE_STRUCTURE0, reinterpret_cast<void*>(reinterpret_cast<StackCell*>(pFrom->m_pValueData)[nSrc])));
        } else {
            reinterpret_cast<StackCell*>(m_pValueData)[i] = reinterpret_cast<StackCell*>(pFrom->m_pValueData)[nSrc];
        }
    }
    for (i = 0; i < nTop; i++) {
        int nSrc = static_cast<int>(pFrom->m_nStackPointer - nTop + i);
        if (static_cast<unsigned char>(m_pTypeData[m_nBasePointer + i]) == NCS_TYPE_STRING) {
            CExoString* pSrc = reinterpret_cast<CExoString*>(reinterpret_cast<StackCell*>(pFrom->m_pValueData)[nSrc]);
            CExoString* pNew = new CExoString();
            *pNew = *pSrc;
            reinterpret_cast<StackCell*>(m_pValueData)[m_nBasePointer + i] = reinterpret_cast<intptr_t>(pNew);
        } else if (static_cast<unsigned char>(m_pTypeData[m_nBasePointer + i]) >= NCS_TYPE_ENGINE_STRUCTURE0 && static_cast<unsigned char>(m_pTypeData[m_nBasePointer + i]) <= NCS_TYPE_ENGINE_STRUCTURE9) {
            reinterpret_cast<StackCell*>(m_pValueData)[m_nBasePointer + i] = reinterpret_cast<intptr_t>(m_pOwner->m_pCmdImplementer->CopyGameDefinedStructure(
                pFrom->m_pTypeData[nSrc] - NCS_TYPE_ENGINE_STRUCTURE0, reinterpret_cast<void*>(reinterpret_cast<StackCell*>(pFrom->m_pValueData)[nSrc])));
        } else {
            reinterpret_cast<StackCell*>(m_pValueData)[m_nBasePointer + i] = reinterpret_cast<StackCell*>(pFrom->m_pValueData)[nSrc];
        }
    }
}

// Frees whatever the cells in [nNew, m_nStackPointer) own and drops the pointer to nNew. This
// is the single cleanup implementation: ClearStack, the pops and the destructors all route
// through it.
void CVirtualMachineStack::SetStackPointer(int nNew)
{
#if defined(__arm__)  // the 32-bit source compares the pointer as an int; the arm64 port's is 64-bit
    int nSp = static_cast<int>(m_nStackPointer);
    if (nSp <= nNew)
        return;
    for (int i = nSp - 1; i >= nNew; i--) {
#else
    if (m_nStackPointer <= static_cast<uint64_t>(nNew))
        return;
    for (int i = static_cast<int>(m_nStackPointer - 1); i >= nNew; i--) {
#endif
        if (static_cast<unsigned char>(m_pTypeData[i]) == NCS_TYPE_STRING) {
            CExoString* pString = static_cast<CExoString*>(m_pValueData[i]);
            if (pString != 0)
                delete pString;
        } else if (static_cast<unsigned char>(m_pTypeData[i]) >= NCS_TYPE_ENGINE_STRUCTURE0 && static_cast<unsigned char>(m_pTypeData[i]) <= NCS_TYPE_ENGINE_STRUCTURE9) {
            m_pOwner->m_pCmdImplementer->DestroyGameDefinedStructure(m_pTypeData[i] - NCS_TYPE_ENGINE_STRUCTURE0,
                                                                     m_pValueData[i]);
        }
    }
    m_nStackPointer = nNew;
}

// Each pop guards the depth and the cell's type, hands back the payload and trims the cell. The
// value cells are untyped 8-byte slots, so the int pop truncates the whole cell while the float pop
// reads a float out of its low half, unlike StackPushFloat, which sign-extends the bits across it.
int CVirtualMachineInternal::StackPopInteger(int* pnOut)
{
    int nTop = m_sStack.GetStackPointer();
    if (nTop < 1)
        return 0;
    nTop--;
    if (m_sStack.m_pTypeData[nTop] != NCS_TYPE_INTEGER)
        return 0;
    *pnOut = static_cast<int>(reinterpret_cast<intptr_t>(m_sStack.m_pValueData[nTop]));
    m_sStack.SetStackPointer(nTop);
    return 1;
}

int CVirtualMachineInternal::StackPopFloat(float* pfOut)
{
    int nTop = m_sStack.GetStackPointer();
    if (nTop < 1)
        return 0;
    nTop--;
    if (m_sStack.m_pTypeData[nTop] != NCS_TYPE_FLOAT)
        return 0;
    *pfOut = *reinterpret_cast<float*>(&m_sStack.m_pValueData[nTop]);
    m_sStack.SetStackPointer(nTop);
    return 1;
}

int CVirtualMachineInternal::StackPopVector(Vector* pvOut)
{
    float fValue;
    int nResult = StackPopFloat(&fValue);
    if (nResult == 1)
        pvOut->z = fValue;
    if (nResult == 1)
        nResult = StackPopFloat(&fValue);
    if (nResult == 1)
        pvOut->y = fValue;
    if (nResult == 1)
        nResult = StackPopFloat(&fValue);
    if (nResult == 1)
        pvOut->x = fValue;
    return nResult;
}

int CVirtualMachineInternal::StackPopString(CExoString* psOut)
{
    int nTop = m_sStack.GetStackPointer();
    if (nTop < 1)
        return 0;
    nTop--;
    if (m_sStack.m_pTypeData[nTop] != NCS_TYPE_STRING)
        return 0;
    *psOut = *static_cast<CExoString*>(m_sStack.m_pValueData[nTop]);
    m_sStack.SetStackPointer(nTop);
    return 1;
}

int CVirtualMachineInternal::StackPopObject(unsigned long long* poidOut)
{
    int nTop = m_sStack.GetStackPointer();
    if (nTop < 1)
        return 0;
    nTop--;
    if (m_sStack.m_pTypeData[nTop] != NCS_TYPE_OBJECT)
        return 0;
    *poidOut = reinterpret_cast<unsigned long long>(m_sStack.m_pValueData[nTop]);
    m_sStack.SetStackPointer(nTop);
    return 1;
}

int CVirtualMachineInternal::StackPopEngineStructure(int nType, void** ppOut)
{
    int nTop = m_sStack.GetStackPointer();
    if (nTop < 1)
        return 0;
    nTop--;
    if (m_sStack.m_pTypeData[nTop] != nType + NCS_TYPE_ENGINE_STRUCTURE0)
        return 0;
    if (m_pCmdImplementer == 0)
        return 0;
    *ppOut = m_pCmdImplementer->CopyGameDefinedStructure(nType, m_sStack.m_pValueData[nTop]);
    m_sStack.SetStackPointer(nTop);
    return 1;
}

// Pushes a saved copy of the current situation, the newest slot, into a fresh heap
// CVirtualMachineScript. The image copy is guarded on the situation's index, not on the image
// pointer.
int CVirtualMachineInternal::StackPopCommand(CVirtualMachineScript** ppOut)
{
    CVirtualMachineScript* pScript = new CVirtualMachineScript();
    *ppOut = pScript;
    CVirtualMachineScript* pSrc = &m_aScriptSituations[m_nSituationCount];
    int nSituationIndex = pSrc->m_nSituationIndex;
    if (nSituationIndex != 0) {
        pScript->m_nDataSize = pSrc->m_nDataSize;
        pScript->m_sData = new char[pSrc->m_nDataSize];
        memcpy(pScript->m_sData, pSrc->m_sData, pSrc->m_nDataSize);  // idiom-exempt: a runtime byte count, not a sizeof
    } else {
        pScript->m_nDataSize = 0;
        pScript->m_sData = 0;
    }
    pScript->m_nCRC = pSrc->m_nCRC;
    pScript->m_nSituationIndex = pSrc->m_nSituationIndex;
    pScript->m_nSecondaryPtr = 0;
    pScript->m_nInstructionPtr = m_nSavedInstructionPtr;
    pScript->m_nStackSize = static_cast<int>(m_sStack.m_nStackPointer);
    pScript->m_pStack = new CVirtualMachineStack();
    (*ppOut)->m_pStack->m_pOwner = this;
    (*ppOut)->m_pStack->CopyFromStack(&m_sStack, m_nStackSizeToSave, m_nBaseStackSizeToSave);
    (*ppOut)->m_sName = m_aScriptSituations[m_nSituationCount].m_sName;
    return 1;
}

// On underflow the counter is re-zeroed, not left at -1, and the out-param is untouched.
int CVirtualMachineInternal::PopInstructionPtr(int* pnOut)
{
    if (m_nInstructionPtr-- <= 0) {
        m_nInstructionPtr = 0;
        return 0;
    }
    *pnOut = m_anInstructionPtrs[m_nInstructionPtr];
    return 1;
}

void CVirtualMachineStack::ModifyIntegerAtLocation(int nLocation, int nValue)
{
    if (nLocation < 0)
        return;
    if (m_pOwner == 0)
        return;
    if (m_pTypeData[nLocation] != NCS_TYPE_INTEGER)
        return;
    reinterpret_cast<StackCell*>(m_pValueData)[nLocation] += nValue;
}

// Reserves one cell, growing both arrays when the stack is full, and seeds the value cell for
// the known tags. The engine-structure tags refuse to push when the stack has no owner, since
// there would be nothing to hand the cleanup to: the type byte is written but the pointer
// stays where it was.
void CVirtualMachineStack::AddToTopOfStack(int nType)
{
    if (m_nStackPointer == static_cast<StackIndex>(m_nCapacity)) {
        unsigned long long nOldCount = m_nStackPointer;
        int64_t nNewSize = m_nCapacity + 256;
        m_nCapacity = static_cast<int>(nNewSize);
        void** pNewValues = new void*[nNewSize];
        char* pNewTypes = new char[nNewSize];
        if (nOldCount != 0) {
            memcpy(pNewValues, m_pValueData, nOldCount * sizeof(void*));
            memcpy(pNewTypes, m_pTypeData, nOldCount * sizeof(*pNewTypes));
        }
        delete[] m_pTypeData;
        delete[] m_pValueData;
        m_pTypeData = pNewTypes;
        m_pValueData = pNewValues;
    }
    K2_ASSUME(m_nStackPointer < static_cast<uint64_t>(m_nCapacity));   // the pointer never passes the capacity
    if (m_nStackPointer < 0)
        return;
    m_pTypeData[m_nStackPointer] = static_cast<char>(nType);
    if (nType == NCS_TYPE_STRING) {
        *reinterpret_cast<StackIndex*>(&m_pValueData[m_nStackPointer]) = 0;
    } else if (nType >= NCS_TYPE_ENGINE_STRUCTURE0 && nType <= NCS_TYPE_ENGINE_STRUCTURE9) {
        if (m_pOwner == 0)
            return;
        *reinterpret_cast<StackIndex*>(&m_pValueData[m_nStackPointer]) = 0;
    } else if (nType == NCS_TYPE_INTEGER) {
        *reinterpret_cast<StackIndex*>(&m_pValueData[m_nStackPointer]) = 0;
    } else if (nType == NCS_TYPE_FLOAT) {
        float fValue = 0.0f;
        m_pValueData[m_nStackPointer] = *reinterpret_cast<void**>(&fValue);
    } else if (nType == NCS_TYPE_OBJECT) {
        *reinterpret_cast<StackIndex*>(&m_pValueData[m_nStackPointer]) = OBJECT_INVALID;
    } else {
        return;
    }
    m_nStackPointer++;
}

// Copies one stack cell onto another, deep-copying the tags whose payload is owned: type 5
// gets a fresh CExoString, with the destination's old one freed first, and the
// engine-structure range goes through the implementer's Destroy/Copy pair.
//
// The source cell is the first parameter and the destination the second. Assigning onto the
// current top cell pushes a new one first.
void CVirtualMachineStack::AssignLocationToLocation(int nSrc, int nDst)
{
    if (nSrc < 0 || nDst < 0)
        return;
#ifdef K2_FIX_ENGINE_BUGS
    if (nSrc == nDst)
        return;
#endif
    if (m_pOwner == 0)
        return;
    if (m_nStackPointer == static_cast<StackIndex>(nDst))
        AddToTopOfStack(m_pTypeData[nSrc]);
    char nType = m_pTypeData[nSrc];
#ifdef K2_FIX_ENGINE_BUGS  // the destination cell's payload is freed by its own tag
    if (m_nStackPointer > static_cast<StackIndex>(nDst)) {
        unsigned char nDstType = static_cast<unsigned char>(m_pTypeData[nDst]);
        if (nDstType == NCS_TYPE_STRING)
            delete static_cast<CExoString*>(m_pValueData[nDst]);
        else if (nDstType >= NCS_TYPE_ENGINE_STRUCTURE0 && nDstType <= NCS_TYPE_ENGINE_STRUCTURE9 && m_pValueData[nDst] != 0)
            m_pOwner->m_pCmdImplementer->DestroyGameDefinedStructure(nDstType - NCS_TYPE_ENGINE_STRUCTURE0, m_pValueData[nDst]);
        m_pValueData[nDst] = 0;
    }
#endif
    if (static_cast<unsigned char>(nType) == NCS_TYPE_STRING) {
#ifndef K2_FIX_ENGINE_BUGS
        delete reinterpret_cast<CExoString*>(reinterpret_cast<StackCell*>(m_pValueData)[nDst]);
#endif
        CExoString* pSrc = reinterpret_cast<CExoString*>(reinterpret_cast<StackCell*>(m_pValueData)[nSrc]);
        K2_ASSUME(pSrc != 0);   // a string cell always owns its CExoString (StackPushString, LoadStack)
        CExoString* pNew = new CExoString();
        *pNew = *pSrc;
        reinterpret_cast<StackCell*>(m_pValueData)[nDst] = reinterpret_cast<intptr_t>(pNew);
    } else if (static_cast<unsigned char>(nType) >= NCS_TYPE_ENGINE_STRUCTURE0 && static_cast<unsigned char>(nType) <= NCS_TYPE_ENGINE_STRUCTURE9) {
#ifndef K2_FIX_ENGINE_BUGS
        if (reinterpret_cast<StackCell*>(m_pValueData)[nDst] != 0)
            m_pOwner->m_pCmdImplementer->DestroyGameDefinedStructure(nType - NCS_TYPE_ENGINE_STRUCTURE0,
                                                                     reinterpret_cast<void*>(reinterpret_cast<StackCell*>(m_pValueData)[nDst]));
#endif
        reinterpret_cast<StackCell*>(m_pValueData)[nDst] = reinterpret_cast<intptr_t>(
            m_pOwner->m_pCmdImplementer->CopyGameDefinedStructure(m_pTypeData[nSrc] - NCS_TYPE_ENGINE_STRUCTURE0,
                                                                  reinterpret_cast<void*>(reinterpret_cast<StackCell*>(m_pValueData)[nSrc])));
    } else {
        reinterpret_cast<StackCell*>(m_pValueData)[nDst] = reinterpret_cast<StackCell*>(m_pValueData)[nSrc];
    }
    m_pTypeData[nDst] = m_pTypeData[nSrc];
}

// Writes the stack as the GFF "Stack" list, with BasePointer / StackPointer / TotalSize on the
// outer struct, then one element per live cell carrying its type tag plus, for the tags whose
// payload is a scalar, the payload under "Value". Tags outside 3..6 fall through to the
// implementer's save slot.
int CVirtualMachineStack::SaveStack(CResGFF* pGff, CResStruct* pStruct)
{
    CResList list;
    CResStruct elem;
    pGff->WriteFieldINT(pStruct, static_cast<int>(m_nBasePointer), const_cast<char*>("BasePointer"));
    pGff->WriteFieldINT(pStruct, static_cast<int>(m_nStackPointer), const_cast<char*>("StackPointer"));
    pGff->WriteFieldINT(pStruct, m_nCapacity, const_cast<char*>("TotalSize"));
    if (m_nCapacity > 0) {
    pGff->AddList(&list, pStruct, const_cast<char*>("Stack"));
    for (int i = 0; static_cast<StackIndex>(i) < m_nStackPointer; i++) {
        pGff->AddListElement(&elem, &list, i);
        pGff->WriteFieldCHAR(&elem, m_pTypeData[i], const_cast<char*>("Type"));
        switch (m_pTypeData[i]) {
        case NCS_TYPE_INTEGER:
            pGff->WriteFieldINT(&elem, *reinterpret_cast<int*>(&m_pValueData[i]), const_cast<char*>("Value"));
            break;
        case NCS_TYPE_FLOAT:
            pGff->WriteFieldFLOAT(&elem, *reinterpret_cast<float*>(&m_pValueData[i]), const_cast<char*>("Value"));
            break;
        case NCS_TYPE_STRING:
            pGff->WriteFieldCExoString(&elem, **reinterpret_cast<CExoString**>(&m_pValueData[i]), const_cast<char*>("Value"));
            break;
        case NCS_TYPE_OBJECT:
            pGff->WriteFieldDWORD(&elem, *reinterpret_cast<unsigned int*>(&m_pValueData[i]), const_cast<char*>("Value"));
            break;
        default:
            m_pOwner->m_pCmdImplementer->SaveGameDefinedStructure(m_pTypeData[i] - NCS_TYPE_ENGINE_STRUCTURE0, m_pValueData[i], pGff, &elem);
            break;
        }
    }
    }
    return 1;
}

// Reads back what SaveStack writes, with the same tag map and the same implementer split, but the
// engine-structure arm sits at the load slot and takes the cell's address, since the load call
// allocates the cell. Both cell arrays are sized from TotalSize, the capacity, not from the
// entry count.
int CVirtualMachineStack::LoadStack(CResGFF* pGff, CResStruct* pStruct)
{
    CResList list;
    CResStruct elem;
    int nSuccess;
    m_nBasePointer = pGff->ReadFieldINT(pStruct, const_cast<char*>("BasePointer"), nSuccess, 0);
    m_nStackPointer = pGff->ReadFieldINT(pStruct, const_cast<char*>("StackPointer"), nSuccess, 0);
    int nCapacity = pGff->ReadFieldINT(pStruct, const_cast<char*>("TotalSize"), nSuccess, 0);
    m_nCapacity = nCapacity;
#ifdef K2_FIX_ENGINE_BUGS
    if (nCapacity < 1) {
        m_nStackPointer = 0;
        m_nBasePointer = 0;
        return 1;
    }
    if (m_nStackPointer > static_cast<uint64_t>(nCapacity))
        m_nStackPointer = nCapacity;
    if (m_nBasePointer > m_nStackPointer)
        m_nBasePointer = m_nStackPointer;
#else
    if (nCapacity < 1)
        return 1;
#endif
    m_pTypeData = new char[nCapacity];
    m_pValueData = new void*[nCapacity];
    pGff->GetList(&list, pStruct, const_cast<char*>("Stack"));
    for (int i = 0; static_cast<StackIndex>(i) < m_nStackPointer; i++) {
        pGff->GetListElement(&elem, &list, i);
        K2_ASSUME(i < nCapacity);   // the stack pointer is clamped to the capacity above
        m_pTypeData[i] = pGff->ReadFieldCHAR(&elem, const_cast<char*>("Type"), nSuccess, 0);
        switch (m_pTypeData[i]) {
        case NCS_TYPE_INTEGER: {
            int nValue = pGff->ReadFieldINT(&elem, const_cast<char*>("Value"), nSuccess, 0);
            reinterpret_cast<StackCell*>(m_pValueData)[i] = nValue;
            break;
        }
        case NCS_TYPE_FLOAT: {
            float fValue = pGff->ReadFieldFLOAT(&elem, const_cast<char*>("Value"), nSuccess, 0.0f);
            reinterpret_cast<StackCell*>(m_pValueData)[i] = *reinterpret_cast<int*>(&fValue);
            break;
        }
        case NCS_TYPE_STRING: {
            CExoString* pValue = new CExoString;
            *pValue = pGff->ReadFieldCExoString(&elem, const_cast<char*>("Value"), nSuccess, CExoString(""));
            m_pValueData[i] = pValue;
            break;
        }
        case NCS_TYPE_OBJECT: {
            int nValue = static_cast<int>(pGff->ReadFieldDWORD(&elem, const_cast<char*>("Value"), nSuccess, 0));
            reinterpret_cast<StackCell*>(m_pValueData)[i] = nValue;
            break;
        }
        default:
            m_pOwner->m_pCmdImplementer->LoadGameDefinedStructure(m_pTypeData[i] - NCS_TYPE_ENGINE_STRUCTURE0,
                                                                  &m_pValueData[i], pGff, &elem);
            break;
        }
    }
    return 1;
}

// Saves one whole script situation, which is the compiled image, the pointer bookkeeping and the
// operand stack, the last as a nested "Stack" struct handed to the Stack pair above.
//
// The CodeSize/Code arm is a three-way fallback. Write the situation's image if it already has
// one; otherwise write a zero CodeSize if the name still compiles; otherwise serialize the
// situation at the current slot, DeleteScript it and step the counter back, since the save
// path consumes the temporary situation it just compiled.
int CVirtualMachineInternal::SaveScriptSituation(CVirtualMachineScript* pSituation, CResGFF* pGff, CResStruct* pStruct)
{
    if (pSituation->m_sData != 0 && pSituation->m_nDataSize != 0) {
        pGff->WriteFieldINT(pStruct, pSituation->m_nDataSize, const_cast<char*>("CodeSize"));
        pGff->WriteFieldVOID(pStruct, pSituation->m_sData, pSituation->m_nDataSize, const_cast<char*>("Code"));
    } else if (ReadScriptFile(&pSituation->m_sName) == 0) {
        pGff->WriteFieldINT(pStruct, m_aScriptSituations[m_nSituationCount].m_nDataSize, const_cast<char*>("CodeSize"));
        pGff->WriteFieldVOID(pStruct, m_aScriptSituations[m_nSituationCount].m_sData,
                             m_aScriptSituations[m_nSituationCount].m_nDataSize, const_cast<char*>("Code"));
        DeleteScript(&m_aScriptSituations[m_nSituationCount]);
        m_nSituationCount--;
    } else {
        pGff->WriteFieldINT(pStruct, 0, const_cast<char*>("CodeSize"));
    }
    pSituation->m_nCRC = 0;
    pGff->WriteFieldDWORD(pStruct, 0, const_cast<char*>("CRC"));
    pGff->WriteFieldINT(pStruct, pSituation->m_nInstructionPtr, const_cast<char*>("InstructionPtr"));
    pGff->WriteFieldINT(pStruct, pSituation->m_nSecondaryPtr, const_cast<char*>("SecondaryPtr"));
    pGff->WriteFieldCExoString(pStruct, pSituation->m_sName, const_cast<char*>("Name"));
    pGff->WriteFieldINT(pStruct, pSituation->m_nStackSize, const_cast<char*>("StackSize"));
    CResStruct stackStruct;
    pGff->AddStructToStruct(&stackStruct, pStruct, const_cast<char*>("Stack"), 0);
    pSituation->m_pStack->SaveStack(pGff, &stackStruct);
    return 1;
}

// The reader half of SaveScriptSituation, with the same field order. A freshly loaded
// situation is always the newest, so its index is forced to 1.
int CVirtualMachineInternal::LoadScriptSituation(CVirtualMachineScript** ppSituation, CResGFF* pGff, CResStruct* pStruct)
{
    CResStruct stackStruct;
    int nSuccess;
    *ppSituation = new CVirtualMachineScript;
    (*ppSituation)->m_nDataSize = pGff->ReadFieldINT(pStruct, const_cast<char*>("CodeSize"), nSuccess, 0);
    if ((*ppSituation)->m_nDataSize != 0)
        (*ppSituation)->m_sData = new char[(*ppSituation)->m_nDataSize];
    else
        (*ppSituation)->m_sData = 0;
    pGff->ReadFieldVOID(pStruct, (*ppSituation)->m_sData, (*ppSituation)->m_nDataSize, const_cast<char*>("Code"), nSuccess, 0);
    (*ppSituation)->m_nCRC = pGff->ReadFieldDWORD(pStruct, const_cast<char*>("CRC"), nSuccess, 0);
    if (nSuccess == 0)
        (*ppSituation)->m_nCRC = 0;
    (*ppSituation)->m_nSituationIndex = 1;
    (*ppSituation)->m_nInstructionPtr = pGff->ReadFieldINT(pStruct, const_cast<char*>("InstructionPtr"), nSuccess, 0);
    (*ppSituation)->m_nSecondaryPtr = pGff->ReadFieldINT(pStruct, const_cast<char*>("SecondaryPtr"), nSuccess, 0);
    (*ppSituation)->m_sName = pGff->ReadFieldCExoString(pStruct, const_cast<char*>("Name"), nSuccess, CExoString(""));
    (*ppSituation)->m_nStackSize = pGff->ReadFieldINT(pStruct, const_cast<char*>("StackSize"), nSuccess, 0);
    pGff->GetStructFromStruct(&stackStruct, pStruct, const_cast<char*>("Stack"));
    (*ppSituation)->m_pStack = new CVirtualMachineStack;
    (*ppSituation)->m_pStack->m_pOwner = this;
    (*ppSituation)->m_pStack->LoadStack(pGff, &stackStruct);
    return 1;
}

// Loads a compiled .ncs into the next free situation slot. Returns 0 on success, or the negated
// SCRIPT_ERROR_TOO_MANY_LEVELS_OF_RECURSION (too many situations), SCRIPT_ERROR_FILE_NOT_OPENED
// (resource demand failed) or SCRIPT_ERROR_FILE_NOT_COMPILED_SUCCESSFULLY (malformed header). The
// situation counter is incremented up front and put back on every failure path.
//
// The "NCS V" prefix, the '.', the two version digits and the trailing 'B' are checked one byte at
// a time; each digit is range-guarded to '1'..'9', contributing 0 when out of range. The payload
// past the header is what the situation keeps.
int CVirtualMachineInternal::ReadScriptFile(CExoString* pScriptName)
{
    int nOld = m_nSituationCount;
    m_nSituationCount = nOld + 1;
    if (nOld > SCRIPT_SITUATION_COUNT - 2) {
        m_nSituationCount = nOld;
        return -SCRIPT_ERROR_TOO_MANY_LEVELS_OF_RECURSION;
    }
    if (pScriptName != 0) {
        CResRef resRef(*pScriptName);
        SetResRef(resRef, 0);
    } else {
        CResRef resRef("");
        SetResRef(resRef, 0);
    }
    if (m_pRes->Demand() == 0) {
        m_nSituationCount--;
        return -SCRIPT_ERROR_FILE_NOT_OPENED;
    }
    char* pData = static_cast<char*>(m_pRes->GetNCSDataPtr());
    int nSize = m_pRes->GetNCSSize();
#ifdef K2_FIX_ENGINE_BUGS
    m_aScriptSituations[m_nSituationCount].m_sName = pScriptName != 0 ? *pScriptName : CExoString("");
#else
    m_aScriptSituations[m_nSituationCount].m_sName = *pScriptName;
#endif
    if (pData[0] == 'N' && pData[1] == 'C' && pData[2] == 'S' && pData[3] == ' '
        && pData[4] == 'V' && pData[6] == '.') {
        int nVersion = 0;
        if (pData[5] >= '1' && pData[5] <= '9')
            nVersion = (pData[5] - '0') * 10;
        if (pData[7] >= '1' && pData[7] <= '9')
            nVersion += pData[7] - '0';
        if (nVersion == 10 && pData[8] == 'B') {
            char* pCode = pData + NCS_HEADER_SIZE;
            int nCodeSize = nSize - NCS_HEADER_SIZE;
            InitializeScript(&m_aScriptSituations[m_nSituationCount], pCode, nCodeSize);
            m_pRes->Release();
            SetResRef(CResRef(""), 0);
            return 0;
        }
    }
    m_nSituationCount--;
    m_pRes->Release();
    return -SCRIPT_ERROR_FILE_NOT_COMPILED_SUCCESSFULLY;
}
