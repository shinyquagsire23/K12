#ifndef ASLPATHS_H
#define ASLPATHS_H

// The ASL path library's folder names and preference keys (K2 only). The header defines them as
// file-local `std::string`s, so every K2 translation unit that includes it builds its own copies at
// startup; nothing reads them in this tree. On armv7 they sit in each unit's merged `.bss` block,
// ahead of the unit's own 12-byte statics.
#if !KOTOR1 && defined(__cplusplus)
#include <string>

static const std::string s_strDocumentsFolder = "Documents";
static const std::string s_strLinuxDataHome = ".local/share/aspyr-media";
static const std::string s_strLinuxDocumentsFolder = s_strLinuxDataHome;
static const std::string s_strLinuxSettingsFolder = s_strLinuxDataHome;
static const std::string s_strMusicFolder = "Music";
static const std::string s_strPicturesFolder = "Pictures";
static const std::string s_strVideosFolder = "Videos";
static const std::string s_strLinuxFontsFolder = s_strLinuxDataHome + "/Fonts";
static const std::string s_strDesktopFolder = "Desktop";
static const std::string s_strCurrentFolder = "./";
static const std::string s_strPathSeparator = "/";
static const std::string s_strPreferencesApplication = "kCFPreferencesCurrentApplication";
#endif

#endif // ASLPATHS_H
