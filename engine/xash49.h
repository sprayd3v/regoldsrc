#ifndef XASH49_H
#define XASH49_H

#include "common.h"

extern bool g_bXash49;

bool X49_Active( void );
void X49_Reset( void );

// Connect / connectionless packet helpers
void X49_BeginConnect( netadr_t from, int challenge );
void X49_HandleClientConnect( netadr_t from, const char* args );
void X49_HandleError( netadr_t from, const char* text, bool reject );

// Incoming message bit reader (net_message replacement for protocol 49)
void X49_ReadBegin( const byte* data, int totalBits );
void X49_ReadSuspend( void );
void X49_ReadResume( void );
bool X49_ReadActive( void );
bool X49_ReadBad( void );
int X49_ReadPos( void );
int X49_ReadLeft( void );
uint32 X49_ReadUBits( int numbits );
int X49_ReadSBits( int numbits );
int X49_ReadOneBit( void );
uint32 X49_PeekUBits( int numbits );
void X49_ReadBytes( void* out, int bytes );

// Outgoing reliable bit-stream helpers (cls.netchan.message in protocol 49 mode)
bool X49_IsNetchanBuf( const sizebuf_t* sb );
void X49_OutClear( void );
void X49_OutWriteUBits( uint32 data, int numbits );
void X49_OutWriteSBits( int data, int numbits );
void X49_OutWriteBytes( const void* data, int bytes );
void X49_OutWritePrint( const char* data );
int X49_OutBits( void );
bool X49_OutOverflow( void );

// Outgoing standalone bit writer (usercmd packet, resource list, etc.)
struct X49BitWriter
{
	byte* data;
	int maxBytes;
	int bitPos;
	bool overflow;

	void Init( byte* buf, int size );
	void WriteUBits( uint32 value, int bits );
	void WriteSBits( int value, int bits );
	void WriteOneBit( int bit );
	void WriteByte( int value );
	void WriteShort( int value );
	void WriteWord( int value );
	void WriteLong( int value );
	void WriteFloat( float value );
	void WriteString( const char* str );
	void WriteBytes( const void* src, int bytes );
	void WriteBits( const void* src, int bits );
};

// Netchan (client side, protocol 49)
void X49_NetchanReset( netadr_t adr, int qport );
bool X49_NetchanProcess( const byte* data, int len, int* outBits );
bool X49_NetchanTakeFragments( int* outBits );
void X49_NetchanTransmit( int unreliableBits, const byte* unreliableData );
void X49_NetchanUpdateAckMirror( void );

// Client packet sender (CL_Move equivalent)
void X49_WritePacket( void );

// Delta table / delta field encoding (protocol 49, table indices 0..7)
void X49_DeltaResetTables( void );
void X49_ParseDeltaTableField( void );
void X49_ReadDeltaFields( int tableIndex, void* from, void* to, int nBufSize, double timebase );
void X49_WriteDeltaFields( X49BitWriter* w, int tableIndex, const void* from, const void* to, int nBufSize, double timebase );
bool X49_DeltaTableReady( int tableIndex );

// Server message parser for protocol 49
void X49_ParseServerMessage( void );

// Helpers implemented in xash49_parse.cpp
extern int g_x49ServerFeatures;
void X49_WriteConsistencyInfo( sizebuf_t* msg );
void X49_LinkStaticEntities( void );

#endif // XASH49_H
