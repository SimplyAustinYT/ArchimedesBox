/*Archimedes' Box - a controller drives every window

  The library, Options, Controls and every other dialog can be used with a
  controller, the way consoles and front ends (Steam Big Picture, RetroArch,
  LaunchBox's Big Box) do it:
    D-pad / left stick up, down   move between the settings and buttons
    D-pad left, right             change the setting (or move along a row)
    A                             press the button, tick the box, next choice
    B                             back: close the window (Cancel)
  A window can handle some presses itself first (the library: A plays, Y
  Controls, X favourite, Start Options, LT/RT what's shown).

  Only the window in use is driven, and only while one of the program's
  windows is - never a dialog behind another program. While a game runs,
  abox_pad.c reads the controllers instead.

  For testing, ABOX_TEST_PAD plugs in a virtual controller and presses its
  buttons: "1500:down,300:a,..." (milliseconds to wait after the previous
  step, not from the start, then the button;
  each is held a tenth of a second; rsleft/rsright/rsup/rsdown push the
  right stick and lsleft/lsright/lsup/lsdown the left stick for 300ms). Not a setting: only the test scripts
  use it.

  Licensed under GPL v2.0, see COPYING.*/

#include <SDL.h>
#include <map>
#include <vector>
#include <string>
#include <wx/wx.h>
#include "wx-padnav.h"
#include "wx-riscos.h"

namespace
{

#define NAV_PADS 4
#define NAV_AXIS 16000

class PadNav : public wxEvtHandler
{
public:
	PadNav();
	SDL_GameController *pads[NAV_PADS] = {};
	bool connected = false;
	std::map<wxWindow *, std::function<bool(const AboxPadPress &)>> handlers;
	std::map<wxWindow *, std::function<void()>> watchers;
private:
	wxTimer timer;
	int prev[SDL_CONTROLLER_BUTTON_MAX + 4] = {};
	int hold = 0, last_dir = -1;
	void OnTimer(wxTimerEvent &);
	void Drive(wxDialog *dialog, const AboxPadPress &p);
	void UpdatePads();
};

PadNav *nav;

/*The program's window in use: the newest modal dialog (only it can be
  used: Options over the library, a message over Options), else the one
  with the input focus.*/
wxDialog *ActiveDialog()
{
	wxDialog *modal = nullptr;
	for (wxWindowList::compatibility_iterator n = wxTopLevelWindows.GetFirst(); n; n = n->GetNext())
	{
		wxDialog *d = wxDynamicCast(n->GetData(), wxDialog);
		if (d && d->IsShown() && d->IsModal())
			modal = d;
	}
	if (modal)
		return modal;
	wxWindow *focus = wxWindow::FindFocus();
	wxDialog *d = wxDynamicCast(focus ? wxGetTopLevelParent(focus) : nullptr, wxDialog);
	return d && d->IsShown() ? d : nullptr;
}

bool AnyDialogShown()
{
	for (wxWindowList::compatibility_iterator n = wxTopLevelWindows.GetFirst(); n; n = n->GetNext())
		if (wxDynamicCast(n->GetData(), wxDialog) && n->GetData()->IsShown())
			return true;
	return false;
}

PadNav::PadNav()
{
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
	timer.SetOwner(this);
	Bind(wxEVT_TIMER, &PadNav::OnTimer, this);
	timer.Start(30);
}

void PadNav::UpdatePads()
{
	bool was = connected;
	SDL_GameControllerUpdate();
	for (int i = 0; i < SDL_NumJoysticks(); i++)
	{
		if (!SDL_IsGameController(i))
			continue;
		SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
		bool open = false;
		for (SDL_GameController *c : pads)
			if (c && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c)) == id)
				open = true;
		for (SDL_GameController *&c : pads)
			if (!open && !c)
			{
				c = SDL_GameControllerOpen(i);
				open = true;
			}
	}
	connected = false;
	for (SDL_GameController *&c : pads)
	{
		if (c && !SDL_GameControllerGetAttached(c))
		{
			SDL_GameControllerClose(c);
			c = nullptr;
		}
		connected |= c != nullptr;
	}
	if (connected != was)
		for (auto &w : watchers)
			if (w.second)
				w.second();
}

void PadNav::OnTimer(wxTimerEvent &)
{
	/*Only while a window of ours is up: during a game the emulator reads
	  the controllers itself*/
	if (!AnyDialogShown())
	{
		memset(prev, 0, sizeof(prev));
		return;
	}
	UpdatePads();
	int now[SDL_CONTROLLER_BUTTON_MAX + 4] = {};
	enum { LT = SDL_CONTROLLER_BUTTON_MAX, RT };
	for (SDL_GameController *c : pads)
	{
		if (!c)
			continue;
		for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++)
			now[b] |= SDL_GameControllerGetButton(c, (SDL_GameControllerButton)b);
		int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
		/*the stick works as the d-pad (the bigger push wins)*/
		if (abs(y) > NAV_AXIS && abs(y) >= abs(x))
			now[y < 0 ? SDL_CONTROLLER_BUTTON_DPAD_UP : SDL_CONTROLLER_BUTTON_DPAD_DOWN] = 1;
		else if (abs(x) > NAV_AXIS)
			now[x < 0 ? SDL_CONTROLLER_BUTTON_DPAD_LEFT : SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = 1;
		now[LT] |= SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > NAV_AXIS;
		now[RT] |= SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > NAV_AXIS;
	}
	wxDialog *dialog = ActiveDialog();
	if (!dialog || (!wxTheApp->IsActive() && !getenv("ABOX_TEST_PAD")))
	{
		memcpy(prev, now, sizeof(prev));
		return;
	}
	auto pressed = [&](int b) { return now[b] && !prev[b]; };
	AboxPadPress p;
	/*Directions: the first press at once, then repeating while held*/
	static const int dirs[4] = { SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
				     SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT };
	int dir = -1;
	for (int k = 0; k < 4; k++)
		if (now[dirs[k]])
			dir = k;
	bool go = false;
	if (dir >= 0)
	{
		if (dir != last_dir || !prev[dirs[dir]])
			hold = 0, go = true;
		else if (++hold >= 12 && hold % 3 == 0)
			go = true;
	}
	last_dir = dir;
	if (go)
		(dir == 0 ? p.up : dir == 1 ? p.down : dir == 2 ? p.left : p.right) = true;
	p.a = pressed(SDL_CONTROLLER_BUTTON_A);
	p.b = pressed(SDL_CONTROLLER_BUTTON_B);
	p.x = pressed(SDL_CONTROLLER_BUTTON_X);
	p.y = pressed(SDL_CONTROLLER_BUTTON_Y);
	p.start = pressed(SDL_CONTROLLER_BUTTON_START);
	p.back = pressed(SDL_CONTROLLER_BUTTON_BACK);
	p.lb = pressed(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
	p.rb = pressed(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
	p.lt = pressed(LT);
	p.rt = pressed(RT);
	memcpy(prev, now, sizeof(prev));
	if (!p.Any())
		return;
	/*Acted on after the timer returns: a press may open a window that
	  runs its own loop (Options), and the timer must keep going in it*/
	CallAfter([this, p]() {
		wxDialog *d = ActiveDialog();
		if (!d)
			return;
		auto h = handlers.find(d);
		if (h != handlers.end() && h->second && h->second(p))
			return;
		Drive(d, p);
	});
}

/*Moves round a dialog: the focus goes from setting to setting in the order
  they're laid out (as Tab does), left/right change a choice.*/
void PadNav::Drive(wxDialog *dialog, const AboxPadPress &p)
{
	wxWindow *focus = wxWindow::FindFocus();
	if (!focus || wxGetTopLevelParent(focus) != dialog)
	{
		/*nothing chosen yet: the first thing in the window*/
		dialog->NavigateIn(wxNavigationKeyEvent::IsForward);
		focus = wxWindow::FindFocus();
		if (p.up || p.down || p.left || p.right)
			return;
	}
	AboxRoChoice *choice = dynamic_cast<AboxRoChoice *>(focus);
	auto key = [](wxWindow *w, int code) {
		wxKeyEvent ev(wxEVT_KEY_DOWN);
		ev.m_keyCode = code;
		ev.SetEventObject(w);
		w->GetEventHandler()->ProcessEvent(ev);
	};
	AboxRoList *rows = dynamic_cast<AboxRoList *>(focus);
	if (rows && (p.up || p.down) && rows->GetItemCount() > 1)
	{
		/*a list: up/down move through it, and on past its ends*/
		int sel = rows->GetSelection(), next = sel + (p.up ? -1 : 1);
		if (next >= 0 && next < (int)rows->GetItemCount())
		{
			rows->SetSelection(next);
			wxCommandEvent ev(wxEVT_LISTBOX, rows->GetId());
			ev.SetEventObject(rows);
			ev.SetInt(next);
			rows->GetEventHandler()->ProcessEvent(ev);
			return;
		}
	}
	if (p.up || p.down || ((p.left || p.right) && !choice))
	{
		if (focus)
			focus->Navigate(p.up || p.left ? wxNavigationKeyEvent::IsBackward : wxNavigationKeyEvent::IsForward);
	}
	else if (p.left || p.right)
		choice->Step(p.left ? -1 : 1, false);
	else if (p.a && focus)
	{
		if (choice)
			choice->Step(1, true);
		else if (dynamic_cast<AboxRoList *>(focus))
			key(focus, WXK_RETURN);
		else if (dynamic_cast<AboxRoButton *>(focus) || dynamic_cast<AboxRoCheck *>(focus))
			key(focus, WXK_SPACE);
	}
	else if (p.b)
	{
		/*B is Cancel (or the window's own escape button, like Close)*/
		int id = dialog->GetEscapeId();
		if (id == wxID_ANY || id == wxID_NONE)
			id = wxID_CANCEL;
		wxWindow *button = dialog->FindWindow(id);
		if (button && dynamic_cast<AboxRoButton *>(button))
			key(button, WXK_SPACE);
		else if (dialog->IsModal())
			AboxEndModal(dialog, id);
		else
			dialog->Close();
	}
}

/* ----------------------------------------------------------- test controller */

#if SDL_VERSION_ATLEAST(2, 24, 0)
int TestPadThread(void *data)
{
	std::string *script = (std::string *)data;
	SDL_Joystick *joy = nullptr;
	static const struct { const char *name; int button; } names[] = {
		{ "a", SDL_CONTROLLER_BUTTON_A }, { "b", SDL_CONTROLLER_BUTTON_B }, { "x", SDL_CONTROLLER_BUTTON_X },
		{ "y", SDL_CONTROLLER_BUTTON_Y }, { "back", SDL_CONTROLLER_BUTTON_BACK }, { "guide", SDL_CONTROLLER_BUTTON_GUIDE },
		{ "start", SDL_CONTROLLER_BUTTON_START }, { "lb", SDL_CONTROLLER_BUTTON_LEFTSHOULDER },
		{ "rb", SDL_CONTROLLER_BUTTON_RIGHTSHOULDER }, { "up", SDL_CONTROLLER_BUTTON_DPAD_UP },
		{ "down", SDL_CONTROLLER_BUTTON_DPAD_DOWN }, { "left", SDL_CONTROLLER_BUTTON_DPAD_LEFT },
		{ "right", SDL_CONTROLLER_BUTTON_DPAD_RIGHT }, { "l3", SDL_CONTROLLER_BUTTON_LEFTSTICK },
		{ "r3", SDL_CONTROLLER_BUTTON_RIGHTSTICK } };
	size_t at = 0;
	while (at < script->size())
	{
		size_t comma = script->find(',', at);
		std::string step = script->substr(at, comma == std::string::npos ? std::string::npos : comma - at);
		at = comma == std::string::npos ? script->size() : comma + 1;
		size_t colon = step.find(':');
		if (colon == std::string::npos)
			continue;
		SDL_Delay((Uint32)atoi(step.c_str()));
		std::string name = step.substr(colon + 1);
		/*name~ms: hold a stick push that long instead of 300ms (a short tap
		  of the stick, to move a pointer a little), or a button or trigger
		  instead of 100ms*/
		int hold_ms = 300, press_ms = 100; /*sticks; buttons and triggers*/
		size_t tilde = name.find('~');
		if (tilde != std::string::npos)
		{
			hold_ms = atoi(name.c_str() + tilde + 1);
			if (hold_ms < 10)
				hold_ms = 10;
			press_ms = hold_ms;
			name = name.substr(0, tilde);
		}
		/*A name the test controller doesn't have is a mistake in the test
		  script: say so, so it can't pass silently by pressing nothing*/
		{
			bool known = name == "lt" || name == "rt" ||
				     ((!name.compare(0, 2, "rs") || !name.compare(0, 2, "ls")) &&
				      (name.substr(2) == "left" || name.substr(2) == "right" || name.substr(2) == "up" || name.substr(2) == "down"));
			for (const auto &n : names)
				if (name == n.name)
					known = true;
			if (name.find('+') != std::string::npos)
				known = true; /*buttons held together: "back+lb"*/
			if (!known)
				fprintf(stderr, "abox: test controller: unknown button '%s' (d-pad is up/down/left/right; sticks lsleft.../rsleft...)\n", name.c_str());
		}
		if (!joy)
			for (int i = 0; i < SDL_NumJoysticks() && !joy; i++)
				if (SDL_JoystickIsVirtual(i))
					joy = SDL_JoystickOpen(i);
		if (!joy)
			continue;
		for (const auto &n : names)
			if (name == n.name)
			{
				SDL_JoystickSetVirtualButton(joy, n.button, 1);
				SDL_Delay(press_ms);
				SDL_JoystickSetVirtualButton(joy, n.button, 0);
			}
		/*several buttons held together ("back+lb~3000": Select + LB, rewind)*/
		if (name.find('+') != std::string::npos)
		{
			std::vector<int> held;
			size_t from = 0;
			while (from <= name.size())
			{
				size_t plus = name.find('+', from);
				std::string one = name.substr(from, plus == std::string::npos ? std::string::npos : plus - from);
				for (const auto &n : names)
					if (one == n.name)
						held.push_back(n.button);
				if (plus == std::string::npos)
					break;
				from = plus + 1;
			}
			for (int b : held)
				SDL_JoystickSetVirtualButton(joy, b, 1);
			SDL_Delay(press_ms);
			for (int b : held)
				SDL_JoystickSetVirtualButton(joy, b, 0);
		}
		/*stick pushes (rsleft... for the right stick, lsleft... for the
		  left): held for 300ms, for layouts where a stick is the mouse*/
		if ((!name.compare(0, 2, "rs") || !name.compare(0, 2, "ls")) && name.size() > 2)
		{
			std::string dir = name.substr(2);
			const bool left = name[0] == 'l';
			int axis = (dir == "left" || dir == "right") ? (left ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX)
								     : (left ? SDL_CONTROLLER_AXIS_LEFTY : SDL_CONTROLLER_AXIS_RIGHTY);
			int value = (dir == "left" || dir == "up") ? -32767 : 32767;
			SDL_JoystickSetVirtualAxis(joy, axis, (Sint16)value);
			SDL_Delay(hold_ms);
			SDL_JoystickSetVirtualAxis(joy, axis, 0);
		}
		if (name == "lt" || name == "rt")
		{
			int axis = name == "lt" ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
			SDL_JoystickSetVirtualAxis(joy, axis, 32767);
			SDL_Delay(press_ms);
			SDL_JoystickSetVirtualAxis(joy, axis, 0);
		}
	}
	return 0;
}

void StartTestPad()
{
	const char *script = getenv("ABOX_TEST_PAD");
	if (!script || !script[0])
		return;
	SDL_VirtualJoystickDesc desc;
	SDL_zero(desc);
	desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
	desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
	desc.naxes = SDL_CONTROLLER_AXIS_MAX;
	desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
	desc.button_mask = (1u << SDL_CONTROLLER_BUTTON_MAX) - 1;
	desc.axis_mask = (1u << SDL_CONTROLLER_AXIS_MAX) - 1;
	desc.name = "Archimedes' Box test controller";
	SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
	int index = SDL_JoystickAttachVirtualEx(&desc);
	if (index < 0)
		return;
	static std::string steps;
	steps = script;
	SDL_CreateThread(TestPadThread, "test pad", &steps);
}
#else
void StartTestPad() {}
#endif

}

void AboxPadNav::Start()
{
	if (nav)
		return;
	StartTestPad();
	nav = new PadNav();
}

bool AboxPadNav::Connected()
{
	return nav && nav->connected;
}

void AboxPadNav::SetHandler(wxWindow *top, std::function<bool(const AboxPadPress &)> handler)
{
	Start();
	if (handler)
		nav->handlers[top] = handler;
	else
		nav->handlers.erase(top);
}

void AboxPadNav::SetConnectionWatcher(wxWindow *top, std::function<void()> watcher)
{
	Start();
	if (watcher)
		nav->watchers[top] = watcher;
	else
		nav->watchers.erase(top);
}
