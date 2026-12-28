#include "quakedef.h"
#include "client.h"
#include "cl_ents.h"
#include "cl_parsefn.h"
#include "cl_pmove.h"
#include "cl_pred.h"
#include "event_flags.h"
#include "event_args.h"
#include "eventapi.h"
#include "pmove.h"
#include "pmovetst.h"
#include "sound.h"
#include "r_studio.h"

unsigned short EV_IndexForEvent( const char* name );
const char* EV_EventForIndex( unsigned short index );
void EV_PlayerTraceExt( float* start, float* end, int traceFlags, int (*pfnIgnore)( physent_t* pe ), pmtrace_t* tr );
const char* EV_SoundForIndex( int index );
msurface_t* EV_TraceSurface( int ground, float* vstart, float* vend );

event_api_t eventapi = 
{
	EVENT_API_VERSION,
	&EV_PlaySound,
	&EV_StopSound,
	&EV_FindModelIndex,
	&EV_IsLocal,
	&EV_LocalPlayerDucking,
	&EV_LocalPlayerViewheight,
	&EV_LocalPlayerBounds,
	&EV_IndexFromTrace,
	&EV_GetPhysent,
	&EV_SetUpPlayerPrediction,
	&CL_PushPMStates,
	&CL_PopPMStates,
	&CL_SetSolidPlayers,
	&EV_SetTraceHull,
	&EV_PlayerTrace,
	&EV_WeaponAnimation,
	&EV_PrecacheEvent,
	&EV_PlaybackEvent,
	&PM_CL_TraceTexture,
	&S_StopSound,
	&EV_KillEvents,
	&EV_IndexForEvent,
	&EV_EventForIndex,
	&EV_PlayerTraceExt,
	&EV_SoundForIndex,
	&EV_TraceSurface
};

unsigned short EV_IndexForEvent( const char* name )
{
	if( !name || !*name )
		return 0;

	for( int i = 1; i < EVENT_MAX_EVENTS && cl.event_precache[ i ].filename[ 0 ]; ++i )
	{
		if( !Q_strcasecmp( cl.event_precache[ i ].filename, name ) )
			return static_cast<unsigned short>( i );
	}

	return 0;
}

const char* EV_EventForIndex( unsigned short index )
{
	if( index < EVENT_MAX_EVENTS && cl.event_precache[ index ].filename[ 0 ] )
		return cl.event_precache[ index ].filename;

	return nullptr;
}

void EV_PlayerTraceExt( float* start, float* end, int traceFlags, int (*pfnIgnore)( physent_t* pe ), pmtrace_t* tr )
{
	if( tr )
		*tr = PM_PlayerTraceEx( start, end, traceFlags, pfnIgnore );
}

const char* EV_SoundForIndex( int index )
{
	if( index >= 0 && index < MAX_SOUNDS && cl.sound_precache[ index ] )
		return cl.sound_precache[ index ]->name;

	return nullptr;
}

msurface_t* EV_TraceSurface( int ground, float* vstart, float* vend )
{
	return nullptr;
}

void EV_PlaySound( int ent, float* origin, int channel, const char* sample, 
				   float volume, float attenuation, int fFlags, int pitch )
{
	sfx_t sfxsentence, *psfx;

	if (fFlags & SND_SENTENCE)
	{
		_snprintf(sfxsentence.name, sizeof(sfxsentence.name), "!%s", rgpszrawsentence[Q_atoi(&sample[1])]);
		psfx = &sfxsentence;
	}
	else
	{
		psfx = CL_LookupSound(sample);
	}

	if (channel == CHAN_STATIC)
		S_StartStaticSound(ent, CHAN_STATIC, psfx, origin, volume, attenuation, fFlags, pitch);
	else
		S_StartDynamicSound(ent, channel, psfx, origin, volume, attenuation, fFlags, pitch);
}

void EV_StopSound( int ent, int channel, const char* sample )
{
	EV_PlaySound(ent, vec3_origin, channel, sample, 0.0, 0.0, SND_STOP, PITCH_NORM);
}

int EV_FindModelIndex( const char* pmodel )
{
	for( int i = 1; i < cl.model_precache_count; ++i )
	{
		if( cl.model_precache[ i ] && !Q_strcasecmp( pmodel, cl.model_precache[ i ]->name ) )
		{
			return i;
		}
	}

	return 0;
}

int EV_IsLocal( int playernum )
{
	return cl.playernum == playernum;
}

int EV_LocalPlayerDucking()
{
	return cl.usehull == 1;
}

void EV_LocalPlayerViewheight( float* viewheight )
{
	VectorCopy(cl.viewheight, viewheight);
}

void EV_LocalPlayerBounds( int hull, float* mins, float* maxs )
{
	if( mins )
	{
		VectorCopy(player_mins[hull], mins);
	}

	if( maxs )
	{
		VectorCopy(player_maxs[hull], maxs);
	}
}

int EV_IndexFromTrace( pmtrace_t* pTrace )
{
	if( pTrace )
		return pmove->physents[ pTrace->ent ].info;

	return 0;
}

physent_t* EV_GetPhysent( int idx )
{
	if( idx >= 0 && idx < pmove->numphysent )
		return &pmove->physents[ idx ];

	return nullptr;
}

void EV_SetUpPlayerPrediction( int dopred, int bIncludeLocalClient )
{
	CL_SetUpPlayerPrediction( dopred != 0, bIncludeLocalClient != 0 );
}

void EV_SetTraceHull( int hull )
{
	pmove->usehull = hull;
}

void EV_PlayerTrace( float* start, float* end, int traceFlags, int ignore_pe, pmtrace_t* tr )
{
	*tr = PM_PlayerTrace( start, end, traceFlags, ignore_pe );
}

void EV_WeaponAnimation( int sequence, int body )
{
	cl.weaponstarttime = 0;
	cl.weaponsequence = sequence;
	cl.viewent.curstate.body = body;
}

unsigned short EV_PrecacheEvent( int type, const char* psz )
{
	for( int i = 1; cl.event_precache[ i ].filename; ++i )
	{
		if( !Q_strcasecmp( cl.event_precache[ i ].filename, psz ) )
			return i;
	}

	return 0;
}

void EV_PlaybackEvent( int flags, const edict_t* pInvoker, unsigned short eventindex, float delay, float* origin, float* angles, float fparam1, float fparam2, int iparam1, int iparam2, int bparam1, int bparam2 )
{
	if( !( flags & FEV_SERVER ) )
	{
		event_args_t event;
		Q_memset( &event, 0, sizeof( event ) );

		event.entindex = flags;

		VectorCopy(origin, event.origin);
		VectorCopy(angles, event.angles);
		
		event.fparam1 = fparam1;
		event.fparam2 = fparam2;
		event.iparam1 = iparam1;
		event.iparam2 = iparam2;
		event.bparam1 = bparam1;
		event.bparam2 = bparam2;

		CL_QueueEvent( flags, eventindex, delay, &event );
	}
}

void EV_KillEvents( int entnum, const char* eventname )
{
	for( int i = 0; i < ARRAYSIZE( cl.events.ei ); ++i )
	{
		auto& event = cl.events.ei[ i ];

		if( event.index != 0 &&
			event.args.entindex == entnum &&
			!Q_strcasecmp( eventname, cl.event_precache[ event.index ].filename ) )
		{
			CL_ResetEvent( &event );
		}
	}
}
