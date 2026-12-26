/*
** The settings page: modules on the left, the selected one's panel on the right.
** Shared by the preferences program and the UniPrefs module.
**
** Each change goes to ENV: at once, where the running bar sees it.  PageWrite()
** keeps the changes, PageRestore() puts back what was there before.
**
** The panels are made by the modules themselves, here as on the bar: the page
** opens the modules that are on, and answers for their settings through a port
** of its own (SCREENBAR_PREFSPORT, found by its task).
*/

#define MAXENTRIES 64
#define MAXGADGETS 24

struct Entry
{
	char file[NAMELEN];
	char title[64];
	BOOL on;
	struct Library *lib;             /* open: obj is there too */
	Object *obj;                     /* never on a window: answers questions only */
};

static struct Entry entries[MAXENTRIES];
static struct Entry placement = { "", "Placement" };     /* not a module: the bar as a whole */
static LONG entrycount;

static struct MUI_CustomClass *pageclass, *panelclass;
static Object *pagelist, *panelbox, *panel, *runtext, *togglebutton, *upbutton, *downbutton;
static struct Entry *panelentry;     /* whose panel is being built or shown */
static struct ScreenbarPort *pageport;
static struct Buffer pagestart, pagetext;
static struct NotifyRequest pagenotify;
static LONG pagesignal = -1;

typedef LONG (*QueryFunc)(register LONG which __asm("d0"), register struct Library *base __asm("a6"));

#define MUIM_Panel_Changed (TAG_USER | (3 << 16) | 1)
#define MUIM_Panel_Collect (TAG_USER | (3 << 16) | 2)
#define MUIM_Page_Toggle   (TAG_USER | (3 << 16) | 11)
#define MUIM_Page_Up       (TAG_USER | (3 << 16) | 12)
#define MUIM_Page_Down     (TAG_USER | (3 << 16) | 13)
#define MUIM_Page_Select   (TAG_USER | (3 << 16) | 14)
#define MUIM_Page_File     (TAG_USER | (3 << 16) | 15)

/* the running bar follows this file */
static void PageLive(void)
{
	if (ConfigToText(&pagetext)) WriteText(PREFSENV, &pagetext);
}

/* ------------------------------------------- MUIC_Mccprefs for the modules */

struct Reg { Object *gadget; ULONG id, attr; };
struct PanelData { struct Reg reg[MAXGADGETS]; LONG count; };
struct MUIP_Panel_Changed { ULONG id; LONG index; };

/* the module's default when there is no setting */
static ULONG ItemValue(ULONG id)
{
	ULONG value = 0;

	if (panelentry == &placement)
	{
		struct Item *i = FindItem(id);

		if (i) return i->value;
		return id == SBCFG_SPACING ? SBCFG_SPACING_DEFAULT : id == SBCFG_FONT ? (ULONG)"" : 0;
	}
	if (panelentry) DoMethod(panelentry->obj, MUIM_GetConfigItem, id, &value);
	return value;
}

static BOOL CollectGadget(struct Reg *r)
{
	ULONG value = 0, old = ItemValue(r->id);

	if (!GetAttr(r->attr, r->gadget, &value)) return FALSE;
	/* an untouched default is not a setting */
	if (SCREENBAR_CFGISSTRING(r->id))
	{
		if (old && value && !strcmp((char *)old, (char *)value)) return FALSE;
	}
	else if (old == value) return FALSE;
	return SetItem(r->id, value);
}

static ULONG PanelDispatcher(register struct IClass *cl __asm("a0"),
                             register Object *obj __asm("a2"),
                             register Msg msg __asm("a1"))
{
	struct IClass *c = cl;
	Object *o = obj;
	Msg m = msg;

	switch (m->MethodID)
	{
		case MUIM_Mccprefs_RegisterGadget:
		{
			struct PanelData *data = INST_DATA(c, o);
			struct MUIP_Mccprefs_RegisterGadget *r = (APTR)m;
			struct Reg *reg = &data->reg[data->count];

			if (!r->gadget || data->count >= MAXGADGETS) return FALSE;
			reg->gadget = r->gadget;
			reg->id     = r->id;
			reg->attr   = r->attr;
			SetAttrs(reg->gadget, MUIA_NoNotify, TRUE, reg->attr, ItemValue(reg->id), TAG_DONE);
			/* a string counts when it is complete: Return, or Save */
			DoMethod(r->gadget, MUIM_Notify,
			         r->attr == MUIA_String_Contents ? MUIA_String_Acknowledge : r->attr,
			         MUIV_EveryTime, o, 2, MUIM_Panel_Changed, data->count);
			data->count++;
			return TRUE;
		}

		case MUIM_Panel_Changed:
		{
			struct PanelData *data = INST_DATA(c, o);

			if (CollectGadget(&data->reg[((struct MUIP_Panel_Changed *)m)->index])) PageLive();
			return 0;
		}

		case MUIM_Panel_Collect:
		{
			struct PanelData *data = INST_DATA(c, o);
			BOOL changed = FALSE;
			LONG i;

			for (i = 0; i < data->count; i++)
				if (CollectGadget(&data->reg[i])) changed = TRUE;
			if (changed) PageLive();
			return changed;
		}
	}
	return DoSuperMethodA(c, o, m);
}

static BOOL PortFind(register ULONG cfgid __asm("d0"), register ULONG *storage __asm("a0"))
{
	ULONG id = cfgid, *to = storage;
	struct Item *i = FindItem(id);

	if (!i) return FALSE;
	*to = i->value;
	return TRUE;
}

static void PortStore(register ULONG cfgid __asm("d0"), register ULONG value __asm("d1"))
{
	ULONG id = cfgid, v = value;

	SetItem(id, v);
}

/* ------------------------------------------------------------- the modules */

static void CloseEntry(struct Entry *e)
{
	/* made by NewObject(): MUI_DisposeObject() would close the class library */
	if (e->obj) DisposeObject(e->obj);
	if (e->lib) CloseLibrary(e->lib);
	e->obj = NULL;
	e->lib = NULL;
}

static BOOL OpenEntry(struct Entry *e)
{
	/* never a NULL list: modules chain it with TAG_MORE */
	static struct TagItem notags[1] = { { TAG_DONE, 0 } };
	struct MUI_CustomClass *mcc;
	char path[256];
	ULONG name = 0;

	if (e->obj) return TRUE;
	strncpy(path, drawer, sizeof(path) - 1);
	path[sizeof(path) - 1] = 0;
	if (!AddPart((APTR)path, (APTR)e->file, sizeof(path))) return FALSE;
	if (!(e->lib = OpenLibrary((APTR)path, 0))) return FALSE;
	mcc = (struct MUI_CustomClass *)((QueryFunc)((UBYTE *)e->lib - 30))(0, e->lib);
	if (!mcc || !(e->obj = NewObjectA(mcc->mcc_Class, NULL, notags)))
	{
		CloseEntry(e);
		return FALSE;
	}
	if (GetAttr(MUIA_Screenbar_DisplayedName, e->obj, &name) && name)
		strncpy(e->title, (char *)name, sizeof(e->title) - 1);
	return TRUE;
}

/* --------------------------------------------------------------- the panel */

/* a panel may use code of its module: always gone before the module is */
static void DropPanel(void)
{
	Object *old = panel;

	panel = NULL;
	panelentry = NULL;
	if (!old) return;
	DoMethod(panelbox, MUIM_Group_InitChange);
	DoMethod(panelbox, OM_REMMEMBER, old);
	DoMethod(panelbox, MUIM_Group_ExitChange);
	DisposeObject(old);
}

static void CollectPanel(void)
{
	if (panel) DoMethod(panel, MUIM_Panel_Collect);
}

static struct Entry *Selected(void)
{
	struct Entry *e = NULL;

	DoMethod(pagelist, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, &e);
	return e;
}

static void PlaceRow(Object *group, const char *label, Object *gadget, Object *shown, ULONG id, ULONG attr)
{
	DoMethod(group, OM_ADDMEMBER, MUI_MakeObject(MUIO_Label, (ULONG)label, MUIO_Label_DoubleFrame));
	DoMethod(group, OM_ADDMEMBER, shown);
	DoMethod(group, MUIM_Mccprefs_RegisterGadget, gadget, id, 3, NULL, attr, NULL);
}

static Object *PlacementPanel(void)
{
	static const char *const positions[] = { "Right", "Centre", "Left", NULL };
	Object *group = NewObject(panelclass->mcc_Class, NULL, MUIA_Group_Columns, 2, TAG_DONE);
	Object *position = MUI_MakeObject(MUIO_Cycle, NULL, (ULONG)positions);
	Object *margin   = MUI_MakeObject(MUIO_Slider, NULL, 0, 200);
	Object *spacing  = MUI_MakeObject(MUIO_Slider, NULL, 0, 40);
	Object *shift    = MUI_MakeObject(MUIO_Slider, NULL, -8, 8);
	Object *string   = MUI_NewObject(MUIC_String, MUIA_Frame, MUIV_Frame_String,
	                                 MUIA_String_MaxLen, 80, MUIA_CycleChain, TRUE, TAG_DONE);
	Object *font = string ? MUI_NewObject(MUIC_Popasl,
		MUIA_Popasl_Type,       1,       /* ASL_FontRequest */
		MUIA_Popstring_String,  string,
		MUIA_Popstring_Button,  MUI_MakeObject(MUIO_PopButton, MUII_PopUp),
		TAG_DONE) : NULL;

	if (!group || !position || !margin || !spacing || !shift || !font)
	{
		if (position) MUI_DisposeObject(position);
		if (margin) MUI_DisposeObject(margin);
		if (spacing) MUI_DisposeObject(spacing);
		if (shift) MUI_DisposeObject(shift);
		if (font) MUI_DisposeObject(font);
		if (group) DisposeObject(group);
		return NULL;
	}
	SetAttrs(string, MUIA_ShortHelp, (ULONG)"Empty: the font of the screen title", TAG_DONE);
	PlaceRow(group, "Position", position, position, SBCFG_POSITION, MUIA_Cycle_Active);
	PlaceRow(group, "Distance to the edge", margin, margin, SBCFG_MARGIN, MUIA_Numeric_Value);
	PlaceRow(group, "Between modules", spacing, spacing, SBCFG_SPACING, MUIA_Numeric_Value);
	PlaceRow(group, "Move down", shift, shift, SBCFG_SHIFT, MUIA_Numeric_Value);
	PlaceRow(group, "Font (empty = title)", string, font, SBCFG_FONT, MUIA_String_Contents);
	/* a font from the requester comes without a Return */
	DoMethod(font, MUIM_Notify, MUIA_Popasl_Active, FALSE, group, 1, MUIM_Panel_Collect);
	return group;
}

static void ShowPanel(void)
{
	struct Entry *e = Selected();
	Object *new = NULL;

	if (e && e == panelentry) return;
	CollectPanel();
	DropPanel();
	if (e == &placement)
	{
		panelentry = e;
		new = PlacementPanel();
	}
	else if (e && e->obj)
	{
		panelentry = e;
		new = (Object *)DoMethod(e->obj, MUIM_Screenbar_BuildSettingsPanel);
		/* an empty group would shrink the window and hide its buttons */
		if (new)
		{
			struct List *children = NULL;

			GetAttr(MUIA_Group_ChildList, new, (ULONG *)&children);
			if (children && IsListEmpty(children))
			{
				DisposeObject(new);
				new = NULL;
			}
		}
	}
	if (!new)
	{
		panelentry = NULL;
		new = NewObject(panelclass->mcc_Class, NULL, TAG_DONE);
		if (!new) return;
		DoMethod(new, OM_ADDMEMBER, MUI_NewObject(MUIC_Text, MUIA_Text_Contents,
			!e ? "Select a module in the list." :
			!e->on ? "This module is off.\nTurn it on to see its settings." :
			"This module has no settings.", TAG_DONE));
	}
	DoMethod(panelbox, MUIM_Group_InitChange);
	DoMethod(panelbox, OM_ADDMEMBER, new);
	DoMethod(panelbox, MUIM_Group_ExitChange);
	panel = new;
}

/* ---------------------------------------------------------------- the list */

static LONG DisplayEntry(register struct Hook *hook __asm("a0"),
                         register char **array __asm("a2"),
                         register struct Entry *entry __asm("a1"))
{
	char **a = array;
	struct Entry *e = entry;

	a[0] = e == &placement ? "" : e->on ? "On" : "Off";
	a[1] = e->title;
	return 0;
}

static struct Hook displayhook = { { NULL, NULL }, (APTR)DisplayEntry, NULL, NULL };

static void AddEntry(const char *file)
{
	struct Entry *e = &entries[entrycount];
	LONG len = strlen(file), i;

	for (i = 0; i < entrycount; i++)
		if (!Stricmp((APTR)entries[i].file, (APTR)file)) return;
	if (entrycount >= MAXENTRIES || len >= NAMELEN) return;
	entrycount++;
	memset(e, 0, sizeof(*e));
	strcpy(e->file, file);
	strncpy(e->title, file, sizeof(e->title) - 1);
	if (len > 5 && len - 5 < (LONG)sizeof(e->title)) e->title[len - 5] = 0;   /* .sbar */
}

static void CloseEntries(void)
{
	LONG i;

	for (i = 0; i < entrycount; i++) CloseEntry(&entries[i]);
	entrycount = 0;
}

/* a button that would do nothing is ghosted: Placement stays the first line */
static void ShowButtons(void)
{
	LONG pos = MUIV_List_Active_Off, count = 0;

	GetAttr(MUIA_List_Active, pagelist, (ULONG *)&pos);
	GetAttr(MUIA_List_Entries, pagelist, (ULONG *)&count);
	SetAttrs(togglebutton, MUIA_Disabled, pos < 1, TAG_DONE);
	SetAttrs(upbutton,     MUIA_Disabled, pos < 2, TAG_DONE);
	SetAttrs(downbutton,   MUIA_Disabled, pos < 1 || pos >= count - 1, TAG_DONE);
}

/* the list as the settings say; the same module stays selected */
static void FillList(void)
{
	struct Entry *e = Selected();
	char active[NAMELEN];
	LONG i, on, pos = 0;                 /* 0 = Placement */

	strcpy(active, e ? e->file : "");
	DropPanel();
	SetAttrs(pagelist, MUIA_NoNotify, TRUE, MUIA_List_Quiet, TRUE, TAG_DONE);
	DoMethod(pagelist, MUIM_List_Clear);
	CloseEntries();

	DoMethod(pagelist, MUIM_List_InsertSingle, &placement, MUIV_List_Insert_Bottom);
	for (i = 0; i < wantcount; i++) AddEntry(wantlist[i]);
	on = entrycount;
	ForEachModuleFile(AddEntry);
	for (i = 0; i < entrycount; i++)
	{
		/* a module that does not load goes off */
		if (i < on) entries[i].on = OpenEntry(&entries[i]);
		if (!Stricmp((APTR)entries[i].file, (APTR)active)) pos = i + 1;
		DoMethod(pagelist, MUIM_List_InsertSingle, &entries[i], MUIV_List_Insert_Bottom);
	}
	SetAttrs(pagelist, MUIA_List_Quiet, FALSE, MUIA_List_Active, pos, TAG_DONE);
	ShowPanel();
	ShowButtons();
}

/* the list says which modules and in what order */
static void ApplyList(void)
{
	struct Entry *e;
	LONG pos;

	CollectPanel();
	for (pos = wantcount = 0; ; pos++)
	{
		e = NULL;
		DoMethod(pagelist, MUIM_List_GetEntry, pos, &e);
		if (!e) break;
		if (e->on) WantModule(e->file);
	}
	PageLive();
}

static void ToggleEntry(void)
{
	struct Entry *e = Selected();

	if (!e || e == &placement) return;
	CollectPanel();
	DropPanel();
	if (e->on)
	{
		e->on = FALSE;
		CloseEntry(e);
	}
	else e->on = OpenEntry(e);
	ApplyList();
	DoMethod(pagelist, MUIM_List_Redraw, MUIV_List_Redraw_All);
	ShowPanel();
}

static void MoveEntry(LONG by)
{
	LONG pos = MUIV_List_Active_Off, count = 0;

	GetAttr(MUIA_List_Active, pagelist, (ULONG *)&pos);
	GetAttr(MUIA_List_Entries, pagelist, (ULONG *)&count);
	if (pos < 1 || pos + by < 1 || pos + by >= count) return;
	DoMethod(pagelist, MUIM_List_Exchange, pos, pos + by);
	SetAttrs(pagelist, MUIA_List_Active, pos + by, TAG_DONE);
	ShowButtons();
	ApplyList();
}

/* ------------------------------------------------- what the programs call */

static void PageStatus(void)
{
	BOOL runs;

	Forbid();
	runs = FindPort((APTR)SCREENBAR_PORTNAME) != NULL;
	Permit();
	SetAttrs(runtext, MUIA_Text_Contents,
	         (ULONG)(runs ? "Changes show at once on the bar." : "ScreenBar is not running."), TAG_DONE);
}

static void PageNewStart(void)
{
	if (ConfigToText(&pagetext))
	{
		strcpy(pagestart.data, pagetext.data);
		pagestart.len = pagetext.len;
	}
}

/* changes that are neither used nor saved */
static BOOL PagePending(void)
{
	CollectPanel();
	return ConfigToText(&pagetext) && strcmp(pagetext.data, pagestart.data) != 0;
}

/* archive = FALSE: until the next start.  FALSE if a file cannot be written */
static BOOL PageWrite(BOOL archive)
{
	CollectPanel();
	if (!ConfigToText(&pagetext) || !WriteText(PREFSENV, &pagetext)) return FALSE;
	if (archive && !ArchiveText(&pagetext)) return FALSE;
	PageNewStart();
	return TRUE;
}

/* the settings were replaced: list, panel and bar follow */
static void PageShow(void)
{
	/* the old panel's gadgets are not to be read any more */
	DropPanel();
	FillList();
	PageLive();
}

static void PageRestore(void)
{
	if (PagePending() && TextToConfig(pagestart.data)) PageShow();
}

static void PageDefaults(void)
{
	DefaultConfig();
	PageShow();
}

static BOOL PageOpenFile(const char *path)
{
	if (!ReadText(path, &pagetext) || !TextToConfig(pagetext.data)) return FALSE;
	PageShow();
	return TRUE;
}

static void PageLastSaved(void)
{
	if (!PageOpenFile(PREFSFILE)) PageDefaults();
}

static BOOL PageSaveAs(const char *path)
{
	CollectPanel();
	return ConfigToText(&pagetext) && WriteText(path, &pagetext);
}

/* ENV: was written, by this page or by a click on the bar */
static void PageFile(void)
{
	struct Buffer b;
	BOOL pending;

	PageStatus();
	if (!NewBuffer(&b)) return;
	if (ReadText(PREFSENV, &b) && ConfigToText(&pagetext) && strcmp(b.data, pagetext.data))
	{
		pending = strcmp(pagetext.data, pagestart.data) != 0;
		if (TextToConfig(b.data))
		{
			FillList();
			if (!pending) PageNewStart();
		}
	}
	FreeVec(b.data);
}

struct PageData { struct MUI_InputHandlerNode ihn; };

static ULONG PageDispatcher(register struct IClass *cl __asm("a0"),
                            register Object *obj __asm("a2"),
                            register Msg msg __asm("a1"))
{
	struct IClass *c = cl;
	Object *o = obj;
	Msg m = msg;

	switch (m->MethodID)
	{
		case MUIM_Setup:
		{
			struct PageData *data = INST_DATA(c, o);

			if (!DoSuperMethodA(c, o, m)) return FALSE;
			if (pagesignal != -1)
			{
				data->ihn.ihn_Object  = o;
				data->ihn.ihn_Method  = MUIM_Page_File;
				data->ihn.ihn_Signals = 1UL << pagesignal;
				data->ihn.ihn_Flags   = 0;
				DoMethod(_app(o), MUIM_Application_AddInputHandler, &data->ihn);
			}
			return TRUE;
		}

		case MUIM_Cleanup:
			if (pagesignal != -1)
				DoMethod(_app(o), MUIM_Application_RemInputHandler,
				         &((struct PageData *)INST_DATA(c, o))->ihn);
			break;

		case MUIM_Page_File:   PageFile();     return 0;
		case MUIM_Page_Toggle: ToggleEntry();  return 0;
		case MUIM_Page_Up:     MoveEntry(-1);  return 0;
		case MUIM_Page_Down:   MoveEntry(1);   return 0;
		case MUIM_Page_Select: ShowPanel(); ShowButtons(); return 0;
	}
	return DoSuperMethodA(c, o, m);
}

static Object *PageButton(const char *label, const char *help)
{
	Object *b = MUI_MakeObject(MUIO_Button, (ULONG)label);

	if (b) SetAttrs(b, MUIA_CycleChain, TRUE, MUIA_ShortHelp, (ULONG)help, TAG_DONE);
	return b;
}

/* after the window and the application are gone */
static void PageExit(void)
{
	panel = NULL;
	panelentry = NULL;
	CloseEntries();
	if (pagesignal != -1)
	{
		if (pagenotify.nr_Name) EndNotify(&pagenotify);
		FreeSignal(pagesignal);
		pagesignal = -1;
	}
	if (pageport)
	{
		Forbid();
		RemPort(&pageport->sp_Port);
		Permit();
		FreeVec(pageport);
		pageport = NULL;
	}
	if (pageclass) MUI_DeleteCustomClass(pageclass);
	if (panelclass) MUI_DeleteCustomClass(panelclass);
	pageclass = panelclass = NULL;
	if (items.lh_Head) ClearConfig();
	if (pagestart.data) FreeVec(pagestart.data);
	if (pagetext.data) FreeVec(pagetext.data);
	pagestart.data = pagetext.data = NULL;
}

/* the page, a group; NULL: call PageExit() all the same */
static Object *PageNew(void)
{
	Object *page, *view, *toggle, *up, *down;

	NewList(&items);
	FindDrawer();
	if (!NewBuffer(&pagestart) || !NewBuffer(&pagetext)) return NULL;
	pageclass  = MUI_CreateCustomClass(NULL, MUIC_Group, NULL, sizeof(struct PageData), (APTR)PageDispatcher);
	panelclass = MUI_CreateCustomClass(NULL, MUIC_Group, NULL, sizeof(struct PanelData), (APTR)PanelDispatcher);
	if (!pageclass || !panelclass) return NULL;

	if (!(pageport = AllocVec(sizeof(*pageport), MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
	pageport->sp_Version     = 2;
	pageport->sp_SignalBit   = -1;
	pageport->sp_PrefsClass  = panelclass->mcc_Class;
	pageport->sp_FindConfig  = PortFind;
	pageport->sp_StoreConfig = PortStore;
	pageport->sp_Port.mp_SigTask = FindTask(NULL);
	pageport->sp_Port.mp_Flags   = PA_IGNORE;
	pageport->sp_Port.mp_Node.ln_Type = NT_MSGPORT;
	pageport->sp_Port.mp_Node.ln_Name = SCREENBAR_PREFSPORT;
	NewList(&pageport->sp_Port.mp_MsgList);
	AddPort(&pageport->sp_Port);

	LoadConfig();
	PageNewStart();

	togglebutton = toggle = PageButton("On / Off", "Puts the module on the bar or takes it off");
	upbutton     = up     = PageButton("Up", "Moves the module to the left");
	downbutton   = down   = PageButton("Down", "Moves the module to the right");

	/* MUI disposes of all children, given or not, when one is missing */
	page = NewObject(pageclass->mcc_Class, NULL,
		MUIA_Group_Child, (ULONG)MUI_NewObject(MUIC_Group,
			MUIA_Group_Horiz, TRUE,
			MUIA_Group_Child, MUI_NewObject(MUIC_Group,
				MUIA_Frame,      MUIV_Frame_Group,
				MUIA_FrameTitle, "Modules, left to right",
				MUIA_Background, MUII_GroupBack,
				MUIA_HorizWeight, 60,
				MUIA_Group_Child, view = MUI_NewObject(MUIC_Listview,
					MUIA_CycleChain, TRUE,
					MUIA_Listview_List, pagelist = MUI_NewObject(MUIC_List,
						MUIA_Frame, MUIV_Frame_InputList,
						MUIA_List_Format, "BAR,",
						MUIA_List_DisplayHook, &displayhook,
						TAG_DONE),
					TAG_DONE),
				MUIA_Group_Child, MUI_NewObject(MUIC_Group,
					MUIA_Group_Horiz, TRUE,
					MUIA_Group_SameWidth, TRUE,
					MUIA_Group_Child, toggle,
					MUIA_Group_Child, up,
					MUIA_Group_Child, down,
					TAG_DONE),
				TAG_DONE),
			MUIA_Group_Child, MUI_NewObject(MUIC_Group,
				MUIA_Frame,      MUIV_Frame_Group,
				MUIA_FrameTitle, "Module settings",
				MUIA_Background, MUII_GroupBack,
				MUIA_Group_Child, panelbox = MUI_NewObject(MUIC_Group,
					/* never empty: MUI 3.8 draws an empty group wrongly */
					MUIA_Group_Child, MUI_NewObject(MUIC_Rectangle,
						MUIA_FixHeight, 0, TAG_DONE),
					TAG_DONE),
				MUIA_Group_Child, MUI_NewObject(MUIC_Rectangle, TAG_DONE),
				TAG_DONE),
			TAG_DONE),
		MUIA_Group_Child, (ULONG)(runtext = MUI_NewObject(MUIC_Text,
			MUIA_Font, MUIV_Font_Tiny,
			MUIA_Text_PreParse, "\33c",
			MUIA_Text_Contents, "",
			TAG_DONE)),
		TAG_DONE);
	if (!page) return NULL;

	DoMethod(pagelist, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, page, 1, MUIM_Page_Select);
	DoMethod(view, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, page, 1, MUIM_Page_Toggle);
	DoMethod(toggle, MUIM_Notify, MUIA_Pressed, FALSE, page, 1, MUIM_Page_Toggle);
	DoMethod(up, MUIM_Notify, MUIA_Pressed, FALSE, page, 1, MUIM_Page_Up);
	DoMethod(down, MUIM_Notify, MUIA_Pressed, FALSE, page, 1, MUIM_Page_Down);

	if ((pagesignal = AllocSignal(-1)) != -1)
	{
		memset(&pagenotify, 0, sizeof(pagenotify));
		pagenotify.nr_Name  = (APTR)PREFSENV;
		pagenotify.nr_Flags = NRF_SEND_SIGNAL;
		pagenotify.nr_stuff.nr_Signal.nr_Task = FindTask(NULL);
		pagenotify.nr_stuff.nr_Signal.nr_SignalNum = pagesignal;
		if (!StartNotify(&pagenotify)) pagenotify.nr_Name = NULL;
	}
	FillList();
	PageStatus();
	return page;
}
