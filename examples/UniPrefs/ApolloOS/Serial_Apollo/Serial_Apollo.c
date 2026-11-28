/* Serial_Apollo - ApolloOS Prefs/Serial 2.1 (AROS, workbench/prefs/serial, git 6230dc2a): serial.prefs, one 34-byte
 * SERL chunk (compiler/include/prefs/serial.h:23-38, 33 bytes padded to 34 by m68k GCC). A Zune PrefsEditor: six
 * cycle gadgets, Test/Revert/Save/Use/Cancel. Spec: docs/serial-apollo-spec-2026-11-25.md.
 *
 * Original bugs not copied (spec section 8): 1 the default BitsPerChar 8 is outside the editor's own encoding (cycle
 * index, 0 = 8 bits): the window ignores it, the CLI writes it (here: 0, what the window writes); 2 a baud rate or
 * buffer size not in the cycle lists is written as the first entry (here: kept until the user picks another);
 * 3 the pad byte 33 is written from an uninitialised stack copy (here: 0).
 */
#include "kit.h"
#include "apollo_b.h"
#include "apollo_prefswin.h"

/* the reader (prefs.c:86-145): StopChunk SERL, one ParseIFF: the FIRST SERL decides, exactly 34 bytes (114) */
static const PChunkSel serl_ch[] = { { PF_ID('S','E','R','L'), 34, 0, 0, 0 } };

/* the cycle labels (sereditor.c:26-71) and the values written (Gadgets2SerPrefs 216-239) */
static const char *const baud_names[] = { "50", "75", "110", "134", "150", "200", "300", "600", "1200", "2400",
    "4800", "9600", "19200", "38400", "57600", "115200", NULL };
static const s32 baud_vals[] = { 50, 75, 110, 134, 150, 200, 300, 600, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 };
static const char *const buf_names[] = { "512", "1024", "2048", "4096", NULL };
static const s32 buf_vals[] = { 512, 1024, 2048, 4096 };
static const char *const bits_names[] = { "8", "7", "6", "5", NULL };      /* cycle index (225) */
static const char *const stop_names[] = { "1", "1.5", "2", NULL };         /* cycle index (227) */
static const char *const parity_names[] = { "None", "Even", "Odd", "Mark", "Space", NULL };   /* PARITY_* (serial.h:40-44) */
static const char *const hshake_names[] = { "XON", "RTS", "None", NULL };  /* HSHAKE_* (serial.h:46-48) */

static const Key serl_keys[] = {
    { .name = "BaudRate", .label = "Baudrate", .type = KT_ENUM, .off = 16, .size = 4, .names = baud_names, .values = baud_vals, .min = NOR },
    { .name = "DataBits", .label = "Data Bits", .type = KT_ENUM, .off = 31, .size = 1, .names = bits_names, .min = NOR },
    { .name = "Parity", .label = "Parity", .type = KT_ENUM, .off = 30, .size = 1, .names = parity_names, .min = NOR },
    { .name = "StopBits", .label = "Stop Bits", .type = KT_ENUM, .off = 32, .size = 1, .names = stop_names, .min = NOR },
    { .name = "InputBuffer", .label = "Input Buffer Size", .type = KT_ENUM, .off = 20, .size = 4, .names = buf_names, .values = buf_vals, .min = NOR },
    { .name = "OutputBuffer", .label = "Output Buffer Size", .type = KT_ENUM, .off = 24, .size = 4, .names = buf_names, .values = buf_vals, .min = NOR },
    /* not in the window, written back as read (prefs.c:122-131, 158-167) */
    { .name = "InputHandshake", .label = "Input handshake", .type = KT_ENUM, .off = 28, .size = 1, .names = hshake_names, .min = NOR },
    { .name = "OutputHandshake", .label = "Output handshake", .type = KT_ENUM, .off = 29, .size = 1, .names = hshake_names, .min = NOR },
    { .name = "Unit0Map", .label = "Unit 0 map", .type = KT_INT, .off = 12, .size = 4, .min = NOR },
};

/* Prefs_Default (prefs.c:308-324, values 57-66): 19200, buffers 512, handshakes HSHAKE_NONE, no parity, 1 stop bit
 * field value 1; BitsPerChar written as the window writes it (bug 1): 0 = "8" */
static void serl_init(PFile *pf)
{
    u8 *d = pf_need(pf, &serl_ch[0], NULL);
    if (!d) return;
    apb_put(d + 16, 4, 19200);
    apb_put(d + 20, 4, 512);
    apb_put(d + 24, 4, 512);
    d[28] = 2; d[29] = 2; d[30] = 0; d[31] = 0; d[32] = 1;
}

static int serl_seen;
static int serl_check(u32 id, const u8 *d, u32 n)
{
    (void)d;
    if (!id) { serl_seen = 0; return 0; }
    if (serl_seen) return 1;
    serl_seen = 1;
    return n == 34 ? 0 : -1;
}

/* bug 3: the pad byte is not part of SerialPrefs' fields (prefs.c:122-131): 0 */
static void serl_after_load(PFile *pf)
{
    u8 *d = pf_find(pf, &serl_ch[0], NULL);
    if (d) d[33] = 0;
}

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/Serial.catalog"   /* locale.c:12, numbers = serial.cd order */

static const char *par_lab[6];
static const LONG par_id[] = { 30, 31, 32, 33, 34, 0 };

/* ColGroup(2) of label, cycle (sereditor.c:143-169) */
static Object *page(Page *p)
{
    int i;
    p->wintitle = TR(7, "Serial Preferences");
    for (i = 0; i < 5; i++) par_lab[i] = parity_names[i];
    par_lab[5] = NULL;
    TRL(par_lab, par_id);
    return VGroup,
        Child, ColGroup(2),
            Child, Label1(TR(24, "Baudrate")), Child, cycle(p, "BaudRate", baud_names),
            Child, Label1(TR(27, "Data Bits")), Child, cycle(p, "DataBits", bits_names),
            Child, Label1(TR(25, "Parity")), Child, cycle(p, "Parity", par_lab),
            Child, Label1(TR(26, "Stop Bits")), Child, cycle(p, "StopBits", stop_names),
            Child, Label1(TR(28, "Input Buffer Size")), Child, cycle(p, "InputBuffer", buf_names),
            Child, Label1(TR(29, "Output Buffer Size")), Child, cycle(p, "OutputBuffer", buf_names),
            End,
        Child, apw_buttons(p),
        End;
}
#endif

static const Module mod = {
    .name = "Serial_Apollo", .title = "Serial", .version = "0.1", .kind = MK_IFF, .file = "serial.prefs",
    .editor = "SYS:Prefs/Serial", .icon_tool = "SYS:Prefs/Serial",
    .mflags = MF_ENVFIRST | MF_NOPROTECT | MF_PRHD_ANY | MF_AFTERLOAD | MF_EXT,
    .xflags = XF_ENVARC_FALLBACK | XF_PRHD_SHORT | XF_CHUNK_FIRST | XF_NEED_CHUNK, .check_chunk = serl_check, .after_load = serl_after_load,
    .chunks = serl_ch, .nchunks = SIZEOF(serl_ch), .keys = serl_keys, .nkeys = SIZEOF(serl_keys), .init = serl_init,
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "Serial Preferences",
};

AP_INFO_OS("Renaud Schweingruber",
        "ApolloOS Serial 2.1",
        "Serial port settings of ApolloOS (serial.prefs): baud rate, data bits, parity, stop bits and buffer sizes.",
           "ApolloOS")
AP_MODULE(mod, Serial_Apollo, "0.1 (25.11.2026)")
