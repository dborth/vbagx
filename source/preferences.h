/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2008-2026
 *
 * preferences.h
 *
 * Preferences save/load to XML file
 ***************************************************************************/

#include <stddef.h>

bool SavePrefs();
bool SavePrefsAndWait();
bool LoadPrefs();
#ifdef __WIIU__
bool LoadBundlePrefs(const char * path); // a bundled game's settings.xml, over the ones loaded (bundle.h)
#endif
void CreateMissingDirectories();
void FixInvalidSettings();
void DefaultSettings();
void ApplySettings();
bool SavePalettes(bool silent);
bool LoadPalettes();
void SetPalette(const char *gameName);
bool SavePaletteAs(bool silent, const char *name);

// Folder that holds settings.xml (false if not known yet). Files that belong next
// to the settings use it too, eg. favorites.txt.
bool GetPrefsFolder(char * folder, size_t folderSize);
// Rewrites a stored usb:/ usb2:/ usb3:/ path to the USB slot the same file is in now
void RemapUsbPathIfNeeded(char * path, size_t pathSize);
