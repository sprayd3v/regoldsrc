//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: Android/POSIX stubs for the Windows-only spray logo WAD updater.
//          Spray logos are client-side cosmetics; keeping them empty allows
//          GameUI to compile and run without GDI.
//
//=============================================================================//

#include "LogoFile.h"

void UpdateLogoWAD( void *phdib, int r, int g, int b )
{
	( void )phdib;
	( void )r;
	( void )g;
	( void )b;
}

bool UpdateLogoWADFromTGA( const char *tga )
{
	( void )tga;
	return false;
}
