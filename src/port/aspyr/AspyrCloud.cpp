#include "AndroidJNI.h"
#include "port/sdlapi.h"

#include <algorithm>
#include <string>

void SetCloudSynchStatus(CloudSynchStatus status);

// The status is bumped to 1, in flight, before the Java call; the native* cloud callbacks advance
// the same enum to 2 and 3, so this is the producer of that handshake.
void SynchCloudSave()
{
    SetCloudSynchStatus(CloudSynchStatus_Synchronizing);

    JNIEnv* env = Android_JNI_GetEnv();
    jclass cls = env->FindClass("com/aspyr/base/ASPYR");
    jmethodID mid = env->GetStaticMethodID(cls, "SynchCloudSave", "()V");
    env->CallStaticVoidMethod(cls, mid);
    env->DeleteLocalRef(cls);
}


static void WriteCloudSaveFile(const char* pszMethod, const char* pszPath, const char* pszData, unsigned int nLen)
{
    JNIEnv* env = Android_JNI_GetEnv();
    jclass cls = env->FindClass("com/aspyr/base/ASPYR");
    jmethodID mid = env->GetStaticMethodID(cls, pszMethod, "(Ljava/lang/String;Ljava/lang/String;J)V");
    jstring jstrPath = env->NewStringUTF(pszPath);
    env->CallStaticVoidMethod(cls, mid, jstrPath, env->NewStringUTF(pszData), static_cast<jlong>(nLen));
    env->DeleteLocalRef(jstrPath);
    env->DeleteLocalRef(cls);
}

// Writes several files with the same path idiom as the single-file writer below, wrapped in a loop
// over the files, with each path appended to one semicolon-separated list that is what reaches
// Java.
void IosCloudWriteFiles(const char** ppszFiles, int nCount, const char* pszData, unsigned int nLen)
{
    std::string strAll;

    for (int i = 0; i < nCount; i++)
    {
        std::string strPath(ppszFiles[i]);
        std::replace(strPath.begin(), strPath.end(), '\\', '/');

        std::string strFull =
            (std::string(SDL_AndroidGetExternalStoragePath()) + "/" + strPath).c_str();

        strAll.append(strFull);
        strAll += ";";
    }

    WriteCloudSaveFile("WriteMultiFileCloudSave", strAll.c_str(), pszData, nLen);
}

// The cloud layer's writer. It normalises the path, glues it onto the external-storage root, and
// hands it to Java along with the payload and its length.
void IosCloudWrite(const char* pszPath, const char* pszData, unsigned int nLen)
{
    std::string strPath(pszPath);
    std::replace(strPath.begin(), strPath.end(), '\\', '/');

    std::string strFull =
        (std::string(SDL_AndroidGetExternalStoragePath()) + "/" + strPath).c_str();
    WriteCloudSaveFile("WriteCloudSave", strFull.c_str(), pszData, nLen);
}

// The rest of the family does nothing on Android. The file is named for iOS and ships in the
// Android library, where every body is an empty shim or a read of the Google-Play flag. The real
// work happens in Java.
bool IsAmazon();

extern volatile bool g_GooglePlay;

void IosCloudWrite(const char* pszPath, const char* pszData, unsigned int nLen);
void IosCloudInit(const char* pszRoot, bool bSomething)
{
    K2_UNUSED(pszRoot); K2_UNUSED(bSomething);
}

bool IosCloudChanged()
{
    return false;
}

bool IosCloudAvailable()
{
    if (IsAmazon())
        return false;
    return g_GooglePlay;
}

void IosCloudDelete()
{
}

bool IosCloudIsAvailable()
{
    return IosCloudAvailable();
}

void IosCloudWrite(const char* pszPath)
{
    IosCloudWrite(pszPath, 0, 0);
}
