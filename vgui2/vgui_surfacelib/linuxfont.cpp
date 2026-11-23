// linuxfont.cpp - FreeType backed font implementation for Android/Linux.
#include "linuxfont.h"

#include <common/android_support.h>
#include <public/vgui/ISurface.h>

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
	  m_iMaxCharWidth( 0 ), m_bUnderlined( false ), m_bValid( false ), m_Face( nullptr )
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

const char* CLinuxFont::ChooseFontFile( bool bold ) const
{
	const char* bundled = bold ? Android_GetBoldFontPath() : Android_GetFontPath();
	if( bundled && *bundled )
		return bundled;

	// Fall back to the regular face when a bundled bold file was not provided.
	if( bold )
	{
		bundled = Android_GetFontPath();
		if( bundled && *bundled )
			return bundled;
	}

	const char* const* fallbacks = bold ? kBoldFontFallbacks : kFontFallbacks;
	for( int i = 0; fallbacks[ i ]; ++i )
	{
		FILE* f = fopen( fallbacks[ i ], "rb" );
		if( f )
		{
			fclose( f );
			return fallbacks[ i ];
		}
	}

	return nullptr;
}

bool CLinuxFont::Create( const char* windowsFontName, int tall, int weight, int blur, int scanlines, int flags )
{
	(void)blur;
	(void)scanlines;

	memset( m_szName, 0, sizeof( m_szName ) );
	if( windowsFontName )
		strncpy( m_szName, windowsFontName, sizeof( m_szName ) - 1 );

	m_iTall = tall > 0 ? tall : 14;
	m_iWeight = weight;
	m_iFlags = flags;
	m_bUnderlined = ( flags & vgui2::ISurface::FONTFLAG_UNDERLINE ) != 0;
	m_bValid = false;

	const bool isBold = ( m_iWeight >= 700 ) ||
		( windowsFontName && strstr( windowsFontName, "Bold" ) != nullptr );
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

	m_iHeight = (int)( m_Face->size->metrics.height >> 6 );
	if( m_iHeight < m_iTall )
		m_iHeight = m_iTall;

	m_iAscent = (int)( m_Face->size->metrics.ascender >> 6 );
	if( m_iAscent <= 0 || m_iAscent > m_iHeight )
		m_iAscent = ( m_iHeight * 3 ) / 4;

	m_iMaxCharWidth = (int)( m_Face->size->metrics.max_advance >> 6 );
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

	const char* fontFile = ChooseFontFile( bold );
	if( !fontFile )
		return false;

	FT_Face face = nullptr;
	if( FT_New_Face( library, fontFile, 0, &face ) != 0 )
	{
		Android_Log( 6 /* ANDROID_LOG_ERROR */, "Could not load font '%s'", fontFile );
		return false;
	}

	if( FT_Set_Pixel_Sizes( face, 0, (FT_UInt)m_iTall ) != 0 )
	{
		FT_Done_Face( face );
		return false;
	}

	m_Face = face;
	return true;
}

void CLinuxFont::GetCharABCWidths( int ch, int& a, int& b, int& c )
{
	a = b = c = 0;
	if( !m_Face || !m_Face->size )
	{
		b = m_iMaxCharWidth;
		return;
	}

	if( FT_Load_Char( m_Face, (FT_ULong)(unsigned int)ch, FT_LOAD_DEFAULT ) != 0 )
	{
		b = m_iMaxCharWidth;
		return;
	}

	const FT_GlyphSlot slot = m_Face->glyph;
	const int advance = (int)( slot->metrics.horiAdvance >> 6 );
	a = (int)( slot->metrics.horiBearingX >> 6 );
	b = (int)( slot->metrics.width >> 6 );
	if( b <= 0 )
		b = advance > 0 ? advance : m_iMaxCharWidth;

	c = advance - a - b;
	if( c < -1 )
		c = -1;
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

	const FT_Int32 loadFlags = FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL;
	if( FT_Load_Char( m_Face, (FT_ULong)(unsigned int)ch, loadFlags ) != 0 )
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
			const int advance = (int)( m_Face->glyph->metrics.horiAdvance >> 6 );
			for( int x = 0; x < advance && x < rgbaWide; ++x )
			{
				byte* dst = prgba + ( (size_t)lineY * rgbaWide + x ) * 4;
				dst[ 0 ] = dst[ 1 ] = dst[ 2 ] = 255;
				dst[ 3 ] = 255;
			}
		}
	}
}

bool CLinuxFont::IsEqualTo( const char* windowsFontName, int tall, int weight, int blur, int scanlines, int flags )
{
	(void)blur;
	(void)scanlines;
	if( !windowsFontName )
		return false;
	return m_iTall == tall && m_iWeight == weight && m_iFlags == flags &&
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
	return FT_Get_Char_Index( m_Face, (FT_ULong)ch ) != 0;
}
