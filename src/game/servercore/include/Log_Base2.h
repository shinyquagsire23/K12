#pragma once

#include "port/libcmath.h"

// log2(n), rounded to the nearest int. Used for the damage-flag-bits to node sub-type mapping.
inline int Log_Base2(int n)
{
    static int nRetVal;
#if KOTOR1 && defined(__arm__) && !defined(K2_FIX_ENGINE_BUGS)
    // sic: K1's 32-bit build truncates, so bits 7, 11 and 14 land one slot low.
    nRetVal = static_cast<int>(log10f(static_cast<float>(n)) * 3.321928f);
#else
    nRetVal = static_cast<int>(log10f(static_cast<float>(n)) * 3.321928f + 0.5f);
#endif
    return nRetVal;
}
