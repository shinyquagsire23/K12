// The ASL2 expansion-archive (OBB) file system: the names Java hands over and the two volumes mounted
// from them. Only the parts that own this unit's statics are here; the volume class is the library's.

#if !KOTOR1
#include <jni.h>
#include <stdio.h>
#include <string>
#include "port/aslpaths.h"

static std::string s_mainObbFileName;
static std::string s_patchObbFileName;

extern "C" void Java_com_aspyr_base_ASPYR_mainObbFileName(JNIEnv* env, jobject, jstring strObbName)
{
    const char* pszName = env->GetStringUTFChars(strObbName, 0);
    s_mainObbFileName.assign(pszName);
}

extern "C" void Java_com_aspyr_base_ASPYR_patchObbFileName(JNIEnv* env, jobject, jstring strObbName)
{
    const char* pszName = env->GetStringUTFChars(strObbName, 0);
    s_patchObbFileName.assign(pszName);
}

// The hosts link their own file layer, not the library's.
#ifndef K2_HOST_BUILD
namespace ASL {
namespace FsApi {

namespace Native {
FILE* fopen(const std::string& sPath, const char* pszMode);
}

namespace Obb {

class Vfs {
public:
    explicit Vfs(FILE* pFile);
    virtual ~Vfs();

private:
    void* m_pArchive;
};

void initVfs()
{
    if (FILE* pMain = Native::fopen(s_mainObbFileName.c_str(), "rb")) {
        static Vfs mainVfs(pMain);
    }
    if (FILE* pPatch = Native::fopen(s_patchObbFileName.c_str(), "rb")) {
        static Vfs patchVfs(pPatch);
    }
}

} // namespace Obb
} // namespace FsApi
} // namespace ASL
#endif // !K2_HOST_BUILD
#endif // !KOTOR1
