/*Archimedes' Box: crash reports and how the last run ended (abox_crash.c)*/
#ifndef ABOX_CRASH_H
#define ABOX_CRASH_H

#ifdef __cplusplus
extern "C" {
#endif

enum
{
	ABOX_LAST_RUN_OK = 0,
	ABOX_LAST_RUN_CRASHED,      /*a crash report was written*/
	ABOX_LAST_RUN_STOPPED,      /*the program had to close itself (reason)*/
	ABOX_LAST_RUN_DIDNT_CLOSE   /*ended from outside: Task Manager, power cut*/
};

typedef struct
{
	int happened;
	char phase[32];      /*"starting", "library", "playing"...*/
	int start_count;     /*how many starts in a row ended while starting*/
	char game[128];
	char report[1024];   /*the crash report's path*/
	char reason[256];
} abox_crash_previous_t;

/*Once, early: reads how the last run ended, then starts watching this one*/
void abox_crash_init(void);
const abox_crash_previous_t *abox_crash_previous(void);
/*What the program is doing now (written for the next start to see)*/
void abox_crash_phase(const char *what);
/*The program has to close itself without crashing (a frozen game)*/
void abox_note_unclean_exit(const char *reason);
/*Closed properly: nothing to report next time*/
void abox_crash_clean_exit(void);
/*End the program now (code 0 counts as closing properly)*/
void abox_hard_exit(int code);

#ifdef __cplusplus
}
#endif

#endif
