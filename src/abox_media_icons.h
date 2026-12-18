/*Archimedes' Box: little 16x16 RISC OS style pictures of where a game is
 kept (floppy disc, hard disc, CD-ROM, folder), shared by the loading popup
 and the library. One letter per pixel; abox_media_rgb() gives the colour
 (the RISC OS desktop's 16 colours), '.' is see-through.*/
#ifndef ABOX_MEDIA_ICONS_H
#define ABOX_MEDIA_ICONS_H

#include "abox.h" /*ABOX_MEDIA_...*/

static const char *const abox_media_icon[ABOX_MEDIA_COUNT][16] = {
	{ /*floppy*/
		"kkkkkkkkkkkkkkk.",
		"kdkllllllllkdkkk",
		"kdkllllkkllkdddk",
		"kdkllllkkllkdddk",
		"kdkllllkkllkdddk",
		"kdkllllllllkdddk",
		"kddkkkkkkkkddddk",
		"kddddddddddddddk",
		"kddwwwwwwwwwwddk",
		"kddwbbbbbbbbwddk",
		"kddwwwwwwwwwwddk",
		"kddwbbbbbbwwwddk",
		"kddwwwwwwwwwwddk",
		"kddwwwwwwwwwwddk",
		"kddwwwwwwwwwwddk",
		"kkkkkkkkkkkkkkkk",
	},
	{ /*harddisc: an open drive, its platter and head arm*/
		"................",
		"................",
		"kkkkkkkkkkkkkkkk",
		"kllllllllllllllk",
		"klggdddddggggggk",
		"klgdwwsssdgggggk",
		"kldwwsssssdggggk",
		"kldwssssssdggggk",
		"kldsssksssdggggk",
		"kldsssssskkggggk",
		"kldsssssssdkgggk",
		"klgdsssssdggkdgk",
		"klggdddddgggkdgk",
		"kmmmmmmmmmmmGGmk",
		"kkkkkkkkkkkkkkkk",
		"................",
	},
	{ /*cd*/
		".....kkkkkk.....",
		"...kkwwsBBBkk...",
		"..kwwwssBBpppk..",
		".kwwwwssBpppppk.",
		".kwwwwsBBppoook.",
		"kwwwwwkkkkoooook",
		"kwwwwkllllkyyyyk",
		"kwwwwkl..lkyyyyk",
		"kssssklsslkGGGGk",
		"ksssssk..kGGGGGk",
		"kssssskkkkGGGttk",
		".klllllsBBGGtttk",
		".kllllllBBBttttk",
		"..kllllllBBtttk.",
		"...kkllllllkk...",
		".....kkkkkk.....",
	},
	{ /*folder*/
		"................",
		"................",
		"..kkkkk.........",
		".kyyyyyk........",
		"kyyyyyyykkkkkkk.",
		"kycccccccccccccy",
		"kyccccccccccccck",
		"kyyyyyyyyyyyyyyk",
		"kyyyyyyyyyyyyyyk",
		"kyyyyyyyyyyyyyyk",
		"kyyyyyyyyyyyyyyk",
		"kyyyyyyyyyyyyyyk",
		"kooooooooooooook",
		"kkkkkkkkkkkkkkkk",
		"................",
		"................",
	},
};

/*How sure the game's controller layout is, for the library: a small pad
  with a badge. Confirmed (tested: green tick), worked out from the manual
  or published sources but not tested (amber), or not checked yet (grey ?)*/

static const char *const abox_padstate_icon[ABOX_PADSTATE_COUNT][16] = {
	{ /*confirmed*/
		"................",
		"................",
		"kkkkkkkkkkkkkkkk",
		"kssssssssssssssk",
		"kskkkkkkkkkkkksk",
		"kskkmkkkkkkkkksk",
		"kskmmmkllklrkrsk",
		"kskkmkkkkkkkkksk",
		"kskkkkkkkkkkkksk",
		"kssssssssskkkkkk",
		"kkkkkkkkkkGGGGGk",
		".........kGGGGwk",
		".........kwGGwGk",
		".........kGwwGGk",
		".........kGGGGGk",
		"..........kkkkk.",
	},
	{ /*manual*/
		"................",
		"................",
		"kkkkkkkkkkkkkkkk",
		"kssssssssssssssk",
		"kskkkkkkkkkkkksk",
		"kskkmkkkkkkkkksk",
		"kskmmmkllklrkrsk",
		"kskkmkkkkkkkkksk",
		"kskkkkkkkkkkkksk",
		"kssssssssskkkkkk",
		"kkkkkkkkkkoooooo",
		".........koooook",
		".........kowwwok",
		".........koooook",
		".........koooook",
		"..........kkkkk.",
	},
	{ /*unchecked*/
		"................",
		"................",
		"kkkkkkkkkkkkkkkk",
		"kssssssssssssssk",
		"kskkkkkkkkkkkksk",
		"kskkmkkkkkkkkksk",
		"kskmmmkllklrkrsk",
		"kskkmkkkkkkkkksk",
		"kskkkkkkkkkkkksk",
		"kssssssssskkkkkk",
		"kkkkkkkkkkmwwwmk",
		".........kmmmwmk",
		".........kmmwwmk",
		".........kmmmmmk",
		".........kmmwmmk",
		"..........kkkkk.",
	},
};

/*the colour of one letter, as 0xRRGGBB; -1 for see-through*/
static inline long abox_media_rgb(char c)
{
	switch (c)
	{
	case 'k': return 0x000000;
	case 'd': return 0x444444;
	case 'g': return 0x777777;
	case 'm': return 0x999999;
	case 'l': return 0xbbbbbb;
	case 's': return 0xdddddd;
	case 'w': return 0xffffff;
	case 'c': return 0xeeeebb;
	case 'b': return 0x004499;
	case 'B': return 0x88ccff;
	case 'y': return 0xeeee00;
	case 'o': return 0xffbb00;
	case 'r': return 0xdd0000;
	case 'G': return 0x00cc00;
	case 'p': return 0xbb88ee;
	case 't': return 0x55cccc;
	default: return -1;
	}
}

#endif
