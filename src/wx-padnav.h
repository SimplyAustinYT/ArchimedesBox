/*Archimedes' Box - a controller drives every window: the library, Options,
  Controls and the other dialogs. See wx-padnav.cc.
  Licensed under GPL v2.0, see COPYING.*/
#ifndef WX_PADNAV_H
#define WX_PADNAV_H

#include <functional>
#include <wx/wx.h>

/*Buttons just pressed this tick (directions repeat while held)*/
struct AboxPadPress
{
	bool up = false, down = false, left = false, right = false;
	bool a = false, b = false, x = false, y = false;
	bool start = false, back = false, lb = false, rb = false, lt = false, rt = false;
	bool Any() const { return up || down || left || right || a || b || x || y || start || back || lb || rb || lt || rt; }
};

namespace AboxPadNav
{
	/*Starts reading controllers (once; safe to call again)*/
	void Start();
	/*A controller is connected*/
	bool Connected();
	/*A window that handles some presses itself (the library's game list):
	  returns true for a press it used; the rest move round the window like
	  any dialog. Cleared with nullptr.*/
	void SetHandler(wxWindow *top, std::function<bool(const AboxPadPress &)> handler);
	/*Called when a controller is connected or disconnected*/
	void SetConnectionWatcher(wxWindow *top, std::function<void()> watcher);
}

#endif
