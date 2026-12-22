/* OST switch for Dies irae, version 1.1 (Amantes amentes 4:3, DX and Steam, Acta est Fabula).
   Loaded as dinput8.dll. Forwards DirectInput8Create to the system DLL and, only when the
   host program contains the exact code it knows, adds the VN/Anime switch. */
#include <windows.h>
#include <stdio.h>


typedef HRESULT (WINAPI *di8c)(HINSTANCE, DWORD, REFIID, LPVOID *, LPUNKNOWN);
static HMODULE real; static di8c realCreate; static HMODULE self;
static wchar_t ini[MAX_PATH + 32];
static int scanning;
static void attempt(const char *from);

static void load_real(void) {
    if (real) return;
    wchar_t p[MAX_PATH + 32]; UINT n = GetSystemDirectoryW(p, MAX_PATH);
    if (!n) return;
    lstrcpyW(p + n, L"\\dinput8.dll");
    real = LoadLibraryW(p);
    if (real) realCreate = (di8c)GetProcAddress(real, "DirectInput8Create");
}
HRESULT WINAPI DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID *o, LPUNKNOWN u) {
    load_real();
    if (scanning) attempt("input");
    return realCreate ? realCreate(h, v, r, o, u) : E_FAIL;
}

/* game addresses, found at run time by scan() (fixed image base, no relocations) */
typedef struct {
    DWORD bgmPath;    /* int  (ctx, number, wchar_t *out)                 */
    DWORD bgmStart;   /* void (startMs, float vol, fadeMs)                */
    DWORD bgmLoop;    /* void (loopStart, loopEnd)                        */
    DWORD setOpt;     /* void (value): hidden yes/no option               */
    DWORD retLoad;    /* return address of setOpt when settings load      */
    DWORD optValue;   /* int: current option value                        */
    DWORD bgm;        /* {handle, active, loop, number, float volume}     */
} build_t;
static const build_t *G;
static build_t found;
#define OPT_VALUE  (*(volatile int *)G->optValue)
#define BGM_HANDLE (*(void *volatile *)G->bgm)
#define BGM_ACTIVE (*(volatile int *)(G->bgm + 4))
#define BGM_NUMBER (*(volatile int *)(G->bgm + 12))
#define BGM_VOLUME (*(volatile float *)(G->bgm + 16))

typedef int  (__cdecl *path_t)(void *, int, wchar_t *);
typedef void (__cdecl *start_t)(int, float, int);
typedef void (__cdecl *two_t)(int, int);
typedef void (__cdecl *one_t)(int);
static path_t oPath; static two_t oLoop; static one_t oSet;
static int anime;                       /* choice for the story (Sound Setting)      */
static int exAnime;                     /* separate choice for the Extras player     */
static DWORD exRet[2];                  /* where the Extras player asks for a file   */

static int mapped(int n) {
    return (n >= 3 && n <= 31) || n == 34 || (n >= 52 && n <= 59) || (n >= 63 && n <= 65);
}
static int __cdecl hPath(void *ctx, int n, wchar_t *out) {
    DWORD r = (DWORD)__builtin_return_address(0);
    if (exRet[0] && (r == exRet[0] || r == exRet[1])) {
        /* Extras: every song with any anime recording, including the four instrumentals */
        if (exAnime && (mapped(n) || n == 1 || n == 61 || n == 62 || n == 67) && oPath(ctx, n + 100, out)) return 1;
        return oPath(ctx, n, out);
    }
    if (anime && mapped(n) && oPath(ctx, n + 100, out)) return 1;
    return oPath(ctx, n, out);           /* VN track, also the fallback */
}
static void __cdecl hLoop(int a, int b) {
    if (anime && mapped(BGM_NUMBER)) return;   /* loop marks belong to the VN file */
    oLoop(a, b);
}
static void __cdecl hSet(int v) {
    if ((unsigned)__builtin_return_address(0) == G->retLoad) {   /* start-up: use our own saved choice */
        anime = GetPrivateProfileIntW(L"OST", L"Anime", 0, ini) != 0;
        oSet(anime);
        return;
    }
    oSet(v);
    v = OPT_VALUE != 0;
    if (v == anime) return;
    anime = v;
    WritePrivateProfileStringW(L"OST", L"Anime", v ? L"1" : L"0", ini);
    if (BGM_HANDLE && BGM_ACTIVE && mapped(BGM_NUMBER))
        ((start_t)G->bgmStart)(0, BGM_VOLUME, 300);
}

static BYTE *tramp;
static void *hook(DWORD at, int len, void *to) {
    BYTE *t = tramp, *p = (BYTE *)at; DWORD old; tramp += 32;
    memcpy(t, p, len); t[len] = 0xE9; *(DWORD *)(t + len + 1) = (at + len) - (DWORD)(t + len + 5);
    VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9; *(DWORD *)(p + 1) = (DWORD)to - (at + 5);
    for (int i = 5; i < len; i++) p[i] = 0x90;
    VirtualProtect(p, len, old, &old); FlushInstructionCache(GetCurrentProcess(), p, len);
    return t;
}
static const BYTE sPath[] = {0x55,0x8B,0xEC,0x56,0x8B,0x75,0x10};
static const BYTE sLoop[] = {0x55,0x8B,0xEC,0xA1}   /* + global address, 8 bytes in all */;
static const BYTE sSet[]  = {0x55,0x8B,0xEC,0x56,0x8B,0x75,0x08};
static const BYTE sStart[]= {0x55,0x8B,0xEC,0x81,0xEC,0x0C,0x02,0x00,0x00};

/* ---------------------------------------------------------------------------------------
   Finding the game's functions by shape. The 4:3, DX and Fabula programs can be read as soon as
   we are loaded. The Steam program's code only exists in memory once Steam has started it, so
   there we wait for the game's own start-up code. If anything differs, the add-on does nothing. */
static BYTE *img; static DWORD tOff, tLen, imgLen;
static int done, tries;
static wchar_t logPath[MAX_PATH + 32], menuFile[MAX_PATH + 64];

static void note(const char *f, ...) {
    char b[512]; va_list a; va_start(a, f); int n = vsnprintf(b, sizeof b - 3, f, a); va_end(a);
    if (n < 0 || n > (int)sizeof b - 3) n = sizeof b - 3;
    b[n++] = '\r'; b[n++] = '\n';
    HANDLE h = CreateFileW(logPath, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, b, n, &w, NULL); CloseHandle(h); }
}
static DWORD rd(DWORD a) { return *(DWORD *)a; }
static int inText(DWORD a) { DWORD b = (DWORD)img + tOff; return a >= b && a < b + tLen - 0x400; }
static int inImg(DWORD a)  { return a >= (DWORD)img + 0x1000 && a < (DWORD)img + imgLen - 64; }
static DWORD callTo(DWORD a) { return a + 5 + rd(a + 1); }

static DWORD wstr(const wchar_t *t) {               /* NUL-delimited wide string in the data */
    int n = (lstrlenW(t) + 1) * 2; BYTE *p = img + tOff + tLen, *e = img + imgLen - n;
    for (p = (BYTE *)(((DWORD)p + 3) & ~3); p < e; p += 2)
        if (*(wchar_t *)p == *t && !memcmp(p, t, n) && !((wchar_t *)p)[-1]) return (DWORD)p;
    return 0;
}
static DWORD pushOf(DWORD v, DWORD from) {
    DWORD b = (DWORD)img + tOff, e = b + tLen - 8;
    for (DWORD p = from ? from : b; p < e; p++) if (*(BYTE *)p == 0x68 && rd(p + 1) == v) return p;
    return 0;
}
static DWORD funcOf(DWORD a) {                      /* back to "push ebp; mov ebp,esp" after padding */
    for (DWORD p = a; p > a - 0x400 && inText(p - 1); p--)
        if (*(BYTE *)p == 0x55 && *(BYTE *)(p + 1) == 0x8B && *(BYTE *)(p + 2) == 0xEC
            && (*(BYTE *)(p - 1) == 0xCC || *(BYTE *)(p - 1) == 0xC3)) return p;
    return 0;
}
static DWORD musicPlay;                             /* void (channel, startMs, float vol, fadeMs, path): all menu/story music */
static DWORD openAny;                               /* void *(const wchar_t *path, int *size) */
static int scan(void) {
    build_t b = {0}; DWORD s, p, q;
    static const wchar_t *need[] = {L"data\\bgm\\", L"SystemVoice", L"LFILE_I", L".\\%s"};
    DWORD str[4];
    for (int i = 0; i < 4; i++) if (!(str[i] = wstr(need[i]))) { note("text %d not found", i); return 0; }

    /* music path builder */
    for (p = 0; (p = pushOf(str[0], p ? p + 1 : 0)); )
        if ((q = funcOf(p)) && p - q < 0x40 && !memcmp((void *)q, sPath, sizeof sPath)) { b.bgmPath = q; break; }
    if (!b.bgmPath) { note("path code not found"); return 0; }

    /* start function: calls number getter, buffer getter, path builder, player */
    for (p = b.bgmPath; p < b.bgmPath + 0x600; p++) {
        if (memcmp((void *)p, sStart, sizeof sStart)) continue;
        DWORD c[4]; int n = 0;
        for (q = p + 9; q < p + 0x60 && n < 4; q++)
            if (*(BYTE *)q == 0xE8 && inText(callTo(q))) { c[n++] = callTo(q); q += 4; }
        if (n == 4 && c[2] == b.bgmPath && *(BYTE *)c[0] == 0xA1) {
            DWORD num = rd(c[0] + 1), h = 0, vol = 0, act = 0;
            for (q = c[3]; q < c[3] + 0x90; q++) {
                if (!h && *(WORD *)q == 0x8E89) h = rd(q + 2);
                if (!vol && rd(q) == 0x86110FF3) vol = rd(q + 4);
                if (!act && *(WORD *)q == 0x86C7 && rd(q + 6) == 1) act = rd(q + 2);
            }
            if (inImg(h) && num == h + 12 && vol == h + 16 && act == h + 4) { b.bgmStart = p; b.bgm = h; musicPlay = c[3]; }
            else note("player layout differs: %lx %lx %lx %lx", h, num, vol, act);
            break;
        }
    }
    if (!b.bgmStart) { note("start code not found"); return 0; }

    /* loop marks */
    static const BYTE tail[] = {0x85,0xC0,0x74};
    for (p = b.bgmStart; p < b.bgmStart + 0x600; p++)
        if (!memcmp((void *)p, sLoop, sizeof sLoop) && rd(p + 4) == b.bgm && !memcmp((void *)(p + 8), tail, 3)
            && *(BYTE *)(p + 11) < 0x20 && !memcmp((void *)(p + 12), "\xFF\x75\x0C\xFF\x75\x08", 6)) { b.bgmLoop = p; break; }
    if (!b.bgmLoop) { note("loop code not found"); return 0; }

    /* option setter, from the place that loads "SystemVoice" */
    for (s = 0; (s = pushOf(str[1], s ? s + 1 : 0)); )
        for (p = s; p < s + 0x40; p++)
            if (*(BYTE *)p == 0x50 && *(BYTE *)(p + 1) == 0xE8 && inText(q = callTo(p + 1))
                && !memcmp((void *)q, sSet, sizeof sSet) && *(BYTE *)(q - 0x10) == 0xA1) {
                b.setOpt = q; b.retLoad = p + 6; b.optValue = rd(q - 0x0F);
            }
    if (!b.setOpt || !inImg(b.optValue)) { note("option code not found"); return 0; }

    /* general file open */
    static const BYTE sOpen[] = {0x55,0x8B,0xEC,0x81,0xEC,0x14,0x02,0x00,0x00};
    for (p = 0; (p = pushOf(str[3], p ? p + 1 : 0)); )
        if ((q = funcOf(p)) && !memcmp((void *)q, sOpen, sizeof sOpen)) {
            DWORD l = pushOf(str[2], p);
            if (l && l - p < 0x100) { openAny = q; break; }
        }
    if (!openAny) { note("file code not found"); return 0; }
    found = b; G = &found;
    note("found: %lx %lx %lx %lx %lx %lx %lx %lx", b.bgmPath, b.bgmStart, b.bgmLoop, b.setOpt, b.retLoad, b.optValue, b.bgm, openAny);
    return 1;
}
/* ---- Extras > Music Appreciation ------------------------------------------------------ */
typedef int   (__cdecl *reg_t)(void *, const wchar_t *, int);
typedef void *(__cdecl *cont_t)(void *, int);
typedef int   (__cdecl *bind_t)(void *, const wchar_t *, int, void *);
typedef void  (__cdecl *radio_t)(void *, int, int, int);
typedef void  (__cdecl *play_t)(void *, int, int);
static struct { DWORD reg, cont, bind, radio, play, state, stop; } X;
typedef void  (__cdecl *stop_t)(void *);
static void *exWnd;                     /* the Extras music screen */
static reg_t oReg;
enum { ID_VN = 0x1F0, ID_AN = 0x1F1 };

static int calls(DWORD f, DWORD *c, int max) {      /* direct calls made by a function, in order */
    int n = 0;
    for (DWORD q = f; q < f + 0x240 && n < max; q++) {
        if (q > f + 0x10 && *(BYTE *)q == 0xC3 && *(BYTE *)(q + 1) == 0xCC) break;
        if (*(BYTE *)q == 0xE8 && inText(callTo(q))) { c[n++] = callTo(q); q += 4; }
    }
    return n;
}
static int scanExtras(void) {
    DWORD b = (DWORD)img + tOff, e = b + tLen - 16, a = 0, m = 0, c[16], q;
    for (DWORD p = b + 16; p < e; p++) {
        if (*(BYTE *)p != 0xE8 || callTo(p) != G->bgmPath) continue;
        static const BYTE t[] = {0x83,0xC4,0x04,0x50};
        if (!memcmp((void *)(p - 6), t, 4) && *(WORD *)(p - 2) == 0x006A) a = p;
        if (!memcmp((void *)(p - 9), t, 4) && *(BYTE *)(p - 5) == 0x68) m = p;
    }
    if (!a || !m || !(X.play = funcOf(m))) { note("extras: player not found"); return 0; }
    int n = calls(X.play, c, 16);
    if (n < 11 || c[2] != G->bgmPath || c[7] != c[8]) { note("extras: player differs (%d)", n); return 0; }
    X.cont = c[6]; X.radio = c[10]; X.state = 0;
    for (q = X.play; q < X.play + 0xC0; q++) if (*(WORD *)q == 0x05C7 && rd(q + 6) == 2) { X.state = rd(q + 2); break; }
    DWORD s = wstr(L"music#%s"), p = s ? pushOf(s, 0) : 0;
    if (!X.state || !inImg(X.state) || !p || !(X.reg = funcOf(p))) { note("extras: screen not found"); return 0; }
    n = calls(X.reg, c, 16);
    if (n < 5 || c[0] != X.cont || c[2] != c[4] || memcmp((void *)X.reg, sStart, sizeof sStart)) { note("extras: screen differs"); return 0; }
    X.bind = c[2]; exRet[0] = a + 5; exRet[1] = m + 5;
    /* the player's own stop: push 300; push [song]; mov [state],1; call fade */
    X.stop = 0;
    for (p = b; p < e - 32; p++)
        if (*(BYTE *)p == 0x68 && rd(p + 1) == 300 && *(WORD *)(p + 5) == 0x35FF && *(WORD *)(p + 11) == 0x05C7
            && rd(p + 13) == X.state && rd(p + 17) == 1 && *(BYTE *)(p + 21) == 0xE8 && inText(callTo(p + 21)) && inImg(rd(p + 7))) {
            DWORD f = funcOf(p);              /* push ebp; mov ebp,esp; mov eax,[state]; cmp eax,2 */
            if (f && p - f < 0x20 && *(BYTE *)(f + 3) == 0xA1 && rd(f + 4) == X.state && !memcmp((void *)(f + 8), "\x83\xF8\x02", 3)) X.stop = f;
            break;
        }
    if (!X.stop) note("extras: stop code not found, leaving that as it was");
    note("extras: %lx %lx %lx %lx %lx %lx", X.reg, X.cont, X.bind, X.radio, X.play, X.state);
    return 1;
}
static void showEx(void *wnd) {
    ((radio_t)X.radio)(((cont_t)X.cont)(wnd, 1), ID_VN, ID_AN, exAnime ? ID_AN : ID_VN);
}
static int __cdecl exClick(void *wnd, int id, int code, int arg) {
    (void)arg;
    if (code != 0) return 0;
    int v = id == ID_AN, was = exAnime;
    exAnime = v; showEx(wnd);
    if (v != was) {
        WritePrivateProfileStringW(L"OST", L"ExtrasAnime", v ? L"1" : L"0", ini);
        if (*(volatile int *)X.state == 2) ((play_t)X.play)(wnd, 0, 300);     /* restart what is playing */
    }
    return 0;
}
/* Game bug: the first time Extras is closed with Back, its song is never stopped and plays on
   top of the menu music. So when menu or story music starts, stop a song that is still on.  */
typedef void (__cdecl *music_t)(int, int, float, int, const wchar_t *);
static const BYTE sMusic[] = {0x55,0x8B,0xEC,0xF3,0x0F,0x10,0x45,0x10};
static music_t oMusic;
static void __cdecl hMusic(int chan, int ms, float vol, int fade, const wchar_t *path) {
    if (*(volatile int *)X.state == 2 && exWnd) ((stop_t)X.stop)(exWnd);   /* same as its Stop button */
    oMusic(chan, ms, vol, fade, path);
}
static int __cdecl hReg(void *wnd, const wchar_t *name, int id) {
    int r = oReg(wnd, name, id);
    exWnd = wnd;
    if (!lstrcmpW(name, L"pagenext_btn")) {
        void *c = ((cont_t)X.cont)(wnd, 1);
        int a = ((bind_t)X.bind)(c, L"music#ostx_vn_opt", ID_VN, exClick);
        int b = ((bind_t)X.bind)(c, L"music#ostx_an_opt", ID_AN, exClick);
        if (a && b) showEx(wnd);
    }
    return r;
}
typedef void *(__cdecl *open_t)(const wchar_t *, void *);
static open_t oOpen;

/* ---- ost_switch.dat --------------------------------------------------------------------
   An ordinary Malie pack with the mod's own files. The 4:3 and DX programs load data1-9.dat,
   but the Steam one has a shorter fixed list, so we open our pack ourselves with the game's
   own pack functions. Without the pack, the same files are used from the data folder.     */
typedef void *(__cdecl *popen_t)(const wchar_t *);
typedef int   (__cdecl *pfind_t)(void *, const wchar_t *, int *, void *);
typedef void *(__cdecl *pdup_t)(void *);
typedef int   (__cdecl *pseek_t)(void *, int, int);
static struct { DWORD open, find, dup, seek; } K;
static wchar_t packFile[MAX_PATH + 32], gameDir[MAX_PATH + 2];
static CRITICAL_SECTION packLock;
static void *pack; static int packTried;

static int scanPack(void) {
    static const BYTE s1[] = {0x55,0x8B,0xEC,0x83,0xEC,0x18,0xA1};
    static const BYTE s2[] = {0x33,0xC5,0x89,0x45,0xFC,0x53,0x56,0x8B,0x75,0x08,0x8D,0x45,0xE8,0x50,0x56};
    static const BYTE aFind[] = {0x83,0xC4,0x10,0x85,0xC0,0x74}, aDup[] = {0x8B,0xD8,0x83,0xC4,0x04,0x85,0xDB,0x75};
    static const BYTE bSeek[] = {0xC1,0xE0,0x0A,0x50,0x53};
    DWORD b = (DWORD)img + tOff, e = b + tLen - 0x100, p; int n = 0;
    for (p = b; p < e; p++)
        if (!memcmp((void *)p, s1, sizeof s1) && !memcmp((void *)(p + 11), s2, sizeof s2)) {
            DWORD q; for (q = p; q < p + 0x60; q++) if (*(BYTE *)q == 0x68 && rd(q + 1) == 0x11C) break;
            if (q < p + 0x60) { K.open = p; n++; }
        }
    for (p = openAny; p < openAny + 0x200; p++) {
        if (*(BYTE *)p != 0xE8 || !inText(callTo(p))) continue;
        if (!K.find && !memcmp((void *)(p + 5), aFind, sizeof aFind)) K.find = callTo(p);
        if (!K.dup  && !memcmp((void *)(p + 5), aDup, sizeof aDup)) K.dup = callTo(p);
        if (!K.seek && !memcmp((void *)(p - 5), bSeek, sizeof bSeek)) K.seek = callTo(p);
    }
    if (n != 1 || !K.find || !K.dup || !K.seek) { note("pack: code differs (%d %lx %lx %lx)", n, K.find, K.dup, K.seek); K.open = 0; return 0; }
    note("pack: %lx %lx %lx %lx", K.open, K.find, K.dup, K.seek);
    return 1;
}
static void *fromPack(const wchar_t *path, void *size) {
    if (!K.open) return NULL;
    if (!packTried) {
        EnterCriticalSection(&packLock);
        if (!packTried) {
            if (GetFileAttributesW(packFile) != INVALID_FILE_ATTRIBUTES) {
                pack = ((popen_t)K.open)(L".\\ost_switch.dat");   /* relative, like the game's own packs */
                note(pack ? "pack: ost_switch.dat opened" : "pack: ost_switch.dat could not be read");
            } else note("pack: no ost_switch.dat, using the data folder");
            packTried = 1;
        }
        LeaveCriticalSection(&packLock);
    }
    if (!pack) return NULL;
    /* packs store ".\data\..." paths */
    wchar_t rel[MAX_PATH + 4]; int n = lstrlenW(gameDir), len = lstrlenW(path);
    if (len >= MAX_PATH) return NULL;
    if (n && len > n && !_wcsnicmp(path, gameDir, n)) { lstrcpyW(rel, L".\\"); lstrcatW(rel, path + n); path = rel; }
    else if (path[0] != L'.' && path[0] && path[1] != L':' && path[1] != L'\\') { lstrcpyW(rel, L".\\"); lstrcatW(rel, path); path = rel; }
    int at = 0; int sz = 0; void *f;
    if (!((pfind_t)K.find)(pack, path, &at, &sz) || !(f = ((pdup_t)K.dup)(pack))) return NULL;
    ((pseek_t)K.seek)(f, at << 10, 0);
    if (size) *(int *)size = sz;
    return f;
}
static void *openOurs(const wchar_t *path, void *size) {
    void *r = fromPack(path, size);
    return r ? r : oOpen(path, size);
}
static const struct { const wchar_t *want, *use; } swap[] = {
    {L"screen/config/sound.svg", L".\\data\\screen\\config\\ost_sound.svg"},
    {L"screen/extra/music.svg",  L".\\data\\screen\\extra\\ost_music.svg"},
    {L"extra/music.csv",         L".\\data\\extra\\ost_music.csv"},
    /* Steam, Chinese: same screens from their own folder */
    {L"screen.cn/config/sound.svg", L".\\data\\screen.cn\\config\\ost_sound.svg"},
    {L"screen.cn/extra/music.svg",  L".\\data\\screen.cn\\extra\\ost_music.svg"},
};
static void *__cdecl hOpen(const wchar_t *path, void *size) {
    int n = lstrlenW(path);
    for (unsigned s = 0; s < sizeof swap / sizeof *swap; s++) {
        if (!exRet[0] && s != 0 && s != 3) continue;   /* Extras part not available: leave it as it was */
        int k = lstrlenW(swap[s].want), i;
        if (n < k) continue;
        for (i = 0; i < k; i++) { wchar_t c = path[n - k + i]; if (c == L'\\') c = L'/'; if (c != swap[s].want[i]) break; }
        if (i == k) { void *r = openOurs(swap[s].use, size); if (r) return r; }
    }
    return openOurs(path, size);
}
static void install(void) {
    tramp = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return;
    int ex = scanExtras();
    scanPack();
    oPath = hook(G->bgmPath, sizeof sPath, hPath);
    oLoop = hook(G->bgmLoop, 8, hLoop);
    oSet  = hook(G->setOpt, sizeof sSet, hSet);
    oOpen = hook(openAny, 9, hOpen);
    if (ex) oReg = hook(X.reg, sizeof sStart, hReg);
    if (ex && X.stop && !memcmp((void *)musicPlay, sMusic, sizeof sMusic)) oMusic = hook(musicPlay, sizeof sMusic, hMusic);
    else if (ex) note("extras: stop fix not installed");
    if (GetFileAttributesW(menuFile) == INVALID_FILE_ATTRIBUTES && (!K.open || GetFileAttributesW(packFile) == INVALID_FILE_ATTRIBUTES))
        note("menu files are missing: copy ost_switch.dat or the data folder too");
}
static void attempt(const char *from) {
    if (done || tries >= 8) return;
    tries++;
    if (!scan()) { note("try %d (%s): not ready or not supported", tries, from); return; }
    done = 1; install();
    anime = GetPrivateProfileIntW(L"OST", L"Anime", 0, ini) != 0;
    exAnime = GetPrivateProfileIntW(L"OST", L"ExtrasAnime", 0, ini) != 0;
    OPT_VALUE = anime;
    note("switch installed (%s)", from);
}
static void (WINAPI *oTime)(LPFILETIME);
static void WINAPI hTime(LPFILETIME t) {
    oTime(t);
    DWORD r = (DWORD)__builtin_return_address(0);
    if (!done && inText(r)) attempt("start-up");       /* only when called by the game's own code */
}
static int prepare_scan(void) {
    img = (BYTE *)GetModuleHandleW(NULL);
    IMAGE_NT_HEADERS32 *nt = (void *)(img + ((IMAGE_DOS_HEADER *)img)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    if (memcmp(s->Name, ".text", 5)) return 0;
    tOff = s->VirtualAddress; tLen = s->Misc.VirtualSize;
    imgLen = s[1].VirtualAddress + s[1].Misc.VirtualSize;             /* code + read-only data */
    if (!wstr(L"sound#systemvoice_yes_opt")) return 0;                /* some other program */
    DWORD ro = imgLen; imgLen = nt->OptionalHeader.SizeOfImage; (void)ro;
    IMAGE_IMPORT_DESCRIPTOR *d = (void *)(img + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    void *t = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetSystemTimeAsFileTime");
    for (; d->Name; d++) {
        if (lstrcmpiA((char *)(img + d->Name), "KERNEL32.dll")) continue;
        IMAGE_THUNK_DATA32 *o = (void *)(img + d->OriginalFirstThunk), *f = (void *)(img + d->FirstThunk);
        for (; o->u1.Ordinal; o++, f++) {
            if (o->u1.Ordinal & 0x80000000) continue;
            if (lstrcmpA((char *)(img + o->u1.AddressOfData + 2), "GetSystemTimeAsFileTime")) continue;
            DWORD old; oTime = t ? (void *)f->u1.Function : NULL;
            if (!oTime) return 0;
            VirtualProtect(f, 4, PAGE_READWRITE, &old); f->u1.Function = (DWORD)hTime; VirtualProtect(f, 4, old, &old);
            return 1;
        }
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) {
    if (why == DLL_PROCESS_ATTACH) {
        self = h; DisableThreadLibraryCalls(h);
        DWORD n = GetModuleFileNameW(h, ini, MAX_PATH); while (n && ini[n - 1] != L'\\') n--;
        ini[n] = 0; lstrcpyW(gameDir, ini); lstrcpyW(packFile, ini); lstrcatW(packFile, L"ost_switch.dat");
        InitializeCriticalSection(&packLock);
        lstrcpyW(logPath, ini); lstrcpyW(menuFile, ini);
        lstrcatW(ini, L"ost_switch.ini"); lstrcatW(logPath, L"ost_switch_log.txt");
        lstrcatW(menuFile, L"data\\screen\\config\\ost_sound.svg");
        DeleteFileW(logPath);
        if (prepare_scan()) { scanning = 1; note("OST switch 1.1"); attempt("load"); }
    }
    return TRUE;
}
