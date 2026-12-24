#include "aurglcore_ios.h"
#include "port/aslglapi.h"

#undef glGetString  // the plain C entry point, not port/k1gl.h's KOTOR 1 name
extern "C" const unsigned char* glGetString(unsigned int eName);
#include "port/crtapi.h"
#include "port/libcstring.h"
#include "port/libcstdlib.h"

// Scan the GL_EXTENSIONS string for pszExtension. The match path returns without freeing the
// duplicate; the fall-through frees it.
bool glExtensionSupported(const char* pszExtension)
{
    char* pszList = _strdup(reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS)));
    char* pszToken = strtok(pszList, " ");
    while (pszToken != 0)
    {
        if (strcmp(pszExtension, pszToken) == 0)
            return true;
        pszToken = strtok(0, " ");
    }
    free(pszList);
    return false;
}
