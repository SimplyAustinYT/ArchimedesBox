/*Archimedes' Box - rewind: the last half minute of play kept in memory, so
  a mistake can be undone by holding Select + LB on the controller.

  Licensed under GPL v2.0, see COPYING.*/
#ifndef ABOX_REWIND_H
#define ABOX_REWIND_H

#ifdef __cplusplus
extern "C" {
#endif

/*Set by the controller code while Select + LB is held*/
extern volatile int abox_rewind_held;

/*Each 10 ms slice of emulation (arc_run), before the CPU runs: takes a
  snapshot each second, or steps back while rewind is held*/
void abox_rewind_tick(void);
/*Forget the kept snapshots (reset, state loaded, another game)*/
void abox_rewind_clear(void);
/*Seconds that can be rewound now*/
int abox_rewind_seconds(void);

#ifdef __cplusplus
}
#endif

#endif
