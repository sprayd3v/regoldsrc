#include "quakedef.h"
#include "wad.h"

#ifdef __ANDROID__
#include "android_support.h"
#include <sys/stat.h>
#include <errno.h>
#include <stdio.h>
#endif

static wadlist_t wads[ 2 ];

void SwapPic( qpic_t* pic );

/*
==================
W_CleanupName

Lowercases name and pads with spaces and a terminating 0 to the length of
lumpinfo_t->name.
Used so lumpname lookups can proceed rapidly by comparing 4 chars at a time
Space padding is so names can be printed nicely in tables.
Can safely be performed in place.
==================
*/
void W_CleanupName(const char* in, char* out)
{
	int i;
	int c;

	for (i = 0; i < 16; i++)
	{
		c = in[i];
		if (!c)
			break;
		if (c >= 'A' && c <= 'Z')
			c += 'a' - 'A';
		out[i] = c;
	}
	if (i < 16)
		Q_memset(&out[i], 0, 16 - i);
}



#ifdef __ANDROID__
// The normal search paths occasionally fail on scoped-storage builds even when
// the file is visible to java.io.File. Try the known absolute locations too,
// and log exactly what the native process can see.
static byte* W_LoadWadFileDirect( const char* filename )
{
	const char* base = Android_GetGamePath();
	if( !base || !*base )
		return nullptr;

	const char* game = com_gamedir[ 0 ] ? com_gamedir : "valve";

	char formats[ 5 ][ 512 ];
	snprintf( formats[ 0 ], sizeof( formats[ 0 ] ), "%s/%s/%s", base, game, filename );
	snprintf( formats[ 1 ], sizeof( formats[ 1 ] ), "%s/valve/%s", base, filename );
	snprintf( formats[ 2 ], sizeof( formats[ 2 ] ), "%s/cstrike/%s", base, filename );
	snprintf( formats[ 3 ], sizeof( formats[ 3 ] ), "%s/%s", base, filename );
	snprintf( formats[ 4 ], sizeof( formats[ 4 ] ), "/storage/emulated/0/Half-Life/%s/%s", game, filename );

	for( const auto& fmt : formats )
	{
		struct stat st;
		const int rc = stat( fmt, &st );
		Android_Log( 4, "WAD_DIRECT_PROBE %s exists=%d size=%lld errno=%d",
			fmt,
			rc == 0 && S_ISREG( st.st_mode ) ? 1 : 0,
			rc == 0 ? static_cast<long long>( st.st_size ) : -1LL,
			rc == 0 ? 0 : errno );

		if( rc != 0 || !S_ISREG( st.st_mode ) || st.st_size <= 0 )
			continue;

		FILE* f = fopen( fmt, "rb" );
		if( !f )
		{
			Android_Log( 4, "WAD_DIRECT_OPEN_FAIL %s errno=%d", fmt, errno );
			continue;
		}

		byte* buffer = reinterpret_cast<byte*>( Hunk_AllocName( static_cast<int>( st.st_size ) + 1, const_cast<char*>( filename ) ) );
		if( !buffer )
		{
			fclose( f );
			return nullptr;
		}

		const size_t got = fread( buffer, 1, static_cast<size_t>( st.st_size ), f );
		fclose( f );
		if( got != static_cast<size_t>( st.st_size ) )
		{
			Android_Log( 4, "WAD_DIRECT_SHORT_READ %s got=%zu want=%lld",
				fmt, got, static_cast<long long>( st.st_size ) );
			continue;
		}

		buffer[ got ] = '\0';
		Android_Log( 4, "WAD_DIRECT_OK %s size=%lld", fmt, static_cast<long long>( got ) );
		return buffer;
	}

	return nullptr;
}
#endif

/*
====================
W_LoadWadFile
====================
*/
int W_LoadWadFile( const char* filename )
{
	lumpinfo_t		*lump_p;
	wadinfo_t		*header;
	unsigned		i;
	int				infotableofs;

	int iWadIndex;

	if( !wads[ 0 ].loaded )
		iWadIndex = 0;
	else if( !wads[ 1 ].loaded )
		iWadIndex = 1;
	else
	{
		Con_Printf( const_cast<char*>("No room for wad %s\n"), filename );
		return -1;
	}

	wadlist_t* pList = &wads[ iWadIndex ];

	pList->wad_base = COM_LoadHunkFile( (char*)filename );
#ifdef __ANDROID__
	if( !pList->wad_base )
	{
		Android_Log( 4, "WAD_FS_FAIL file=%s base=%s game=%s",
			filename, Android_GetGamePath(), com_gamedir );
		pList->wad_base = W_LoadWadFileDirect( filename );
	}
#endif
	if( !pList->wad_base )
	{
		if( iWadIndex == 0 )
			Sys_Error( "W_LoadWadFile: couldn't load %s", filename );

		Con_Printf( const_cast<char*>("WARNING:  W_LoadWadFile, couldn't load %s\n"), filename );
		return -1;
	}

	Q_strncpy( pList->wadname, filename, ARRAYSIZE( pList->wadname ) );

	pList->loaded = true;

	header = ( wadinfo_t * ) pList->wad_base;

	if( header->identification[ 0 ] != 'W'
		|| header->identification[ 1 ] != 'A'
		|| header->identification[ 2 ] != 'D'
		|| header->identification[ 3 ] != '3' )
		Sys_Error( "Wad file %s doesn't have WAD3 id\n", filename );

	pList->wad_numlumps = LittleLong( header->numlumps );
	infotableofs = LittleLong( header->infotableofs );
	pList->wad_lumps = ( lumpinfo_t * ) ( pList->wad_base + infotableofs );

	for( i = 0, lump_p = pList->wad_lumps; i<static_cast<unsigned int>( pList->wad_numlumps ); i++, lump_p++ )
	{
		lump_p->filepos = LittleLong( lump_p->filepos );
		lump_p->size = LittleLong( lump_p->size );
		W_CleanupName( lump_p->name, lump_p->name );
		if( lump_p->type == TYP_QPIC )
			SwapPic( ( qpic_t * ) ( pList->wad_base + lump_p->filepos ) );
	}

	return iWadIndex;
}


/*
=============
W_GetLumpinfo
=============
*/
lumpinfo_t* W_GetLumpinfo( int wad, const char* name, bool doerror )
{
	int		i;
	lumpinfo_t	*lump_p;
	char	clean[ 16 ];

	W_CleanupName( name, clean );

	for( lump_p = wads[ wad ].wad_lumps, i = 0; i<wads[ wad ].wad_numlumps; i++, lump_p++ )
	{
		if( !strcmp( clean, lump_p->name ) )
			return lump_p;
	}

	if( doerror )
		Sys_Error( "W_GetLumpinfo: %s not found", name );

	return nullptr;
}

void* W_GetLumpName( int wad, const char* name )
{
	lumpinfo_t	*lump;

	lump = W_GetLumpinfo( wad, name, true );

	return ( void * ) ( wads[ wad ].wad_base + lump->filepos );
}

void* W_GetLumpNum( int wad, int num )
{
	lumpinfo_t	*lump;

	if( num < 0 || num > wads[ wad ].wad_numlumps )
		Sys_Error( "W_GetLumpNum: bad number: %i", num );

	lump = wads[ wad ].wad_lumps + num;

	return ( void * ) ( wads[ wad ].wad_base + lump->filepos );
}

/*
=============================================================================

automatic byte swapping

=============================================================================
*/

void SwapPic( qpic_t* pic )
{
	pic->width = LittleLong( pic->width );
	pic->height = LittleLong( pic->height );
}

void W_Shutdown()
{
	if( wads[ 0 ].loaded )
	{
		memset( &wads[ 0 ], 0, sizeof( wads[ 0 ] ) );

		if( wads[ 1 ].loaded )
		{
			memset( &wads[ 1 ], 0, sizeof( wads[ 1 ] ) );
		}
	}
}
