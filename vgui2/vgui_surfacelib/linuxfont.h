// linuxfont.h - FreeType backed VGUI font implementation for Android/Linux.
//
// Mirrors the CWin32Font interface so the shared VGUI surfacelib code can use
// it. Font faces and metrics are selected to match the Win32 GDI build, so
// menus, HUD text and localization strings render with the same layout on
// Android as on PC.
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
	bool ResolveFontFile( const char* windowsFontName, bool bold, bool symbol, char* out, size_t outSize ) const;
	FT_ULong MapChar( int ch ) const;
	FT_Int32 GetLoadFlags( int ch, bool render ) const;

private:
	char m_szName[ 128 ];
	int  m_iTall;
	int  m_iWeight;
	int  m_iFlags;
	int  m_iHeight;
	int  m_iAscent;
	int  m_iMaxCharWidth;
	int  m_iBlur;
	int  m_iScanLines;
	int  m_iDropShadowOffset;
	bool m_bUnderlined;
	bool m_bAntiAliased;
	bool m_bRotary;
	bool m_bAdditive;
	bool m_bSymbol;
	bool m_bValid;

	FT_Face m_Face;
};

#endif // VGUI2_VGUI_SURFACELIB_LINUXFONT_H
