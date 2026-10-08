/*
 * DSETUP.dll shim for Gangsters: Organized Crime.
 *
 * gangsters.exe imports the (obsolete) DirectX setup DLL from its own folder, which makes it a reliable
 * injection point: we ship this DLL as DSETUP.dll, forward all of its exports to the original (renamed
 * DSETUP_orig.dll), and use DllMain to hook the game's MCI music calls.
 */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "mci_music.h"

static FILE *g_log;

void shim_log(const char *fmt, ...) {
    if (!g_log) return;
    va_list ap; va_start(ap, fmt);
    fprintf(g_log, "[%lu] ", GetCurrentThreadId());
    vfprintf(g_log, fmt, ap); fputc('\n', g_log); fflush(g_log);
    va_end(ap);
}

/* Replace one import (by name) of `dll` in module `mod`'s IAT. Returns 1 if patched. */
static int hook_iat(HMODULE mod, const char *dll, const char *func, void *replacement, void **original) {
    BYTE *base = (BYTE *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); d->Name; d++) {
        if (lstrcmpiA((const char *)(base + d->Name), dll)) continue;
        IMAGE_THUNK_DATA *oft = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *ft = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; oft->u1.AddressOfData; oft++, ft++) {
            if (IMAGE_SNAP_BY_ORDINAL(oft->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME *n = (IMAGE_IMPORT_BY_NAME *)(base + oft->u1.AddressOfData);
            if (strcmp((const char *)n->Name, func)) continue;
            DWORD old;
            VirtualProtect(&ft->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            if (original && !*original) *original = (void *)ft->u1.Function;
            ft->u1.Function = (DWORD_PTR)replacement;
            VirtualProtect(&ft->u1.Function, sizeof(void *), old, &old);
            return 1;
        }
    }
    return 0;
}

static void install_hooks(void) {
    /* GOG's PATCH.dll maps the game's CD-audio commands to Music\N.mp3 MCI calls; hook its imports so that
     * mapping stays intact. Without PATCH.dll (non-GOG copy) hook the exe directly. Never hook both: PATCH.dll
     * may wrap the exe's import at runtime, which would recurse. */
    HMODULE m = GetModuleHandleA("PATCH.dll");
    const char *which = "PATCH.dll";
    if (!m) { m = GetModuleHandleA(NULL); which = "exe"; }
    void *ignore = NULL;
    int a = hook_iat(m, "winmm.dll", "mciSendCommandA", (void *)mci_send_command, &ignore);
    int b = hook_iat(m, "winmm.dll", "mciGetErrorStringA", (void *)mci_get_error_string, &ignore);
    shim_log("hooked %s: mciSendCommandA=%d mciGetErrorStringA=%d", which, a, b);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        char p[MAX_PATH];
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, p, MAX_PATH);
        char *s = strrchr(p, '\\');
        if (s) *s = 0;
        char logpath[MAX_PATH];
        wsprintfA(logpath, "%s\\gangsters_patch.log", p);
        g_log = fopen(logpath, "w");
        char orig[MAX_PATH];
        wsprintfA(orig, "%s\\DSETUP_orig.dll", p);
        HMODULE o = LoadLibraryA(orig);   /* resolves our forwarded exports */
        shim_log("shim attached; DSETUP_orig=%p", (void *)o);
        mci_music_init(p);
        install_hooks();
    }
    return TRUE;
}
