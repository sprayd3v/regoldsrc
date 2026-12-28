// The legacy VGUI1 wrapper depends on a closed vgui library that is not part
// of regoldsrc. Android uses VGUI2/GameUI directly, so these entry points are
// no-ops, EXCEPT VGuiWrap_Paint: the engine's VGui_Paint() routes the 3D world
// render (VGui_ViewportPaintBackground -> V_RenderView -> R_RenderView) through
// VGuiWrap_Paint(false) even when VGUI1 is not used. Stubbing it out meant
// V_RenderView was never called on Android, leaving a black framebuffer with
// only the 2D HUD (crosshair) drawn by SCR_UpdateScreen.
#include <windows.h>
#include <SDL2/SDL.h>

struct SDL_Window;

SDL_Window* pmainwindow = nullptr;

extern void VGui_ViewportPaintBackground( int* extents );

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

void VGuiWrap_Paint( int paintAll )
{
	(void)paintAll;

	int extents[ 4 ] = { 0, 0, 0, 0 };

	extern int g_AndroidRenderWidth;
	extern int g_AndroidRenderHeight;
	if( g_AndroidRenderWidth > 0 && g_AndroidRenderHeight > 0 )
	{
		// Match GL_BeginRendering when the Android scaled FBO is active.
		extents[ 2 ] = g_AndroidRenderWidth;
		extents[ 3 ] = g_AndroidRenderHeight;
	}
	else if( pmainwindow )
	{
		// Match GL_BeginRendering (which uses the real EGL drawable size).
		// Using SDL_GetWindowSize here could disagree with the drawable when
		// SDL's logical window size was changed, shrinking the world viewport
		// to a small rectangle of the screen.
		SDL_GL_GetDrawableSize( pmainwindow, &extents[ 2 ], &extents[ 3 ] );
		if( extents[ 2 ] <= 0 || extents[ 3 ] <= 0 )
			SDL_GetWindowSize( pmainwindow, &extents[ 2 ], &extents[ 3 ] );
	}

	if( extents[ 2 ] <= 0 || extents[ 3 ] <= 0 )
	{
		extents[ 2 ] = 640;
		extents[ 3 ] = 480;
	}

	// This renders the world, entities, view model, HUD redraw and then
	// restores the full-screen viewport for the surrounding VGUI2/GameUI
	// paint pass (identical to VGuiWrap_Paint(false) on desktop).
	VGui_ViewportPaintBackground( extents );
}
