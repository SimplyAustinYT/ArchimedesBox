/*Archimedes' Box: crash reports, and noticing a run that didn't end well.

  If the program crashes, a report goes in user/logs (crash-<date>.txt, and
  on Windows a crash-<date>.dmp a developer can open): what it was running,
  where it crashed, and the end of archimedesbox.log. A small file
  (user/logs/last-run.txt) says what the program is doing while it runs and
  is removed when it closes properly, so the next start can tell the player
  plainly that last time it crashed, froze or was ended, and offer to start
  once without the display extras if it keeps crashing as it starts.

  Licensed under GPL v2.0, see COPYING.*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include "abox.h"
#include "abox_crash.h"

#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <unistd.h>
#if defined(__GLIBC__)
#include <execinfo.h>
#define ABOX_HAVE_BACKTRACE 1
#endif
#endif


static char marker_path[ABOX_PATH_MAX];
static char logs_dir[ABOX_PATH_MAX];
static char phase[32] = "starting";
static int start_count = 1;
static int handling;

/*what the last run left behind*/
static abox_crash_previous_t previous;

static void read_marker(void)
{
	FILE *f = fopen(marker_path, "r");
	char line[ABOX_PATH_MAX + 32];
	memset(&previous, 0, sizeof(previous));
	if (!f)
		return;
	previous.happened = ABOX_LAST_RUN_DIDNT_CLOSE;
	while (fgets(line, sizeof(line), f))
	{
		char *v = strchr(line, '=');
		if (!v)
			continue;
		*v++ = 0;
		v[strcspn(v, "\r\n")] = 0;
		if (!strcmp(line, "phase"))
			snprintf(previous.phase, sizeof(previous.phase), "%s", v);
		else if (!strcmp(line, "count"))
			previous.start_count = atoi(v);
		else if (!strcmp(line, "game"))
			snprintf(previous.game, sizeof(previous.game), "%s", v);
		else if (!strcmp(line, "report"))
		{
			snprintf(previous.report, sizeof(previous.report), "%s", v);
			previous.happened = ABOX_LAST_RUN_CRASHED;
		}
		else if (!strcmp(line, "reason") && previous.happened != ABOX_LAST_RUN_CRASHED)
		{
			snprintf(previous.reason, sizeof(previous.reason), "%s", v);
			previous.happened = ABOX_LAST_RUN_STOPPED;
		}
	}
	fclose(f);
}

static void write_marker(const char *report, const char *reason)
{
	FILE *f = fopen(marker_path, "w");
	if (!f)
		return;
	fprintf(f, "phase=%s\ncount=%d\ngame=%s\nmachine=%s\n", phase, start_count, abox_current_game_id, abox_machine_running);
	if (report && report[0])
		fprintf(f, "report=%s\n", report);
	if (reason && reason[0])
		fprintf(f, "reason=%s\n", reason);
	fclose(f);
}

void abox_crash_phase(const char *what)
{
	snprintf(phase, sizeof(phase), "%s", what);
	if (marker_path[0] && !handling)
		write_marker(NULL, NULL);
}

void abox_note_unclean_exit(const char *reason)
{
	if (marker_path[0])
		write_marker(NULL, reason);
}

void abox_crash_clean_exit(void)
{
	if (marker_path[0] && !handling)
		remove(marker_path);
}

/*Leave right away, skipping the C library's and the DLLs' own clean-up.
  Everything worth keeping has been saved by then; that clean-up is where a
  closed program can hang on (unloading DLLs while a download thread is
  still in WinHTTP), staying in Task Manager with no window.*/
void abox_hard_exit(int code)
{
	if (code == 0)
		abox_crash_clean_exit();
	fflush(NULL);
#ifdef _WIN32
	TerminateProcess(GetCurrentProcess(), (UINT)code);
#endif
	_exit(code);
}

const abox_crash_previous_t *abox_crash_previous(void)
{
	return &previous;
}

/* --------------------------------------------------------- the report */

static void report_name(char *out, size_t size, const char *ext)
{
	time_t t = time(NULL);
	struct tm *tm = localtime(&t);
	char stamp[32] = "unknown";
	if (tm)
		strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm);
	snprintf(out, size, "%s%ccrash-%s.%s", logs_dir, ABOX_SEP, stamp, ext);
}

/*the last few KB of archimedesbox.log, so the report says what led up to it*/
static void append_log_tail(FILE *out)
{
	char path[ABOX_PATH_MAX], buf[8192];
	FILE *f;
	long size;
	size_t n;
	snprintf(path, sizeof(path), "%s%carchimedesbox.log", logs_dir, ABOX_SEP);
	f = fopen(path, "rb");
	if (!f)
		return;
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, size > (long)sizeof(buf) ? size - (long)sizeof(buf) : 0, SEEK_SET);
	n = fread(buf, 1, sizeof(buf), f);
	fclose(f);
	fprintf(out, "\n--- end of archimedesbox.log ---\n");
	fwrite(buf, 1, n, out);
	fprintf(out, "\n");
}

static FILE *begin_report(char *path, size_t size, const char *what)
{
	FILE *f;
	report_name(path, size, "txt");
	f = fopen(path, "w");
	if (!f)
		return NULL;
	fprintf(f, "%s %s crash report\n\n", ABOX_NAME, ABOX_VERSION);
	fprintf(f, "What happened: %s\n", what);
	fprintf(f, "Doing: %s\nGame: %s\nMachine: %s\n", phase,
		abox_current_game_id[0] ? abox_current_game_id : "(none)",
		abox_machine_running[0] ? abox_machine_running : "(none)");
	{
		time_t t = time(NULL);
		fprintf(f, "Time: %s", ctime(&t));
	}
	return f;
}

static void end_report(FILE *f, const char *path)
{
	append_log_tail(f);
	fclose(f);
	write_marker(path, NULL);
}

#ifdef _WIN32

typedef BOOL (WINAPI *minidump_fn)(HANDLE, DWORD, HANDLE, int, void *, void *, void *);
typedef struct { DWORD ThreadId; EXCEPTION_POINTERS *ExceptionPointers; BOOL ClientPointers; } abox_mdei_t;

static void write_module_line(FILE *f, const char *label, void *addr)
{
	HMODULE m = NULL;
	char name[MAX_PATH] = "?";
	if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			       (LPCSTR)addr, &m) && m)
	{
		const char *base;
		GetModuleFileNameA(m, name, sizeof(name));
		base = strrchr(name, '\\');
		fprintf(f, "%s%p  %s+0x%llx\n", label, addr, base ? base + 1 : name,
			(unsigned long long)((const char *)addr - (const char *)m));
	}
	else
		fprintf(f, "%s%p\n", label, addr);
}

static void write_minidump(EXCEPTION_POINTERS *ep)
{
	char path[ABOX_PATH_MAX];
	HMODULE dbghelp = LoadLibraryA("dbghelp.dll");
	minidump_fn dump;
	HANDLE h;
	abox_mdei_t info;
	if (!dbghelp)
		return;
	dump = (minidump_fn)(void (*)(void))GetProcAddress(dbghelp, "MiniDumpWriteDump");
	if (!dump)
		return;
	report_name(path, sizeof(path), "dmp");
	h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
		return;
	info.ThreadId = GetCurrentThreadId();
	info.ExceptionPointers = ep;
	info.ClientPointers = FALSE;
	/*MiniDumpNormal | MiniDumpWithThreadInfo: small, enough for a stack*/
	dump(GetCurrentProcess(), GetCurrentProcessId(), h, 0x00000000 | 0x00001000, ep ? &info : NULL, NULL, NULL);
	CloseHandle(h);
}

static void report_windows(EXCEPTION_POINTERS *ep, const char *what)
{
	char path[ABOX_PATH_MAX];
	FILE *f;
	void *frames[48];
	USHORT n, k;
	if (handling++)
		return;
	fflush(NULL);
	f = begin_report(path, sizeof(path), what);
	if (f)
	{
		if (ep && ep->ExceptionRecord)
		{
			fprintf(f, "Exception: 0x%08lx\n", (unsigned long)ep->ExceptionRecord->ExceptionCode);
			write_module_line(f, "At: ", ep->ExceptionRecord->ExceptionAddress);
		}
		fprintf(f, "\nStack:\n");
		n = RtlCaptureStackBackTrace(0, 48, frames, NULL);
		for (k = 0; k < n; k++)
			write_module_line(f, "  ", frames[k]);
		end_report(f, path);
	}
	write_minidump(ep);
}

static LONG WINAPI unhandled(EXCEPTION_POINTERS *ep)
{
	report_windows(ep, "the program crashed");
	return EXCEPTION_EXECUTE_HANDLER; /*ends the program*/
}

static void on_abort(int sig)
{
	(void)sig;
	report_windows(NULL, "the program stopped itself (abort)");
	TerminateProcess(GetCurrentProcess(), 3);
}

#else

static void on_signal(int sig)
{
	char path[ABOX_PATH_MAX];
	FILE *f;
	if (!handling++)
	{
		fflush(NULL);
		f = begin_report(path, sizeof(path), sig == SIGABRT ? "the program stopped itself (abort)" : "the program crashed");
		if (f)
		{
			fprintf(f, "Signal: %d\n\nStack:\n", sig);
#ifdef ABOX_HAVE_BACKTRACE
			{
				void *frames[48];
				int n = backtrace(frames, 48);
				fflush(f);
				backtrace_symbols_fd(frames, n, fileno(f));
			}
#endif
			end_report(f, path);
		}
	}
	signal(sig, SIG_DFL);
	raise(sig);
}

#endif

void abox_crash_init(void)
{
	abox_user_path(logs_dir, sizeof(logs_dir), "logs");
	abox_mkdir_p(logs_dir);
	snprintf(marker_path, sizeof(marker_path), "%s%clast-run.txt", logs_dir, ABOX_SEP);
	read_marker();
	/*crashes as it starts, in a row, counted so safe mode can be offered*/
	start_count = previous.happened && !strcmp(previous.phase, "starting") ? previous.start_count + 1 : 1;
	snprintf(phase, sizeof(phase), "starting");
	write_marker(NULL, NULL);
#ifdef _WIN32
	SetUnhandledExceptionFilter(unhandled);
	signal(SIGABRT, on_abort);
#else
	{
		int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
		size_t k;
		for (k = 0; k < sizeof(sigs) / sizeof(sigs[0]); k++)
			signal(sigs[k], on_signal);
	}
#endif
}
