#include "CExoArrayListImpl.h"
#include "exostring.h"
#include "exolocstring.h"
#include "exoresman.h"
#include "Vector.h"
#include "swroomsurfacemesh.h"
#include "swgui.h"
#include "exobaseinternal.h"
#include "nwccreaturestats.h"
#include "nwscreaturestats.h"
#include "nwsvartable.h"
#include "nwsjournal.h"
#include "ClientExoAppInternal.h"
#include "nwjournal.h"


// DerefContains compares pointees: no by-value element type has one.
template <> int CExoArrayList<unsigned long long>::DerefContains(unsigned long long) const = delete;
#if K2_ULL_DISTINCT
template <> int CExoArrayList<uint32_l_t>::DerefContains(uint32_l_t) const = delete;
#endif
template <> int CExoArrayList<int>::DerefContains(int) const = delete;
template <> int CExoArrayList<float>::DerefContains(float) const = delete;
template <> int CExoArrayList<unsigned short>::DerefContains(unsigned short) const = delete;
template <> int CExoArrayList<CExoString>::DerefContains(CExoString) const = delete;
template <> int CExoArrayList<CResRef>::DerefContains(CResRef) const = delete;
template <> int CExoArrayList<CExoLocString>::DerefContains(CExoLocString) const = delete;

// Every element type the rest of the engine instantiates.
template class CExoArrayList<unsigned long long>;

#if K2_ULL_DISTINCT
template class CExoArrayList<uint32_l_t>;
#else  // `unsigned long long` is the 32-bit id here; the 64-bit effect-id list is its own type
template void CExoArrayList<uint64_ll_t>::AddUnique(uint64_ll_t);
#endif

template class CExoArrayList<int>;

template class CExoArrayList<float>;

template class CExoArrayList<unsigned short>;

template class CExoArrayList<CExoString>;

template class CExoArrayList<CResRef>;

template class CExoArrayList<CExoLocString>;

template void CExoArrayList<CSWRoomSurfaceMeshAABBNode>::Allocate(int);

template void CExoArrayList<Vector>::Insert(Vector, int);

template void CExoArrayList<CFileInfo>::Allocate(int);
template void CExoArrayList<CFileInfo>::Insert(CFileInfo, int);

template void CExoArrayList<CSWGuiExtent>::Add(CSWGuiExtent);

template void CExoArrayList<CSWCStats_SpellLikeAbility>::Allocate(int);
template void CExoArrayList<CSWSStats_SpellLikeAbility>::Allocate(int);

template void CExoArrayList<CSWSScriptVar>::Allocate(int);

template void CExoArrayList<SJournalEntry>::Allocate(int);

template void CExoArrayList<CExoArrayList<CExoString> >::Allocate(int);

template void CExoArrayList<CGuiStringStruct>::Allocate(int);

template void CExoArrayList<CGuiStringStruct>::Insert(CGuiStringStruct, int);

template void CExoArrayList<CSWCJournalPendingUpdate>::Allocate(int);

template void CExoArrayList<CWorldJournalEntry>::Allocate(int);
