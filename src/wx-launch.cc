/*Archimedes' Box - preparing a game launch (shared by the command line and
  the game library). Licensed under GPL v2.0, see COPYING.*/
#include <vector>
#include <map>
#include <string>
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/log.h>
#include <wx/filename.h>
#include <wx/utils.h>
#include <wx/app.h>
#include <wx/init.h>
#include <algorithm>
#include "wx-launch.h"
#include "wx-riscos.h"
#include "wx-padnav.h"
#include "abox_archive.h"
extern "C"
{
	#include "abox_gamedb.h"
	#include "abox_pad.h"
}

extern "C"
{
	#include "arc.h"
	#include "config.h"
	#include "romload.h"
}

/*Messages from the command line come before the program's window system
  has started (a front end starting a game that can't be played): start
  it then, so the message can be shown at all. The program ends after such
  a message, so it isn't started twice.*/
void AboxEnsureGui(void)
{
	static wxInitializer *gui;
	if (wxTheApp || gui)
		return;
	wxApp::SetInstance(new wxApp());
	static int argc = 1;
	static char name[] = "ArchimedesBox";
	static char *argv[] = { name, NULL };
	gui = new wxInitializer(argc, argv);
	AboxStartModalTracking();
}

void AboxShowError(const wxString &message, wxWindow *parent)
{
	AboxEnsureGui();
	AboxRoError(parent, message);
}

/*Returns true if the profile's ROM set is installed; otherwise explains
  where to put the ROM files.*/
static bool CheckRoms(const abox_profile_t *profile, wxWindow *parent)
{
	wxString report = AboxRefreshRoms(); /*picks up ROMs added since the library opened*/

	if (AboxRomsInstalled(profile))
		return true;

	wxString problem;
	AboxEnsureGui();
	if (!report.empty())
		problem = report + "\n\n";
	wxChar sep = wxFileName::GetPathSeparator();
	bool answer = AboxRoAsk(parent, problem + wxString::Format(
		"This game needs the %s ROM, which isn't installed yet.\n\n"
		"Put the ROM file(s) - or the .zip/.7z they came in - in this folder:\n%sroms%c%s%c\n"
		"(or use \"Add ROM...\" in the library)\n\n"
		"%s does not include RISC OS ROMs; use ROM files you own.\n\n"
		"Open that folder now?",
		profile->rom_set, exname, sep, profile->rom_set, sep, wxString::FromUTF8(ABOX_NAME)),
		"Open the folder", "Not now");
	if (answer)
		AboxOpenRomFolder(profile);
	return false;
}

/*A CD-ROM game but no working CD-ROM card ROM: what's wrong, what to get
  and where it goes, with the card's folder a click away*/
void AboxCdRomNeeded(wxWindow *parent)
{
	char text[4096];
	abox_cd_card_needed(text, sizeof(text));
	AboxEnsureGui();
	if (AboxRoAsk(parent, wxString::FromUTF8(text),
		      "Open the folder", "Not now"))
	{
		wxString folder = wxString::FromUTF8(exname) + "podules" + wxFileName::GetPathSeparator() + "aka31";
		if (!wxDirExists(folder))
			wxFileName::Mkdir(folder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
		wxLaunchDefaultApplication(folder);
	}
}

/*RISC OS System resources. Copies a dropped !System folder (or the folder
  holding one) into user/hostfs/!System, merging with what's there.
  Returns how many files were copied.*/
static int copy_tree(const wxString &from, const wxString &to)
{
	wxDir dir(from);
	wxString name;
	int copied = 0;
	if (!dir.IsOpened())
		return 0;
	if (!wxDirExists(to))
		wxFileName::Mkdir(to, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
	wxChar sep = wxFileName::GetPathSeparator();
	for (bool ok = dir.GetFirst(&name, wxEmptyString, wxDIR_FILES | wxDIR_DIRS | wxDIR_HIDDEN); ok; ok = dir.GetNext(&name))
	{
		wxString src = from + sep + name, dst = to + sep + name;
		if (wxDirExists(src))
			copied += copy_tree(src, dst);
		else if (wxCopyFile(src, dst, true))
			copied++;
	}
	return copied;
}

/*PlayIt as it came on some discs (the RISC OS 4 CD's PLYIT154 archive): no
  !PlayIt application, just a Modules folder with the PlayIt module and its
  drivers (Standard, Acorn16bit...). Made into the !PlayIt a hard disc of the
  time had: the module, its drivers in Drivers, and a !Boot setting
  PlayIt$Dir and PlayIt$Path (Mastermind asks for <PlayIt$Path>Standard).
  Returns how many files were copied, 0 if the folder isn't one.*/
static int build_playit(const wxString &folder)
{
	wxChar sep = wxFileName::GetPathSeparator();
	wxString mods = folder + sep + "Modules";
	wxString module, name;
	if (!wxDirExists(mods))
		return 0;
	{
		wxDir d(mods);
		for (bool ok = d.IsOpened() && d.GetFirst(&name, wxEmptyString, wxDIR_FILES); ok; ok = d.GetNext(&name))
			if (name.Lower() == "playit,ffa" || name.Lower() == "playit")
				module = mods + sep + name;
	}
	if (module.empty() || (!wxFileExists(mods + sep + "Standard,ffd") && !wxFileExists(mods + sep + "Standard")))
		return 0;
	char dest[ABOX_PATH_MAX];
	abox_user_path(dest, sizeof(dest), "hostfs/!PlayIt");
	wxString to = wxString::FromUTF8(dest);
	wxFileName::Mkdir(to + sep + "Drivers", wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
	int n = wxCopyFile(module, to + sep + "PlayIt,ffa", true) ? 1 : 0;
	wxDir d(mods);
	for (bool ok = d.IsOpened() && d.GetFirst(&name, wxEmptyString, wxDIR_FILES); ok; ok = d.GetNext(&name))
		if (name.Lower().EndsWith(",ffd") && wxCopyFile(mods + sep + name, to + sep + "Drivers" + sep + name, true))
			n++;
	static const char boot[] =
		"| Archimedes' Box: !PlayIt made from the PlayIt module and drivers you added\n"
		"Set PlayIt$Dir <Obey$Dir>\n"
		"Set PlayIt$Path <PlayIt$Dir>.,<PlayIt$Dir>.Drivers.\n";
	{
		wxFFile f(to + sep + "!Boot,feb", "wb");
		if (f.IsOpened())
			f.Write(boot, sizeof(boot) - 1);
	}
	/*PlayIt:Ensure, which later games run to load the module (Desdemona,
	  Islands: "File 'PlayIt:Ensure' not found" without it), as !PlayIt
	  itself has*/
	{
		static const char ensure[] = "RMEnsure PlayIt 0 RMLoad <PlayIt$Dir>.PlayIt\n";
		wxFFile f(to + sep + "Ensure,feb", "wb");
		if (f.IsOpened())
			f.Write(ensure, sizeof(ensure) - 1);
	}
	{
		static const char run[] = "RMEnsure PlayIt 0 RMLoad <PlayIt$Dir>.PlayIt\n";
		wxFFile f(to + sep + "!Run,feb", "wb");
		if (f.IsOpened())
		{
			f.Write(boot, sizeof(boot) - 1);
			f.Write(run, sizeof(run) - 1);
		}
	}
	return n;
}

/*!65Host, Acorn's BBC Micro emulator (RISC OS 3's Applications Disc 2), or
  a folder holding it: copied next to !System and booted with it. Returns
  how many files were copied, 0 if there's none.*/
static int install_65host(const wxString &folder)
{
	wxChar sep = wxFileName::GetPathSeparator();
	wxString host;
	if (wxFileName(folder).GetFullName().Lower() == "!65host")
		host = folder;
	else
	{
		wxDir d(folder);
		wxString name;
		for (bool ok = d.IsOpened() && d.GetFirst(&name, wxEmptyString, wxDIR_DIRS); ok; ok = d.GetNext(&name))
			if (name.Lower() == "!65host")
				host = folder + sep + name;
	}
	if (host.empty())
		return 0;
	char dest[ABOX_PATH_MAX];
	abox_user_path(dest, sizeof(dest), "hostfs/!65Host");
	return copy_tree(host, wxString::FromUTF8(dest));
}

static int install_system_folder(const wxString &dropped)
{
	wxChar sep = wxFileName::GetPathSeparator();
	wxString src = dropped;
	char dest[ABOX_PATH_MAX];
	int n65 = 0; /*files of a !65Host found beside the rest*/
	/*an archive of PlayIt's modules (no !PlayIt inside): unpacked to a
	  scratch folder and made into !PlayIt*/
	if (wxFileExists(src) && abox_archive_kind(src.mb_str()) != ABOX_ARCHIVE_NONE && !abox_archive_is_system_pack(src.mb_str()))
	{
		char tmp[ABOX_PATH_MAX], err[128];
		abox_user_path(tmp, sizeof(tmp), "system-unpack");
		wxString t = wxString::FromUTF8(tmp);
		if (wxDirExists(t))
			wxFileName::Rmdir(t, wxPATH_RMDIR_RECURSIVE);
		int n = 0;
		if (abox_archive_extract(src.mb_str(), tmp, err, sizeof(err)) > 0)
		{
			n = build_playit(t);
			/*(or an archive of the !PlayIt application itself)*/
			if (!n && wxDirExists(t + sep + "!PlayIt"))
			{
				abox_user_path(dest, sizeof(dest), "hostfs/!PlayIt");
				n = copy_tree(t + sep + "!PlayIt", wxString::FromUTF8(dest));
			}
			n += install_65host(t); /*(or of !65Host)*/
		}
		wxFileName::Rmdir(t, wxPATH_RMDIR_RECURSIVE);
		if (n)
			return n;
	}
	if (wxDirExists(src))
	{
		int n = build_playit(src);
		if (n)
			return n;
		n65 = install_65host(src);
		if (n65 && wxFileName(src).GetFullName().Lower() == "!65host")
			return n65;
	}
	/*a floppy image holding !65Host or !PlayIt (RISC OS 3's Applications
	  Disc 2): unpacked to a scratch folder and looked through*/
	if (wxFileExists(src) && abox_archive_kind(src.mb_str()) == ABOX_ARCHIVE_NONE)
	{
		wxString low = src.Lower();
		if (low.EndsWith(".adf") || low.EndsWith(".adl"))
		{
			wxFFile in(src, "rb");
			wxFileOffset len = in.IsOpened() ? in.Length() : 0;
			int n = 0;
			if (len > 0 && len <= 1700 * 1024)
			{
				std::vector<uint8_t> disc((size_t)len);
				if (in.Read(disc.data(), disc.size()) == disc.size())
				{
					char tmp[ABOX_PATH_MAX];
					abox_user_path(tmp, sizeof(tmp), "system-unpack");
					wxString t = wxString::FromUTF8(tmp);
					if (wxDirExists(t))
						wxFileName::Rmdir(t, wxPATH_RMDIR_RECURSIVE);
					if (abox_adf_extract(disc.data(), disc.size(), tmp) > 0)
					{
						n = install_65host(t);
						wxString pi = t + sep + "!PlayIt";
						if (wxDirExists(pi))
						{
							abox_user_path(dest, sizeof(dest), "hostfs/!PlayIt");
							n += copy_tree(pi, wxString::FromUTF8(dest));
						}
					}
					wxFileName::Rmdir(t, wxPATH_RMDIR_RECURSIVE);
				}
			}
			if (n)
				return n;
		}
	}
	/*a zipped !System (RISC OS Open's "Universal !System"): unpacked, with
	  its RISC OS file types, to a scratch folder, then merged like a folder*/
	if (wxFileExists(src) && abox_archive_is_system_pack(src.mb_str()))
	{
		char tmp[ABOX_PATH_MAX], err[128];
		abox_user_path(tmp, sizeof(tmp), "system-unpack");
		wxString t = wxString::FromUTF8(tmp);
		if (wxDirExists(t))
			wxFileName::Rmdir(t, wxPATH_RMDIR_RECURSIVE);
		int n = abox_archive_extract(src.mb_str(), tmp, err, sizeof(err)) > 0 ? install_system_folder(t) : 0;
		wxFileName::Rmdir(t, wxPATH_RMDIR_RECURSIVE);
		return n;
	}
	if (!wxDirExists(src))
		return 0;
	wxString leaf = wxFileName(src).GetFullName();
	/*!PlayIt (the sample player some games use for their sounds), or a
	  folder holding one: kept next to !System and booted with it*/
	{
		wxString playit;
		if (leaf.Lower() == "!playit")
			playit = src;
		else
		{
			wxDir d(src);
			wxString name;
			for (bool ok = d.IsOpened() && d.GetFirst(&name, wxEmptyString, wxDIR_DIRS); ok; ok = d.GetNext(&name))
				if (name.Lower() == "!playit")
					playit = src + sep + name;
			wxString res = src + sep + "Resources" + sep + "!PlayIt"; /*!Boot.Resources.!PlayIt*/
			if (playit.empty() && wxDirExists(res))
				playit = res;
		}
		if (!playit.empty())
		{
			abox_user_path(dest, sizeof(dest), "hostfs/!PlayIt");
			int n = copy_tree(playit, wxString::FromUTF8(dest));
			if (leaf.Lower() == "!playit")
				return n;
		}
	}
	/*a folder that holds !System (a !Boot, or the disc it came on)*/
	if (leaf.Lower() != "!system")
	{
		wxDir d(src);
		wxString name;
		bool found = false;
		for (bool ok = d.IsOpened() && d.GetFirst(&name, wxEmptyString, wxDIR_DIRS); ok; ok = d.GetNext(&name))
			if (name.Lower() == "!system")
			{
				src = src + sep + name;
				found = true;
				break;
			}
		if (!found)
		{
			wxString res = src + sep + "Resources" + sep + "!System"; /*!Boot.Resources.!System*/
			if (!wxDirExists(res))
				return n65;
			src = res;
		}
	}
	abox_user_path(dest, sizeof(dest), "hostfs/!System");
	return copy_tree(src, wxString::FromUTF8(dest)) + n65;
}

/*Fonts that aren't in the machines' ROMs (Sassoon, NewHall, Selwyn,
  Sidney from RISC OS's HardDisc4 !Fonts): every font folder in a !Fonts
  copied into user/hostfs/!Fonts, which the boot adds to Font$Path.
  Returns how many files were copied.*/
static int install_fonts(const wxString &fonts, wxString *names)
{
	wxChar sep = wxFileName::GetPathSeparator();
	char dest[ABOX_PATH_MAX];
	abox_user_path(dest, sizeof(dest), "hostfs/!Fonts");
	wxString to = wxString::FromUTF8(dest);
	wxDir d(fonts);
	wxString name;
	int n = 0;
	for (bool ok = d.IsOpened() && d.GetFirst(&name, wxEmptyString, wxDIR_DIRS); ok; ok = d.GetNext(&name))
	{
		if (name.StartsWith("!"))
			continue;
		int k = copy_tree(fonts + sep + name, to + sep + name);
		if (k > 0 && names)
			*names += (names->empty() ? "" : ", ") + name;
		n += k;
	}
	return n;
}

/*B-em, the BBC Micro emulator (its Windows zip, or the folder): copied to
  user/bbc/b-em, where BBC games find it*/
static bool is_bem_folder(const wxString &dir)
{
	wxChar sep = wxFileName::GetPathSeparator();
	return wxFileExists(dir + sep + "b-em.exe") || wxFileExists(dir + sep + "b-em");
}

/*Looks through a folder (and folders in it, a few deep) for the RISC OS
  parts games need, and installs each where Archimedes' Box keeps it:
  !System merged into user/hostfs/!System, !Fonts' fonts, !PlayIt (or the
  PlayIt module and drivers), !65Host and B-em. A whole hard disc
  (HardDisc4, with them in !Boot.Resources) works too. What was installed
  is added to what.*/
static bool support_bem_only; /*a game's archive: only B-em is taken from it*/
static int install_bbc_rom(const wxString &file);
static int install_support_walk(const wxString &dir, int depth, wxString &what)
{
	wxChar sep = wxFileName::GetPathSeparator();
	char dest[ABOX_PATH_MAX];
	int total = 0;
	wxString leaf = wxFileName(dir).GetFullName().Lower();
	if (is_bem_folder(dir))
	{
		abox_user_path(dest, sizeof(dest), "bbc/b-em");
		int n = copy_tree(dir, wxString::FromUTF8(dest));
		if (n)
			what += "B-em (the BBC Micro emulator)\n";
		return n;
	}
	if (support_bem_only)
		return 0;
	/*BBC ROM files (os12.rom, basic2.rom...) here*/
	{
		wxDir d(dir);
		wxString name;
		int roms = 0;
		for (bool ok = d.IsOpened() && d.GetFirst(&name, "*.rom", wxDIR_FILES); ok; ok = d.GetNext(&name))
			roms += install_bbc_rom(dir + sep + name);
		if (roms)
		{
			what += wxString::Format("BBC Micro ROMs for B-em (%d)\n", roms);
			total += roms;
		}
	}
	if (leaf == "!system")
	{
		abox_user_path(dest, sizeof(dest), "hostfs/!System");
		int n = copy_tree(dir, wxString::FromUTF8(dest));
		if (n)
			what += wxString::Format("!System (%d files)\n", n);
		return n;
	}
	if (leaf == "!fonts")
	{
		wxString names;
		int n = install_fonts(dir, &names);
		if (n)
			what += "Fonts: " + names + "\n";
		return n;
	}
	if (leaf == "!playit")
	{
		abox_user_path(dest, sizeof(dest), "hostfs/!PlayIt");
		int n = copy_tree(dir, wxString::FromUTF8(dest));
		if (n)
			what += "!PlayIt\n";
		return n;
	}
	if (leaf == "!65host")
	{
		int n = install_65host(dir);
		if (n)
			what += "!65Host (Acorn's BBC Micro emulator)\n";
		return n;
	}
	{
		int n = build_playit(dir);
		if (n)
		{
			what += "!PlayIt (made from the PlayIt module and its drivers)\n";
			total += n;
		}
	}
	if (depth <= 0)
		return total;
	wxDir d(dir);
	wxString name;
	for (bool ok = d.IsOpened() && d.GetFirst(&name, wxEmptyString, wxDIR_DIRS); ok; ok = d.GetNext(&name))
		total += install_support_walk(dir + sep + name, depth - 1, what);
	return total;
}

/*A file or folder the player dropped, if it holds RISC OS parts games
  need (a !System, !Boot, !Fonts, !PlayIt, !65Host, B-em, a whole
  HardDisc4, or an archive or floppy image of them): installed, and what
  was installed returned ("" if it held none)*/
wxString AboxInstallSupportFiles(const wxString &path, bool bem_only)
{
	wxString what;
	support_bem_only = bem_only;
	if (wxDirExists(path))
	{
		install_support_walk(path, 4, what);
		return what.Trim();
	}
	if (!wxFileExists(path))
		return what;
	wxString low = path.Lower();
	if (low.EndsWith(".rom") && install_bbc_rom(path))
		return "BBC Micro ROM for B-em: " + wxFileName(path).GetFullName();
	if (abox_archive_kind(path.mb_str()) != ABOX_ARCHIVE_NONE)
	{
		char tmp[ABOX_PATH_MAX], err[128];
		abox_user_path(tmp, sizeof(tmp), "support-unpack");
		wxString t = wxString::FromUTF8(tmp);
		if (wxDirExists(t))
			wxFileName::Rmdir(t, wxPATH_RMDIR_RECURSIVE);
		if (abox_archive_extract(path.mb_str(), tmp, err, sizeof(err)) > 0)
			install_support_walk(t, bem_only ? 0 : 5, what);
		wxFileName::Rmdir(t, wxPATH_RMDIR_RECURSIVE);
	}
	else if (low.EndsWith(".adf") || low.EndsWith(".adl"))
	{
		int n = install_system_folder(path);
		if (n > 0)
			what = wxString::Format("RISC OS parts from %s (%d files)", wxFileName(path).GetFullName(), n);
	}
	return what.Trim();
}

/*What a game needs that isn't installed yet, for the library: a short
  label for its Status column ("Needs RISC OS 2 ROM") and what to do, for
  its details. Empty when it has all it needs. Checked again every few
  seconds, so a game turns back to its tested status (Plays...) as soon as
  the part is added.*/
static wxString needs_rom_words(const char *rom_set)
{
	static const struct { const char *set, *words; } names[] = {
		{ "arthur030", "Arthur 0.30" }, { "arthur120", "Arthur 1.20" }, { "riscos200", "RISC OS 2" },
		{ "riscos201", "RISC OS 2.01" }, { "riscos300", "RISC OS 3.00" }, { "riscos310", "RISC OS 3.10" },
		{ "riscos311", "RISC OS 3.11" }, { "riscos319", "RISC OS 3.19" },
	};
	for (const auto &n : names)
		if (!strcmp(rom_set, n.set))
			return n.words;
	return rom_set;
}

static bool font_present(const char *font)
{
	/*"Sassoon.Primary": user/hostfs/!Fonts/Sassoon/Primary*/
	char rel[ABOX_PATH_MAX], path[ABOX_PATH_MAX];
	snprintf(rel, sizeof(rel), "hostfs/!Fonts/%s", font);
	for (char *c = rel + strlen("hostfs/!Fonts/"); *c; c++)
		if (*c == '.')
			*c = '/';
	abox_user_path(path, sizeof(path), rel);
	return wxDirExists(wxString::FromUTF8(path));
}

/*The BBC Micro's ROMs B-em needs (its standard Model B: OS 1.20, BASIC 2
  and Acorn's DFS 0.90), which aren't free to pass on: the player adds
  them. The others B-em knows go in the same folders by name.*/
static const char *const bbc_os_roms[] = { "os12.rom", "os01.rom", "os51.rom", "usmos.rom", "bpos.rom", "deos.rom",
					   "mos320.rom", "mos320p.rom", "mos323.rom", "mos350.rom", "mos350p.rom", "mos353.rom", NULL };
static const char *const bbc_general_roms[] = { "basic2.rom", "dfs09.rom", "basic1.rom", "basic4.rom", "basic48.rom",
						"dfs226.rom", "adfs130.rom", "adfs210.rom", "integra120.rom", "integra12p.rom",
						"logo1.rom", "logo2.rom", "oddos345.rom", "stladfs21.rom", "stldfs21.rom",
						"usbasic.rom", "usdnfs.rom", "utils.rom", "wddfs153.rom", "wordwiseplus14f.rom", NULL };

static bool bbc_roms_present(void)
{
	static const char *const need[] = { "bbc/b-em/roms/os/os12.rom", "bbc/b-em/roms/general/basic2.rom",
					    "bbc/b-em/roms/general/dfs09.rom", NULL };
	char p[ABOX_PATH_MAX];
	for (int k = 0; need[k]; k++)
	{
		abox_user_path(p, sizeof(p), need[k]);
		if (!abox_file_exists(p))
			return false;
	}
	return true;
}

/*A BBC ROM file (by its name, as B-em and MAME's sets call them): copied
  into B-em's roms folder. Returns 1 if it was one.*/
static int install_bbc_rom(const wxString &file)
{
	wxString name = wxFileName(file).GetFullName().Lower();
	const char *sub = NULL;
	for (int k = 0; bbc_os_roms[k] && !sub; k++)
		if (name == bbc_os_roms[k])
			sub = "bbc/b-em/roms/os";
	for (int k = 0; bbc_general_roms[k] && !sub; k++)
		if (name == bbc_general_roms[k])
			sub = "bbc/b-em/roms/general";
	if (!sub)
		return 0;
	char dir[ABOX_PATH_MAX];
	abox_user_path(dir, sizeof(dir), sub);
	wxString d = wxString::FromUTF8(dir);
	wxFileName::Mkdir(d, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
	return wxCopyFile(file, d + wxFileName::GetPathSeparator() + name, true) ? 1 : 0;
}

static bool bem_present(void)
{
	char path[ABOX_PATH_MAX];
	abox_user_path(path, sizeof(path), "bbc/b-em");
	return is_bem_folder(wxString::FromUTF8(path));
}

static void game_needs_now(int entry, const char *path, wxString *label, wxString *detail)
{
	wxString low = wxString::FromUTF8(path ? path : "").Lower();
	label->clear();
	detail->clear();
	/*BBC Micro discs and tapes*/
	if ((low.EndsWith(".uef") || low.EndsWith(".csw")) && !bem_present())
	{
		*label = "Needs B-em";
		*detail = "Needs B-em, the BBC Micro emulator, for this BBC tape: drop B-em's folder or zip onto the library to add it.";
		return;
	}
	if (bem_present() && !bbc_roms_present() && (low.EndsWith(".uef") || low.EndsWith(".csw") ||
	    ((low.EndsWith(".ssd") || low.EndsWith(".dsd")) && !abox_system_module_present("!65Host"))))
	{
		*label = "Needs BBC ROM";
		*detail = "Needs the BBC Micro's ROMs for B-em: os12.rom (OS 1.20), basic2.rom (BASIC 2) and dfs09.rom (DFS). "
			  "Drop them, or a folder or zip of them, onto the library to add them.";
		return;
	}
	if ((low.EndsWith(".ssd") || low.EndsWith(".dsd")) && !bem_present() && !abox_system_module_present("!65Host"))
	{
		*label = "Needs !65Host";
		*detail = "Needs Acorn's BBC Micro emulator !65Host (RISC OS 3's Applications Disc 2) or B-em: drop either onto the library to add it.";
		return;
	}
	if (low.EndsWith(".uef") || low.EndsWith(".csw") || low.EndsWith(".ssd") || low.EndsWith(".dsd"))
		return; /*a BBC game: the rest is about the Archimedes*/
	if (entry >= 0 && abox_gamedb_cpu(entry)[0])
	{
		/*it plays on the Risc PC (RPCEmu) once that and a Risc PC ROM are
		  there (looked for once every few seconds, as the ROMs are read)*/
		static wxLongLong when;
		static int have = -1;
		wxLongLong now = wxGetLocalTimeMillis();
		if (have < 0 || now - when > 3000)
		{
			char engine[ABOX_PATH_MAX], rom[ABOX_PATH_MAX];
			have = !abox_riscpc_engine_present() ? 0 : abox_riscpc_find(engine, sizeof(engine), rom, sizeof(rom), NULL) == 1 ? 2 : 1;
			when = now;
		}
		if (have == 0)
		{
			*label = "Risc PC only";
			*detail = "Needs a Risc PC: it won't run on the Archimedes machines here.";
		}
		else if (have == 1)
		{
			*label = "Needs ROM";
			*detail = "Needs a Risc PC ROM (RISC OS 3.50 or later): drop it onto the library, or put it in roms/riscpc.";
		}
		return;
	}
	/*the RISC OS ROM its machine uses*/
	if (entry >= 0)
	{
		int why;
		const abox_profile_t *profile = abox_game_profile(NULL, abox_gamedb_machine(entry), 0, &why);
		if (profile)
			for (int r = 0; r < ROM_MAX; r++)
				if (!strcmp(config_get_romset_name(r), profile->rom_set) && !(romset_available_mask & (1 << r)))
				{
					wxString rom = needs_rom_words(profile->rom_set);
					*label = "Needs ROM";
					*detail = "Needs the " + rom + " ROM: drop your ROM file (or a folder or zip of ROMs) onto the library to add it.";
					return;
				}
	}
	/*a CD needs the CD-ROM card's ROM*/
	if (abox_is_cd_image(path ? path : "") && !abox_cd_card(exname, "")[0])
	{
		*label = "Needs CD ROM";
		*detail = "Needs a CD-ROM card's ROM (the AKA32 or Eesox card): drop it onto the library to add it.";
		return;
	}
	if (entry < 0)
		return;
	char mods[16][40];
	int n = abox_gamedb_system_modules(entry, mods, 16);
	wxString sys, apps;
	for (int k = 0; k < n; k++)
		if (!abox_system_module_present(mods[k]))
		{
			wxString *to = mods[k][0] == '!' ? &apps : &sys;
			*to += (to->empty() ? "" : ", ") + wxString::FromUTF8(mods[k]);
		}
	if (!apps.empty())
	{
		*label = "Needs " + apps.BeforeFirst(',');
		*detail = "Needs " + apps + ": drop it (or a !Boot or disc that has it) onto the library to add it.";
		return;
	}
	if (!sys.empty())
	{
		*label = "Needs !System";
		*detail = "Needs these RISC OS modules from a !System: " + sys + ". Drop a !System folder, a !Boot or a zip of them onto the library to add them.";
		return;
	}
	char fonts[8][40];
	n = abox_gamedb_fonts(entry, fonts, 8);
	wxString nf;
	for (int k = 0; k < n; k++)
		if (!font_present(fonts[k]))
			nf += (nf.empty() ? "" : ", ") + wxString::FromUTF8(fonts[k]);
	if (!nf.empty())
	{
		*label = "Needs fonts";
		*detail = "Needs these fonts, which aren't in the ROM: " + nf + ". Drop a !Fonts folder (RISC OS's HardDisc4 has them) onto the library to add them.";
	}
}

bool AboxGameNeeds(int entry, const char *path, wxString *label, wxString *detail)
{
	struct Cached { wxString label, detail; wxLongLong when; };
	static std::map<std::string, Cached> cache;
	std::string key = std::to_string(entry) + "|" + (path ? path : "");
	wxLongLong now = wxGetLocalTimeMillis();
	auto it = cache.find(key);
	if (it == cache.end() || now - it->second.when > 3000)
	{
		Cached c;
		game_needs_now(entry, path, &c.label, &c.detail);
		c.when = now;
		it = cache.insert_or_assign(key, c).first;
	}
	if (label)
		*label = it->second.label;
	if (detail)
		*detail = it->second.detail;
	return !it->second.label.empty();
}

/*Every module in a comma-separated list is in the player's !System*/
static bool all_present(const char *list)
{
	char one[64];
	while (*list)
	{
		size_t n = strcspn(list, ",");
		snprintf(one, sizeof(one), "%.*s", (int)n, list);
		if (one[0] && !abox_system_module_present(one))
			return false;
		list += n;
		while (*list == ',' || *list == ' ')
			list++;
	}
	return true;
}

/*A game that needs modules from the RISC OS System resources, which aren't
  in the player's !System: what's missing, where to get it, and a drop
  target that installs it. Returns false to cancel the launch.*/
static bool system_asked; /*this launch has shown it already*/
static int launch_entry = -1; /*the game database's entry for the game starting*/

static bool CheckSystemResources(int entry, const char *missing_now, bool before, wxWindow *parent)
{
	char missing[512];
	if (before && system_asked)
		return true;
	if (missing_now && missing_now[0])
		snprintf(missing, sizeof(missing), "%s", missing_now);
	else if (abox_system_modules_missing(entry, missing, sizeof(missing)) <= 0)
		return true;
	char dest[ABOX_PATH_MAX];
	abox_user_path(dest, sizeof(dest), "hostfs/!System");
	AboxEnsureGui();
	if (before)
		system_asked = true;
	wxArrayString buttons;
	if (before)
	{
		buttons.Add("Play anyway");
		buttons.Add("Open the folder");
		buttons.Add("Cancel");
	}
	else
	{
		buttons.Add("OK");
		buttons.Add("Open the folder");
	}
	bool playit = !strcasecmp(missing, "!PlayIt");
	/*RISC OS Open's System resources come with the program (system/): a
	  module still missing isn't in them, so pointing there would only send
	  the player round in a circle*/
	bool bundled = wxFileExists(wxString::FromUTF8(abox_program_dir()) + wxFileName::GetPathSeparator() + "system"
				    + wxFileName::GetPathSeparator() + "RISC-OS-Open-System-resources.zip");
	bool bbc = !strcasecmp(missing, "!65Host");
	if (playit || bbc)
		abox_user_path(dest, sizeof(dest), "hostfs"); /*!PlayIt and !65Host go in here, next to !System*/
	wxString text = bbc ? wxString::Format(
		"THIS IS A BBC MICRO GAME, RUN THROUGH ACORN'S BBC MICRO EMULATOR, !65HOST. DRAG YOUR !65HOST FOLDER ONTO THIS BOX TO ADD IT.\n\n"
		"%s"
		"Where to get it: !65Host came with RISC OS 3, on Acorn's Applications Disc 2 (and with RISC OS 2's applications). "
		"You can also drop the folder that holds !65Host, or that Applications disc's .adf image.\n\n"
		"Where it goes (if you'd rather copy it yourself): %s",
		before ? "Without it the game stops with \"!65host cannot be found\".\n\n" : "The game stopped because it couldn't find !65Host.\n\n",
		wxString::FromUTF8(dest)) : playit ? wxString::Format(
		"THIS GAME PLAYS ITS SOUNDS THROUGH !PLAYIT. DRAG YOUR !PLAYIT FOLDER ONTO THIS BOX TO ADD IT.\n\n"
		"%s"
		"Where to get it: !PlayIt is free. It was on most Archimedes hard discs of the time (in !Boot.Resources), "
		"and the current version is on its page at riscos.info (search \"PlayIt riscos.info\"). You can also drop "
		"a !Boot folder or the folder that holds !PlayIt.\n\n"
		"Where it goes (if you'd rather copy it yourself): %s",
		before ? "Without it the game stops with \"File 'Standard' not found\".\n\n" : "The game stopped because it couldn't find !PlayIt's sound driver.\n\n",
		wxString::FromUTF8(dest)) : wxString::Format(
		"THIS GAME NEEDS THE RISC OS SYSTEM RESOURCES (!SYSTEM). DRAG YOUR !SYSTEM FOLDER ONTO THIS BOX TO ADD IT.\n\n"
		"Missing: %s\n\n"
		"%s"
		"%s"
		"%s"
		"Where it goes (if you'd rather copy it yourself): %s",
		wxString::FromUTF8(missing),
		bundled ? "Where to get it: Archimedes' Box already has RISC OS Open's free System resources, but this module "
		          "isn't one of them. Look for it in a !System from a hard disc of the time, or with the program it "
		          "came from (the game's notes in the library may say which). You can also drop a !Boot folder or the "
		          "folder that holds !System.\n\n"
		        : "Where to get it: the !System folder from your Archimedes' hard disc or its Applications discs, or the "
		          "free \"System resources\" download from RISC OS Open (riscosopen.org). You can also drop a !Boot folder "
		          "or the folder that holds !System.\n\n",
		before ? "Without it the game stops with \"File 'System:Modules...' not found\".\n\n" : "The game stopped because it couldn't find this in System:.\n\n",
		wxString::FromUTF8(missing).Lower().Contains("!playit") ? "!PlayIt (the free sound player from riscos.info, also on most hard discs of the time in !Boot.Resources) "
		                                 "can be dropped on this box too.\n\n" : "",
		wxString::FromUTF8(dest));
	bool installed = false;
	for (;;)
	{
		int r = AboxRoMessage(parent, bbc ? "!65Host needed" : playit ? "!PlayIt needed" : "System resources needed", text, buttons,
			[&installed](const wxArrayString &files) {
				for (const wxString &f : files)
					if (install_system_folder(f) > 0)
						installed = true;
				return installed;
			}, "error");
		if (r == -2 || installed)
		{
			char still[512];
			if (missing_now && missing_now[0] ? !all_present(missing_now)
			    : abox_system_modules_missing(entry, still, sizeof(still)) > 0)
			{
				installed = false;
				AboxRoMessage(parent, bbc ? "!65Host needed" : playit ? "!PlayIt needed" : "System resources needed",
					      bbc ? "THAT ISN'T !65HOST. DROP THE !65HOST FOLDER ITSELF, OR THE DISC IT'S ON.\n\n"
					            "What you dropped was copied in, but !65Host is still missing."
					      : playit ? "THAT ISN'T !PLAYIT. DROP THE !PLAYIT FOLDER ITSELF (WITH ITS !BOOT FILE INSIDE).\n\n"
					               "What you dropped was copied in, but !PlayIt is still missing."
					             : (bundled ? "THAT !SYSTEM DOESN'T HAVE WHAT THIS GAME NEEDS. TRY ANOTHER, SUCH AS ONE FROM A HARD DISC OF THE TIME.\n\n"
					                         "What you dropped was copied in, but the module is still missing."
					                       : "THAT !SYSTEM DOESN'T HAVE WHAT THIS GAME NEEDS. TRY A NEWER ONE (RISC OS OPEN'S SYSTEM RESOURCES).\n\n"
					                         "What you dropped was copied in, but the module is still missing."), wxArrayString(1, &buttons[0]), nullptr, "error");
				continue;
			}
			AboxRoMessage(parent, bbc ? "!65Host added" : playit ? "!PlayIt added" : "System resources added",
				      bbc ? "!65Host is installed. BBC Micro games will find it from now on." : playit ? "!PlayIt is installed. Games will find it from now on." : "!System is installed. The game will find it from now on.",
				      wxArrayString(1, &buttons[0]), nullptr, "info");
			return true;
		}
		if (r == 1)
		{
			wxFileName::Mkdir(wxString::FromUTF8(dest), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
			wxLaunchDefaultApplication(wxString::FromUTF8(dest));
			continue;
		}
		return before ? r == 0 : true;
	}
}

/*Fonts a game uses that aren't in the ROM (Sassoon): a box saying which,
  with a drop target that installs a !Fonts. Returns false to cancel.*/
static bool CheckFonts(int entry, wxWindow *parent)
{
	char fonts[8][40];
	int n = entry >= 0 ? abox_gamedb_fonts(entry, fonts, 8) : 0;
	wxString missing;
	for (int k = 0; k < n; k++)
		if (!font_present(fonts[k]))
			missing += (missing.empty() ? "" : ", ") + wxString::FromUTF8(fonts[k]);
	if (missing.empty())
		return true;
	char dest[ABOX_PATH_MAX];
	abox_user_path(dest, sizeof(dest), "hostfs/!Fonts");
	AboxEnsureGui();
	wxArrayString buttons;
	buttons.Add("Play anyway");
	buttons.Add("Open the folder");
	buttons.Add("Cancel");
	wxString text = wxString::Format(
		"THIS GAME USES FONTS THAT AREN'T IN THE ROM. DRAG A !FONTS FOLDER ONTO THIS BOX TO ADD THEM.\n\n"
		"Missing: %s\n\n"
		"Where to get them: the !Fonts folder from a RISC OS hard disc of the time, or RISC OS Open's HardDisc4. "
		"You can also drop a !Boot folder or a zip that holds !Fonts.\n\n"
		"Without them the game stops with \"... font not found\".\n\n"
		"Where they go (if you'd rather copy them yourself): %s",
		missing, wxString::FromUTF8(dest));
	for (;;)
	{
		bool installed = false;
		int r = AboxRoMessage(parent, "Fonts needed", text, buttons,
			[&installed](const wxArrayString &files) {
				for (const wxString &f : files)
					if (!AboxInstallSupportFiles(f, false).empty())
						installed = true;
				return installed;
			}, "error");
		if (r == -2 || installed)
		{
			bool all = true;
			for (int k = 0; k < n; k++)
				if (!font_present(fonts[k]))
					all = false;
			if (!all)
			{
				AboxRoMessage(parent, "Fonts needed",
					      "THOSE AREN'T THE FONTS THIS GAME NEEDS. DROP A !FONTS FOLDER THAT HAS THEM.\n\n"
					      "What you dropped was copied in, but the fonts are still missing.",
					      wxArrayString(1, &buttons[0]), nullptr, "error");
				continue;
			}
			AboxRoMessage(parent, "Fonts added", "The fonts are installed. Games will find them from now on.",
				      wxArrayString(1, &buttons[0]), nullptr, "info");
			return true;
		}
		if (r == 1)
		{
			wxFileName::Mkdir(wxString::FromUTF8(dest), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
			wxLaunchDefaultApplication(wxString::FromUTF8(dest));
			continue;
		}
		return r == 0;
	}
}

void AboxSystemModuleMissing(wxWindow *parent)
{
	if (abox_missing_module[0] && !all_present(abox_missing_module))
		CheckSystemResources(-1, abox_missing_module, false, parent);
	abox_missing_module[0] = 0;
}

static wxString RomFolder(const abox_profile_t *profile)
{
	wxChar sep = wxFileName::GetPathSeparator();
	return wxString(exname) + "roms" + sep + wxString(profile->rom_set);
}

static int RomSetIndex(const char *name)
{
	for (int c = 0; c < ROM_MAX; c++)
		if (!strcmp(config_get_romset_name(c), name))
			return c;
	return -1;
}

static wxString pending_rom_report;

wxString AboxRefreshRoms()
{
	char report[4096];

	abox_rom_import_folder(exname, report, sizeof(report));
	romset_available_mask = 0;
	rom_establish_availability();
	wxString r = wxString(report).Trim();
	if (!r.empty())
		pending_rom_report = r;
	return r;
}

wxString AboxTakeRomReport()
{
	wxString r = pending_rom_report;
	pending_rom_report.clear();
	return r;
}

wxString AboxImportRomFiles(const wxArrayString &paths, int *installed)
{
	char report[4096];
	std::vector<wxCharBuffer> bufs;
	std::vector<const char *> ptrs;

	wxString cards;
	int card_n = 0;

	/*CD-ROM card ROMs go to their card's folder; the rest are RISC OS ROMs*/
	for (size_t c = 0; c < paths.size(); c++)
	{
		char card_report[512];
		int r = abox_card_rom_import(exname, paths[c].mb_str(), card_report, sizeof(card_report));
		if (r)
		{
			cards += wxString::FromUTF8(card_report) + "\n";
			card_n += r > 0;
			continue;
		}
		bufs.push_back(paths[c].mb_str());
	}
	for (size_t c = 0; c < bufs.size(); c++)
		ptrs.push_back(bufs[c].data());
	report[0] = 0;
	int n = ptrs.empty() ? 0 : abox_rom_import_files(exname, ptrs.data(), (int)ptrs.size(), report, sizeof(report));
	if (installed)
		*installed = n + card_n;
	romset_available_mask = 0;
	rom_establish_availability();
	return (cards + wxString(report)).Trim();
}

/*ROMs in a games folder just added: RISC OS ROMs not installed yet, and a
  CD-ROM card ROM when no working one is, are installed (recognised by
  their contents, whatever they're called). Returns what happened, for a
  message, or "" if nothing was found to add.*/
int AboxInstallSystemPack(const wxString &path)
{
	return install_system_folder(path);
}

/*The RISC OS System resources that come with the program (RISC OS Open's
  "System resources" archive, Apache 2.0, in system/ beside the program):
  merged into user/hostfs/!System once, and again only when a newer archive
  comes with an update, so games that need ABCLib, CLib, the Toolbox and
  other newer modules just work. A !System the player adds later still wins
  for anything it has that's newer, as it's merged over this one.*/
void AboxInstallBundledSystem(void)
{
	/*Every .zip in the program's system folder, merged into the same
	  !System: RISC OS Open's System resources and Archimedes' Box's own
	  modules (Archimedes-Box-System-modules.zip, MemAlloc). Installed again
	  only when the set of zips changes.*/
	wxChar sep = wxFileName::GetPathSeparator();
	wxString dir = wxString::FromUTF8(abox_program_dir()) + sep + "system";
	if (!wxDirExists(dir))
		return;
	wxArrayString packs;
	wxDir::GetAllFiles(dir, &packs, "*.zip", wxDIR_FILES);
	if (packs.IsEmpty())
		return;
	packs.Sort();
	wxString stamp;
	for (const wxString &pack : packs)
		stamp += wxString::Format("%s %lld\n", wxFileName(pack).GetFullName(),
					  (long long)wxFileName(pack).GetSize().GetValue());
	stamp.Trim();
	char marker[ABOX_PATH_MAX];
	abox_user_path(marker, sizeof(marker), "system-bundled.txt");
	wxString had;
	if (wxFileExists(wxString::FromUTF8(marker)))
	{
		wxLogNull quiet;
		wxFFile mf(wxString::FromUTF8(marker), "r");
		if (mf.IsOpened())
			mf.ReadAll(&had);
	}
	had.Trim();
	if (had == stamp)
		return;
	int all = 0;
	for (const wxString &pack : packs)
	{
		int n = install_system_folder(pack);
		rpclog("Archimedes' Box: RISC OS System resources from the program folder (%s): %d files\n",
		       (const char *)wxFileName(pack).GetFullName().utf8_str(), n);
		if (n > 0)
			all += n;
	}
	if (all > 0)
	{
		wxFFile mf(wxString::FromUTF8(marker), "w");
		if (mf.IsOpened())
			mf.Write(stamp);
	}
}

wxString AboxImportRomsFromFolder(const wxString &folder)
{
	static abox_found_rom_t found[64];
	int n = abox_rom_find_in_folder(folder.utf8_str(), found, 64);
	wxString done, problems;
	std::vector<std::string> sets_done;
	bool card_done = abox_cd_card(exname, "")[0] != 0;

	for (int k = 0; k < n; k++)
	{
		wxArrayString one;
		one.Add(wxString::FromUTF8(found[k].path));
		if (!strcmp(found[k].set, "cd-card"))
		{
			if (card_done)
				continue;
			int installed = 0;
			wxString r = AboxImportRomFiles(one, &installed);
			if (installed)
			{
				card_done = true;
				done += r + "\n";
			}
			else
				problems += r + "\n";
			continue;
		}
		int set = RomSetIndex(found[k].set);
		if (set < 0 || (romset_available_mask & (1 << set)) ||
		    std::find(sets_done.begin(), sets_done.end(), std::string(found[k].set)) != sets_done.end())
			continue;
		int installed = 0;
		wxString r = AboxImportRomFiles(one, &installed);
		if (installed)
		{
			sets_done.push_back(found[k].set);
			done += r + "\n";
		}
	}
	/*a bad CD ROM only matters if no good one turned up*/
	if (!card_done && !problems.empty())
		done += problems;
	return done.Trim();
}

bool AboxRomsInstalled(const abox_profile_t *profile)
{
	if (!profile)
		return false;
	int set = RomSetIndex(profile->rom_set);
	return set >= 0 && (romset_available_mask & (1 << set));
}

void AboxOpenRomFolder(const abox_profile_t *profile)
{
	if (!profile)
		profile = abox_profile_default();
	wxString folder = RomFolder(profile);
	if (!wxDirExists(folder))
		wxFileName::Mkdir(folder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
	wxLaunchDefaultApplication(folder);
}

/*Called from the in-game menu: swap the disc in drive 0, as a player would*/
static void insert_disc(const char *path)
{
	static char name[ABOX_PATH_MAX];
	if (abox_is_save_disc(path) && !abox_file_exists(path) && abox_make_blank_disc(path))
	{
		abox_toast("Couldn't make the save disc: check the user folder isn't read-only");
		return;
	}
	snprintf(name, sizeof(name), "%s", path);
	arc_disc_change(0, name);
}

bool AboxGetGameMachine(const wxString &game_path, AboxGameMachine *out)
{
	abox_disc_info_t info;
	abox_match_t how = ABOX_MATCH_NONE;
	abox_controls_t c;
	char file_id[ABOX_GAME_ID_MAX];
	int entry = -1, port = 0;
	wxFileName file(game_path);

	memset(out, 0, sizeof(*out));
	memset(&info, 0, sizeof(info));
	if (abox_disc_fingerprint(game_path.mb_str(), &info) == 0)
		entry = abox_gamedb_identify(&info, &how);
	abox_layout_key(entry, file.GetName().utf8_str(), out->key, sizeof(out->key));
	if (abox_game_id(game_path.mb_str(), file_id, sizeof(file_id)))
		file_id[0] = 0;
	if (abox_controls_load_game(&c, out->key, file_id) && c.mode == ABOX_CTRL_A3010)
		port = 1;
	if (entry >= 0)
	{
		abox_controls_load(&c, NULL);
		if (abox_gamedb_controls(entry, &c) == 0 && c.mode == ABOX_CTRL_A3010)
			port = 1;
	}
	abox_game_setting_get(out->key, "machine", out->choice, sizeof(out->choice));
	abox_game_setting_get(out->key, "card", out->card, sizeof(out->card));
	snprintf(out->db_card, sizeof(out->db_card), "%s", entry >= 0 ? abox_gamedb_card(entry) : "");
	out->automatic = abox_game_profile(NULL, entry >= 0 ? abox_gamedb_machine(entry) : "", port, &out->why);
	return true;
}

/*The game last started, for starting it again on a bigger machine*/
static wxString relaunch_path;
static abox_launch_mode_t relaunch_mode;

bool AboxRelaunchBigger(wxWindow *parent)
{
	const abox_profile_t *p = abox_profile_find(abox_machine_retry);
	if (!p || relaunch_path.empty())
		return false;
	return AboxPrepareLaunch(relaunch_path, p, relaunch_mode, parent);
}

/*B-em, the BBC Micro emulator (github.com/stardot/b-em), if the player has
  added it: its folder as it unzips (b-em.exe with its roms, discs and
  DLLs) in user/bbc/b-em. BBC Micro discs and tapes then play in it, with
  the BBC's own hardware emulated, instead of through !65Host.*/
static wxString find_bem()
{
	char p[ABOX_PATH_MAX];
#ifdef _WIN32
	abox_user_path(p, sizeof(p), "bbc/b-em/b-em.exe");
#else
	abox_user_path(p, sizeof(p), "bbc/b-em/b-em");
#endif
	return abox_file_exists(p) ? wxString::FromUTF8(p) : wxString();
}

bool AboxPrepareLaunch(const wxString &game_path_in, const abox_profile_t *profile,
		       abox_launch_mode_t mode, wxWindow *parent)
{
	relaunch_path = game_path_in;
	system_asked = false;
	launch_entry = -1;
	relaunch_mode = mode;
	abox_machine_retry[0] = 0;
	abox_machine_retry_allowed = profile == NULL; /*set again once the machine is chosen*/
	char err[1024], save_path[ABOX_PATH_MAX], cfg_path[ABOX_PATH_MAX];
	wxFileName game_file(game_path_in);
	game_file.MakeAbsolute();
	wxString game_path = game_file.GetFullPath();
	/*a CD dump's .bin started on its own (a front end listing the .bin, or
	  a .bin dropped on the program): its .cue beside it says how to read
	  it, so the .cue is played*/
	if (game_file.GetExt().Lower() == "bin")
	{
		static const char *const exts[] = { "cue", "CUE", "Cue" };
		for (const char *e : exts)
		{
			wxFileName cue(game_file);
			cue.SetExt(e);
			if (cue.FileExists())
			{
				game_path = cue.GetFullPath();
				game_file = cue;
				break;
			}
		}
	}

	/*the test scripts' virtual controller (ABOX_TEST_PAD) also plays
	  games started straight from the command line*/
	if (getenv("ABOX_TEST_PAD"))
		AboxPadNav::Start();

	if (!abox_file_exists(game_path.mb_str()))
	{
		AboxShowError("Can't find the game file:\n" + game_path, parent);
		return false;
	}
	/*A BBC Micro disc or tape with B-em added: played in B-em (its own
	  window, full screen, booting the disc as SHIFT-BREAK did). Without
	  it, discs go to !65Host (abox_prepare_save_disc) and tapes can't play.*/
	{
		wxString ext = game_file.GetExt().Lower();
		bool disc = ext == "ssd" || ext == "dsd", tape = ext == "uef" || ext == "csw";
		if (disc || tape)
		{
			wxString bem = find_bem();
			if (!bem.empty() && !getenv("ABOX_BBC_65HOST"))
			{
				wxExecuteEnv env;
				env.cwd = wxFileName(bem).GetPath();
				wxString cmd = "\"" + bem + "\" " + (disc ? "-disc \"" + game_path + "\" -autoboot" : "-tape \"" + game_path + "\"") + " -fullscreen";
				rpclog("Archimedes' Box: BBC Micro game, playing it in B-em: %s\n", (const char *)cmd.mb_str());
				wxExecute(cmd, wxEXEC_SYNC, NULL, &env);
				return false;
			}
			if (tape)
			{
				char where[ABOX_PATH_MAX];
				abox_user_path(where, sizeof(where), "bbc/b-em");
				AboxShowError("THIS IS A BBC MICRO TAPE, WHICH NEEDS B-EM, THE BBC MICRO EMULATOR. ADD IT TO PLAY BBC TAPES.\n\n"
					      "Where to get it: github.com/stardot/b-em (Releases). Unzip its folder so that b-em.exe ends up in:\n" +
					      wxString::FromUTF8(where), parent);
				return false;
			}
		}
	}
	/*A playlist (.m3u) from a front end: its first disc starts the game and
	  the others, in the playlist's order, are the discs to swap to*/
	static char playlist[ABOX_MAX_DISCS][ABOX_PATH_MAX];
	int playlist_n = 0;
	if (abox_is_playlist(game_path.mb_str()))
	{
		playlist_n = abox_read_playlist(game_path.mb_str(), playlist, ABOX_MAX_DISCS);
		if (playlist_n < 1)
		{
			AboxShowError("None of the discs listed in this playlist can be found:\n" + game_path, parent);
			return false;
		}
		game_path = wxString::FromUTF8(playlist[0]);
		game_file = wxFileName(game_path);
	}
	/*A disc holding only a Spark or ArcFS archive (freeware passed on that
	  way): played like any application archive, unpacked to the hard disc*/
	{
		char inner[ABOX_PATH_MAX];
		if (abox_disc_archive(game_path.mb_str(), inner, sizeof(inner)) == 0)
		{
			rpclog("Archimedes' Box: the disc holds only an archive, %s\n", inner);
			game_path = wxString(inner);
		}
	}
	/*Started from a later disc of a set (a front end that lists every disc,
	  or a file dropped on the program): games start from disc 1, and say
	  so if you don't ("Please run Ixion from disc 1"). The others stay in
	  the in-game menu to swap to.*/
	if (!abox_is_cd_image(game_path.mb_str()) && !playlist_n)
	{
		static char first[ABOX_MAX_DISCS][ABOX_PATH_MAX];
		int cur = 0, n = abox_disc_set(game_path.mb_str(), first, ABOX_MAX_DISCS, &cur);
		if (n < 2)
			n = abox_gamedb_disc_set(game_path.mb_str(), first, ABOX_MAX_DISCS, &cur);
		if (n > 1 && cur > 0 && abox_file_exists(first[0]))
		{
			rpclog("Archimedes' Box: starting from the set's first disc, %s\n", first[0]);
			game_path = wxString::FromUTF8(first[0]);
		}
	}
	/*A CD-ROM needs a CD-ROM card (its ROM holds the CD filing system)*/
	const bool cd_image = abox_is_cd_image(game_path.mb_str()) ||
			      (abox_is_zip_file(game_path.mb_str()) && abox_zip_game_is_cd(game_path.mb_str()));
	/*(asked once the game is known: a Risc PC game plays its CD on the
	  Risc PC's own drive)*/
	const bool cd_card_missing = cd_image && !abox_cd_card(exname, "")[0];
	/*Run the game from its protected copy in user/saves so the original
	  file is never modified and saves can be backed up. A CD-ROM can't be
	  written to, so it's played from where it is.*/
	if (cd_image && !abox_is_zip_file(game_path.mb_str()))
		snprintf(save_path, sizeof(save_path), "%s", (const char *)game_path.mb_str());
	else if (abox_prepare_save_disc(game_path.mb_str(), save_path, sizeof(save_path), err, sizeof(err)))
	{
		AboxShowError(wxString(err), parent);
		return false;
	}

	/*Multi-disc games: the other discs (same name, another disc number)
	  get their own protected copies, ready to swap in from the menu*/
	const bool app_archive = abox_archive_is_app_game(game_path.mb_str()) != 0;
	abox_discs.game_count = 0;
	memset(abox_discs.found, 0, sizeof(abox_discs.found));
	{
		/*the folder it came from, for "Find manually..." in the disc menu*/
		wxString dir = wxFileName(game_path).GetPath();
		snprintf(abox_discs.source_dir, sizeof(abox_discs.source_dir), "%s", (const char *)dir.mb_str());
	}
	if (cd_image)
	{
		/*The CD stays in the CD-ROM drive; the floppy drive starts empty,
		  with a blank save disc ready to put in from the menu*/
		char dir[ABOX_PATH_MAX], id[ABOX_GAME_ID_MAX], rel[ABOX_GAME_ID_MAX + 8];
		if (abox_game_id(game_path.mb_str(), id, sizeof(id)))
			snprintf(id, sizeof(id), "cd");
		snprintf(rel, sizeof(rel), "saves/%s", id);
		abox_user_path(dir, sizeof(dir), rel);
		abox_mkdir_p(dir);
		abox_discs.count = 1;
		abox_discs.current = 0;
		snprintf(abox_discs.path[0], ABOX_PATH_MAX, "%s%c%s", dir, ABOX_SEP, ABOX_SAVE_DISC_NAME);
		abox_insert_disc_hook = insert_disc;
	}
	else if (app_archive)
	{
		/*Played from HostFS: the only disc is the game's save disc*/
		abox_discs.count = 1;
		abox_discs.current = 0;
		snprintf(abox_discs.path[0], ABOX_PATH_MAX, "%s", save_path);
		abox_insert_disc_hook = insert_disc;
	}
	else
	{
		static char set[ABOX_MAX_DISCS][ABOX_PATH_MAX];
		int n, c;
		if (playlist_n > 1)
		{
			/*the playlist's discs, starting from its first*/
			for (n = 0; n < playlist_n; n++)
				snprintf(set[n], ABOX_PATH_MAX, "%s", playlist[n]);
			abox_discs.current = 0;
		}
		else
		{
			n = abox_disc_set(game_path.mb_str(), set, ABOX_MAX_DISCS, &abox_discs.current);
			/*discs named some other way: the database knows them by checksum*/
			if (n < 2)
				n = abox_gamedb_disc_set(game_path.mb_str(), set, ABOX_MAX_DISCS, &abox_discs.current);
		}
		abox_discs.count = 0;
		for (c = 0; c < n; c++)
		{
			char copy[ABOX_PATH_MAX], e2[256];
			if (c == abox_discs.current)
				snprintf(copy, sizeof(copy), "%s", save_path);
			else if (abox_prepare_save_disc(set[c], copy, sizeof(copy), e2, sizeof(e2)))
				continue;
			if (c == abox_discs.current)
				abox_discs.current = abox_discs.count;
			snprintf(abox_discs.path[abox_discs.count++], ABOX_PATH_MAX, "%s", copy);
		}
		if (abox_discs.count < 1)
		{
			abox_discs.count = 1;
			abox_discs.current = 0;
			snprintf(abox_discs.path[0], ABOX_PATH_MAX, "%s", save_path);
		}
		/*Add-on discs (extra tracks, missions...) found beside the game go
		  after its own discs, to put in when the game asks for them*/
		abox_discs.game_count = abox_discs.count;
		memset(abox_discs.addon_name, 0, sizeof(abox_discs.addon_name));
		{
			abox_disc_info_t gi;
			int ge = -1;
			memset(&gi, 0, sizeof(gi));
			if (abox_disc_fingerprint(game_path.mb_str(), &gi) == 0)
				ge = abox_gamedb_identify(&gi, NULL);
			static char addons[4][ABOX_PATH_MAX];
			int na = ge >= 0 ? abox_gamedb_addon_discs(ge, game_path.mb_str(), addons, 4) : 0;
			for (int a = 0; a < na && abox_discs.count < ABOX_MAX_DISCS; a++)
			{
				char copy[ABOX_PATH_MAX], e2[256];
				abox_disc_info_t ai;
				abox_dump_info_t ad;
				if (abox_prepare_save_disc(addons[a], copy, sizeof(copy), e2, sizeof(e2)))
					continue;
				memset(&ai, 0, sizeof(ai));
				int ae = abox_disc_fingerprint(addons[a], &ai) == 0 ? abox_gamedb_dump_info(-1, ai.sha1, &ad) : -1;
				const char *t = ae >= 0 ? abox_gamedb_title(ae) : "";
				const char *g = abox_gamedb_title(ge);
				/*"Stunt Racer 2000: Extra Tracks" -> "Extra Tracks"*/
				if (!strncmp(t, g, strlen(g)))
					t += strlen(g);
				while (*t == ':' || *t == ' ' || *t == '-')
					t++;
				snprintf(abox_discs.addon_name[abox_discs.count], sizeof(abox_discs.addon_name[0]), "%s", t);
				snprintf(abox_discs.path[abox_discs.count++], ABOX_PATH_MAX, "%s", copy);
				rpclog("Archimedes' Box: add-on disc %s in the disc menu (%s)\n", t, addons[a]);
			}
		}
		/*...and a blank save disc, made the first time it's put in*/
		{
			char dir[ABOX_PATH_MAX];
			const char *sep = strrchr(save_path, ABOX_SEP);
			snprintf(dir, sizeof(dir), "%.*s", sep ? (int)(sep - save_path) : 0, save_path);
			snprintf(abox_discs.path[abox_discs.count++], ABOX_PATH_MAX, "%s%c%s", dir, ABOX_SEP, ABOX_SAVE_DISC_NAME);
		}
		abox_insert_disc_hook = insert_disc;
	}

	/*The game's controller layout. In order: the player's own layout for
	  this game (shared by every copy and disc of it), the game database's,
	  then the standard one. All available ones can be switched between in
	  the in-game menu.*/
	{
		abox_disc_info_t info;
		abox_match_t how = ABOX_MATCH_NONE;
		char file_id[ABOX_GAME_ID_MAX];
		int entry = -1;
		abox_layout_choice_t *ch = &abox_layout_choice;

		memset(ch, 0, sizeof(*ch));
		memset(&info, 0, sizeof(info));
		if (abox_game_id(game_path.mb_str(), file_id, sizeof(file_id)))
			file_id[0] = 0;
		abox_boot_run_override[0] = 0;
		abox_boot_commands[0] = 0;
		if (abox_disc_fingerprint(game_path.mb_str(), &info) == 0)
			entry = abox_gamedb_identify(&info, &how);
			launch_entry = entry;
		/*a BBC Micro game played through !65Host is framed by the BBC Micro
		  bezel (with bezels on), as Risc PC games are by the Risc PC's*/
		{
			wxString ext = game_file.GetExt().Lower();
			bool bbc = ext == "ssd" || ext == "dsd";
			char mods[16][40];
			int n = entry >= 0 ? abox_gamedb_system_modules(entry, mods, 16) : 0;
			for (int k = 0; k < n; k++)
				bbc = bbc || !strcasecmp(mods[k], "!65Host");
			abox_bezel_for_game[0] = 0;
			if (bbc)
			{
				char bz[ABOX_PATH_MAX];
				abox_bezel_folder(bz, sizeof(bz));
				if (wxFileExists(wxString::FromUTF8(bz) + wxFileName::GetPathSeparator() + "BBC Micro.png"))
					snprintf(abox_bezel_for_game, sizeof(abox_bezel_for_game), "BBC Micro.png");
			}
		}
		abox_layout_key(entry, game_file.GetName().utf8_str(), abox_current_game_id, sizeof(abox_current_game_id));

		ch->have[ABOX_LAYOUT_OWN] = abox_controls_load_game(&ch->layout[ABOX_LAYOUT_OWN], abox_current_game_id, file_id);
		abox_controls_load(&ch->layout[ABOX_LAYOUT_STANDARD], NULL);
		ch->have[ABOX_LAYOUT_STANDARD] = 1;
		abox_controls_preset(&ch->layout[ABOX_LAYOUT_POINTCLICK], ABOX_LAYOUT_POINTCLICK);
		abox_controls_preset(&ch->layout[ABOX_LAYOUT_STEERING], ABOX_LAYOUT_STEERING);
		ch->have[ABOX_LAYOUT_POINTCLICK] = ch->have[ABOX_LAYOUT_STEERING] = 1;
		if (entry >= 0)
		{
			ch->layout[ABOX_LAYOUT_DATABASE] = ch->layout[ABOX_LAYOUT_STANDARD];
			ch->have[ABOX_LAYOUT_DATABASE] = abox_gamedb_controls(entry, &ch->layout[ABOX_LAYOUT_DATABASE]) == 0;
		}
		{
			/*the library picture: named by the title the library shows*/
			char name[128], title[128];
			abox_display_name(game_path.mb_str(), name, sizeof(name)); /*as the library names it*/
			abox_game_title(name, title, sizeof(title));
			/*the library lists a game the database knows by the database's
			  name, so its picture goes by that name too*/
			if (entry >= 0)
				snprintf(title, sizeof(title), "%s", abox_gamedb_title(entry));
			abox_picture_file(title, abox_picture_path, sizeof(abox_picture_path));
			abox_picture_request = 0;
			{
				FILE *pf = fopen(abox_picture_path, "rb");
				abox_picture_auto = pf == NULL; /*only for games without one*/
				if (pf)
					fclose(pf);
			}
		}
		/*About this copy (the in-game menu): what the lists say about it*/
		{
			abox_dump_info_t d;
			int n = 0;
			memset(abox_copy_about, 0, sizeof(abox_copy_about));
			if (entry >= 0)
				snprintf(abox_copy_about[n++], sizeof(abox_copy_about[0]), "%.70s", abox_gamedb_title(entry));
			if (entry >= 0 && info.sha1[0] && abox_gamedb_dump_info(entry, info.sha1, &d) >= 0)
			{
				char lists[64];
				static const char *const names[] = { "TOSEC", "No-Intro", "MAME", "Redump" };
				abox_dump_lists_text(d.lists, lists, sizeof(lists));
				snprintf(abox_copy_about[n++], sizeof(abox_copy_about[0]), "This copy: %s%s%s", abox_dump_verdict(&d, 0),
					 strcmp(abox_dump_verdict(&d, 0), "Bad dump") ? " dump" : "",
					 d.disc > 0 ? (d.disc == 1 ? ", disc 1" : ", a later disc") : "");
				snprintf(abox_copy_about[n++], sizeof(abox_copy_about[0]), "%s%s", lists[0] ? "In: " : "In no published list",
					 lists);
				for (int k = 0; k < 4 && n < ABOX_COPY_LINES; k++)
				{
					const char *as = abox_gamedb_dump_listed_as(entry, info.sha1, names[k]);
					if (as[0])
						snprintf(abox_copy_about[n++], sizeof(abox_copy_about[0]), "%s: %.58s", names[k], as);
				}
			}
			else if (entry >= 0)
				snprintf(abox_copy_about[n++], sizeof(abox_copy_about[0]), "This copy's checksum is in no published list");
			else
				snprintf(abox_copy_about[n++], sizeof(abox_copy_about[0]), "Not in the game database");
			if (n < ABOX_COPY_LINES && info.sha1[0])
				snprintf(abox_copy_about[n++], sizeof(abox_copy_about[0]), "SHA-1 %.40s", info.sha1);
		}
		if (entry < 0 || abox_gamedb_player2(entry, &abox_player2))
			memset(&abox_player2, 0, sizeof(abox_player2));
		ch->current = ch->have[ABOX_LAYOUT_OWN] ? ABOX_LAYOUT_OWN
			    : ch->have[ABOX_LAYOUT_DATABASE] ? ABOX_LAYOUT_DATABASE : ABOX_LAYOUT_STANDARD;
		abox_controls = ch->layout[ch->current];

		/*Fast loading: this game's own choice, else the database's
		  suggestion, else the library default*/
		{
			int fm = abox_game_fast_load_get(abox_current_game_id);
			if (fm == ABOX_FAST_DEFAULT && entry >= 0)
				fm = abox_fast_mode_from_name(abox_gamedb_fast_load(entry));
			if (fm == ABOX_FAST_DEFAULT)
				fm = abox_settings.fast_load ? ABOX_FAST_ALWAYS : ABOX_FAST_STARTUP;
			/*--fast-load / --no-fast-load on the command line win for this run*/
			if (abox_cli_fast_load >= 0)
				fm = abox_cli_fast_load ? ABOX_FAST_ALWAYS : ABOX_FAST_OFF;
			abox_game_fast_mode = fm;
			abox_fast_load = fm == ABOX_FAST_ALWAYS;
		}
		/*The machine: given on the command line, else this game's own
		  choice, the database's, the A3010 for its joystick port, or the
		  standard one*/
		if (!profile)
		{
			char choice[32];
			int why, uses_port = 0, c;
			for (c = 0; c < ABOX_LAYOUT_COUNT; c++)
				if (ch->have[c] && ch->layout[c].mode == ABOX_CTRL_A3010 && (c == ch->current || c == ABOX_LAYOUT_DATABASE || c == ABOX_LAYOUT_OWN))
					uses_port = 1;
			abox_game_setting_get(abox_current_game_id, "machine", choice, sizeof(choice));
			profile = abox_game_profile(choice, entry >= 0 ? abox_gamedb_machine(entry) : "", uses_port, &why);
			/*A CD-ROM needs a CD-ROM card in a full-size expansion slot,
			  which the A3010 doesn't have (only a mini-podule slot). The
			  A5000 has four and RISC OS 3, which the AKA32 card's CDFS
			  needs, so a CD plays on it unless the player chose a machine*/
			if (cd_image && why != ABOX_MACHINE_WHY_PLAYER && !strcmp(profile->machine, "a3010") && abox_profile_find("a5000"))
			{
				profile = abox_profile_find("a5000");
				why = ABOX_MACHINE_WHY_STANDARD;
			}
			abox_machine_retry_allowed = why != ABOX_MACHINE_WHY_PLAYER;
			rpclog("Archimedes' Box: machine %s (%s)\n", profile->id,
			       why == ABOX_MACHINE_WHY_PLAYER ? "chosen for this game" : why == ABOX_MACHINE_WHY_DATABASE ? "game database"
			       : why == ABOX_MACHINE_WHY_JOYSTICK ? "joystick port" : "standard");
		}
		snprintf(abox_machine_running, sizeof(abox_machine_running), "%s", profile->id);
		abox_machine_running_kb = profile->mem_size_kb;
		abox_machine_running_ro3 = !strcmp(profile->rom_set, "riscos311");
		abox_gamedb_set_boot_disc(info.sha1);
		if (entry >= 0 && abox_gamedb_boot_run(entry)[0])
			snprintf(abox_boot_run_override, sizeof(abox_boot_run_override), "%s", abox_gamedb_boot_run(entry));
		/*A disc whose catalogue can't be read before it starts (.jfd, .hfe...):
		  run the game's own program rather than the first one on the disc,
		  which may be a helper (Cycloids' key changer !CycKeys)*/
		else if (entry >= 0 && abox_gamedb_disc_app(entry)[0] && info.name_count <= 0)
			snprintf(abox_boot_run_override, sizeof(abox_boot_run_override), "%s", abox_gamedb_disc_app(entry));
		if (entry >= 0)
			abox_gamedb_boot_commands(entry, abox_boot_commands, sizeof(abox_boot_commands));
		abox_boot_load_modules[0] = 0;
		abox_boot_wimp_mode = entry >= 0 ? abox_gamedb_screen_mode(entry) : -1;
		abox_boot_multisync = entry >= 0 && (!strcmp(abox_gamedb_monitor(entry), "vga") || !strcmp(abox_gamedb_monitor(entry), "multisync"));
		if (entry >= 0)
			abox_gamedb_load_modules(entry, abox_boot_load_modules, sizeof(abox_boot_load_modules));
		abox_no_icon_click = entry >= 0 && !abox_gamedb_click_icon(entry);
		abox_jfd_startup = entry >= 0 && abox_gamedb_jfd_startup(entry);
		/*Started by a front end: magazine discs and collections open on the
		  desktop with the disc's window, as Play does in the library*/
		if (mode == ABOX_LAUNCH_DIRECT && !abox_launch_choice[0] && entry >= 0 &&
		    (!strcmp(abox_gamedb_category(entry), "magazine") || !strcmp(abox_gamedb_category(entry), "collection")))
			snprintf(abox_launch_choice, sizeof(abox_launch_choice), "*disc");
		if (!strcmp(abox_launch_choice, "*disc"))
			abox_no_icon_click = 1; /*the disc is opened for you to choose*/
		abox_rma_kb = entry >= 0 ? abox_gamedb_rma_kb(entry) : 0;
		abox_sprite_kb = entry >= 0 ? abox_gamedb_sprite_kb(entry) : 0;
		abox_two_drives = entry >= 0 && abox_gamedb_drives(entry) == 2;
		abox_write_protect = entry >= 0 && abox_gamedb_write_protect(entry);
		/*Software that needs a Risc PC (its screen modes, VRAM or StrongARM)
		  can't run on the Archimedes machines emulated here: say so first, and
		  let the player try anyway*/
		/*With RPCEmu and a Risc PC ROM in place, it plays on that instead
		  (abox_riscpc.c), once it's on the hard disc*/
		bool riscpc = false;
		/*(ABOX_TEST_RISCPC: the test scripts try any game on it)*/
		if ((entry >= 0 && abox_gamedb_cpu(entry)[0]) || getenv("ABOX_TEST_RISCPC"))
		{
			char engine[ABOX_PATH_MAX], roms[ABOX_PATH_MAX];
			riscpc = abox_riscpc_find(engine, sizeof(engine), roms, sizeof(roms), NULL) == 1;
		}
		abox_app_name_max = riscpc ? 40 : 10;
		if (cd_card_missing && !riscpc)
		{
			AboxCdRomNeeded(parent);
			return false;
		}
		if (entry >= 0 && abox_gamedb_cpu(entry)[0] && !riscpc)
		{
			const bool sa = !strcmp(abox_gamedb_cpu(entry), "strongarm");
			AboxEnsureGui();
			if (!AboxRoAsk(parent, wxString::Format(
				"THIS NEEDS A RISC PC%s, SO IT WON'T RUN HERE.\n\n"
				"%s was made for Acorn's Risc PC, the machine after the Archimedes. "
				"Archimedes' Box emulates the Archimedes (A310 to A5000), so it will most likely stop with an error "
				"or not start at all. Risc PC support may come later.\n\n"
				"Try it anyway?",
				sa ? " WITH A STRONGARM" : "", wxString::FromUTF8(abox_gamedb_title(entry))),
				"Try anyway", "Cancel"))
				return false;
		}
		/*Modules from the RISC OS System resources that the player hasn't added*/
		if (entry >= 0 && !CheckSystemResources(entry, NULL, true, parent))
			return false;
		/*and fonts it uses that aren't in the ROM*/
		if (entry >= 0 && !CheckFonts(entry, parent))
			return false;
		{
			char card_choice[32] = "";
			abox_game_setting_get(abox_current_game_id, "card", card_choice, sizeof(card_choice));
			if (abox_cmdline_card[0] && mode == ABOX_LAUNCH_DIRECT)
				snprintf(card_choice, sizeof(card_choice), "%s", abox_cmdline_card);
			snprintf(abox_card, sizeof(abox_card), "%s",
				 abox_card_for_game(card_choice, entry >= 0 ? abox_gamedb_card(entry) : ""));
			if (abox_card[0] && !abox_card_installed(exname, abox_card_find(abox_card)))
				abox_card[0] = 0; /*not installed (or its ROM is missing): play without*/
			/*A CD-ROM goes in a CD-ROM card's drive: the one chosen for the
			  game if it reads CDs, else the first installed*/
			if (cd_image)
			{
				/*(abox_cd_card can hand back abox_card itself, so copy
				  through another buffer: copying a string onto itself
				  wiped the chosen card)*/
				char cd_card[sizeof(abox_card)];
				snprintf(cd_card, sizeof(cd_card), "%s", abox_cd_card(exname, abox_card));
				snprintf(abox_card, sizeof(abox_card), "%s", cd_card);
			}
		}
		if (ch->current == ABOX_LAYOUT_OWN)
			snprintf(abox_launch_note, sizeof(abox_launch_note), "Controls: your layout for %s",
				 entry >= 0 ? abox_gamedb_title(entry) : "this game");
		else if (ch->current == ABOX_LAYOUT_DATABASE)
			snprintf(abox_launch_note, sizeof(abox_launch_note), "Controls: %s layout from the game database",
				 abox_gamedb_title(entry));
		else
			snprintf(abox_launch_note, sizeof(abox_launch_note),
				 "Controls: standard layout (Guide button = menu to change it)");
		/*The original's copy check: say so as the game starts, so a question
		  from the manual isn't taken for a hang (cracked copies skip it)*/
		{
			abox_dump_info_t d;
			const char *words = entry >= 0 ? abox_protection_words(abox_gamedb_protection(entry)) : NULL;
			bool cracked = entry >= 0 && info.sha1[0] && abox_gamedb_dump_info(entry, info.sha1, &d) >= 0 &&
				       (d.flags & (ABOX_DUMP_CRACKED | ABOX_DUMP_FIXED));
			if (words && !cracked)
				snprintf(abox_launch_note, sizeof(abox_launch_note), "This game asks for %s before it starts", words);
			/*A front end can't offer a better copy as the library does: say so*/
			if (entry >= 0 && info.sha1[0] && abox_gamedb_dump_info(entry, info.sha1, &d) >= 0 && (d.flags & ABOX_DUMP_BAD))
				snprintf(abox_launch_note, sizeof(abox_launch_note), "This copy is a bad dump: it may not load or may crash");
		}
		/*Hard disc installs: the game's folder on HostFS*/
		abox_install_name_for(entry >= 0 ? abox_gamedb_title(entry) : (const char *)game_file.GetName().utf8_str(),
				      abox_install_name, sizeof(abox_install_name));
		abox_install_wanted = entry >= 0 ? abox_gamedb_install(entry) : 0;
		if (app_archive || abox_install_wanted)
			abox_install_name_claim(info.sha1, entry >= 0 ? abox_gamedb_disc_app(entry) : "");
		/*Other programs it needs beside it, from the library*/
		abox_companion_clear();
		{
			char progs[4][64];
			int np = entry >= 0 ? abox_gamedb_required_programs(entry, progs, 4) : 0;
			for (int k = 0; k < np; k++)
			{
				int pe = abox_gamedb_find(progs[k]);
				const char *pt = pe >= 0 ? abox_gamedb_title(pe) : progs[k];
				if (abox_companion_prepare(progs[k], pt))
					snprintf(abox_launch_note, sizeof(abox_launch_note),
						 "This game needs %s beside it: add it to your library", pt);
				else
					rpclog("Archimedes' Box: %s is ready beside the game\n", pt);
			}
		}
		{
			char app[96];
			/*An archive of application folders: unpack it into the game's
			  hard disc folder the first time, then run it from there*/
			if (app_archive && !abox_installed_app(app, sizeof(app)))
			{
				char aerr[256] = "";
				int n = abox_install_from_archive(game_path.mb_str(), aerr, sizeof(aerr));
				rpclog("Archimedes' Box: unpacked %d files from %s %s\n", n, (const char *)game_path.mb_str(), aerr);
				if (n < 0)
					snprintf(abox_launch_note, sizeof(abox_launch_note), "Couldn't unpack the game: %s", aerr);
			}
			/*A game split over several discs: copy them all into its hard
			  disc folder, where the halves join up, then run it from there*/
			if (abox_install_wanted == ABOX_INSTALL_FROM_DISCS && !abox_installed_app(app, sizeof(app)))
			{
				int n = abox_install_from_discs();
				rpclog("Archimedes' Box: installed %d files from %d disc(s)\n", n, abox_discs.count);
				if (n < 0)
					snprintf(abox_launch_note, sizeof(abox_launch_note),
						 "Couldn't copy the game's discs to the hard disc: are all %s's discs in the same folder?",
						 abox_install_name);
			}
			if (riscpc)
			{
				char rerr[512] = "";
				/*full-screen as the Archimedes would start: the command
				  line's choice from a front end, else the library's*/
				const int riscpc_fullscreen = mode == ABOX_LAUNCH_DIRECT ? abox_start_fullscreen : abox_settings.fullscreen;
				/*the newest RISC OS the game runs on, from the database
				  ("3.71" -> 371): the Ankh demo finds too little video
				  memory on RISC OS 4*/
				int riscpc_max = 0;
				{
					const char *mx = abox_gamedb_riscos_max(entry), *dot = strchr(mx, '.');
					riscpc_max = atoi(mx) * 100;
					if (riscpc_max && dot && dot[1] >= '0' && dot[1] <= '9')
						riscpc_max += (dot[1] - '0') * 10 + (dot[2] >= '0' && dot[2] <= '9' ? dot[2] - '0' : 0);
				}
				/*boot.run names the program when it isn't the folder's
				  first (Repton 1 ProAction's !RPcRepton)*/
				const char *run;
				if (cd_image)
				{
					/*RPCEmu reads ISO images (2048-byte sectors) only*/
					const char *dot = strrchr(save_path, '.');
					if (!dot || strcasecmp(dot, ".iso"))
					{
						AboxShowError("THIS CD IMAGE ISN'T AN ISO. The Risc PC reads .iso CD images only: "
							      "convert this one to an .iso to play it.", parent);
						return false;
					}
					/*A CD that only holds the game as a zip (AMCOG's): the
					  zip's program goes on the Risc PC's hard disc, as the
					  CD's ReadMe has the player do*/
					{
						char zip[ABOX_PATH_MAX];
						snprintf(zip, sizeof(zip), "%s.zip", save_path);
						if (!abox_cd_lone_zip(save_path, zip))
						{
							char aerr[256] = "";
							if (!abox_installed_app(app, sizeof(app)))
								abox_install_from_archive(zip, aerr, sizeof(aerr));
							if (abox_installed_app(app, sizeof(app)))
							{
								rpclog("Archimedes' Box: installed %s from the CD's zip\n", app);
								if (abox_riscpc_start(abox_install_name, app, NULL, riscpc_max, riscpc_fullscreen, mode == ABOX_LAUNCH_DIRECT, rerr, sizeof(rerr)))
								{
									AboxShowError(wxString::FromUTF8(rerr), parent);
									return false;
								}
								if (mode == ABOX_LAUNCH_DIRECT)
									exit(0);
								return false;
							}
							rpclog("Archimedes' Box: the CD's zip didn't unpack: %s\n", aerr);
						}
					}
					if (abox_riscpc_start(NULL, abox_gamedb_disc_app(entry), save_path, riscpc_max, riscpc_fullscreen, mode == ABOX_LAUNCH_DIRECT, rerr, sizeof(rerr)))
					{
						AboxShowError(wxString::FromUTF8(rerr), parent);
						return false;
					}
					if (mode == ABOX_LAUNCH_DIRECT)
						exit(0);
					return false;
				}
				if (!abox_installed_app(app, sizeof(app)))
				{
					/*A floppy: in the Risc PC's drive 0 (its save copy, which
					  gets what the game writes)*/
					const char *dot = strrchr(save_path, '.');
					if (!dot || strcasecmp(dot, ".adf"))
					{
						AboxShowError("THIS RISC PC GAME'S DISC ISN'T AN ADF. The Risc PC reads .adf floppy images; "
							      "games that come as an archive of their program go on its hard disc.", parent);
						return false;
					}
					if (abox_riscpc_start(NULL, abox_boot_run_override[0] ? abox_boot_run_override : abox_gamedb_disc_app(entry),
							      save_path, riscpc_max, riscpc_fullscreen, mode == ABOX_LAUNCH_DIRECT, rerr, sizeof(rerr)))
					{
						AboxShowError(wxString::FromUTF8(rerr), parent);
						return false;
					}
					if (mode == ABOX_LAUNCH_DIRECT)
						exit(0);
					return false;
				}
				run = abox_gamedb_boot_run(entry)[0] ? abox_gamedb_boot_run(entry) : app;
				if (abox_riscpc_start(abox_install_name, run, NULL, riscpc_max, riscpc_fullscreen, mode == ABOX_LAUNCH_DIRECT, rerr, sizeof(rerr)))
				{
					AboxShowError(wxString::FromUTF8(rerr), parent);
					return false;
				}
				/*Started from a front end: Archimedes' Box closes with the Risc PC*/
				if (mode == ABOX_LAUNCH_DIRECT)
					exit(0);
				return false;
			}
			if (abox_installed_app(app, sizeof(app)))
				snprintf(abox_launch_note, sizeof(abox_launch_note), "Running %s from the hard disc", app);
			else if (abox_install_wanted == ABOX_INSTALL_DRAG)
				snprintf(abox_launch_note, sizeof(abox_launch_note),
					 "First time only: drag the game's icon into the %s window to install it", abox_install_name);
		}
		/*What each key does in this game, for the button guide*/
		ch->jobs = entry >= 0 ? abox_gamedb_jobs(entry, ch->job_key, ch->job_name, ABOX_MAX_JOBS) : 0;
		snprintf(ch->game_title, sizeof(ch->game_title), "%s",
			 entry >= 0 ? abox_gamedb_title(entry) : (const char *)game_file.GetName().utf8_str());
		snprintf(ch->status, sizeof(ch->status), "%s", entry >= 0 ? abox_gamedb_status(entry) : "");
		/*(the last disc in the list is the blank save disc)*/
		if (!cd_image && !app_archive && abox_discs.game_count > 1)
		{
			size_t l = strlen(abox_launch_note);
			snprintf(abox_launch_note + l, sizeof(abox_launch_note) - l,
				 ". Disc %d of %d: change discs in the menu (Guide button)", abox_discs.current + 1, abox_discs.game_count);
		}
		if (!cd_image && !app_archive && abox_discs.count - 1 > abox_discs.game_count && abox_discs.game_count > 0)
		{
			size_t l = strlen(abox_launch_note);
			snprintf(abox_launch_note + l, sizeof(abox_launch_note) - l,
				 ". Add-on disc (%s) in the disc menu", abox_discs.addon_name[abox_discs.game_count]);
		}
		rpclog("Archimedes' Box: %s (layout %s, sha1 %s)\n", abox_launch_note, abox_current_game_id, info.sha1);
	}

	if (!CheckRoms(profile, parent))
		return false;
	if (abox_controls.mode == ABOX_CTRL_A3010 && strcmp(profile->machine, "a3010"))
	{
		size_t l = strlen(abox_launch_note);
		snprintf(abox_launch_note + l, sizeof(abox_launch_note) - l,
			 ". Joystick needs the A3010 machine: pick Automatic or A3010 in the library");
	}

	abox_user_path(cfg_path, sizeof(cfg_path), "configs/game-launch.cfg");
	if (strlen(cfg_path) >= sizeof(machine_config_file))
	{
		AboxShowError("The program folder path is too long. Move Archimedes' Box to a shorter folder path, e.g. C:\\ArchimedesBox.", parent);
		return false;
	}
	if (abox_write_launch_config(profile, save_path, cfg_path, err, sizeof(err)))
	{
		AboxShowError(wxString(err), parent);
		return false;
	}

	strcpy(machine_config_file, cfg_path);
	strcpy(machine_config_name, "Archimedes Box");
	abox_active_profile = profile;
	abox_launch_mode = mode;

	/*Auto-boot: set the machine up to start the game by itself. If that
	  isn't possible the game still starts, just at the RISC OS desktop.*/
	abox_autoboot_active = 0;
	if (abox_autoboot && abox_profile_can_autoboot(profile))
	{
		if (abox_prepare_autoboot(profile, exname, save_path, err, sizeof(err)) == 0)
		{
			char missing[512], rom_dir[ABOX_PATH_MAX];
			abox_autoboot_active = 1;
			/*The game's !Run loads modules from System: that nothing here has
			  (the database's list was checked above)*/
			snprintf(rom_dir, sizeof(rom_dir), "%sroms%c%s", exname, ABOX_SEP, profile->rom_set);
			/*its own instructions, for the in-game menu*/
			if (abox_read_disc_instructions() > 0)
				rpclog("Archimedes' Box: instructions from %s (%d lines)\n", abox_help_file, abox_help_count);
			/*keys the game's loader waits for (boot.keys in the database)*/
			{
				char keys[64];
				int after = launch_entry >= 0 ? abox_gamedb_boot_keys(launch_entry, keys, sizeof(keys)) : 0;
				abox_autotype_start(after ? keys : "", after);
			}
			if (abox_run_file_missing_modules(rom_dir, missing, sizeof(missing)) > 0)
			{
				rpclog("Archimedes' Box: !Run needs from System: %s\n", missing);
				if (!CheckSystemResources(-1, missing, true, parent))
					return false;
			}
		}
		else
			rpclog("Archimedes' Box: auto-boot not set up: %s\n", err);
	}
	else
	{
		abox_remove_autoboot_file();
		/*RISC OS 2: no start-up file, so the start command is typed at the
		  desktop's F12 command line once the desktop is up*/
		abox_autotype_start("", 0);
		if (abox_autoboot && !strcmp(profile->rom_set, "riscos200"))
		{
			char line[160], text[200];
			if (!abox_ro2_start_line(save_path, line, sizeof(line)))
			{
				snprintf(text, sizeof(text), "\f%s\r", line);
				abox_autotype_start(text, 12000);
				rpclog("Archimedes' Box: RISC OS 2 start: typing \"%s\"\n", line);
			}
		}
	}
	rpclog("Archimedes' Box launch: profile=%s game=%s copy=%s\n", profile->id, (const char *)game_path.mb_str(), save_path);
	return true;
}
