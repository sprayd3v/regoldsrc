// xash49_delta.cpp
// Xash3D FWGS protocol 49 delta table decoder/encoder. The server streams field
// descriptions (svc_deltatable) during signon; field indices follow Xash3D's
// field tables and are translated to our struct offsets in xash49_fields.h.

#include "quakedef.h"
#include "common.h"
#include "event_args.h"
#include "entity_state.h"
#include "usercmd.h"
#include "weaponinfo.h"
#include "pm_shared/pm_movevars.h"
#include "delta.h"
#include "android_support.h"
#include "xash49.h"
#include "xash49_fields.h"

#include <cmath>

#define X49_MAX_DELTA_TABLES 8
#define X49_MAX_DELTA_FIELDS 128

struct X49DeltaField
{
	int nameIndex;
	int offset;
	int size;
	int flags;      // our delta flags (DT_BYTE..DT_STRING + DT_SIGNED)
	int bits;
	float multiplier;
	float post_multiplier;
};

struct X49DeltaTable
{
	int numFields;
	X49DeltaField fields[X49_MAX_DELTA_FIELDS];
};

static X49DeltaTable s_tables[X49_MAX_DELTA_TABLES];

void X49_DeltaResetTables( void )
{
	memset( s_tables, 0, sizeof( s_tables ) );
}

bool X49_DeltaTableReady( int tableIndex )
{
	return tableIndex >= 0 && tableIndex < X49_MAX_DELTA_TABLES && s_tables[tableIndex].numFields > 0;
}

static const X49FieldDesc* X49_GetFieldTable( int tableIndex, int* count )
{
	*count = 0;
	switch( tableIndex )
	{
	case 0: *count = ARRAYSIZE( x49_ev_fields ); return x49_ev_fields;
	case 1: *count = ARRAYSIZE( x49_pm_fields ); return x49_pm_fields;
	case 2: *count = ARRAYSIZE( x49_cmd_fields ); return x49_cmd_fields;
	case 3: *count = ARRAYSIZE( x49_cd_fields ); return x49_cd_fields;
	case 4: *count = ARRAYSIZE( x49_wd_fields ); return x49_wd_fields;
	case 5:
	case 6:
	case 7: *count = ARRAYSIZE( x49_ent_fields ); return x49_ent_fields;
	default: return nullptr;
	}
}

static int X49_ToLocalFlags( int xashFlags )
{
	int flags = xashFlags & 0xFF; // DT_BYTE..DT_STRING
	if( xashFlags & ( 1 << 8 ))   // Xash DT_SIGNED
		flags |= DT_SIGNED;       // engine DT_SIGNED is bit 31
	return flags;
}

void X49_ParseDeltaTableField( void )
{
	int tableIndex = (int)X49_ReadUBits( 4 );
	int nameIndex = (int)X49_ReadUBits( 8 );
	int xashFlags = (int)X49_ReadUBits( 10 );
	int bits = (int)X49_ReadUBits( 5 ) + 1;

	float mul = 1.0f;
	float postMul = 1.0f;
	if( X49_ReadOneBit() )
	{
		uint32 u = X49_ReadUBits( 32 );
		union { uint32 u; float f; } c;
		c.u = u;
		mul = c.f;
	}
	if( X49_ReadOneBit() )
	{
		uint32 u = X49_ReadUBits( 32 );
		union { uint32 u; float f; } c;
		c.u = u;
		postMul = c.f;
	}

	if( tableIndex < 0 || tableIndex >= X49_MAX_DELTA_TABLES )
	{
		Android_Log( 6, "X49_DELTA invalid table %d nameIndex=%d", tableIndex, nameIndex );
		return;
	}

	int fieldCount = 0;
	const X49FieldDesc* fields = X49_GetFieldTable( tableIndex, &fieldCount );
	if( !fields || nameIndex < 0 || nameIndex >= fieldCount )
	{
		Android_Log( 6, "X49_DELTA invalid field table=%d nameIndex=%d/%d", tableIndex, nameIndex, fieldCount );
		return;
	}

	// The engine may occasionally send a field name not present in our CRC
	// version of a mod; we still must keep a placeholder so field ordering and
	// bit consumption stay aligned.
	if( fields[nameIndex].offset < 0 )
	{
		// Unknown/unsupported field (e.g. Xash-only movevars extras). Keep a
		// placeholder with offset -1 so its bits are read and discarded.
	}

	int flags = X49_ToLocalFlags( xashFlags );
	X49DeltaTable& table = s_tables[tableIndex];

	// Delta_AddField updates existing fields with the same name rather than
	// appending duplicates.
	int existing = -1;
	for( int i = 0; i < table.numFields; i++ )
	{
		if( table.fields[i].nameIndex == nameIndex )
		{
			existing = i;
			break;
		}
	}

	if( existing >= 0 )
	{
		X49DeltaField& f = table.fields[existing];
		f.flags = flags;
		f.bits = bits;
		f.multiplier = mul;
		f.post_multiplier = postMul;
		return;
	}

	if( table.numFields >= X49_MAX_DELTA_FIELDS )
	{
		Android_Log( 6, "X49_DELTA table %d overflow", tableIndex );
		return;
	}

	X49DeltaField& f = table.fields[table.numFields++];
	f.nameIndex = nameIndex;
	f.offset = fields[nameIndex].offset;
	f.size = fields[nameIndex].size;
	f.flags = flags;
	f.bits = bits;
	f.multiplier = mul;
	f.post_multiplier = postMul;

	if( table.numFields <= 4 || table.numFields == 128 )
		Android_Log( 4, "X49_DELTA table=%d field#%d off=%d size=%d flags=0x%x bits=%d mul=%.3f post=%.3f",
			tableIndex, table.numFields - 1, f.offset, f.size, f.flags, f.bits, f.multiplier, f.post_multiplier );
}

static inline float X49_UIntAsFloat( uint32 u )
{
	union { uint32 u; float f; } c;
	c.u = u;
	return c.f;
}

static inline uint32 X49_FloatAsUInt( float f )
{
	union { uint32 u; float f; } c;
	c.f = f;
	return c.u;
}

static double X49_IntegerToDouble( uint32 v, bool bSigned )
{
	return bSigned ? (double)(int32)v : (double)v;
}

static uint32 X49_IntegerFromDouble( double v, bool bSigned )
{
	if( bSigned )
	{
		if( v < -2147483648.0 ) v = -2147483648.0;
		if( v > 2147483647.0 ) v = 2147483647.0;
		return (uint32)(int32)v;
	}
	if( v < 0.0 ) v = 0.0;
	if( v > 4294967295.0 ) v = 4294967295.0;
	return (uint32)v;
}

static uint32 X49_PostMultiplyInteger( const X49DeltaField& f, uint32 v, bool bSigned )
{
	if( f.multiplier == 1.0f && f.post_multiplier == 1.0f )
		return v;
	double d = X49_IntegerToDouble( v, bSigned );
	if( f.multiplier != 1.0f ) d /= f.multiplier;
	if( f.post_multiplier != 1.0f ) d *= f.post_multiplier;
	return X49_IntegerFromDouble( d, bSigned );
}

static int X49_ClampInteger( const X49DeltaField& f, int value, int signbit )
{
	if( f.bits < 32 )
	{
		int signbits = f.bits - signbit;
		int maxnum = ( 1 << signbits ) - 1;
		if( value > maxnum )
			value = maxnum;
		else if( signbit && value < -maxnum - 1 )
			value = -maxnum - 1;
	}
	return value;
}

static uint32 X49_PreMultiplyInteger( const X49DeltaField& f, uint32 v, bool bSigned )
{
	if( f.multiplier == 1.0f )
		return v;
	double d = X49_IntegerToDouble( v, bSigned ) * f.multiplier;
	return X49_IntegerFromDouble( d, bSigned );
}

static void X49_CopyField( const X49DeltaField& f, const byte* from, byte* to )
{
	if( f.offset < 0 || !from || !to )
		return;

	const byte* src = from + f.offset;
	byte* dst = to + f.offset;
	const int type = f.flags & ~DT_SIGNED;

	if( type == DT_BYTE )
		*dst = *src;
	else if( type == DT_SHORT )
		memcpy( dst, src, 2 );
	else if( type == DT_INTEGER || type == DT_FLOAT || type == DT_ANGLE ||
		type == DT_TIMEWINDOW_8 || type == DT_TIMEWINDOW_BIG )
		memcpy( dst, src, 4 );
	else if( type == DT_STRING )
	{
		int maxSize = f.size > 0 ? f.size : 0;
		int i = 0;
		if( maxSize > 0 )
		{
			while( i < maxSize - 1 && src[i] )
			{
				dst[i] = src[i];
				i++;
			}
			dst[i] = 0;
		}
	}
}

static void X49_ReadField( const X49DeltaField& f, byte* to, double timebase )
{
	const bool bSigned = ( f.flags & DT_SIGNED ) != 0;
	const int type = f.flags & ~DT_SIGNED;
	byte scratch[256];
	byte* dst = ( f.offset >= 0 && to && f.offset < 8192 ) ? ( to + f.offset ) : scratch;
	int dstSize = ( f.offset >= 0 && f.size > 0 ) ? f.size : (int)sizeof( scratch );

	if( dst == scratch )
		memset( scratch, 0, sizeof( scratch ) );

	if( type == DT_BYTE )
	{
		uint32 v = bSigned ? (uint32)X49_ReadSBits( f.bits ) : X49_ReadUBits( f.bits );
		v = X49_PostMultiplyInteger( f, v, bSigned );
		if( bSigned ) *(int8*)dst = (int8)v;
		else *dst = (byte)v;
	}
	else if( type == DT_SHORT )
	{
		uint32 v = bSigned ? (uint32)X49_ReadSBits( f.bits ) : X49_ReadUBits( f.bits );
		v = X49_PostMultiplyInteger( f, v, bSigned );
		if( bSigned ) *(int16*)dst = (int16)v;
		else *(uint16*)dst = (uint16)v;
	}
	else if( type == DT_INTEGER )
	{
		uint32 v = bSigned ? (uint32)X49_ReadSBits( f.bits ) : X49_ReadUBits( f.bits );
		v = X49_PostMultiplyInteger( f, v, bSigned );
		memcpy( dst, &v, 4 );
	}
	else if( type == DT_FLOAT )
	{
		uint32 raw = bSigned ? (uint32)X49_ReadSBits( f.bits ) : X49_ReadUBits( f.bits );
		double d = bSigned ? (double)(int32)raw : (double)raw;
		if( f.multiplier != 1.0f ) d /= f.multiplier;
		if( f.post_multiplier != 1.0f ) d *= f.post_multiplier;
		float fl = (float)d;
		memcpy( dst, &fl, 4 );
	}
	else if( type == DT_ANGLE )
	{
		uint32 raw = X49_ReadUBits( f.bits );
		float fl = (float)raw * ( 360.0f / (float)( 1u << f.bits ) );
		memcpy( dst, &fl, 4 );
	}
	else if( type == DT_TIMEWINDOW_8 )
	{
		int32 raw = X49_ReadSBits( f.bits );
		float fl = (float)( ( timebase * 100.0 - (double)raw ) / 100.0 );
		memcpy( dst, &fl, 4 );
	}
	else if( type == DT_TIMEWINDOW_BIG )
	{
		int32 raw = X49_ReadSBits( f.bits );
		float fl = (float)( ( timebase * f.multiplier - (double)raw ) / ( f.multiplier != 0.0f ? f.multiplier : 1.0f ) );
		memcpy( dst, &fl, 4 );
	}
	else if( type == DT_STRING )
	{
		int i = 0;
		for( ;; )
		{
			int c = (int)X49_ReadUBits( 8 );
			if( i < dstSize - 1 )
				dst[i++] = (byte)c;
			if( !c )
				break;
		}
		if( dstSize > 0 )
			dst[dstSize - 1] = 0;
	}
	else
	{
		// Unknown type: consume the nominal bit count to stay aligned.
		if( f.flags & ( DT_BYTE | DT_SHORT | DT_INTEGER | DT_FLOAT | DT_ANGLE | DT_TIMEWINDOW_8 | DT_TIMEWINDOW_BIG ) )
			X49_ReadUBits( f.bits );
	}
}

void X49_ReadDeltaFields( int tableIndex, void* from, void* to, int nBufSize, double timebase )
{
	if( tableIndex < 0 || tableIndex >= X49_MAX_DELTA_TABLES )
		return;

	X49DeltaTable& table = s_tables[tableIndex];
	for( int i = 0; i < table.numFields; i++ )
	{
		X49DeltaField& f = table.fields[i];

		if( f.offset < 0 || f.offset >= nBufSize )
		{
			// Unsupported field: consume presence bit and value if present.
			if( X49_ReadOneBit() )
			{
				X49DeltaField dummy = f;
				dummy.offset = -1;
				X49_ReadField( dummy, nullptr, timebase );
			}
			continue;
		}

		if( !X49_ReadOneBit() )
		{
			X49_CopyField( f, (const byte*)from, (byte*)to );
			continue;
		}
		X49_ReadField( f, (byte*)to, timebase );
	}
}

static bool X49_CompareField( const X49DeltaField& f, const byte* from, const byte* to )
{
	if( f.offset < 0 || !from || !to )
		return true; // inactive: treat as identical

	const byte* a = from + f.offset;
	const byte* b = to + f.offset;
	const int type = f.flags & ~DT_SIGNED;

	if( type == DT_BYTE || type == DT_SHORT || type == DT_INTEGER || type == DT_FLOAT ||
		type == DT_ANGLE || type == DT_TIMEWINDOW_8 || type == DT_TIMEWINDOW_BIG )
	{
		int bytes = ( type == DT_BYTE ) ? 1 : ( type == DT_SHORT ) ? 2 : 4;
		if( !memcmp( a, b, bytes ) )
			return true;
		// For numeric floats/integers with multiplier, compare quantized values
		if( type == DT_FLOAT )
		{
			float fa, fb;
			memcpy( &fa, a, 4 );
			memcpy( &fb, b, 4 );
			int ia = (int)( (double)fa * f.multiplier );
			int ib = (int)( (double)fb * f.multiplier );
			return ia == ib;
		}
		if( type == DT_FLOAT || type == DT_ANGLE )
			return false;
		return false;
	}
	if( type == DT_STRING )
	{
		if( !a[0] && !b[0] )
			return true;
		return Q_strncmp( (const char*)a, (const char*)b, f.size > 0 ? f.size : 1 ) == 0;
	}
	return true;
}

static void X49_WriteFieldValue( X49BitWriter& w, const X49DeltaField& f, const byte* to, double timebase )
{
	if( f.offset < 0 || !to )
		return;

	const bool bSigned = ( f.flags & DT_SIGNED ) != 0;
	const int type = f.flags & ~DT_SIGNED;
	const int signbit = bSigned ? 1 : 0;
	const byte* src = to + f.offset;

	if( type == DT_BYTE || type == DT_SHORT || type == DT_INTEGER )
	{
		uint32 v = 0;
		if( type == DT_BYTE )
			v = bSigned ? (uint32)*(const int8*)src : (uint32)*src;
		else if( type == DT_SHORT )
			v = bSigned ? (uint32)*(const int16*)src : (uint32)*(const uint16*)src;
		else
			v = bSigned ? (uint32)*(const int32*)src : *(const uint32*)src;
		v = X49_PreMultiplyInteger( f, v, bSigned );
		int sv = X49_ClampInteger( f, (int)v, signbit );
		if( bSigned )
			w.WriteSBits( sv, f.bits );
		else
			w.WriteUBits( (uint32)sv, f.bits );
	}
	else if( type == DT_FLOAT )
	{
		float fl;
		memcpy( &fl, src, 4 );
		int iv = (int)( (double)fl * f.multiplier );
		iv = X49_ClampInteger( f, iv, signbit );
		if( bSigned ) w.WriteSBits( iv, f.bits );
		else w.WriteUBits( (uint32)iv, f.bits );
	}
	else if( type == DT_ANGLE )
	{
		float fl;
		memcpy( &fl, src, 4 );
		uint32 shift = 1u << f.bits;
		int64_t d = (int64_t)( shift * fmod( (double)fl, 360.0 ) ) / 360;
		w.WriteUBits( (uint32)( d & ( shift - 1 ) ), f.bits );
	}
	else if( type == DT_TIMEWINDOW_8 )
	{
		float fl;
		memcpy( &fl, src, 4 );
		int dt = (int)floor( ( timebase - fl ) * 100.0 + 0.5 );
		dt = X49_ClampInteger( f, dt, 1 );
		w.WriteSBits( dt, f.bits );
	}
	else if( type == DT_TIMEWINDOW_BIG )
	{
		float fl;
		memcpy( &fl, src, 4 );
		int dt = (int)floor( ( timebase - fl ) * f.multiplier + 0.5 );
		dt = X49_ClampInteger( f, dt, 1 );
		w.WriteSBits( dt, f.bits );
	}
	else if( type == DT_STRING )
	{
		w.WriteString( (const char*)src );
	}
}

void X49_WriteDeltaFields( X49BitWriter* w, int tableIndex, const void* from, const void* to, int nBufSize, double timebase )
{
	(void)nBufSize;
	if( !w || tableIndex < 0 || tableIndex >= X49_MAX_DELTA_TABLES )
		return;

	X49DeltaTable& table = s_tables[tableIndex];
	for( int i = 0; i < table.numFields; i++ )
	{
		const X49DeltaField& f = table.fields[i];
		if( f.offset < 0 || X49_CompareField( f, (const byte*)from, (const byte*)to ) )
		{
			w->WriteOneBit( 0 );
			continue;
		}
		w->WriteOneBit( 1 );
		X49_WriteFieldValue( *w, f, (const byte*)to, timebase );
	}
}
