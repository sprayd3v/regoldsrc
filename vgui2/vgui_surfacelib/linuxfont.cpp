// linuxfont.cpp - font implementation for Android/Linux (no FreeType yet).
#include "linuxfont.h"

#include <string.h>

CLinuxFont::CLinuxFont()
	: m_iTall(0), m_iWeight(0), m_iFlags(0), m_iHeight(0), m_iAscent(0),
	  m_iMaxCharWidth(0), m_bUnderlined(false), m_bValid(false)
{
	m_szName[0] = '\0';
}

CLinuxFont::~CLinuxFont() = default;

bool CLinuxFont::Create( const char* windowsFontName, int tall, int weight, int blur, int scanlines, int flags )
{
	(void)blur; (void)scanlines;
	memset( m_szName, 0, sizeof( m_szName ) );
	if ( windowsFontName )
		strncpy( m_szName, windowsFontName, sizeof( m_szName ) - 1 );

	m_iTall = tall;
	m_iWeight = weight;
	m_iFlags = flags;
	m_iHeight = tall > 0 ? tall : 14;
	m_iAscent = m_iHeight * 3 / 4;
	m_iMaxCharWidth = m_iHeight * 3 / 4;
	if ( m_iMaxCharWidth < 1 ) m_iMaxCharWidth = 1;
	m_bUnderlined = ( flags & ( 1 << 0 ) ) != 0; // approximate FONT_UNDERLINE
	m_bValid = true;
	return true;
}

void CLinuxFont::GetCharABCWidths( int ch, int& a, int& b, int& c )
{
	(void)ch;
	a = 0;
	b = m_iMaxCharWidth;
	c = 0;
}

void CLinuxFont::GetCharRGBA( int ch, int rgbaX, int rgbaY, int rgbaWide, int rgbaTall, byte* prgba )
{
	(void)rgbaX; (void)rgbaY;
	if ( !prgba || rgbaWide <= 0 || rgbaTall <= 0 )
		return;

	memset( prgba, 0, (size_t)rgbaWide * rgbaTall * 4 );

	const unsigned seed = (unsigned)ch * 2654435761u;
	for ( int y = 0; y < rgbaTall; ++y )
	{
		for ( int x = 0; x < rgbaWide; ++x )
		{
			bool on = ( x == 0 || y == 0 || x == rgbaWide - 1 || y == rgbaTall - 1 ) ||
			          ( ( ( x * 7 + y * 3 + (int)seed ) % 13 ) < 5 );
			if ( on )
			{
				byte* p = prgba + ( (size_t)y * rgbaWide + x ) * 4;
				p[0] = p[1] = p[2] = (byte)255;
				p[3] = (byte)255;
			}
		}
	}
}

bool CLinuxFont::IsEqualTo( const char* windowsFontName, int tall, int weight, int blur, int scanlines, int flags )
{
	(void)blur; (void)scanlines; (void)flags;
	if ( !windowsFontName )
		return false;
	return m_iTall == tall && m_iWeight == weight && strcmp( m_szName, windowsFontName ) == 0;
}

bool CLinuxFont::IsValid() { return m_bValid; }
const char* CLinuxFont::GetName() { return m_szName; }
int CLinuxFont::GetHeight() { return m_iHeight; }
int CLinuxFont::GetAscent() { return m_iAscent; }
int CLinuxFont::GetMaxCharWidth() { return m_iMaxCharWidth; }
int CLinuxFont::GetFlags() { return m_iFlags; }
bool CLinuxFont::GetUnderlined() { return m_bUnderlined; }
bool CLinuxFont::HasChar( int ch ) { return ch >= 32; }