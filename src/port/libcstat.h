#ifndef LIBCSTAT_H
#define LIBCSTAT_H
#include "k2stdint.h"
#include "k2layout.h"

// The engine's <sys/stat.h>, with bionic's struct stat (aarch64 and arm) and the three calls the engine
// makes, declared once (port/libcbase.h explains the scheme). stat and chmod are nounwind where
// bionic's are not, so this header comes after every system header in a TU.

#if defined(K2_HOST_BUILD)
// The host C library fills its own, larger layout, so this model would overflow the stack there.
// Only st_mode and the modification time are read, and every layout carries them.
#include <sys/stat.h>
#else  // bionic's declarations, without its headers

#if !defined(_SYS_STAT_H_)
#if defined(__arm__)  // bionic's arm layout (0x68 bytes): 64-bit ids, 32-bit inode and times
struct stat {
    uint64_ll_t   st_dev;
    unsigned char __pad0[4];
    unsigned int  __st_ino;
    unsigned int  st_mode;
    unsigned int  st_nlink;
    unsigned int  st_uid;
    unsigned int  st_gid;
    uint64_ll_t   st_rdev;
    unsigned char __pad3[4];
    int64_ll_t    st_size;
    unsigned int  st_blksize;
    uint64_ll_t   st_blocks;
    int32_t       st_atime_sec, st_atime_nsec;
    int32_t       st_mtime_sec, st_mtime_nsec;
    int32_t       st_ctime_sec, st_ctime_nsec;
    uint64_ll_t   st_ino;
};
#else
struct stat {
    uint64_t      st_dev;
    uint64_t      st_ino;
    unsigned int  st_mode;
    unsigned int  st_nlink;
    unsigned int  st_uid;
    unsigned int  st_gid;
    uint64_t      st_rdev;
    uint64_t      _pad1;
    int64_t       st_size;
    int           st_blksize;
    int           _pad2;
    int64_t       st_blocks;
    int64_t       st_atime_sec, st_atime_nsec;
    int64_t       st_mtime_sec, st_mtime_nsec;
    int64_t       st_ctime_sec, st_ctime_nsec;
    unsigned int  _unused4, _unused5;
};
K2_LAYOUT_ASSERT(sizeof(struct stat) == 0x80, "bionic aarch64 stat size drift");
#endif

extern "C" {
int stat(const char* pszPath, struct stat* pBuf) throw();
int chmod(const char* pszPath, unsigned int nMode) throw();
int fstat(int fd, struct stat* pBuf);
}
#endif

#endif  // K2_HOST_BUILD

#endif // LIBCSTAT_H
