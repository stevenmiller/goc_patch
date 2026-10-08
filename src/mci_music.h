#pragma once
#include <windows.h>
#include <mmsystem.h>

void shim_log(const char *fmt, ...);
void mci_music_init(const char *game_dir);

MCIERROR WINAPI mci_send_command(MCIDEVICEID id, UINT msg, DWORD_PTR flags, DWORD_PTR param);
BOOL WINAPI mci_get_error_string(MCIERROR err, LPSTR buf, UINT len);

extern MCIERROR (WINAPI *g_real_mciSendCommandA)(MCIDEVICEID, UINT, DWORD_PTR, DWORD_PTR);
extern BOOL (WINAPI *g_real_mciGetErrorStringA)(MCIERROR, LPSTR, UINT);
