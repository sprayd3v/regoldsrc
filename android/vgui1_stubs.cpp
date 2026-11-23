// The legacy VGUI1 wrapper depends on a closed vgui library that is not part
// of regoldsrc. Android uses VGUI2/GameUI directly, so these entry points are
// no-ops. pmainwindow is kept here because the SDL input/audio code expects it.
#include <windows.h>

struct SDL_Window;

SDL_Window* pmainwindow = nullptr;

// Windows-only timing lock and sound buffer hooks used by sys_getmodes.cpp.
CRITICAL_SECTION s_Time_CriticalSection;

void Snd_AcquireBuffer()
{
}

void Snd_ReleaseBuffer()
{
}

namespace vgui
{
class Panel;
}

void VGuiWrap_SetRootPanelSize()
{
}

void VGuiWrap_Startup()
{
}

void VGuiWrap_Shutdown()
{
}

int VGuiWrap_CallEngineSurfaceAppHandler( void*, void* )
{
	return 0;
}

vgui::Panel* VGuiWrap_GetPanel()
{
	return nullptr;
}

void VGuiWrap_ReleaseMouse()
{
}

void VGuiWrap_GetMouse()
{
}

void VGuiWrap_SetVisible( int )
{
}

void VGuiWrap_Paint( int )
{
}
