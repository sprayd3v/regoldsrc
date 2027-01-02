#include "quakedef.h"

#include "BaseUI_Interface.h"
#include "BaseUISurface.h"
#include "FontTextureCache.h"
#include "vgui2/vgui_surfacelib/FontManager.h"
#if defined(__ANDROID__)
#include "vgui2/vgui_surfacelib/linuxfont.h"
#else
#include "vgui2/vgui_surfacelib/Win32Font.h"
#endif

bool CFontTextureCache::CacheEntryLessFunc( const cacheentry_t& lhs, const cacheentry_t& rhs )
{
	if( lhs.font < rhs.font )
		return true;

	if( lhs.font > rhs.font )
		return false;

	return lhs.wch < rhs.wch;
}

CFontTextureCache::CFontTextureCache()
	: m_CharCache( 0, 256, &CFontTextureCache::CacheEntryLessFunc )
	, m_PageList()
{
	cacheentry_t listHead;

	memset( &listHead, 0, sizeof( listHead ) );

	m_LRUListHeadIndex = m_CharCache.Insert( listHead );

	m_CharCache[ m_LRUListHeadIndex ].nextEntry = m_LRUListHeadIndex;
	m_CharCache[ m_LRUListHeadIndex ].prevEntry = m_LRUListHeadIndex;
}

CFontTextureCache::~CFontTextureCache()
{
}

bool CFontTextureCache::AllocatePageForChar( int charWide, int charTall, int& pageIndex, int& drawX, int& drawY, int& twide, int& ttall )
{
	pageIndex = m_PageList.Count() - 1;

	int iHeight;

	if( charTall <= 16 )
	{
		iHeight = 16;
	}
	else
	{
		iHeight = 0;

		for( int i = 0; i < 32 && iHeight < charTall; ++i )
		{
			iHeight = 1 << i;
		}
	}

	if( iHeight > 256 )
	{
		return false;
	}

	if( charWide <= 0 || iHeight <= 0 || charWide > 256 || iHeight > 256 )
		return false;

	// Reuse any existing page of the same height class that still has room.
	// The previous code only looked at the most recently allocated page, so
	// alternating between font heights (as the Options dialog does) allocated
	// a brand new 256x256 texture for almost every glyph. That burned GPU
	// memory and uploaded hundreds of textures on the first menu frame.
	page_t* pPage = nullptr;
	int foundPageIndex = -1;

	for( int i = 0; i < m_PageList.Count(); ++i )
	{
		page_t& candidate = m_PageList[ i ];
		if( candidate.fontHeight != iHeight )
			continue;

		int nextX = candidate.nextX;
		int nextY = candidate.nextY;

		if( nextX + charWide > candidate.wide )
		{
			nextX = 0;
			nextY += candidate.fontHeight;
		}

		if( nextY + iHeight > candidate.tall )
			continue;

		candidate.nextX = nextX + charWide;
		candidate.nextY = nextY;
		pPage = &candidate;
		foundPageIndex = i;
		break;
	}

	if( !pPage )
	{
		foundPageIndex = m_PageList.AddToTail();
		pPage = &m_PageList[ foundPageIndex ];

		pPage->textureID = staticSurface->CreateNewTextureID();
		pPage->fontHeight = iHeight;
		pPage->wide = 256;
		pPage->tall = 256;
		pPage->nextX = charWide;
		pPage->nextY = 0;

		byte rgba[ 256 * 256 * 4 ];
		memset( rgba, 0, sizeof( rgba ) );

		staticSurface->DrawSetTextureRGBAWithAlphaChannel(
			pPage->textureID,
			rgba,
			pPage->wide, pPage->tall,
			false
		);
	}

	pageIndex = foundPageIndex;
	// The cursor always advances by charWide, so the allocated X is the
	// updated cursor minus charWide (works for both fresh and wrapped rows).
	drawX = pPage->nextX - charWide;
	drawY = pPage->nextY;
	twide = pPage->wide;
	ttall = pPage->tall;

	return true;
}

bool CFontTextureCache::GetTextureForChar( vgui2::HFont font, wchar_t wch, int* textureID, float* texCoords )
{
	cacheentry_t cacheitem;

	memset( &cacheitem, 0, sizeof( cacheitem ) );

	cacheitem.font = font;
	cacheitem.wch = wch;

	auto index = m_CharCache.Find( cacheitem );

	if( index == m_CharCache.InvalidIndex() )
	{
		auto pFont = FontManager().GetFontForChar( font, wch );

		if( !pFont )
			return false;

		const auto fontTall = pFont->GetHeight();

		int a, b, c;

		pFont->GetCharABCWidths( wch, a, b, c );

		int fontWide = b;

		if( pFont->GetUnderlined() )
		{
			fontWide = a + b + c;
		}

		int page, drawX, drawY, twide, ttall;

		if( !AllocatePageForChar( fontWide, fontTall, page, drawX, drawY, twide, ttall ) )
			return false;

#ifndef _WIN32
		const auto size = 4 * fontWide * fontTall;

		auto pBuffer = reinterpret_cast<byte*>( stackalloc( size + 15 ) );
		
		auto pDest = AlignValue( pBuffer, 16 );
#else
		int size = fontWide * fontTall * 4;
		unsigned char* pDest = (unsigned char*)_alloca(size); // (size + 3) & ~3
#endif

		if( size >= 4 )
			memset( pDest, 0, size );

		pFont->GetCharRGBA( wch, 0, 0, fontWide, fontTall, pDest );

		if( page < 0 || page >= m_PageList.Count() || fontWide <= 0 || fontTall <= 0 ||
			drawX < 0 || drawY < 0 ||
			drawX + fontWide > twide || drawY + fontTall > ttall )
			return false;

		auto& pageData = m_PageList[ page ];

		staticSurface->DrawSetTexture( pageData.textureID );

		staticSurface->DrawSetSubTextureRGBA(
			pageData.textureID,
			drawX, drawY,
			pDest,
			fontWide, fontTall
		);

		cacheitem.page = page;

		cacheitem.texCoords[ 0 ] = static_cast<double>( drawX ) / (float)twide;
		cacheitem.texCoords[ 1 ] = static_cast<double>( drawY ) / (float)ttall;
		cacheitem.texCoords[ 2 ] = static_cast<double>( drawX + fontWide ) / (float)twide;
		cacheitem.texCoords[ 3 ] = static_cast<double>( drawY + fontTall ) / (float)ttall;

		index = m_CharCache.Insert( cacheitem );
	}

	const auto& cacheData = m_CharCache[ index ];
	const auto& pageData = m_PageList[ cacheData.page ];

	*textureID = pageData.textureID;

	texCoords[ 0 ] = cacheData.texCoords[ 0 ];
	texCoords[ 1 ] = cacheData.texCoords[ 1 ];
	texCoords[ 2 ] = cacheData.texCoords[ 2 ];
	texCoords[ 3 ] = cacheData.texCoords[ 3 ];

	return true;
}
