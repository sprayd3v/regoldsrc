// xash49.cpp
// Xash3D FWGS protocol 49 client transport (connect handshake, bitstream
// netchan, fragmentation and delta table support). GoldSrc protocol 48 stays
// untouched and is still used for normal servers.

#include "quakedef.h"
#include "client.h"
#include "net_chan.h"
#include "net_ws.h"
#include "host.h"
#include "cmd.h"
#include "cvar.h"
#include "common.h"
#include "android_support.h"
#include "xash49.h"

#include <vector>
#include <string>

#ifndef CL_UPDATE_MASK
#define CL_UPDATE_MASK (CL_UPDATE_BACKUP - 1)
#endif

bool g_bXash49 = false;
int g_x49ServerFeatures = 0;

bool X49_Active( void )
{
	return g_bXash49;
}

// ---------------------------------------------------------------------------
// Small utility functions
// ---------------------------------------------------------------------------
static inline int X49_ByteLen( int bits )
{
	return ( bits + 7 ) >> 3;
}

static inline uint32 X49_MaskBits( int bits )
{
	if( bits <= 0 )
		return 0;
	if( bits >= 32 )
		return 0xFFFFFFFFu;
	return ( 1u << bits ) - 1u;
}

static byte X49_ReadByteAt( const byte* p, int bitPos )
{
	return ( p[bitPos >> 3] >> ( bitPos & 7 ) ) & 1;
}

static uint32 X49_ReadBitsRaw( const byte* p, int bitPos, int bits )
{
	uint32 out = 0;
	for( int i = 0; i < bits; i++ )
	{
		if( X49_ReadByteAt( p, bitPos + i ) )
			out |= ( 1u << i );
	}
	return out;
}

static void X49_WriteBitRaw( byte* p, int bitPos, int value )
{
	byte mask = (byte)( 1u << ( bitPos & 7 ) );

	if( value )
		p[bitPos >> 3] |= mask;
	else
		p[bitPos >> 3] &= (byte)~mask;
}

// ---------------------------------------------------------------------------
// X49BitWriter
// ---------------------------------------------------------------------------
void X49BitWriter::Init( byte* buf, int size )
{
	data = buf;
	maxBytes = size;
	bitPos = 0;
	overflow = false;
}

void X49BitWriter::WriteOneBit( int bit )
{
	if( bitPos >= maxBytes * 8 )
	{
		overflow = true;
		return;
	}
	X49_WriteBitRaw( data, bitPos, bit );
	bitPos++;
}

void X49BitWriter::WriteUBits( uint32 value, int bits )
{
	if( bits <= 0 )
		return;

	if( bitPos + bits > maxBytes * 8 )
	{
		overflow = true;
		bitPos = maxBytes * 8;
		return;
	}

	for( int i = 0; i < bits; i++ )
		X49_WriteBitRaw( data, bitPos + i, ( value >> i ) & 1 );

	bitPos += bits;
}

// Xash3D sign encoding: sign bit is the last bit of the field.
void X49BitWriter::WriteSBits( int value, int bits )
{
	if( bits <= 0 )
		return;
	if( bits == 1 )
	{
		WriteOneBit( value < 0 );
		return;
	}

	uint32 low = (uint32)value & X49_MaskBits( bits - 1 );
	WriteUBits( low, bits - 1 );
	WriteOneBit( value < 0 );
}

void X49BitWriter::WriteByte( int value ) { WriteUBits( (uint32)( value & 0xFF ), 8 ); }
void X49BitWriter::WriteShort( int value ) { WriteUBits( (uint32)( value & 0xFFFF ), 16 ); }
void X49BitWriter::WriteWord( int value ) { WriteUBits( (uint32)( value & 0xFFFF ), 16 ); }
void X49BitWriter::WriteLong( int value ) { WriteUBits( (uint32)value, 32 ); }

void X49BitWriter::WriteFloat( float value )
{
	union { float f; uint32 u; } conv;
	conv.f = value;
	WriteUBits( conv.u, 32 );
}

void X49BitWriter::WriteBytes( const void* src, int bytes )
{
	const byte* p = (const byte*)src;
	for( int i = 0; i < bytes; i++ )
		WriteUBits( p[i], 8 );
}

void X49BitWriter::WriteBits( const void* src, int bits )
{
	const byte* p = (const byte*)src;
	for( int i = 0; i < bits; i++ )
		WriteOneBit( X49_ReadByteAt( p, i ) );
}

void X49BitWriter::WriteString( const char* str )
{
	if( !str )
	{
		WriteByte( 0 );
		return;
	}
	while( *str )
		WriteByte( (byte)*str++ );
	WriteByte( 0 );
}

// ---------------------------------------------------------------------------
// Incoming message bit reader
// ---------------------------------------------------------------------------
static const byte* s_readData = nullptr;
static int s_readTotalBits = 0;
static int s_readPos = 0;
static bool s_readActive = false;
static bool s_readBad = false;
static bool s_readSuspended = false;

void X49_ReadSuspend( void )
{
	s_readSuspended = true;
}

void X49_ReadResume( void )
{
	s_readSuspended = false;
}

bool X49_ReadActive( void )
{
	return s_readActive && !s_readSuspended;
}

void X49_ReadBegin( const byte* data, int totalBits )
{
	s_readData = data;
	s_readTotalBits = totalBits;
	s_readPos = 0;
	s_readActive = true;
	s_readBad = false;
}

bool X49_ReadBad( void )
{
	return s_readBad;
}

int X49_ReadPos( void )
{
	return s_readPos;
}

int X49_ReadLeft( void )
{
	return s_readTotalBits - s_readPos;
}

uint32 X49_ReadUBits( int numbits )
{
	if( numbits <= 0 )
		return 0;

	if( !s_readData || s_readPos + numbits > s_readTotalBits )
	{
		s_readBad = true;
		s_readPos = s_readTotalBits;
		return 0;
	}

	uint32 val = X49_ReadBitsRaw( s_readData, s_readPos, numbits );
	s_readPos += numbits;
	return val;
}

int X49_ReadSBits( int numbits )
{
	if( numbits <= 0 )
		return 0;
	if( numbits == 1 )
		return X49_ReadOneBit() ? -1 : 0;

	uint32 low = X49_ReadUBits( numbits - 1 );
	int sign = X49_ReadOneBit();

	if( sign )
	{
		// same as Xash3D: -(BIT(numbits - 1) - low)
		int64 mag = ( (int64)1 << ( numbits - 1 ) ) - (int64)low;
		return (int)( -mag );
	}
	return (int)low;
}

int X49_ReadOneBit( void )
{
	if( !s_readData || s_readPos >= s_readTotalBits )
	{
		s_readBad = true;
		return 0;
	}
	int val = X49_ReadByteAt( s_readData, s_readPos++ );
	return val;
}

uint32 X49_PeekUBits( int numbits )
{
	if( numbits <= 0 || !s_readData || s_readPos + numbits > s_readTotalBits )
		return 0;
	return X49_ReadBitsRaw( s_readData, s_readPos, numbits );
}

void X49_ReadBytes( void* out, int bytes )
{
	byte* dst = (byte*)out;
	// fast path for byte-aligned reads
	if( ( s_readPos & 7 ) == 0 && s_readPos + bytes * 8 <= s_readTotalBits )
	{
		memcpy( dst, s_readData + ( s_readPos >> 3 ), bytes );
		s_readPos += bytes * 8;
		return;
	}
	for( int i = 0; i < bytes; i++ )
		dst[i] = (byte)X49_ReadUBits( 8 );
}

// ---------------------------------------------------------------------------
// Outgoing reliable bitstream stored alongside cls.netchan.message
// ---------------------------------------------------------------------------
static byte s_outData[MAX_MSGLEN * 2];
static int s_outBits = 0;
static bool s_outOverflow = false;

bool X49_IsNetchanBuf( const sizebuf_t* sb )
{
	return g_bXash49 && sb == &cls.netchan.message;
}

void X49_OutClear( void )
{
	s_outBits = 0;
	s_outOverflow = false;
	if( X49_Active() )
	{
		cls.netchan.message.cursize = 0;
		cls.netchan.message.flags &= ~FSB_OVERFLOWED;
	}
}

void X49_OutWriteUBits( uint32 data, int numbits )
{
	if( numbits <= 0 )
		return;
	if( s_outBits + numbits > (int)sizeof( s_outData ) * 8 )
	{
		s_outOverflow = true;
		return;
	}
	for( int i = 0; i < numbits; i++ )
		X49_WriteBitRaw( s_outData, s_outBits + i, ( data >> i ) & 1 );
	s_outBits += numbits;
	cls.netchan.message.cursize = X49_ByteLen( s_outBits );
}

void X49_OutWriteSBits( int data, int numbits )
{
	if( numbits <= 0 )
		return;
	if( numbits == 1 )
	{
		X49_OutWriteUBits( data < 0 ? 1 : 0, 1 );
		return;
	}
	X49_OutWriteUBits( (uint32)data & X49_MaskBits( numbits - 1 ), numbits - 1 );
	X49_OutWriteUBits( data < 0 ? 1 : 0, 1 );
}

void X49_OutWriteBytes( const void* data, int bytes )
{
	const byte* p = (const byte*)data;
	for( int i = 0; i < bytes; i++ )
		X49_OutWriteUBits( p[i], 8 );
}

void X49_OutWritePrint( const char* data )
{
	const int len = Q_strlen( (char*)data ) + 1;
	// Mirror SZ_Print semantics: overwrite an existing trailing NUL.
	if( s_outBits >= 8 && ( s_outBits & 7 ) == 0 )
	{
		byte last = s_outData[( s_outBits >> 3 ) - 1];
		if( last == 0 )
		{
			s_outBits -= 8;
			cls.netchan.message.cursize = X49_ByteLen( s_outBits );
		}
	}
	X49_OutWriteBytes( data, len );
}

int X49_OutBits( void )
{
	return s_outBits;
}

bool X49_OutOverflow( void )
{
	return s_outOverflow;
}

// ---------------------------------------------------------------------------
// Netchan 49 (client only, no cookie extension, no munge, LZSS fragments)
// ---------------------------------------------------------------------------
static const int X49_MAX_FRAG_DATA = 512 * 1024;

struct X49FragStream
{
	int id;
	int count;
	int received;
	bool have[1024];
	byte chunks[128][2048];
	int chunkBits[128];
	bool ready;
	int readyBits;
	byte readyData[X49_MAX_FRAG_DATA];
};

static struct
{
	bool initialized;
	netadr_t remote;
	int qport;

	int incoming_sequence;
	int incoming_acknowledged;
	int incoming_reliable_acknowledged;
	int incoming_reliable_sequence;
	int outgoing_sequence;
	int reliable_sequence;
	int last_reliable_sequence;
	double last_received;

	byte reliable_buf[MAX_MSGLEN * 2];
	int reliable_bits;

	X49FragStream frag[2];
} s_nc;

static byte s_x49Payload[MAX_MSGLEN * 2];
static int s_x49PayloadBits = 0;
static int s_x49ReadyBits = 0;

static bool X49_LZSS_IsCompressed( const byte* source, int input_len )
{
	if( input_len <= 8 )
		return false;
	return source[0] == 'L' && source[1] == 'Z' && source[2] == 'S' && source[3] == 'S';
}

static uint32 X49_LZSS_GetActualSize( const byte* source, int input_len )
{
	if( !X49_LZSS_IsCompressed( source, input_len ) )
		return 0;
	return (uint32)source[4] | ( (uint32)source[5] << 8 ) | ( (uint32)source[6] << 16 ) | ( (uint32)source[7] << 24 );
}

static uint32 X49_LZSS_Decompress( const byte* pInput, byte* pOutput, int input_len, int output_len )
{
	if( input_len <= 8 )
		return 0;

	uint32 actualSize = X49_LZSS_GetActualSize( pInput, input_len );
	if( !actualSize || actualSize > (uint32)output_len )
		return 0;

	uint32 totalBytes = 0;
	int getCmdByte = 0;
	int cmdByte = 0;
	const byte* pInputEnd = pInput + input_len - 1;
	byte* pOrigOutput = pOutput;

	pInput += 8;

	while( 1 )
	{
		if( !getCmdByte )
		{
			if( pInput > pInputEnd )
				return 0;
			cmdByte = *pInput++;
		}
		getCmdByte = ( getCmdByte + 1 ) & 7;

		if( cmdByte & 1 )
		{
			if( pInput >= pInputEnd )
				return 0;

			int position = *pInput++ << 4;
			position |= ( *pInput >> 4 );
			int count = ( *pInput++ & 0x0F ) + 1;

			if( count == 1 )
				break;

			byte* pSource = pOutput - position - 1;
			if( totalBytes + count > (uint32)output_len || pSource < pOrigOutput )
				return 0;

			for( int i = 0; i < count; i++ )
				*pOutput++ = *pSource++;
			totalBytes += count;
		}
		else
		{
			if( totalBytes + 1 > (uint32)output_len || pInput > pInputEnd )
				return 0;

			*pOutput++ = *pInput++;
			totalBytes++;
		}
		cmdByte >>= 1;
	}

	if( totalBytes != actualSize )
		return 0;
	return totalBytes;
}

static void X49_ResetFragStream( X49FragStream& f )
{
	f.id = -1;
	f.count = 0;
	f.received = 0;
	memset( f.have, 0, sizeof( f.have ) );
	memset( f.chunkBits, 0, sizeof( f.chunkBits ) );
	f.ready = false;
	f.readyBits = 0;
}

void X49_NetchanReset( netadr_t adr, int qport )
{
	memset( &s_nc, 0, sizeof( s_nc ) );
	s_nc.initialized = true;
	s_nc.remote = adr;
	s_nc.qport = qport & 0xFFFF;
	s_nc.incoming_sequence = 0;
	s_nc.incoming_acknowledged = 0;
	s_nc.incoming_reliable_acknowledged = 0;
	s_nc.incoming_reliable_sequence = 0;
	s_nc.outgoing_sequence = 1;
	s_nc.reliable_sequence = 0;
	s_nc.last_reliable_sequence = 0;
	s_nc.last_received = realtime;
	s_nc.reliable_bits = 0;
	X49_ResetFragStream( s_nc.frag[0] );
	X49_ResetFragStream( s_nc.frag[1] );

	s_x49PayloadBits = 0;
	X49_OutClear();
}

static void X49_MirrorNetchan( void )
{
	cls.netchan.remote_address = s_nc.remote;
	cls.netchan.incoming_sequence = s_nc.incoming_sequence;
	cls.netchan.incoming_acknowledged = s_nc.incoming_acknowledged;
	cls.netchan.incoming_reliable_acknowledged = s_nc.incoming_reliable_acknowledged;
	cls.netchan.incoming_reliable_sequence = s_nc.incoming_reliable_sequence;
	cls.netchan.outgoing_sequence = s_nc.outgoing_sequence;
	cls.netchan.reliable_sequence = s_nc.reliable_sequence;
	cls.netchan.last_reliable_sequence = s_nc.last_reliable_sequence;
	cls.netchan.last_received = (float)s_nc.last_received;
}

void X49_NetchanUpdateAckMirror( void )
{
	if( X49_Active() && s_nc.initialized )
		X49_MirrorNetchan();
}

// Insert/replace a bit range in payload buffer at *bits
static void X49_ExciseBits( byte* buf, int& bits, int startBit, int removeBits )
{
	if( removeBits <= 0 || startBit < 0 || startBit + removeBits > bits )
		return;
	int endBit = startBit + removeBits;
	int remaining = bits - endBit;

	for( int i = 0; i < remaining; i++ )
		X49_WriteBitRaw( buf, startBit + i, X49_ReadByteAt( buf, endBit + i ) );
	bits -= removeBits;
	// clear trailing partial bits beyond new bits
	int tailByte = ( bits + 7 ) >> 3;
	if( bits & 7 )
	{
		byte mask = (byte)( ( 1u << ( bits & 7 ) ) - 1u );
		buf[bits >> 3] &= mask;
	}
	int maxBytes = X49_ByteLen( bits );
	(void)tailByte;
}

bool X49_NetchanProcess( const byte* data, int len, int* outBits )
{
	*outBits = 0;

	if( !s_nc.initialized || !data || len < 8 )
		return false;

	int totalBits = len * 8;
	uint32 w1 = X49_ReadBitsRaw( data, 0, 32 );
	uint32 w2 = X49_ReadBitsRaw( data, 32, 32 );
	int pos = 64;

	uint32 seq = w1 & 0x3FFFFFFFu;
	uint32 ack = w2 & 0x3FFFFFFFu;
	bool reliable = ( w1 >> 31 ) & 1;
	bool hasFrag = ( w1 >> 30 ) & 1;
	bool reliableAck = ( w2 >> 31 ) & 1;

	static int s_dbgIn = 0;
	if( s_dbgIn < 12 )
	{
		s_dbgIn++;
		char hex[3 * 48 + 1] = {};
		int dumpLen = len < 48 ? len : 48;
		for( int i = 0; i < dumpLen; i++ )
			snprintf( hex + i * 3, 4, "%02x ", data[i] );
		Android_Log( 4, "X49_IN w1=0x%08x w2=0x%08x seq=%u ack=%u rel=%d frag=%d len=%d hex=%s",
			w1, w2, seq, ack, reliable ? 1 : 0, hasFrag ? 1 : 0, len, hex );
	}

	// server->client packets have no qport
	if( (int)seq <= s_nc.incoming_sequence )
		return false;

	if( (int)reliableAck == ( s_nc.reliable_sequence & 1 ) && (int)ack >= s_nc.last_reliable_sequence )
		s_nc.reliable_bits = 0;

	s_nc.incoming_sequence = (int)seq;
	s_nc.incoming_acknowledged = (int)ack;
	s_nc.incoming_reliable_acknowledged = (int)reliableAck;
	if( reliable )
		s_nc.incoming_reliable_sequence ^= 1;

	s_nc.last_received = realtime;

	struct FragInfo
	{
		bool present;
		uint32 id;
		int offset;
		int length;
	} frags[2] = {};

	if( hasFrag )
	{
		for( int i = 0; i < 2; i++ )
		{
			int flag = (int)X49_ReadBitsRaw( data, pos, 8 );
			pos += 8;
			if( flag )
			{
				frags[i].present = true;
				frags[i].id = X49_ReadBitsRaw( data, pos, 32 );
				pos += 32;
				frags[i].offset = (int)X49_ReadBitsRaw( data, pos, 32 );
				pos += 32;
				frags[i].length = (int)X49_ReadBitsRaw( data, pos, 32 );
				pos += 32;
				if( s_dbgIn <= 4 )
					Android_Log( 4, "X49_FRAG stream=%d id=%u count=%u off=%d len=%d", i, frags[i].id >> 16, frags[i].id & 0xFFFF, frags[i].offset, frags[i].length );
			}
		}
	}

	if( pos > totalBits )
		return false;

	int payloadBits = totalBits - pos;
	if( payloadBits > (int)sizeof( s_x49Payload ) * 8 )
	{
		Android_Log( 6, "X49_NET payload too large: %d bits", payloadBits );
		return false;
	}

	// copy payload bits to scratch buffer
	memset( s_x49Payload, 0, X49_ByteLen( payloadBits ) );
	for( int i = 0; i < payloadBits; i++ )
		X49_WriteBitRaw( s_x49Payload, i, X49_ReadByteAt( data, pos + i ) );

	int curBits = payloadBits;

	// Process fragments
	for( int s = 0; s < 2; s++ )
	{
		if( !frags[s].present )
			continue;

		if( frags[s].offset < 0 || frags[s].length < 0 ||
			frags[s].offset + frags[s].length > curBits )
		{
			Android_Log( 6, "X49_NET bad fragment range stream=%d off=%d len=%d payload=%d", s, frags[s].offset, frags[s].length, curBits );
			continue;
		}

		X49FragStream& f = s_nc.frag[s];
		bool newCount = ( f.count != (int)( frags[s].id & 0xFFFF ) || f.ready || f.count == 0 );
		int id = (int)( frags[s].id >> 16 );
		int count = (int)( frags[s].id & 0xFFFF );
		(void)newCount;

		// In Xash netchan fragid carries (fragment index << 16) | total_count.
		// All fragments of one message share total_count, while the index
		// changes 1..count. Start a new buffer only when the count changes or
		// the previous buffer is already complete.
		if( f.count != count || f.ready )
		{
			X49_ResetFragStream( f );
			f.count = count;
			f.id = count; // message identity is its fragment count here
		}

		if( id <= 0 || id > 128 || frags[s].length < 0 || frags[s].length > 2048 * 8 )
		{
			Android_Log( 6, "X49_NET fragment overflow id=%d off=%d len=%d", id, frags[s].offset, frags[s].length );
			continue;
		}

		// Copy fragment payload out of the packet and store it by its
		// fragment index. Xash reassembles buffers in index order (1..count);
		// frag_offset only locates the data inside the packet stream.
		memset( f.chunks[id], 0, X49_ByteLen( frags[s].length ) + 1 );
		for( int i = 0; i < frags[s].length; i++ )
			X49_WriteBitRaw( f.chunks[id], i, X49_ReadByteAt( s_x49Payload, frags[s].offset + i ) );
		f.chunkBits[id] = frags[s].length;

		if( !f.have[id] )
		{
			f.have[id] = true;
			f.received++;
		}

		// remove fragment bits from normal payload stream
		X49_ExciseBits( s_x49Payload, curBits, frags[s].offset, frags[s].length );

		Android_Log( 4, "X49_NET frag stream=%d id=%d/%d received=%d off=%d len=%d",
			s, id, f.count, f.received, frags[s].offset, frags[s].length );

		if( f.received >= f.count && !f.ready )
		{
			// Concatenate fragments in order 1..count.
			static byte joined[128 * 2048];
			int joinedBits = 0;
			bool missing = false;
			memset( joined, 0, sizeof( joined ) );
			for( int ch = 1; ch <= f.count; ch++ )
			{
				if( !f.have[ch] || f.chunkBits[ch] <= 0 )
				{
					missing = true;
					break;
				}
				if( joinedBits + f.chunkBits[ch] > (int)sizeof( joined ) * 8 )
				{
					missing = true;
					break;
				}
				for( int b = 0; b < f.chunkBits[ch]; b++ )
					X49_WriteBitRaw( joined, joinedBits + b, X49_ReadByteAt( f.chunks[ch], b ) );
				joinedBits += f.chunkBits[ch];
			}

			if( !missing )
			{
				int fullBytes = X49_ByteLen( joinedBits );
				if( fullBytes > 8 && X49_LZSS_IsCompressed( joined, fullBytes ) )
				{
					uint32 actual = X49_LZSS_GetActualSize( joined, fullBytes );
					if( actual > 0 && actual <= X49_MAX_FRAG_DATA )
					{
						uint32 outSize = X49_LZSS_Decompress( joined, f.readyData, fullBytes, X49_MAX_FRAG_DATA );
						if( outSize )
						{
							f.readyBits = (int)outSize * 8;
							f.ready = true;
							Android_Log( 4, "X49_NET fragment stream=%d decompressed %d -> %d bytes", s, fullBytes, (int)outSize );
						}
						else
						{
							Android_Log( 6, "X49_NET LZSS decompress failed (%d bytes)", fullBytes );
						}
					}
				}
				else
				{
					if( fullBytes > X49_MAX_FRAG_DATA ) fullBytes = X49_MAX_FRAG_DATA;
					memcpy( f.readyData, joined, fullBytes );
					f.readyBits = joinedBits;
					f.ready = true;
					Android_Log( 4, "X49_NET fragment stream=%d complete %d bytes (%d bits)", s, fullBytes, f.readyBits );
				}
			}
		}
	}

	*outBits = curBits;
	if( curBits > 0 )
		s_x49ReadyBits = curBits;
	return curBits > 0;
}

bool X49_NetchanTakeFragments( int* outBits )
{
	*outBits = 0;
	if( !X49_Active() || !s_nc.initialized )
		return false;

	for( int s = 0; s < 2; s++ )
	{
		X49FragStream& f = s_nc.frag[s];
		if( !f.ready )
			continue;

		int bits = f.readyBits;
		if( bits > 0 && bits <= (int)sizeof( s_x49Payload ) * 8 )
		{
			int bytes = X49_ByteLen( bits );
			memcpy( s_x49Payload, f.readyData, bytes );
			*outBits = bits;
			s_x49ReadyBits = bits;
		}
		f.ready = false;
		f.readyBits = 0;
		X49_ResetFragStream( f );
		return *outBits > 0;
	}
	return false;
}

void X49_NetchanTransmit( int unreliableBits, const byte* unreliableData )
{
	if( !X49_Active() || !s_nc.initialized )
		return;

	bool send_reliable = false;

	if( s_nc.incoming_acknowledged > s_nc.last_reliable_sequence &&
		s_nc.incoming_reliable_acknowledged != s_nc.reliable_sequence )
		send_reliable = true;

	if( s_nc.reliable_bits == 0 && X49_OutBits() > 0 )
	{
		s_nc.reliable_bits = X49_OutBits();
		memcpy( s_nc.reliable_buf, s_outData, X49_ByteLen( s_nc.reliable_bits ) );
		s_nc.reliable_sequence ^= 1;
		send_reliable = true;
		X49_OutClear();
	}

	uint32 w1 = (uint32)s_nc.outgoing_sequence | ( send_reliable ? 0x80000000u : 0u );
	uint32 w2 = (uint32)s_nc.incoming_sequence | ( (uint32)( s_nc.incoming_reliable_sequence & 1 ) << 31 );

	byte packet[65536];
	memset( packet, 0, sizeof( packet ) );
	X49BitWriter w;
	w.Init( packet, sizeof( packet ) );

	w.WriteUBits( w1, 32 );
	w.WriteUBits( w2, 32 );
	w.WriteWord( s_nc.qport );

	if( send_reliable )
	{
		// TODO: outgoing fragmentation if reliable payload exceeds packet size
		w.WriteBits( s_nc.reliable_buf, s_nc.reliable_bits );
		s_nc.last_reliable_sequence = s_nc.outgoing_sequence;
	}

	if( unreliableBits > 0 && unreliableData &&
		w.bitPos + unreliableBits <= w.maxBytes * 8 )
	{
		w.WriteBits( unreliableData, unreliableBits );
	}
	else if( unreliableBits > 0 )
	{
		Android_Log( 6, "X49_NET outgoing unreliable overflow bits=%d free=%d", unreliableBits, w.maxBytes * 8 - w.bitPos );
	}

	s_nc.outgoing_sequence++;

	// pad small packets with clc_nop to 16 bytes
	while( X49_ByteLen( w.bitPos ) < 16 && !w.overflow )
		w.WriteByte( 1 );

	if( w.overflow )
	{
		Android_Log( 6, "X49_NET outgoing packet overflow" );
		return;
	}

	int sendLen = X49_ByteLen( w.bitPos );
	static int s_dbgOut = 0;
	if( s_dbgOut < 12 )
	{
		s_dbgOut++;
		Android_Log( 4, "X49_OUT seq=%d ack=%d rel=%d relbits=%d unrelbits=%d len=%d",
			s_nc.outgoing_sequence - 1, s_nc.incoming_sequence, send_reliable ? 1 : 0,
			s_nc.reliable_bits, unreliableBits, sendLen );
	}
	NET_SendPacket( NS_CLIENT, sendLen, (char*)packet, s_nc.remote );
	X49_MirrorNetchan();
}

// ---------------------------------------------------------------------------
// Handshake
// ---------------------------------------------------------------------------
static uint32 s_qport = 0;
static char s_uuid[33] = {};
static int s_lastChallenge = 0;
static netadr_t s_connectAddr;

static void X49_GenerateID( void )
{
	if( s_qport == 0 )
	{
		s_qport = 1 + ( (uint32)(uintptr_t)&s_qport ^ (uint32)( Sys_FloatTime() * 100000.0 ) ) % 65535;
	}

	if( !s_uuid[0] )
	{
		uint32 seed = (uint32)( Sys_FloatTime() * 1000003.0 ) ^ (uint32)(uintptr_t)&s_uuid;
		static const char hex[] = "0123456789abcdef";
		for( int i = 0; i < 32; i++ )
		{
			seed = seed * 1664525u + 1013904223u;
			s_uuid[i] = hex[( seed >> 24 ) & 15];
		}
		s_uuid[32] = 0;
	}
}

static void X49_RefreshUserinfo( void )
{
	for( cvar_t* var = cvar_vars; var; var = var->next )
	{
		if( ( var->flags & FCVAR_USERINFO ) && !( var->flags & FCVAR_CLIENTDLL ) )
			Info_SetValueForKey( cls.userinfo, var->name, var->string, sizeof( cls.userinfo ) );
	}
}

void X49_Reset( void )
{
	g_bXash49 = false;
	s_nc.initialized = false;
	s_x49PayloadBits = 0;
	s_readActive = false;
	s_readBad = false;
	s_outBits = 0;
	X49_ResetFragStream( s_nc.frag[0] );
	X49_ResetFragStream( s_nc.frag[1] );
}

void X49_BeginConnect( netadr_t from, int challenge )
{
	X49_GenerateID();
	g_bXash49 = true;
	s_connectAddr = from;
	s_lastChallenge = challenge;
	s_nc.initialized = false;
	s_nc.remote = from;
	s_nc.qport = (int)s_qport;
	X49_RefreshUserinfo();

	char protinfo[512];
	protinfo[0] = 0;
	Info_SetValueForKey( protinfo, "d", "1", sizeof( protinfo ) );
	Info_SetValueForKey( protinfo, "v", "regoldsrc", sizeof( protinfo ) );
	Info_SetValueForKey( protinfo, "uuid", s_uuid, sizeof( protinfo ) );
	char qportStr[32];
	snprintf( qportStr, sizeof( qportStr ), "%u", (unsigned)s_qport );
	Info_SetValueForKey( protinfo, "qport", qportStr, sizeof( protinfo ) );
	Info_SetValueForKey( protinfo, "ext", "0", sizeof( protinfo ) );

	char data[2048];
	_snprintf( data, sizeof( data ), "%c%c%c%cconnect %i %i \"%s\" \"%s\"\n",
		255, 255, 255, 255, 49, challenge, protinfo, cls.userinfo );
	data[sizeof( data ) - 1] = 0;

	Android_Log( 4, "X49_CONNECT %s challenge=%d qport=%u userinfo=\"%s\" protinfo=\"%s\"",
		NET_AdrToString( from ), challenge, (unsigned)s_qport, cls.userinfo, protinfo );

	NET_SendPacket( NS_CLIENT, Q_strlen( data ), data, from );
	cls.connect_time = realtime;
}

void X49_HandleClientConnect( netadr_t from, const char* args )
{
	if( !g_bXash49 )
		return;

	if( cls.state == ca_connected )
		return;

	if( !NET_CompareAdr( from, s_connectAddr ) && !NET_CompareAdr( from, cls.netchan.remote_address ) )
		return;

	Cmd_TokenizeString( const_cast<char*>( args ) );
	const char* prot = ( Cmd_Argc() > 1 ) ? Cmd_Argv( 1 ) : "";
	const char* chal = Info_ValueForKey( prot, "challenge" );
	if( chal && chal[0] && Q_atoi( chal ) != s_lastChallenge )
	{
		Android_Log( 6, "X49_CONNECT challenge mismatch (got %s expected %d)", chal, s_lastChallenge );
		return;
	}

	Android_Log( 4, "X49_CONNECT accepted from %s protinfo=\"%s\"", NET_AdrToString( from ), prot );

	// Set up our own bit-level netchan; stop the byte-level 48 netchan from
	// interfering by keeping it synchronized (CL_ConnectClient handles state).
	cls.userid = 0;
	cls.trueaddress[0] = 0;
	cls.build_num = 0;

	X49_NetchanReset( from, (int)s_qport );
	X49_MirrorNetchan();

	NET_ClearLagData( true, false );
	cls.state = ca_connected;

	MSG_WriteByte( &cls.netchan.message, clc_stringcmd );
	MSG_WriteString( &cls.netchan.message, "new" );

	cls.nextcmdtime = realtime;
	cls.demonum = -1;
	cls.signon = 0;
	cls.connect_time = realtime;
	cl.validsequence = 0;
	cl.delta_sequence = -1;
	cls.lastoutgoingcommand = -1;
}

void X49_HandleError( netadr_t from, const char* text, bool reject )
{
	Android_Log( 4, "X49_SERVER %s: %s", reject ? "reject" : "msg", text ? text : "" );
	if( reject )
	{
		COM_ExplainDisconnection( true, const_cast<char*>( "%s" ), text && text[0] ? text : "Server rejected connection" );
		CL_Disconnect();
	}
}

// ---------------------------------------------------------------------------
// Placeholder parser / write packet (implemented in later stage)
// ---------------------------------------------------------------------------
void X49_ParseServerMessage( void )
{
	X49_ReadBegin( s_x49Payload, s_x49ReadyBits );
	if( s_x49ReadyBits != 64 || s_x49Payload[0] != 0x01 )
	{
		char hex[3 * 40 + 1] = {};
		int n = X49_ByteLen( s_x49ReadyBits );
		if( n > 40 ) n = 40;
		for( int i = 0; i < n; i++ )
			snprintf( hex + i * 3, 4, "%02x ", s_x49Payload[i] );
		Android_Log( 4, "X49_MSG received %d bits (%d bytes) hex=%s", s_x49ReadyBits, X49_ByteLen( s_x49ReadyBits ), hex );
	}
	// Full command dispatch is implemented in the next stage.
}

void X49_WritePacket( void )
{
	if( !X49_Active() || !s_nc.initialized || cls.state < ca_connected )
		return;

	if( cls.state == ca_connected )
	{
		// signon: only transmit reliable data (new/begin/sendres)
		X49_NetchanTransmit( 0, nullptr );
	}
}
