/*
** The settings file: which modules, in what order, and the modules' own items.
** Shared by ScreenBar, its preferences program and the UniPrefs module.
**
** ENV:ScreenBar.prefs is in use, ENVARC:ScreenBar.prefs is what is saved:
**   ScreenBar 1
**   M Clock            an enabled module, left to right
**   I 7e5b8011 1       a number, by config id
**   S 7e5bc013 %H:%M   a string
*/

#define PREFSENV   "ENV:ScreenBar.prefs"
#define PREFSFILE  "ENVARC:ScreenBar.prefs"
#define PREFSNEW   "ENVARC:ScreenBar.prefs.new"
#define PREFSMAGIC "ScreenBar 1\n"
#define PREFSMAX   16384
#define STRMAX     256
#define MAXWANTED  32
#define NAMELEN    108

struct Item
{
	struct MinNode node;
	ULONG id, value;
	char  str[1];                    /* STRMAX bytes for a string item */
};

static struct List items;                   /* NewList() it first */
static char wantlist[MAXWANTED][NAMELEN];   /* file names, with .sbar */
static LONG wantcount;
static const char *drawer = "PROGDIR:Classes/Screenbar";

static struct Item *FindItem(ULONG id)
{
	struct Item *i;

	for (i = (APTR)items.lh_Head; i->node.mln_Succ; i = (APTR)i->node.mln_Succ)
		if (i->id == id) return i;
	return NULL;
}

/* TRUE if the value changed */
static BOOL SetItem(ULONG id, ULONG value)
{
	BOOL isstr = SCREENBAR_CFGISSTRING(id) != 0;
	struct Item *i = FindItem(id);
	BOOL isnew = !i;

	if (!i)
	{
		if (!(i = AllocVec(sizeof(*i) + (isstr ? STRMAX : 0), MEMF_ANY | MEMF_CLEAR))) return FALSE;
		i->id = id;
		AddTail(&items, (struct Node *)i);
	}
	if (isstr)
	{
		const char *s = value ? (const char *)value : "";

		if (!isnew && !strncmp(i->str, s, STRMAX - 1)) return FALSE;
		strncpy(i->str, s, STRMAX - 1);
		i->value = (ULONG)i->str;
		return TRUE;
	}
	if (!isnew && i->value == value) return FALSE;
	i->value = value;
	return TRUE;
}

static void ClearConfig(void)
{
	struct Node *n;

	while ((n = RemHead(&items))) FreeVec(n);
	wantcount = 0;
}

static void WantModule(const char *name)
{
	LONG len = strlen(name), i;
	char *to = wantlist[wantcount];

	if (!len || len > NAMELEN - 6 || wantcount >= MAXWANTED) return;
	strcpy(to, name);
	if (len < 6 || Stricmp((APTR)(name + len - 5), (APTR)".sbar")) strcat(to, ".sbar");
	for (i = 0; i < wantcount; i++)
		if (!Stricmp(wantlist[i], to)) return;
	wantcount++;
}

/* ---- text form ---- */

struct Buffer { char *data; LONG len; BOOL full; };

static BOOL NewBuffer(struct Buffer *b)
{
	b->len = 0;
	b->full = FALSE;
	return (b->data = AllocVec(PREFSMAX, MEMF_ANY | MEMF_CLEAR)) != NULL;
}

static void Put(struct Buffer *b, const char *s)
{
	for (; *s; s++)
		if (b->len < PREFSMAX - 1) b->data[b->len++] = *s;
		else b->full = TRUE;
	b->data[b->len] = 0;
}

static BOOL ConfigToText(struct Buffer *b)
{
	struct Item *i;
	char line[32];
	LONG m;

	b->len = 0;
	b->full = FALSE;
	Put(b, PREFSMAGIC);
	for (m = 0; m < wantcount; m++)
	{
		Put(b, "M ");
		Put(b, wantlist[m]);
		Put(b, "\n");
	}
	for (i = (APTR)items.lh_Head; i->node.mln_Succ; i = (APTR)i->node.mln_Succ)
	{
		if (SCREENBAR_CFGISSTRING(i->id))
		{
			snprintf(line, sizeof(line), "S %08lx ", (unsigned long)i->id);
			Put(b, line);
			Put(b, i->str);
			Put(b, "\n");
		}
		else
		{
			snprintf(line, sizeof(line), "I %08lx %lu\n", (unsigned long)i->id, (unsigned long)i->value);
			Put(b, line);
		}
	}
	return !b->full;
}

static ULONG Number(const char *s, BOOL hex)
{
	ULONG v = 0;

	for (; ; s++)
	{
		char c = *s;

		if (c >= '0' && c <= '9') c -= '0';
		else if (hex && c >= 'a' && c <= 'f') c -= 'a' - 10;
		else if (hex && c >= 'A' && c <= 'F') c -= 'A' - 10;
		else return v;
		v = (hex ? v << 4 : (v << 3) + (v << 1)) + c;
	}
}

static BOOL IsConfig(const char *text)
{
	return !strncmp(text, PREFSMAGIC, sizeof(PREFSMAGIC) - 1);
}

/* the text is left unchanged */
static BOOL TextToConfig(const char *s)
{
	char line[STRMAX + 16];

	if (!IsConfig(s)) return FALSE;
	ClearConfig();
	while (*s)
	{
		LONG n = 0;

		for (; *s && *s != '\n'; s++) if (n < (LONG)sizeof(line) - 1) line[n++] = *s;
		if (*s) s++;
		line[n] = 0;

		if (line[0] == 'M' && line[1] == ' ') WantModule(line + 2);
		else if ((line[0] == 'I' || line[0] == 'S') && line[1] == ' ' && n >= 11)
		{
			ULONG id = Number(line + 2, TRUE);
			BOOL isstr = line[0] == 'S';

			if (id && isstr == (SCREENBAR_CFGISSTRING(id) != 0))
				SetItem(id, isstr ? (ULONG)(line + 11) : Number(line + 11, FALSE));
		}
	}
	return TRUE;
}

/* ---- files ---- */

/* TRUE for a settings file */
static BOOL ReadText(const char *path, struct Buffer *b)
{
	BPTR file = Open((APTR)path, MODE_OLDFILE);
	LONG n;

	if (!file) return FALSE;
	n = Read(file, b->data, PREFSMAX - 1);
	Close(file);
	b->len = n > 0 ? n : 0;
	b->data[b->len] = 0;
	return IsConfig(b->data);
}

static BOOL WriteText(const char *path, struct Buffer *b)
{
	BPTR file = Open((APTR)path, MODE_NEWFILE);
	BOOL ok;

	if (!file) return FALSE;
	ok = Write(file, b->data, b->len) == b->len;
	if (!Close(file)) ok = FALSE;
	return ok;
}

/* written aside first: a full disk must not cost the old settings */
static BOOL ArchiveText(struct Buffer *b)
{
	if (!WriteText(PREFSNEW, b))
	{
		DeleteFile(PREFSNEW);
		return FALSE;
	}
	DeleteFile(PREFSFILE);
	return Rename(PREFSNEW, PREFSFILE) != 0;
}

/* ---- the drawer of the modules ---- */

/* beside the program, else the system's */
static void FindDrawer(void)
{
	BPTR lock = Lock((APTR)drawer, ACCESS_READ);

	if (lock) UnLock(lock); else drawer = "SYS:Classes/Screenbar";
}

/* calls func with every .sbar of the drawer, from A to Z */
static void ForEachModuleFile(void (*func)(const char *))
{
	struct List names;
	struct Node *n, *next, *at;
	struct FileInfoBlock *fib;
	BPTR lock;

	NewList(&names);
	if (!(fib = AllocDosObject(DOS_FIB, NULL))) return;
	if ((lock = Lock((APTR)drawer, ACCESS_READ)))
	{
		if (Examine(lock, fib))
			while (ExNext(lock, fib))
			{
				LONG len = strlen((char *)fib->fib_FileName);

				if (fib->fib_DirEntryType > 0 || len < 6 ||
				    Stricmp(fib->fib_FileName + len - 5, (APTR)".sbar")) continue;
				if (!(n = AllocVec(sizeof(*n) + len + 1, MEMF_CLEAR))) break;
				n->ln_Name = (char *)(n + 1);
				strcpy(n->ln_Name, (char *)fib->fib_FileName);

				for (at = names.lh_Head; at->ln_Succ; at = at->ln_Succ)
					if (Stricmp(at->ln_Name, n->ln_Name) > 0) break;
				Insert(&names, n, at->ln_Pred == (struct Node *)&names.lh_Head ? NULL : at->ln_Pred);
			}
		UnLock(lock);
	}
	FreeDosObject(DOS_FIB, fib);

	for (n = names.lh_Head; (next = n->ln_Succ); n = next)
	{
		func(n->ln_Name);
		FreeVec(n);
	}
}

/* without settings: every module, from Z to A, Clock on the right */
static void WantFirst(const char *name)
{
	if (wantcount < MAXWANTED && strlen(name) < NAMELEN)
	{
		memmove(wantlist[1], wantlist[0], wantcount++ * NAMELEN);
		strcpy(wantlist[0], name);
	}
}

static void DefaultConfig(void)
{
	LONG i;

	ClearConfig();
	ForEachModuleFile(WantFirst);
	for (i = 0; i < wantcount - 1; i++)
		if (!Stricmp((APTR)wantlist[i], (APTR)"Clock.sbar"))
		{
			char clock[NAMELEN];

			strcpy(clock, wantlist[i]);
			memmove(wantlist[i], wantlist[i + 1], (wantcount - 1 - i) * NAMELEN);
			strcpy(wantlist[wantcount - 1], clock);
			break;
		}
}

/* what is in use, else what is saved, else the defaults */
static void LoadConfig(void)
{
	struct Buffer b;
	BOOL ok = FALSE;

	if (NewBuffer(&b))
	{
		if (ReadText(PREFSENV, &b) || ReadText(PREFSFILE, &b)) ok = TextToConfig(b.data);
		FreeVec(b.data);
	}
	if (!ok) DefaultConfig();
}
