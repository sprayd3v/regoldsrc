// linuxfont.cpp - FreeType backed font implementation for Android/Linux.
//
// The GoldSrc VGUI schemes were authored against Windows GDI fonts
// (Verdana/Tahoma/Arial/Marlett) with positive lfHeight meaning the cell
// height (tmHeight). This backend loads the same TTF faces bundled with the
// APK, scales the em size so FreeType's line height matches the requested
// GDI cell height, and reproduces the Win32 bold/antialias/dropshadow,
// underline, strikeout and symbol-font behavior.
#include "linuxfont.h"

#include <common/android_support.h>
#include <public/vgui/ISurface.h>

#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <mutex>

namespace
{
std::mutex g_FTLibraryMutex;
FT_Library g_FTLibrary = nullptr;

const char* const kFontFallbacks[] =
{
	"/system/fonts/Roboto-Regular.ttf",
	"/system/fonts/DroidSans.ttf",
	"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
	nullptr
};

const char* const kBoldFontFallbacks[] =
{
	"/system/fonts/Roboto-Bold.ttf",
	"/system/fonts/DroidSans-Bold.ttf",
	"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
	nullptr
};

bool FileExists( const char* path )
{
	if( !path || !*path )
		return false;
	FILE* f = fopen( path, "rb" );
	if( f )
	{
		fclose( f );
		return true;
	}
	return false;
}

bool ContainsNoCase( const char* haystack, const char* needle )
{
	if( !haystack || !needle )
		return false;
	const size_t needleLen = strlen( needle );
	if( needleLen == 0 )
		return true;
	for( const char* p = haystack; *p; ++p )
	{
		size_t i = 0;
		while( i < needleLen && p[ i ] &&
			tolower( (unsigned char)p[ i ] ) == tolower( (unsigned char)needle[ i ] ) )
			++i;
		if( i == needleLen )
			return true;
	}
	return false;
}

void GetFontDirectory( char* out, size_t outSize )
{
	out[ 0 ] = '\0';

	const char* base = Android_GetFontPath();
	if( !base || !*base )
		base = Android_GetBoldFontPath();
	if( !base || !*base )
		return;

	strncpy( out, base, outSize - 1 );
	out[ outSize - 1 ] = '\0';

	char* slash = strrchr( out, '/' );
	char* backslash = strrchr( out, '\\' );
	if( backslash && ( !slash || backslash > slash ) )
		slash = backslash;
	if( slash )
		*slash = '\0';
}

int F26Dot6ToInt( FT_Pos value )
{
	if( value >= 0 )
		return (int)( ( value + 32 ) >> 6 );
	return -(int)( ( -value + 32 ) >> 6 );
}

void ApplyDropShadow( int rgbaWide, int rgbaTall, int charWide, int charTall, int offset, byte* rgba )
{
	if( offset <= 0 )
		return;

	// Walk bottom-up/right-to-left so the source pixels are not overwritten.
	for( int y = charTall - 1; y >= offset; --y )
	{
		for( int x = charWide - 1; x >= offset; --x )
		{
			if( x < 0 || y < 0 || x >= rgbaWide || y >= rgbaTall )
				continue;

			byte* dest = rgba + ( (size_t)y * rgbaWide + x ) * 4;
			if( dest[ 3 ] != 0 )
				continue;

			const int srcX = x - offset;
			const int srcY = y - offset;
			if( srcX < 0 || srcY < 0 || srcX >= rgbaWide || srcY >= rgbaTall )
				continue;

			const byte* src = rgba + ( (size_t)srcY * rgbaWide + srcX ) * 4;
			dest[ 0 ] = 0;
			dest[ 1 ] = 0;
			dest[ 2 ] = 0;
			dest[ 3 ] = src[ 3 ];
		}
	}
}

void ApplyScanlines( int rgbaWide, int rgbaTall, int scanLines, byte* rgba )
{
	if( scanLines < 2 )
		return;

	for( int y = 0; y < rgbaTall; ++y )
	{
		if( y % scanLines == 0 )
			continue;
		byte* line = rgba + (size_t)y * rgbaWide * 4;
		for( int x = 0; x < rgbaWide; ++x, line += 4 )
		{
			line[ 0 ] = (byte)( line[ 0 ] * 0.7 );
			line[ 1 ] = (byte)( line[ 1 ] * 0.7 );
			line[ 2 ] = (byte)( line[ 2 ] * 0.7 );
		}
	}
}
}

FT_Library CLinuxFont::GetLibrary()
{
	std::lock_guard< std::mutex > lock( g_FTLibraryMutex );
	if( !g_FTLibrary )
	{
		if( FT_Init_FreeType( &g_FTLibrary ) != 0 )
		{
			Android_Log( 6 /* ANDROID_LOG_ERROR */, "Failed to initialize FreeType" );
			g_FTLibrary = nullptr;
		}
	}
	return g_FTLibrary;
}

void CLinuxFont::ShutdownLibrary()
{
	std::lock_guard< std::mutex > lock( g_FTLibraryMutex );
	if( g_FTLibrary )
	{
		FT_Done_FreeType( g_FTLibrary );
		g_FTLibrary = nullptr;
	}
}

CLinuxFont::CLinuxFont()
	: m_iTall( 0 ), m_iWeight( 0 ), m_iFlags( 0 ), m_iHeight( 0 ), m_iAscent( 0 ),
	  m_iMaxCharWidth( 0 ), m_iBlur( 0 ), m_iScanLines( 0 ), m_iDropShadowOffset( 0 ),
	  m_bUnderlined( false ), m_bAntiAliased( false ), m_bRotary( false ),
	  m_bAdditive( false ), m_bSymbol( false ), m_bValid( false ), m_Face( nullptr )
{
	m_szName[ 0 ] = '\0';
}

CLinuxFont::~CLinuxFont()
{
	if( m_Face )
	{
		FT_Done_Face( m_Face );
		m_Face = nullptr;
	}
}

bool CLinuxFont::ResolveFontFile( const char* windowsFontName, bool bold, bool symbol, char* out, size_t outSize ) const
{
	char dir[ 1024 ];
	GetFontDirectory( dir, sizeof( dir ) );

	const char* file = nullptr;
	if( symbol || ( windowsFontName && ContainsNoCase( windowsFontName, "marlett" ) ) )
		file = "marlett.ttf";
	else if( windowsFontName && ContainsNoCase( windowsFontName, "verdana" ) )
		file = bold ? "verdanab.ttf" : "verdana.ttf";
	else if( windowsFontName && ContainsNoCase( windowsFontName, "tahoma" ) )
		file = bold ? "tahomabd.ttf" : "tahoma.ttf";
	else if( windowsFontName && ContainsNoCase( windowsFontName, "arial" ) )
		file = bold ? "arialbd.ttf" : "arial.ttf";
	else if( windowsFontName && ContainsNoCase( windowsFontName, "dejavu" ) )
		file = bold ? "DejaVuSans-Bold.ttf" : "DejaVuSans.ttf";
	else
		// The Win32 build falls back to Tahoma for the "WenQuanYi Zen Hei"
		// foreign-language font and for any other unknown scheme family.
		file = bold ? "tahomabd.ttf" : "tahoma.ttf";

	auto tryDirFile = [&]( const char* name ) -> bool
	{
		if( !name || !*name )
			return false;
		if( dir[ 0 ] )
		{
			snprintf( out, outSize, "%s/%s", dir, name );
			if( FileExists( out ) )
				return true;
		}
		// The bundled files may also have been installed next to the engine.
		snprintf( out, outSize, "%s", name );
		return FileExists( out );
	};

	if( file && tryDirFile( file ) )
		return true;

	// If the specific bold face is unavailable, use the regular face of the
	// same family before falling back to the catch-all DejaVu face.
	if( windowsFontName && ContainsNoCase( windowsFontName, "verdana" ) && tryDirFile( "verdana.ttf" ) )
		return true;
	if( windowsFontName && ContainsNoCase( windowsFontName, "tahoma" ) && tryDirFile( "tahoma.ttf" ) )
		return true;
	if( windowsFontName && ContainsNoCase( windowsFontName, "arial" ) && tryDirFile( "arial.ttf" ) )
		return true;

	const char* bundled = bold ? Android_GetBoldFontPath() : Android_GetFontPath();
	if( bundled && *bundled )
	{
		snprintf( out, outSize, "%s", bundled );
		if( FileExists( out ) )
			return true;
	}

	const char* other = bold ? Android_GetFontPath() : Android_GetBoldFontPath();
	if( other && *other )
	{
		snprintf( out, outSize, "%s", other );
		if( FileExists( out ) )
			return true;
	}

	const char* const* fallbacks = bold ? kBoldFontFallbacks : kFontFallbacks;
	for( int i = 0; fallbacks[ i ]; ++i )
	{
		if( FileExists( fallbacks[ i ] ) )
		{
			snprintf( out, outSize, "%s", fallbacks[ i ] );
			return true;
		}
	}

	return false;
}

bool CLinuxFont::Create( const char* windowsFontName, int tall, int weight, int blur, int scanlines, int flags )
{
	memset( m_szName, 0, sizeof( m_szName ) );
	if( windowsFontName )
		strncpy( m_szName, windowsFontName, sizeof( m_szName ) - 1 );

	m_iTall = tall > 0 ? tall : 14;
	m_iWeight = weight;
	m_iFlags = flags;
	m_iBlur = blur;
	m_iScanLines = scanlines;
	m_iDropShadowOffset = ( flags & vgui2::ISurface::FONTFLAG_DROPSHADOW ) != 0 ? 1 : 0;
	m_bUnderlined = ( flags & vgui2::ISurface::FONTFLAG_UNDERLINE ) != 0;
	m_bAntiAliased = ( flags & vgui2::ISurface::FONTFLAG_ANTIALIAS ) != 0;
	m_bRotary = ( flags & vgui2::ISurface::FONTFLAG_ROTARY ) != 0;
	m_bAdditive = ( flags & vgui2::ISurface::FONTFLAG_ADDITIVE ) != 0;
	m_bSymbol = ( flags & vgui2::ISurface::FONTFLAG_SYMBOL ) != 0;
	m_bValid = false;

	// GDI's FW_SEMIBOLD (600) selects the bold face of Verdana/Arial, which is
	// what the CS 1.6 scheme uses for every "Default" font.
	const bool isBold = ( m_iWeight >= 600 ) ||
		( windowsFontName && ContainsNoCase( windowsFontName, "bold" ) );
	if( !EnsureFace( isBold ) )
		return false;

	if( ( flags & vgui2::ISurface::FONTFLAG_ITALIC ) != 0 && m_Face )
	{
		FT_Matrix matrix;
		matrix.xx = 0x10000;
		matrix.xy = 0x2000;  // ~11 degree slant
		matrix.yx = 0;
		matrix.yy = 0x10000;
		FT_Set_Transform( m_Face, &matrix, nullptr );
	}
	else if( m_Face )
	{
		FT_Set_Transform( m_Face, nullptr, nullptr );
	}

	// Win32 GDI uses the requested height as the cell height (tmHeight) for a
	// positive lfHeight. FreeType's pixel size is the em size, so scale it by
	// units_per_EM / face->height to make the line height match.
	m_iHeight = m_iTall + m_iDropShadowOffset;

	int ascent = F26Dot6ToInt( m_Face->size->metrics.ascender );
	if( ascent <= 0 || ascent > m_iHeight )
		ascent = ( m_iHeight * 83 ) / 100;
	if( ascent < 1 )
		ascent = 1;
	m_iAscent = ascent;

	m_iMaxCharWidth = F26Dot6ToInt( m_Face->size->metrics.max_advance );
	if( m_iMaxCharWidth < 1 )
		m_iMaxCharWidth = 1;

	m_bValid = true;
	return true;
}

bool CLinuxFont::EnsureFace( bool bold )
{
	if( m_Face )
		return true;

	FT_Library library = GetLibrary();
	if( !library )
		return false;

	char fontFile[ 1024 ];
	if( !ResolveFontFile( m_szName, bold, m_bSymbol, fontFile, sizeof( fontFile ) ) )
	{
		Android_Log( 6 /* ANDROID_LOG_ERROR */, "No usable font file for '%s'", m_szName );
		return false;
	}

	FT_Face face = nullptr;
	if( FT_New_Face( library, fontFile, 0, &face ) != 0 )
	{
		Android_Log( 6 /* ANDROID_LOG_ERROR */, "Could not load font '%s'", fontFile );
		return false;
	}

	double pixelSize = (double)m_iTall;
	if( face->units_per_EM > 0 && face->height > 0 )
		pixelSize = (double)m_iTall * (double)face->units_per_EM / (double)face->height;
	if( pixelSize < 1.0 )
		pixelSize = 1.0;

	FT_F26Dot6 charHeight = (FT_F26Dot6)( pixelSize * 64.0 + 0.5 );
	if( FT_Set_Char_Size( face, 0, charHeight, 72, 72 ) != 0 )
	{
		if( FT_Set_Pixel_Sizes( face, 0, (FT_UInt)m_iTall ) != 0 )
		{
			FT_Done_Face( face );
			return false;
		}
	}

	m_Face = face;
	return true;
}

FT_ULong CLinuxFont::MapChar( int ch ) const
{
	const FT_ULong code = (FT_ULong)(unsigned int)ch;
	if( !m_Face )
		return code;

	if( m_bSymbol || ( m_iFlags & vgui2::ISurface::FONTFLAG_SYMBOL ) )
	{
		if( ch >= 0x20 && ch <= 0xFF && FT_Get_Char_Index( m_Face, code ) == 0 )
			return (FT_ULong)( 0xF000 + ch );
	}
	return code;
}

FT_Int32 CLinuxFont::GetLoadFlags( int ch, bool render ) const
{
	FT_Int32 loadFlags = FT_LOAD_DEFAULT;
	// Match Win32: only Latin characters are antialiased; if the font has no
	// antialias flag GDI renders a crisp monochrome bitmap.
	const bool antialias = m_bAntiAliased && ch <= 0x00FF;
	loadFlags |= antialias ? FT_LOAD_TARGET_NORMAL : FT_LOAD_TARGET_MONO;
	if( render )
		loadFlags |= FT_LOAD_RENDER;
	return loadFlags;
}

void CLinuxFont::GetCharABCWidths( int ch, int& a, int& b, int& c )
{
	a = b = c = 0;
	if( !m_Face || !m_Face->size )
	{
		b = m_iMaxCharWidth;
		return;
	}

	const FT_ULong mapped = MapChar( ch );
	if( FT_Load_Char( m_Face, mapped, FT_LOAD_DEFAULT ) != 0 )
	{
		b = m_iMaxCharWidth;
		return;
	}

	const FT_GlyphSlot slot = m_Face->glyph;
	const int advance = F26Dot6ToInt( slot->metrics.horiAdvance );
	a = F26Dot6ToInt( slot->metrics.horiBearingX );
	b = F26Dot6ToInt( slot->metrics.width );
	if( b <= 0 )
		b = advance > 0 ? advance : m_iMaxCharWidth;

	c = advance - a - b;
	if( m_iBlur != 0 )
	{
		a -= m_iBlur;
		b += m_iBlur * 2 + m_iDropShadowOffset;
		c -= m_iBlur + m_iDropShadowOffset;
	}
}

void CLinuxFont::GetCharRGBA( int ch, int rgbaX, int rgbaY, int rgbaWide, int rgbaTall, byte* prgba )
{
	if( !prgba || rgbaWide <= 0 || rgbaTall <= 0 )
		return;

	memset( prgba, 0, (size_t)rgbaWide * rgbaTall * 4 );
	if( !m_Face || !m_Face->glyph || ch == '\t' )
		return;

	// GetCharABCWidths reloads the glyph slot with FT_LOAD_DEFAULT. Do that
	// before rendering, otherwise it invalidates the rendered bitmap buffer.
	int a, b, c;
	GetCharABCWidths( ch, a, b, c );

	const FT_ULong mapped = MapChar( ch );
	if( FT_Load_Char( m_Face, mapped, GetLoadFlags( ch, true ) ) != 0 )
		return;

	if( !m_Face->glyph )
		return;

	FT_Bitmap& bitmap = m_Face->glyph->bitmap;
	if( bitmap.buffer && bitmap.rows && bitmap.width )
	{
		// VGUI draws the glyph with the pen at (0, ascent) and applies A/C
		// spacing itself, so shift by the left side bearing here.
		const int originX = rgbaX + m_Face->glyph->bitmap_left - a;
		const int originY = rgbaY + m_iAscent - m_Face->glyph->bitmap_top;

		for( unsigned int row = 0; row < bitmap.rows; ++row )
		{
			const int y = originY + (int)row;
			if( y < rgbaY || y >= rgbaY + rgbaTall )
				continue;

			const byte* src = bitmap.buffer + (size_t)row * bitmap.pitch;
			for( unsigned int col = 0; col < bitmap.width; ++col )
			{
				const int x = originX + (int)col;
				if( x < rgbaX || x >= rgbaX + rgbaWide )
					continue;

				byte alpha;
				if( bitmap.pixel_mode == FT_PIXEL_MODE_MONO )
					alpha = ( src[ col >> 3 ] & ( 0x80 >> ( col & 7 ) ) ) ? 255 : 0;
				else
					alpha = src[ col ];

				if( !alpha )
					continue;

				byte* dst = prgba + ( (size_t)y * rgbaWide + x ) * 4;
				dst[ 0 ] = dst[ 1 ] = dst[ 2 ] = 255;
				dst[ 3 ] = alpha;
			}
		}
	}

	if( m_bUnderlined || ( m_iFlags & vgui2::ISurface::FONTFLAG_STRIKEOUT ) )
	{
		const int lineY = m_bUnderlined
			? rgbaY + m_iAscent + 1
			: rgbaY + m_iAscent / 2;
		if( lineY >= rgbaY && lineY < rgbaY + rgbaTall )
		{
			const int advance = F26Dot6ToInt( m_Face->glyph->metrics.horiAdvance );
			for( int x = 0; x < advance && x < rgbaWide; ++x )
			{
				byte* dst = prgba + ( (size_t)( lineY - rgbaY ) * rgbaWide + x ) * 4;
				dst[ 0 ] = dst[ 1 ] = dst[ 2 ] = 255;
				dst[ 3 ] = 255;
			}
		}
	}

	if( m_iDropShadowOffset )
	{
		const int charWide = m_bUnderlined ? rgbaWide : b;
		const int charTall = m_iHeight;
		ApplyDropShadow( rgbaWide, rgbaTall, charWide, charTall, m_iDropShadowOffset, prgba );
	}

	ApplyScanlines( rgbaWide, rgbaTall, m_iScanLines, prgba );

	// Rotary glyphs are only used by a few debug/credits screens; keep the
	// cell intact rather than corrupting it.
	(void)m_bRotary;
	(void)m_bAdditive;
}

bool CLinuxFont::IsEqualTo( const char* windowsFontName, int tall, int weight, int blur, int scanlines, int flags )
{
	if( !windowsFontName )
		return false;
	return m_iTall == tall && m_iWeight == weight && m_iFlags == flags &&
		m_iBlur == blur && m_iScanLines == scanlines &&
		stricmp( m_szName, windowsFontName ) == 0;
}

bool CLinuxFont::IsValid() { return m_bValid; }
const char* CLinuxFont::GetName() { return m_szName; }
int CLinuxFont::GetHeight() { return m_iHeight; }
int CLinuxFont::GetAscent() { return m_iAscent; }
int CLinuxFont::GetMaxCharWidth() { return m_iMaxCharWidth; }
int CLinuxFont::GetFlags() { return m_iFlags; }
bool CLinuxFont::GetUnderlined() { return m_bUnderlined; }

bool CLinuxFont::HasChar( int ch )
{
	if( !m_Face || ch < 0 )
		return false;
	return FT_Get_Char_Index( m_Face, MapChar( ch ) ) != 0;
}
