#pragma once
#include "k2stdint.h"

#if KOTOR1
// bionic's _FORTIFY_SOURCE=2 memcpy (bits/fortify/string.h), which K1's unaligned stores went
// through: an always-inline wrapper whose destination carries its object size. The engine's own
// declarations (port/libcstring.h) leave memcpy an opaque call, and bionic's header cannot be
// included beside them.
static inline __attribute__((always_inline)) void* K1FortifiedMemcpy(
    void* const pDst __attribute__((pass_object_size(0))), const void* pSrc, size_t nSize)
{
    size_t nDstSize = __builtin_object_size(pDst, 0);
    if (nDstSize == static_cast<size_t>(-1) || nDstSize >= nSize)
        return __builtin_memcpy(pDst, pSrc, nSize);  // idiom-exempt: forwards the caller's byte count
    return __builtin___memcpy_chk(pDst, pSrc, nSize, nDstSize);
}

// bionic's memcpy as the build's API level declares it: the fortified wrapper from API 17, the plain
// builtin below (K1's armv7 libKOTOR.so is API 16).
static inline __attribute__((always_inline)) void* K1BionicMemcpy(
    void* const pDst __attribute__((pass_object_size(0))), const void* pSrc, size_t nSize)
{
#if !defined(K2_HOST_BUILD) && (!defined(_FORTIFY_SOURCE) || (defined(__ANDROID_API__) && __ANDROID_API__ < 17))
    return __builtin_memcpy(pDst, pSrc, nSize);  // idiom-exempt: forwards the caller's byte count
#else
    return K1FortifiedMemcpy(pDst, pSrc, nSize);
#endif
}

// K1 only: a pointer into a possibly unaligned buffer, carried with an alignment flag so elements
// can be read and written through memcpy when the pointer is misaligned.
template <class T>
struct CAlignedPtr {
    T*   m_p;
    bool m_bAligned;

    CAlignedPtr() : m_p(0), m_bAligned(true) {}
    CAlignedPtr(T* p) : m_p(p), m_bAligned((reinterpret_cast<uint64_t>(p) & 3) == 0) {}
    CAlignedPtr(const CAlignedPtr& o) : m_p(o.m_p), m_bAligned(o.m_bAligned) {}
    CAlignedPtr& operator=(T* p)
    {
        m_p = p;
        m_bAligned = (reinterpret_cast<uint64_t>(p) & 3) == 0;
        return *this;
    }
    operator T*() const { return m_p; }
    CAlignedPtr operator+(unsigned int n) const { return CAlignedPtr(m_p + n); }

    T Get() const
    {
        if (m_bAligned) {
            return *m_p;
        }
        T t;
        __builtin_memcpy(&t, reinterpret_cast<const char*>(m_p), sizeof(T));
        return t;
    }
    T Get(int n) const
    {
        CAlignedPtr p(*this);
        p.m_p = reinterpret_cast<T*>(reinterpret_cast<char*>(m_p) + n * sizeof(T));  // raw-offset: the aligned-pointer helper steps by sizeof(T)
        return p.Get();
    }
    void Set(const T& t)
    {
        if (m_bAligned) {
            *m_p = t;
        } else {
            K1FortifiedMemcpy(reinterpret_cast<char*>(m_p), &t, sizeof(T));
        }
    }
    // Set through bionic's memcpy as the build's API level declares it (K1BionicMemcpy): the res-helper
    // stamps' pointer store.
    void SetPlain(const T& t)
    {
        if (m_bAligned) {
            *m_p = t;
        } else {
            K1BionicMemcpy(reinterpret_cast<char*>(m_p), &t, sizeof(T));
        }
    }
    // The indexed setters read the pointer before the alignment flag, so both arms store through one
    // address and the compiler merges them (the K1 images keep the flag's dead load).
    void Set(int n, const T& t)
    {
        T* p = m_p;
        if (m_bAligned) {
            p[n] = t;
        } else {
            K1FortifiedMemcpy(reinterpret_cast<char*>(p + n), &t, sizeof(T));
        }
    }
    void SetAt(unsigned int n, const T& t)
    {
        T* p = m_p;
        if (m_bAligned) {
            p[n] = t;
        } else {
            K1FortifiedMemcpy(reinterpret_cast<char*>(p) + n * sizeof(T), &t, sizeof(T));  // raw-offset: the aligned-pointer helper steps by sizeof(T)
        }
    }
    // The indexed setters through bionic's memcpy as the build's API level declares it (K1BionicMemcpy):
    // the collision-mesh transforms and the GFF packer, whose images hold the value in registers.
    void SetPlain(int n, const T& t)
    {
        T* p = m_p;
        if (m_bAligned) {
            p[n] = t;
        } else {
            K1BionicMemcpy(reinterpret_cast<char*>(p + n), &t, sizeof(T));
        }
    }
    void SetAtPlain(unsigned int n, const T& t)
    {
        char* p = reinterpret_cast<char*>(m_p) + n * sizeof(T);  // raw-offset: the aligned-pointer helper steps by sizeof(T)
        if (m_bAligned) {
            *reinterpret_cast<T*>(p) = t;
        } else {
            K1BionicMemcpy(p, &t, sizeof(T));
        }
    }
    void SetAtPlain(int n, const T& t)
    {
        char* p = reinterpret_cast<char*>(m_p) + n * sizeof(T);  // raw-offset: the aligned-pointer helper steps by sizeof(T)
        if (m_bAligned) {
            *reinterpret_cast<T*>(p) = t;
        } else {
            K1BionicMemcpy(p, &t, sizeof(T));
        }
    }
    // The indexed setters with the copy's destination typed `T*` where bionic's memcpy is the plain
    // builtin (K1BionicMemcpy's API gate): the builtin then carries T's alignment, so the unaligned arm
    // lowers to the aligned arm's store (the triangle-adjacency fill, the GFF field append).
    void SetTyped(int n, const T& t)
    {
        T* p = m_p;
        if (m_bAligned) {
            p[n] = t;
        } else {
#if !defined(K2_HOST_BUILD) && (!defined(_FORTIFY_SOURCE) || (defined(__ANDROID_API__) && __ANDROID_API__ < 17))
            __builtin_memcpy(p + n, &t, sizeof(T));
#else
            K1FortifiedMemcpy(reinterpret_cast<char*>(p + n), &t, sizeof(T));
#endif
        }
    }
    void SetAtTyped(unsigned int n, const T& t)
    {
        T* p = m_p;
        if (m_bAligned) {
            p[n] = t;
        } else {
#if !defined(K2_HOST_BUILD) && (!defined(_FORTIFY_SOURCE) || (defined(__ANDROID_API__) && __ANDROID_API__ < 17))
            __builtin_memcpy(p + n, &t, sizeof(T));
#else
            K1FortifiedMemcpy(reinterpret_cast<char*>(p) + n * sizeof(T), &t, sizeof(T));
#endif
        }
    }
    // Frees the buffer and nulls the pointer; the alignment flag is left alone.
    void Delete()
    {
        if (m_p != 0) {
            delete m_p;
            m_p = 0;
        }
    }
};
#endif
