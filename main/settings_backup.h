/* TamaNest settings backup on the SD card (settings_backup.c). */
#pragma once
#include <stdbool.h>
#define SETTINGS_BACKUP_PATH "/sdcard/saves/settings.bak"
bool settings_backup_write(const char *path);      /* writes only when the contents changed; false = could not write */
bool settings_backup_exists(const char *path);
int  settings_backup_restore(const char *path);    /* entries restored, -1 = no usable file */
