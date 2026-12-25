#ifndef INTUITION_SCREENBAR_H
#define INTUITION_SCREENBAR_H

/*
** Screenbar plugin definitions for AmigaOS 3.
**
** Names and values are those of the MorphOS API (intuition/screenbar.h and
** intuition/screens.h), so that module sources can be shared.  On MorphOS the
** host is intuition.library; here it is the ScreenBar commodity.  What
** intuition does itself on MorphOS goes through the helpers at the end.
*/

#include <exec/types.h>
#include <exec/ports.h>
#include <utility/tagitem.h>
#include <libraries/mui.h>

/* config ids: isstring = 1 for a text item, 0 for a ULONG */
#define MUI_CFGID(tagbase,isstring,x) \
	((((tagbase) << 16) & 0x7fffffff) | 0x00008000 | ((isstring) << 14) | (x))

#define MUISERIALNO_INTUITION 0xFECF
#define TAGBASE_SCREENBAR ((TAG_USER | (MUISERIALNO_INTUITION << 16)) + 3000)

/* attributes a module may answer in OM_GET */
#define MUIA_Screenbar_DisplayedName      (TAGBASE_SCREENBAR + 2)
#define MUIA_Screenbar_DisplayedImage     (TAGBASE_SCREENBAR + 3)

/* methods implemented by modules */
#define MUIM_Screenbar_BuildSettingsPanel (TAGBASE_SCREENBAR + 20)
#define MUIM_Screenbar_KnowsConfigItem    (TAGBASE_SCREENBAR + 21)
#define MUIM_Screenbar_DefaultConfigItem  (TAGBASE_SCREENBAR + 22)
#define MUIM_Screenbar_UpdateConfigItem   MUIM_UpdateConfig
#define MUIM_Screenbar_Signal             (TAGBASE_SCREENBAR + 26)

/* methods implemented by the host */
#define MUIM_Screenbar_Lock               (TAGBASE_SCREENBAR + 24)
#define MUIM_Screenbar_Unlock             (TAGBASE_SCREENBAR + 25)

/* extension, not in MorphOS: to the parent, when the width of a module has to change */
#define MUIM_Screenbar_Relayout           (TAGBASE_SCREENBAR + 60)
/* extension: the bar's one timer.  To a module: so many milliseconds went by; it does its
** work when due and returns how long it can wait now, 0 = no need.  To the parent: ask again
** now.  MUI 3.8's own timer handlers wake the program at each frame, however long their time */
#define MUIM_Screenbar_Timer              (TAGBASE_SCREENBAR + 61)

/* extension: settings of the bar as a whole; a module may read them like its own */
#define SBCFG_POSITION  0x7e5b8001   /* 0 right, 1 centre, 2 left */
#define SBCFG_MARGIN    0x7e5b8002   /* pixels to that edge */
#define SBCFG_SPACING   0x7e5b8003   /* pixels between two modules */
#define SBCFG_SHIFT     0x7e5b8004   /* pixels down, may be negative */
#define SBCFG_FONT      0x7e5bc005   /* "name/size", "" = the title's */
#define SBCFG_SPACING_DEFAULT 12

struct MUIP_Screenbar_BuildSettingsPanel { ULONG id; };
struct MUIP_Screenbar_KnowsConfigItem    { ULONG id; ULONG cfgid; };
struct MUIP_Screenbar_DefaultConfigItem  { ULONG id; ULONG cfgid; };
#define MUIP_Screenbar_UpdateConfigItem MUIP_UpdateConfig
struct MUIP_Screenbar_Lock               { ULONG id; };
struct MUIP_Screenbar_Unlock             { ULONG id; };
struct MUIP_Screenbar_Signal             { ULONG id; };
struct MUIP_Screenbar_Timer              { ULONG id; ULONG millis; };

/* ScreenbarControl() tags, ti_Data = struct MUI_CustomClass *.
** mcc_Class->cl_ID must hold the module's name. */
#define SBCT_Dummy           (TAG_USER + 0x60500)
#define SBCT_InstallPlugin   (SBCT_Dummy + 1)
#define SBCT_UninstallPlugin (SBCT_Dummy + 2)

/* screen attributes; read them with ScreenbarGetAttr(), NOT with GetAttr():
** an AmigaOS 3 screen is not a BOOPSI object */
#ifndef SA_Dummy
#define SA_Dummy (TAG_USER + 32)
#endif
#define SA_ScreenbarTextYPos (SA_Dummy + 134) /* baseline of the title text */
#define SA_ScreenbarTextPen  (SA_Dummy + 135)
#define SA_ScreenbarTextFont (SA_Dummy + 136) /* struct TextFont * */
#define SA_ScreenbarSignal   (SA_Dummy + 137) /* signal BIT, not yours to free */

/* ---- AmigaOS 3 side: the host's public port ---- */

#define SCREENBAR_PORTNAME  "SCREENBAR"
/* a settings program answers its modules through a port of this name; there may be
** several, each for its own task (mp_SigTask): sp_FindConfig and sp_PrefsClass only */
#define SCREENBAR_PREFSPORT "SCREENBAR.PREFS"

struct ScreenbarPort
{
	struct MsgPort sp_Port;      /* mp_SigTask = the host's task */
	ULONG          sp_Version;   /* 2 = the settings fields below */
	LONG           sp_SignalBit; /* SA_ScreenbarSignal */

	/* version 2; the functions are for the host's task only, that is for a
	** module's methods */
	struct IClass *sp_PrefsClass;   /* what MUIC_Mccprefs is on MorphOS */
	BOOL (*sp_FindConfig)(register ULONG cfgid __asm("d0"), register ULONG *storage __asm("a0"));
	void (*sp_StoreConfig)(register ULONG cfgid __asm("d0"), register ULONG value __asm("d1"));
};

struct ScreenbarMessage
{
	struct Message  sm_Message;
	struct TagItem *sm_Tags;
	ULONG           sm_Result;
};

/* TRUE for a text item: its value is a string pointer, else it is the ULONG */
#define SCREENBAR_CFGISSTRING(id) ((id) & (1 << 14))

struct Screen;

/* in sdk/screenbar_os3.c: #include it in one source file of the program */
ULONG ScreenbarControlA(struct TagItem *tags);
ULONG ScreenbarGetAttr(struct Screen *scr, ULONG attr, ULONG *storage);

/* Settings.  A module reads its own with MUIM_GetConfigItem, as on MorphOS
** (sdk/mui/mccheader.c passes it on; a runtime module calls this instead).
** Gives the stored value, else the one of MUIM_Screenbar_DefaultConfigItem.
** A string belongs to the host: copy it. */
ULONG ScreenbarGetConfig(Object *module, ULONG cfgid, ULONG *storage);

/* Extension: keeps a value the user changed on the bar itself (a click). */
void ScreenbarStoreConfig(ULONG cfgid, ULONG value);

/* Base class of a settings panel: NewObject(ScreenbarPrefsClass(), NULL, ...)
** where a MorphOS module says MUI_NewObject(MUIC_Mccprefs, ...).  A group that
** understands MUIM_Mccprefs_RegisterGadget, which MUI 3.8 does not have.
** Only valid during MUIM_Screenbar_BuildSettingsPanel. */
struct IClass *ScreenbarPrefsClass(void);

#endif
