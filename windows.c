#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "xt.h"
#include <commdlg.h>
#include <stdio.h>
int sound_open(void);
void sound_send(XT *, int);
void sound_reset(void);
void sound_close(void);
// Flat GDI+ API for the original PNG photographs.
typedef struct {
  UINT32 version;
  void *callback;
  BOOL threads, codecs;
} Startup;
__declspec(dllimport) int WINAPI GdiplusStartup(ULONG_PTR *, const Startup *,
                                                void *);
__declspec(dllimport) void WINAPI GdiplusShutdown(ULONG_PTR);
__declspec(dllimport) int WINAPI GdipCreateBitmapFromFile(const WCHAR *,
                                                          void **);
__declspec(dllimport) int WINAPI GdipCreateHBITMAPFromBitmap(void *, HBITMAP *,
                                                             UINT);
__declspec(dllimport) int WINAPI GdipDisposeImage(void *);
static XT xt;
static u32 glass[1440 * 700];
static int crt = 1, lines = 1, full = 0, with87 = 1;
static HMENU main_menu, visual, system_menu;
static WINDOWPLACEMENT saved;
static LONG style;
static void fullscreen(HWND win) {
  if (!full) {
    MONITORINFO mi = {0};
    mi.cbSize = sizeof mi;
    saved.length = sizeof saved;
    if (!GetWindowPlacement(win, &saved) ||
        !GetMonitorInfoA(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &mi))
      return;
    style = GetWindowLongA(win, GWL_STYLE);
    full = 1;
    SetMenu(win, NULL);
    SetWindowLongA(win, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
    RECT r = mi.rcMonitor;
    SetWindowPos(win, HWND_TOP, r.left, r.top, r.right - r.left,
                 r.bottom - r.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
  } else {
    full = 0;
    SetWindowLongA(win, GWL_STYLE, style);
    SetMenu(win, main_menu);
    SetWindowPlacement(win, &saved);
    SetWindowPos(win, NULL, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
  }
  InvalidateRect(win, NULL, FALSE);
}
static u8 disk[737280], font[8192];
static u32 pixels[720 * 350];
static u8 rom[32768], hd[21411840], hdcheck[21411840];
static DWORD last, frame;
static int limited = 1, dirty;
static int mode = 4, mono, view = 1, paused;
static HBITMAP photos[4];
static const struct Skin {
  const WCHAR *path;
  int l, t, r, b, x, y, X, Y;
} skins[] = {
    {L"crt\\CM14_Monitor.png", 195, 308, 1853, 1750, 437, 559, 1608, 1446},
    {L"crt\\CM14_Conjunto.png", 60, 168, 1477, 1876, 280, 395, 1257, 1128},
    {L"crt\\MM12_Monitor.png", 174, 187, 1872, 1670, 432, 444, 1615, 1354},
    {L"crt\\MM12_Conjunto.png", 99, 280, 1437, 1767, 357, 474, 1175, 1096}};
static const char *files[] = {"a.img",          "hd.bin",  "math.bin",
                              "video_test.bin", "FreeDOS", "Disquete BIOS",
                              "HD20 BIOS"};
static size_t load(const char *name, u8 *p, size_t n) {
  FILE *f = fopen(name, "rb");
  if (!f)
    return 0;
  size_t k = fread(p, 1, n, f);
  fclose(f);
  return k;
}
static void execute(void) {
  for (int i = 0; i < 50000 && xt.state == RUN; i++) {
    step(&xt);
    if (xt.state == RUN && xt.start == xt.ip)
      break;
  }
}
static int show_panel, audible = 1, available;
static DWORD flash_a, flash_c, report;
static uint64_t base_cycles, base_steps;
static double mhz, rate;
static unsigned ram;
static u8 floppy[2][737280];
static int bank;
static WCHAR mounted[MAX_PATH];
static void media(HWND win, int cmd) {
  if (!xt.firmware) {
    MessageBoxA(win, "Usa o arranque pela BIOS para trocar disquetes.",
                "Drive A", MB_OK);
    return;
  }
  if (cmd == 51) {
    if (mount_a(&xt, NULL, 0)) {
      mounted[0] = 0;
      return;
    }
  } else {
    WCHAR filename[MAX_PATH] = L"Demo1.img";
    if (cmd == 50) {
      filename[0] = 0;
      OPENFILENAMEW dialog = {0};
      dialog.lStructSize = sizeof dialog;
      dialog.hwndOwner = win;
      dialog.lpstrFilter = L"Disquetes RAW (*.img, *.ima, "
                           L"*.dsk)\0*.img;*.ima;*.dsk\0Todos\0*.*\0";
      dialog.lpstrFile = filename;
      dialog.nMaxFile = MAX_PATH;
      dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
      if (!GetOpenFileNameW(&dialog))
        return;
    } else if (cmd == 53)
      lstrcpyW(filename, L"Demo2.img");
    FILE *f = _wfopen(filename, L"rb");
    size_t n = f ? fread(floppy[bank ^ 1], 1, 737280, f) : 0;
    int valid =
        f && (n == 368640 || n == 737280) && fgetc(f) == EOF && !ferror(f);
    if (f)
      fclose(f);
    if (!valid) {
      MessageBoxA(win, "Escolhe uma imagem RAW de 360 ou 720 KiB.", "Drive A",
                  MB_ICONWARNING);
      return;
    }
    if (mount_a(&xt, floppy[bank ^ 1], n)) {
      bank ^= 1;
      WCHAR *end = wcsrchr(filename, L'\\');
      lstrcpynW(mounted, end ? end + 1 : filename, MAX_PATH);
      return;
    }
  }
  MessageBoxA(win, "A unidade esta ocupada. Volta a tentar no prompt do DOS.",
              "Drive A", MB_ICONINFORMATION);
}
static void measure(DWORD now) {
  DWORD elapsed = now - report;
  if (elapsed < 500)
    return;
  mhz = (xt.cycles - base_cycles) / (1000.0 * elapsed);
  rate = (xt.steps - base_steps) / (1000.0 * elapsed);
  report = now;
  base_cycles = xt.cycles;
  base_steps = xt.steps;
  if (show_panel) {
    ram = 0;
    for (unsigned i = 0; i < 640 * 1024; i++)
      ram += xt.m[i] != 0;
  }
}
static void led(HDC dc, int x, int y, int on, COLORREF light,
                const char *name) {
  HBRUSH b = CreateSolidBrush(on ? light : RGB(54, 65, 68));
  HGDIOBJ prev = SelectObject(dc, b);
  Ellipse(dc, x, y + 2, x + 11, y + 13);
  SelectObject(dc, prev);
  DeleteObject(b);
  TextOutA(dc, x + 15, y, name, (int)strlen(name));
}
static void panel(HDC dc, int left, int right, int bottom) {
  RECT rect = {left, 0, right, bottom};
  HBRUSH bg = CreateSolidBrush(RGB(20, 30, 39));
  FillRect(dc, &rect, bg);
  DeleteObject(bg);
  int line = max(13, min(21, (bottom - 18) / 25)), y = 10;
  HFONT f =
      CreateFontA(-min(line - 1, 15), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET,
                  0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, "Consolas");
  HGDIOBJ prev = SelectObject(dc, f);
  int save = SaveDC(dc);
  IntersectClipRect(dc, left, 0, right, bottom);
  char str[128];
#define ROW(...)                                                               \
  do {                                                                         \
    snprintf(str, sizeof str, __VA_ARGS__);                                    \
    TextOutA(dc, left + 14, y, str, (int)strlen(str));                         \
    y += line;                                                                 \
  } while (0)
#define TITLE(t)                                                               \
  do {                                                                         \
    SetTextColor(dc, RGB(246, 192, 103));                                      \
    ROW("%s", t);                                                              \
    SetTextColor(dc, RGB(202, 222, 228));                                      \
  } while (0)
  TITLE("EURO XT    /    F9");
  if (paused)
    ROW("Em pausa");
  else if (!xt.firmware)
    ROW("Diagnostico direto");
  else if (!xt.realtime)
    ROW("POST / arranque acelerado");
  else if (limited)
    ROW("%.2f MHz estimados", mhz);
  else
    ROW("Ritmo maximo");
  ROW("%.3f M passos/s", paused ? 0 : rate);
  y += line / 2;
  TITLE("INTEL 8088");
  ROW("AX %04X  BX %04X  CX %04X", xt.r[AX], xt.r[BX], xt.r[CX]);
  ROW("DX %04X  SI %04X  DI %04X", xt.r[DX], xt.r[SI], xt.r[DI]);
  ROW("SP %04X  BP %04X  FL %04X", xt.r[SP], xt.r[BP], xt.f);
  ROW("CS %04X  DS %04X  ES %04X", xt.s[CS], xt.s[DS], xt.s[ES]);
  ROW("SS %04X  IP %04X  OP %02X", xt.s[SS], xt.ip, xt.opcode);
  ROW("Fila %u/4    IRQ0 %u", xt.was_timed ? xt.qlen : 0, xt.irq[0]);
  y += line / 2;
  TITLE("INTEL 8087");
  ROW("%s   Pilha %d/8", xt.coprocessor ? "Ligado" : "Desligado", xt.depth);
  ROW("CW %04X   SW %04X", xt.control,
      (xt.status87 & ~0x3800) | (((-xt.depth) & 7) << 11));
  if (xt.depth)
    ROW("ST(0) %.9g", (double)xt.st[0]);
  else
    ROW("ST(0)  --");
  y += line / 2;
  TITLE("MEMORIA E DISCO");
  ROW("RAM  %u KiB convencionais", xt.m[0x413] + 256 * xt.m[0x414]);
  ROW("%.1f KiB nao nulos", ram / 1024.0);
  ROW("A: %u KiB   %u leit.", (unsigned)(xt.disk ? xt.bytes / 1024 : 0),
      xt.floppy_reads);
  ROW("HD %u leit.   %u escr.", xt.reads - xt.floppy_reads, xt.writes);
  y += line / 2;
  TITLE("PIT 8253   /   PC SPEAKER");
  ROW("CH0 %u    CH2 %u", xt.ch[0].reload ? xt.ch[0].reload : 65536,
      xt.ch[2].reload ? xt.ch[2].reload : 65536);
  ROW("%s", !available           ? "Audio indisponivel"
            : !audible           ? "Som desligado"
            : (xt.ports[97] & 2) ? "Som ativo"
                                 : "Em silencio");
#undef TITLE
#undef ROW
  RestoreDC(dc, save);
  SelectObject(dc, prev);
  DeleteObject(f);
}

static void reset(void) {
  sound_reset();
  mounted[0] = 0;
  base_cycles = base_steps = 0;
  mhz = rate = 0;
  report = GetTickCount();
  flash_a = flash_c = report;
  if (mode == 5)
    lstrcpyW(mounted, L"a.img");
  paused = 0;

  last = GetTickCount();
  if (mode >= 4) {
    if (mode == 5)
      load("a.img", disk, sizeof disk);
    power(&xt, rom, mode == 5 ? disk : NULL, sizeof disk,
          mode == 4   ? hd
          : mode == 6 ? hdcheck
                      : NULL,
          mono);
    xt.coprocessor = with87;
    return;
  }
  size_t n = load(files[mode], disk, sizeof disk);
  // Only the in-memory caption changes. The supplied floppy stays intact.
  if (mode == 0 && n >= 512) {
    const char old[] = "via the real BIOS.";
    for (size_t i = 0; i + sizeof(old) - 1 <= 512; i++)
      if (!memcmp(disk + i, old, sizeof(old) - 1))
        memcpy(disk + i, "via BIOS services.", sizeof(old) - 1);
  }
  boot(&xt, disk, n, mode == 1, mono);
  paused = 0;
  execute();
}
static void draw(HWND win, HDC out) {
  RECT rc;
  GetClientRect(win, &rc);
  int side = show_panel && rc.right > 580 ? 262 : 0;
  int W = rc.right - side, H = rc.bottom - (full ? 0 : 49);
  if (W < 1 || H < 1)
    return;
  HDC dc = CreateCompatibleDC(out);
  HBITMAP buf = CreateCompatibleBitmap(out, rc.right, rc.bottom);
  HGDIOBJ prev = SelectObject(dc, buf);
  HBRUSH bg = CreateSolidBrush(RGB(10, 15, 20));
  FillRect(dc, &rc, bg);
  DeleteObject(bg);
  SetStretchBltMode(dc, HALFTONE);
  SetBrushOrgEx(dc, 0, 0, NULL);
  int desk =
      view == 3 && W >= 1.48 * H && photos[2 * mono + 1] && photos[2 * mono];
  int j = mono * 2 + (view == 2 || (view == 3 && !desk));
  const struct Skin *s = &skins[j];
  int photo = view && photos[j];
  int sw = photo ? s->r - s->l : 4, sh = photo ? s->b - s->t : 3;
  double k = min(W / (sw * (desk ? 1.61 : 1.0)), (double)H / sh);
  int w = sw * k, h = sh * k, x = (W - w) / 2, y = (H - h) / 2;
  if (photo) {
    HDC src = CreateCompatibleDC(out);
    HGDIOBJ old = SelectObject(src, photos[j]);
    if (desk) {
      int cw = w * .57, ch = cw * (mono ? 406 : 413) / (mono ? 1321 : 1361),
          gap = w * .04;
      x = (W - w - cw - gap) / 2;
      SelectObject(src, photos[j + 1]);
      StretchBlt(dc, x + w + gap, y + h - ch, cw, ch, src, mono ? 107 : 88,
                 mono ? 1353 : 1456, mono ? 1321 : 1361, mono ? 406 : 413,
                 SRCCOPY);
      SelectObject(src, photos[j]);
    }
    StretchBlt(dc, x, y, w, h, src, s->l, s->t, sw, sh, SRCCOPY);
    SelectObject(src, old);
    DeleteDC(src);
    x += (s->x - s->l) * k;
    y += (s->y - s->t) * k;
    w = (s->X - s->x) * k;
    h = (s->Y - s->y) * k;
  }
  int a, b;
  raster(&xt, font, pixels, &a, &b,
         (GetTickCount() / 500) % 2 && (xt.firmware || xt.state == KEY));
  const u32 *output = pixels;
  if (crt) {
    tube(pixels, a, b, glass, lines);
    output = glass;
    a *= 2;
    b *= 2;
  }
  BITMAPINFO info = {0};
  info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth = a;
  info.bmiHeader.biHeight = -b;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  StretchDIBits(dc, x, y, w, h, 0, 0, a, b, output, &info, DIB_RGB_COLORS,
                SRCCOPY);
  const char *states[] = {"Em curso", "Teclado ativo", "HLT",
                          "Instrucao ou servico indisponivel"};
  char status[256];
  const char *speeds[] = {"4.77", "7.15", "9.54", "?"};
  snprintf(status, sizeof status,
           "   %s  |  %s%s  |  %s  |  %s  |  %s  |  %04X:%04X  %02X",
           mono ? "MM12" : "CM14", files[mode], dirty ? " *" : "",
           xt.firmware ? "BIOS 1.01" : "BIOS simulada",
           paused ? "Pausa" : states[xt.state],
           limited ? speeds[xt.rtc[11] >> 6] : "Max", xt.s[CS], xt.start,
           xt.opcode);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(189, 210, 220));
  SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
  if (!full) {
    TextOutA(dc, 0, H + 4, status, (int)strlen(status));
    DWORD now = GetTickCount();
    led(dc, 10, H + 25, (LONG)(flash_c - now) > 0, RGB(255, 172, 46), "HD20");
    led(dc, 79, H + 25, (LONG)(flash_a - now) > 0, RGB(96, 230, 149), "A:");
    RECT box = {113, H + 25, W - 105, rc.bottom};
    DrawTextW(dc, mounted[0] ? mounted : L"Sem disquete", -1, &box,
              DT_END_ELLIPSIS | DT_SINGLELINE | DT_NOPREFIX);
    const char *label =
        available ? (audible ? "Som ligado" : "Sem som") : "Sem audio";
    if (W > 230)
      TextOutA(dc, W - 94, H + 25, label, (int)strlen(label));
  }
  if (show_panel)
    panel(dc, max(0, rc.right - 262), rc.right, H);
  BitBlt(out, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
  SelectObject(dc, prev);
  DeleteObject(buf);
  DeleteDC(dc);
}

static int save_disk(HWND win) {
  FILE *f = fopen("sessao.tmp", "wb");
  int ok = 0;
  if (f) {
    ok = fwrite(hd, 1, sizeof hd, f) == sizeof hd;
    if (fclose(f))
      ok = 0;
    if (ok)
      ok = MoveFileExA("sessao.tmp", "sessao.img",
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
  }
  if (!ok) {
    MessageBoxA(win, "Erro a guardar sessao.img", "HD20", MB_ICONERROR);
    return 0;
  }
  dirty = 0;
  xt.writes = 0;
  return 1;
}
static void pump(void) {
  DWORD now = GetTickCount(), dt = now - last;
  last = now;
  if (dt > 80)
    dt = 80;
  unsigned a = xt.floppy_reads, c = xt.reads - a + xt.writes;
  slice(&xt, mode == 4, limited, dt);
  if (a != xt.floppy_reads)
    flash_a = now + 170;
  if (c != xt.reads - xt.floppy_reads + xt.writes)
    flash_c = now + 170;
  sound_send(&xt, audible);
  measure(now);
  if (mode == 4 && xt.writes)
    dirty = 1;
}
static LRESULT CALLBACK proc(HWND win, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_COMMAND: {
    int id = LOWORD(wp);
    if (id == 48)
      show_panel = !show_panel;
    if (id == 49) {
      audible = !audible;
      sound_reset();
      xt.pcm_count = 0;
    }
    if (id >= 50 && id <= 53) {
      media(win, id);
      last = GetTickCount();
    }
    CheckMenuItem(system_menu, 48, show_panel ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(system_menu, 49, audible ? MF_CHECKED : MF_UNCHECKED);
    if (id >= 10 && id <= 16) {
      mode = id - 10;
      reset();
    }
    if (id == 20 || id == 21) {
      mono = id - 20;
      reset();
    }
    if (id == 34)
      crt = !crt;
    if (id == 35)
      lines = !lines;
    if (id == 36)
      fullscreen(win);
    if (id == 47) {
      with87 = !with87;
      reset();
    }
    if (id >= 30 && id <= 33)
      view = id - 30;
    if (id == 40)
      reset();
    if (id == 41)
      paused = !paused;
    if (id == 42) {
      SendMessage(win, WM_CLOSE, 0, 0);
      return 0;
    }
    if (id == 43 && xt.firmware) {
      paused = 0;
      setup(&xt);
    }
    if (id == 44)
      limited = 0;
    if (id == 45)
      limited = 1;
    CheckMenuRadioItem(visual, 30, 33, 30 + view, MF_BYCOMMAND);
    CheckMenuItem(visual, 34, crt ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(visual, 35, lines ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(system_menu, 47, with87 ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuRadioItem(system_menu, 44, 45, 44 + limited, MF_BYCOMMAND);
    if (id == 46 && save_disk(win))
      MessageBoxA(win, "sessao.img guardada.", "HD20", MB_OK);
    InvalidateRect(win, NULL, FALSE);
    return 0;
  }
  case WM_CLOSE:
    if (dirty) {
      int answer =
          MessageBoxA(win, "Guardar as alteracoes do HD20 em sessao.img?",
                      "Euro XT", MB_YESNOCANCEL | MB_ICONQUESTION);
      if (answer == IDCANCEL || (answer == IDYES && !save_disk(win)))
        return 0;
    }
    DestroyWindow(win);
    return 0;
  case WM_SYSKEYUP:
  case WM_SYSKEYDOWN:
  case WM_KEYUP:
  case WM_KEYDOWN:
    if (wp == VK_F9 || wp == VK_F10) {
      if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && !(lp & (1L << 30)))
        SendMessage(win, WM_COMMAND, wp == VK_F9 ? 48 : 49, 0);
      return 0;
    }
    if (wp == VK_F11) {
      if (msg == WM_KEYDOWN && !(lp & (1L << 30)))
        fullscreen(win);
      return 0;
    }
    if (wp == VK_F12) {
      if (msg == WM_KEYDOWN && !(lp & (1L << 30)))
        SendMessage(win, WM_COMMAND, 43, 0);
      return 0;
    }
    if (msg == WM_SYSKEYDOWN && wp == VK_F4)
      return DefWindowProcA(win, msg, wp, lp);
    if (xt.firmware) {
      int sc = (lp >> 16) & 127;
      if (!paused && sc && sc <= 88)
        scan(&xt, sc | ((msg == WM_KEYUP || msg == WM_SYSKEYUP) ? 128 : 0));
      return 0;
    }
    break;
  case WM_CHAR:
  case WM_SYSCHAR:
    if (!xt.firmware && !paused && (wp == 13 || (wp >= 32 && wp <= 126))) {
      key(&xt, (u16)wp);
      execute();
      InvalidateRect(win, NULL, FALSE);
    }
    return 0;
  case WM_TIMER:
    if (!paused && xt.firmware && xt.state != UNSUPPORTED)
      pump();
    if (!paused && GetTickCount() - frame >= 40) {
      frame = GetTickCount();
      InvalidateRect(win, NULL, FALSE);
    }
    return 0;
  case WM_LBUTTONDBLCLK:
    fullscreen(win);
    return 0;
  case WM_KILLFOCUS:
    if (xt.firmware) {
      scan(&xt, 0xaa);
      scan(&xt, 0xb6);
      scan(&xt, 0x9d);
      scan(&xt, 0xb8);
    }
    return 0;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(win, &ps);
    draw(win, dc);
    EndPaint(win, &ps);
    return 0;
  }
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcA(win, msg, wp, lp);
}
static HMENU menu(void) {
  HMENU bar = CreateMenu(), tests = CreatePopupMenu(),
        screens = CreatePopupMenu(), machine = CreatePopupMenu();
  AppendMenuA(bar, MF_POPUP, (UINT_PTR)tests, "Arranque");
  AppendMenuA(tests, 0, 14, "FreeDOS HD20");
  AppendMenuA(tests, 0, 15, "Disquete 720K - BIOS");
  AppendMenuA(tests, 0, 16, "HD20 de teste - BIOS");
  AppendMenuA(tests, MF_SEPARATOR, 0, NULL);
  AppendMenuA(tests, 0, 10, "Disquete - direto");
  AppendMenuA(tests, 0, 11, "HD20 - direto");
  AppendMenuA(tests, 0, 12, "8087   |   6 x 7");
  AppendMenuA(tests, 0, 13, "Video");
  HMENU floppy_menu = CreatePopupMenu();
  AppendMenuA(bar, MF_POPUP, (UINT_PTR)floppy_menu, "Disquete");
  AppendMenuA(floppy_menu, 0, 50, "Inserir imagem em A: ...");
  AppendMenuA(floppy_menu, 0, 51, "Retirar disquete");
  AppendMenuA(floppy_menu, MF_SEPARATOR, 0, NULL);
  AppendMenuA(floppy_menu, 0, 52, "Demo 1 - Coimbra");
  AppendMenuA(floppy_menu, 0, 53, "Demo 2 - Schneider");
  AppendMenuA(bar, MF_POPUP, (UINT_PTR)screens, "Visualizacao");
  AppendMenuA(screens, 0, 20, "CM14   |   CGA (reinicia)");
  AppendMenuA(screens, 0, 21, "MM12   |   Hercules (reinicia)");
  AppendMenuA(screens, MF_SEPARATOR, 0, NULL);
  AppendMenuA(screens, 0, 30, "So ecra");
  AppendMenuA(screens, 0, 31, "Monitor");
  AppendMenuA(screens, 0, 32, "Conjunto");
  AppendMenuA(screens, 0, 33, "Secretaria panoramica");
  AppendMenuA(screens, MF_SEPARATOR, 0, NULL);
  AppendMenuA(screens, MF_CHECKED, 34, "Curvatura e fosforo CRT");
  AppendMenuA(screens, MF_CHECKED, 35, "Linhas de varrimento CRT");
  AppendMenuA(screens, 0, 36, "Ecra inteiro / janela\tF11");
  AppendMenuA(bar, MF_POPUP, (UINT_PTR)machine, "Maquina");
  AppendMenuA(bar, 0, 43, "SETUP BIOS");
  AppendMenuA(machine, 0, 48, "Painel tecnico\tF9");
  AppendMenuA(machine, available ? MF_CHECKED : MF_GRAYED, 49,
              "PC Speaker\tF10");
  AppendMenuA(machine, MF_SEPARATOR, 0, NULL);
  AppendMenuA(machine, 0, 44, "Ritmo maximo");
  AppendMenuA(machine, 0, 45, "Ritmo da BIOS (aprox.)");
  AppendMenuA(machine, 0, 46, "Guardar HD20 em sessao.img");
  AppendMenuA(machine, 0, 40, "Reiniciar");
  AppendMenuA(machine, 0, 41, "Pausa / continuar");
  AppendMenuA(machine, 0, 42, "Sair");
  AppendMenuA(machine, MF_CHECKED, 47, "Intel 8087 (reinicia)");
  visual = screens;
  system_menu = machine;
  main_menu = bar;
  CheckMenuRadioItem(screens, 30, 33, 31, MF_BYCOMMAND);
  CheckMenuRadioItem(machine, 44, 45, 45, MF_BYCOMMAND);
  return bar;
}
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR args, int show) {
  (void)prev;
  (void)args;
  WCHAR path[MAX_PATH];
  DWORD count = GetModuleFileNameW(NULL, path, MAX_PATH);
  if (count && count < MAX_PATH) {
    WCHAR *end = wcsrchr(path, L'\\');
    if (end) {
      *end = 0;
      SetCurrentDirectoryW(path);
    }
  }
  if (load("crt\\EuroXT_Caracteres.rom", font, sizeof font) != sizeof font ||
      !load("a.img", disk, sizeof disk)) {
    MessageBoxA(NULL, "Extrai todos os ficheiros do ZIP antes de abrir.",
                "Euro XT", MB_ICONERROR);
    return 1;
  }
  const char *pathHD =
      GetFileAttributesA("sessao.img") == INVALID_FILE_ATTRIBUTES
          ? "biblioteca.img"
          : "sessao.img";
  if (load(pathHD, hd, sizeof hd) != sizeof hd ||
      load("bios.bin", rom, sizeof rom) != sizeof rom ||
      load("hdtest.img", hdcheck, sizeof hdcheck) != sizeof hdcheck) {
    MessageBoxA(NULL, "Verifica as imagens HD20 e a ROM.", "Euro XT",
                MB_ICONERROR);
    return 1;
  }
  Startup input = {1, NULL, 0, 0};
  ULONG_PTR tok = 0;
  if (!GdiplusStartup(&tok, &input, NULL)) {
    for (int i = 0; i < 4; i++) {
      void *p = NULL;
      if (!GdipCreateBitmapFromFile(skins[i].path, &p)) {
        GdipCreateHBITMAPFromBitmap(p, &photos[i], 0xff0a0f14);
        GdipDisposeImage(p);
      }
    }
  }
  available = sound_open();
  audible = available;
  reset();
  WNDCLASSA wc = {0};
  wc.style = CS_DBLCLKS;
  wc.hInstance = inst;
  wc.lpfnWndProc = proc;
  wc.lpszClassName = "EuroXT_C";
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  RegisterClassA(&wc);
  HWND win = CreateWindowA(wc.lpszClassName,
                           "Schneider Euro XT   /   C 0.4   -   F9 Painel   /  "
                           " F10 Som   /   F11 Ecra inteiro   /   F12 SETUP",
                           WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                           960, 760, NULL, menu(), inst, NULL);
  if (!win)
    return 1;
  ShowWindow(win, show);
  SetTimer(win, 1, 10, NULL);
  MSG msg;
  while (GetMessageA(&msg, NULL, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageA(&msg);
  }
  sound_close();
  for (int i = 0; i < 4; i++)
    if (photos[i])
      DeleteObject(photos[i]);
  if (tok)
    GdiplusShutdown(tok);
  return 0;
}
