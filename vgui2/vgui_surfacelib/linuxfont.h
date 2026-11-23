// linuxfont.h - FreeType backed VGUI font implementation for Android/Linux.
//
// Mirrors the CWin32Font interface so the shared VGUI surfacelib code can use
// it. Glyph metrics and masks come from FreeType, so VGUI menus, HUD text and
// localization strings render with real glyphs on Android.
#ifndef VGUI2_VGUI_SURFACELIB_LINUXFONT_H
#define VGUI2_VGUI_SURFACELIB_LINUXFONT_H

#include <tier0/platform.h>

#include <ft2build.h>
#include FT_FREETYPE_H

// compat/windows.h defines GetCharABCWidths as a Win32 API macro. Keep the
// FreeType font method name intact in both declarations and definitions.
#ifdef GetCharABCWidths
#undef GetCharABCWidths
#endif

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

	// FreeType library is shared by all font instances.
	static FT_Library GetLibrary();
	static void ShutdownLibrary();

private:
	bool EnsureFace( bool bold );
	const char* ChooseFontFile( bool bold ) const;

private:
	char m_szName[ 128 ];
	int  m_iTall;
	int  m_iWeight;
	int  m_iFlags;
	int  m_iHeight;
	int  m_iAscent;
	int  m_iMaxCharWidth;
	bool m_bUnderlined;
	bool m_bValid;

	FT_Face m_Face;
};

#endif // VGUI2_VGUI_SURFACELIB_LINUXFONT_H
