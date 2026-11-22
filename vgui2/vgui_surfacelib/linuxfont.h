// linuxfont.h - FreeType-less font implementation for Android/Linux.
//
// Mirrors the CWin32Font interface so the shared VGUI surfacelib code can use
// it. This is a functional placeholder: it produces a deterministic bitmap per
// glyph. A real FreeType/SDL_ttf backend can replace GetCharRGBA later without
// touching the rest of the UI code.
#ifndef VGUI2_VGUI_SURFACELIB_LINUXFONT_H
#define VGUI2_VGUI_SURFACELIB_LINUXFONT_H

#include <tier0/platform.h>

class CLinuxFont
{
public:
	CLinuxFont();
	~CLinuxFont();

	bool Create( const char* windowsFontName, int tall, int weight, int blur, int scanlines, int flags );
	void GetCharABCWidths( int ch, int& a, int& b, int& c );
	void GetCharRGBA( int ch, int rgbaX, int rgbaY, int rgbaWide, int rgbaTall, byte* prgba );
	bool IsEqualTo( const char* windowsFontName, int tall, int weight, int blur, int scanlines, int flags );
	bool IsValid();
	const char* GetName();
	int GetHeight();
	int GetAscent();
	int GetMaxCharWidth();
	int GetFlags();
	bool GetUnderlined();
	bool HasChar( int ch );

private:
	char m_szName[128];
	int  m_iTall;
	int  m_iWeight;
	int  m_iFlags;
	int  m_iHeight;
	int  m_iAscent;
	int  m_iMaxCharWidth;
	bool m_bUnderlined;
	bool m_bValid;
};

#endif // VGUI2_VGUI_SURFACELIB_LINUXFONT_H