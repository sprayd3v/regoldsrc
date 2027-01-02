#include "quakedef.h"
#include "pr_edict.h"
#include "progs.h"
#include "server.h"
#include "host.h"
#include "world.h"
#include "../common/android_support.h"

int SuckOutClassname(char* szInputStream, edict_t* pEdict, char* pszOutName, int outSize);

void ED_ClearEdict(edict_t* e)
{
	Q_memset(&e->v, 0, sizeof(e->v));
	e->free = FALSE;
	ReleaseEntityDLLFields(e);
	InitEntityDLLFields(e);
}

edict_t* ED_Alloc(void)
{
	int i;
	edict_t* e;

	// Search for free entity
	for (i = svs.maxclients + 1; i < sv.num_edicts; i++)
	{
		e = &sv.edicts[i];
		if (e->free && (e->freetime <= 2.0 || sv.time - e->freetime >= 0.5))
		{
			ED_ClearEdict(e);
			return e;
		}
	}

	// Check if we are out of free edicts
	if (i >= sv.max_edicts)
	{
		if (!sv.max_edicts)
		{
			Sys_Error(__FUNCTION__ ": no edicts yet");
		}
		Sys_Error(__FUNCTION__ ": no free edicts");
	}

	// Use new one
	sv.num_edicts++;
	e = &sv.edicts[i];

	ED_ClearEdict(e);
	return e;
}

void ED_Free(edict_t* ed)
{
	if (!ed->free)
	{
		int iIndex = ed - sv.edicts;

		SV_UnlinkEdict(ed);
		FreeEntPrivateData(ed);

		ed->serialnumber++;
		ed->freetime = (float)sv.time;
		ed->free = TRUE;
		ed->v.flags = 0;
		ed->v.model = 0;

		ed->v.takedamage = 0;
		ed->v.modelindex = 0;
		ed->v.colormap = 0;
		ed->v.skin = 0;
		ed->v.frame = 0;
		ed->v.scale = 0;
		ed->v.gravity = 0;
		ed->v.nextthink = -1.0;
		ed->v.solid = SOLID_NOT;

		VectorCopy(vec3_origin, ed->v.origin);
		VectorCopy(vec3_origin, ed->v.angles);
	}
}

void ED_Count(void)
{
	int i;
	edict_t* ent;
	int active = 0, models = 0, solid = 0, step = 0;

	for (i = 0; i < sv.num_edicts; i++)
	{
		ent = &sv.edicts[i];
		if (!ent->free)
		{
			active++;
			models += (ent->v.model) ? 1 : 0;
			solid += (ent->v.solid) ? 1 : 0;
			step += (ent->v.movetype == MOVETYPE_STEP) ? 1 : 0;
		}
	}

	Con_Printf(const_cast<char*>("num_edicts:%3i\n"), sv.num_edicts);
	Con_Printf(const_cast<char*>("active    :%3i\n"), active);
	Con_Printf(const_cast<char*>("view      :%3i\n"), models);
	Con_Printf(const_cast<char*>("touch     :%3i\n"), solid);
	Con_Printf(const_cast<char*>("step      :%3i\n"), step);
}

// GoldSrc string_t values are 32-bit offsets from pr_strings.  On 64-bit
// Android the hunk allocation can live more than 2 GB away from the old
// read-only empty-string base, so the truncated pointer difference no longer
// round-trips through (pr_strings + offset).  Keep every engine-allocated
// string in one contiguous arena inside this module instead; all offsets then
// stay small and remain valid after pointer arithmetic on arm64.
#if defined(__LP64__) || defined(_WIN64)
static char s_engineStringPool[32 * 1024 * 1024];
#else
static char s_engineStringPool[8 * 1024 * 1024];
#endif
static size_t s_engineStringPoolUsed = 1; // offset 0 is always ""
static bool s_engineStringPoolInitialized = false;

void ED_ResetStringPool(void)
{
	if (s_engineStringPoolInitialized)
	{
		// Keep the pool append-only: strings allocated by the game DLL during
		// GiveFnptrsToDll/GameInit must stay valid across map loads.
		return;
	}
	s_engineStringPool[0] = 0;
	s_engineStringPoolUsed = 1;
	pr_strings = s_engineStringPool;
	s_engineStringPoolInitialized = true;
}

char* ED_NewString(const char* string)
{
	if (!s_engineStringPoolInitialized)
		ED_ResetStringPool();

	if (!string)
		string = "";

	int l = Q_strlen(string);

	if (s_engineStringPoolUsed + (size_t)l + 1 > sizeof(s_engineStringPool))
	{
		Sys_Error(__FUNCTION__ ": engine string pool exhausted (%u bytes)", (unsigned)sizeof(s_engineStringPool));
		return s_engineStringPool + s_engineStringPoolUsed;
	}

	char* new_s = s_engineStringPool + s_engineStringPoolUsed;
	s_engineStringPoolUsed += (size_t)l + 1;
	char* new_p = new_s;

	for (int i = 0; i < l; i++, new_p++)
	{
		if (string[i] == '\\' && i < l - 1)
		{
			if (string[i + 1] == 'n')
				*new_p = '\n';
			else
				*new_p = '\\';
			i++;
		}
		else
		{
			*new_p = string[i];
		}
	}
	*new_p = 0;

	return new_s;
}

char* ED_ParseEdict(char* data, edict_t* ent)
{
	qboolean init = FALSE;
	char keyname[256];
	int n;
	ENTITYINIT pEntityInit;
	char* className;
	char classnameBuf[256];
	KeyValueData kvd;

	if (ent != sv.edicts)
		Q_memset(&ent->v, 0, sizeof(ent->v));

	InitEntityDLLFields(ent);

	classnameBuf[0] = 0;
	if (SuckOutClassname(data, ent, classnameBuf, sizeof(classnameBuf)))
	{
		// Validate/repair ent->v.classname so it is always a valid 32-bit
		// offset into the engine string pool, then use the parsed token
		// directly for entity lookup.
		int classOff = (int)ent->v.classname;
		bool validOff = classOff > 0 && classOff < (int)sizeof(s_engineStringPool);
		if (validOff && !Q_strcmp(pr_strings + classOff, classnameBuf))
		{
			className = (char*)(pr_strings + classOff);
		}
		else
		{
			Android_Log(6, "ED_ParseEdict: repaired classname '%s' (was off=%d pr=%p pool=%p ent=%d)",
				classnameBuf, classOff, (void*)pr_strings, (void*)s_engineStringPool,
				(int)(ent - sv.edicts));
			ent->v.classname = AllocEngineString(classnameBuf);
			className = classnameBuf;
		}

		pEntityInit = GetEntityInit(className);
		if (pEntityInit)
		{
			pEntityInit(&ent->v);
			init = TRUE;
		}
		else
		{
			pEntityInit = GetEntityInit("custom");
			if (pEntityInit)
			{
				pEntityInit(&ent->v);
				kvd.szClassName = const_cast<char*>("custom");
				kvd.szKeyName = const_cast<char*>("customclass");
				kvd.szValue = className;
				kvd.fHandled = FALSE;
				gEntityInterface.pfnKeyValue(ent, &kvd);
				init = TRUE;
			}
			else
			{
				Con_DPrintf(const_cast<char*>("Can't init %s\n"), className);
				init = FALSE;
			}
		}

		while (true)
		{
			data = COM_Parse(data);

			if (com_token[0] == '}')
				break;

			if (!data)
				Host_Error(__FUNCTION__ ": EOF without closing brace");

			Q_strncpy(keyname, com_token, ARRAYSIZE(keyname) - 1);
			keyname[ARRAYSIZE(keyname) - 1] = 0;
			// Remove tail spaces
			n = Q_strlen(keyname);
			while (n && keyname[n - 1] == ' ')
			{
				keyname[n - 1] = 0;
				n--;
			}

			data = COM_Parse(data);
			if (!data)
			{
				Host_Error(__FUNCTION__ ": EOF without closing brace");
			}
			if (com_token[0] == '}')
			{
				Host_Error(__FUNCTION__ ": closing brace without data");
			}

			if (className != NULL && !Q_strcmp(className, com_token))
				continue;

			if (!Q_strcmp(keyname, "angle"))
			{
				float value = (float)Q_atof(com_token);
				if (value >= 0.0)
				{
					_snprintf(com_token, sizeof(com_token), "%f %f %f", ent->v.angles[0], value, ent->v.angles[2]);
				}
				else if ((int)value == -1)
				{
					_snprintf(com_token, sizeof(com_token), "-90 0 0");
				}
				else
				{
					_snprintf(com_token, sizeof(com_token), "90 0 0");
				}

				Q_strcpy(keyname, "angles");
			}

			kvd.szClassName = className;
			kvd.szKeyName = keyname;
			kvd.szValue = com_token;
			kvd.fHandled = FALSE;
			gEntityInterface.pfnKeyValue(ent, &kvd);
		}
	}

	if (!init)
	{
		ent->free = 1;
		ent->serialnumber++;
	}
	return data;
}

void ED_LoadFromFile(char* data)
{
	edict_t* ent;
	int inhibit;

	Android_Log( 4, "STAGE 21g ED_LoadFromFile begin data=%p", static_cast<void*>( data ) );
	gGlobalVariables.time = (float)sv.time;

	ent = NULL;
	inhibit = 0;
	while (true)
	{
		data = COM_Parse(data);
		if (!data)
		{
			break;
		}
		if (com_token[0] != '{')
		{
			Host_Error(__FUNCTION__ ": found %s when expecting {", com_token);
		}

		if (ent)
		{
			ent = ED_Alloc();
		}
		else
		{
			ent = sv.edicts;
			ReleaseEntityDLLFields(sv.edicts);
			InitEntityDLLFields(ent);
		}

		data = ED_ParseEdict(data, ent);

		if (ent->free)
		{
			continue;
		}

		if (deathmatch.value != 0.0 && (ent->v.spawnflags & SF_NOTINDEATHMATCH))
		{
			ED_Free(ent);
			inhibit++;
		}
		else
		{
			if (ent->v.classname)
			{
				if (gEntityInterface.pfnSpawn(ent) < 0 || (ent->v.flags & FL_KILLME))
				{
					ED_Free(ent);
				}
			}
			else
			{
				Con_Printf(const_cast<char*>("No classname for:\n"));
				ED_Free(ent);
			}
		}
	}
	Con_DPrintf(const_cast<char*>("%i entities inhibited\n"), inhibit);
	Android_Log( 4, "STAGE 21h ED_LoadFromFile done num_edicts=%d inhibited=%d", sv.num_edicts, inhibit );
}

void PR_Init(void)
{
}

edict_t *EDICT_NUM(int n)
{
	if (n < 0 || n >= sv.max_edicts)
	{
		Sys_Error(__FUNCTION__ ": bad number %i", n);
	}
	return &sv.edicts[n];
}

int NUM_FOR_EDICT(const edict_t *e)
{
	int b;
	b = e - sv.edicts;

	if (b < 0 || b >= sv.num_edicts)
	{
#ifdef __ANDROID__
		Android_Log(6, "NUM_FOR_EDICT bad pointer: ptr=%p base=%p index=%d num=%d max=%d sizeof=%zu",
			static_cast<const void*>(e), static_cast<const void*>(sv.edicts),
			b, sv.num_edicts, sv.max_edicts, sizeof(edict_t));
#endif
		Sys_Error(__FUNCTION__ ": bad pointer");
	}

	return b;
}

int SuckOutClassname(char* szInputStream, edict_t* pEdict, char* pszOutName, int outSize)
{
	char szKeyName[256];
	KeyValueData kvd;

	if (pszOutName && outSize > 0)
		pszOutName[0] = 0;

	// key
	szInputStream = COM_Parse(szInputStream);

	if (!szInputStream)
		return 0;

	while (com_token[0] != '}')
	{
		Q_strncpy(szKeyName, com_token, ARRAYSIZE(szKeyName) - 1);
		szKeyName[ARRAYSIZE(szKeyName) - 1] = 0;

		// value
		szInputStream = COM_Parse(szInputStream);

		if (!szInputStream || !Q_strcmp(szKeyName, "classname"))
		{
			if (pszOutName && outSize > 0)
			{
				Q_strncpy(pszOutName, com_token, outSize - 1);
				pszOutName[outSize - 1] = 0;
			}

			kvd.szClassName = NULL;
			kvd.szKeyName = szKeyName;
			kvd.szValue = com_token;
			kvd.fHandled = FALSE;

			gEntityInterface.pfnKeyValue(pEdict, &kvd);

			if (kvd.fHandled == FALSE)
			{
				Host_Error(__FUNCTION__ ": parse error");
			}

			return 1;
		}

		// next key
		szInputStream = COM_Parse(szInputStream);

		if (!szInputStream)
		{
			return 0;
		}
	}

	// classname not found
	return 0;
}

void ReleaseEntityDLLFields(edict_t* pEdict)
{
	FreeEntPrivateData(pEdict);
}

void InitEntityDLLFields(edict_t *pEdict)
{
	pEdict->v.pContainingEntity = pEdict;
}

void* PvAllocEntPrivateData(edict_t* pEdict, int32 cb)
{
	FreeEntPrivateData(pEdict);

	if (cb <= 0)
	{
		return NULL;
	}

	pEdict->pvPrivateData = Mem_Calloc(1, cb);

	return pEdict->pvPrivateData;
}

void* PvEntPrivateData(edict_t* pEdict)
{
	if (!pEdict)
	{
		return NULL;
	}

	return pEdict->pvPrivateData;
}

void FreeEntPrivateData(edict_t* pEdict)
{
	if (pEdict->pvPrivateData)
	{
		if (gNewDLLFunctions.pfnOnFreeEntPrivateData)
		{
			gNewDLLFunctions.pfnOnFreeEntPrivateData(pEdict);
		}

		Mem_Free(pEdict->pvPrivateData);
		pEdict->pvPrivateData = NULL;
	}
}

void FreeAllEntPrivateData(void)
{
	for (int i = 0; i < sv.num_edicts; i++)
	{
		FreeEntPrivateData(&sv.edicts[i]);
	}
}

edict_t* PEntityOfEntOffset(int iEntOffset)
{
	return PROG_TO_EDICT(iEntOffset);
}

int EntOffsetOfPEntity(const edict_t *pEdict)
{
	return (char *)pEdict - (char *)sv.edicts;
}

int IndexOfEdict(const edict_t *pEdict)
{
	int index = 0;
	if (pEdict)
	{
		index = pEdict - sv.edicts;
		if (index < 0 || index > sv.max_edicts)
		{
			Sys_Error("Bad entity in " __FUNCTION__ "()");
		}
	}
	return index;
}

edict_t* PEntityOfEntIndex(int iEntIndex)
{
	if (iEntIndex < 0 || iEntIndex >= sv.max_edicts)
	{
		return NULL;
	}

	edict_t *pEdict = EDICT_NUM(iEntIndex);

	if (pEdict->free || !pEdict->pvPrivateData)
	{
		if (iEntIndex >= svs.maxclients || pEdict->free)
			return NULL;
	}

	return pEdict;
}

const char* SzFromIndex(string_t iString)
{
	return (const char *)(pr_strings + iString);
}

entvars_t* GetVarsOfEnt(edict_t *pEdict)
{
	return &pEdict->v;
}

edict_t* FindEntityByVars(entvars_t *pvars)
{
	for (int i = 0; i < sv.num_edicts; i++)
	{
		edict_t *pEdict = &sv.edicts[i];
		if (&pEdict->v == pvars)
		{
			return pEdict;
		}
	}
	return NULL;
}

float CVarGetFloat(const char *szVarName)
{
	return Cvar_VariableValue(const_cast<char*>(szVarName));
}

const char* CVarGetString(const char *szVarName)
{
	return Cvar_VariableString(const_cast<char*>(szVarName));
}

cvar_t* CVarGetPointer(const char* szVarName)
{
	return Cvar_FindVar(szVarName);
}

void CVarSetFloat(const char* szVarName, float flValue)
{
	Cvar_SetValue(const_cast<char*>(szVarName), flValue);
}

void CVarSetString(const char* szVarName, const char* szValue)
{
	Cvar_Set(const_cast<char*>(szVarName), const_cast<char*>(szValue));
}

void CVarRegister(cvar_t *pCvar)
{
	if (pCvar)
	{
		pCvar->flags |= FCVAR_EXTDLL;
		Cvar_RegisterVariable(pCvar);
	}
}

string_t AllocEngineString(const char *szValue)
{
	string_t off = static_cast<string_t>( ED_NewString( szValue ) - pr_strings );
	static int dbgAlloc = 0;
	if( dbgAlloc < 12 )
	{
		dbgAlloc++;
		Android_Log(4, "AllocEngineString('%s') -> off=%u pr_strings=%p pool=%p used=%u",
			szValue ? szValue : "(null)", (unsigned)off, (void*)pr_strings, (void*)s_engineStringPool,
			(unsigned)s_engineStringPoolUsed);
	}
	return off;
}

void SaveSpawnParms(edict_t *pEdict)
{
	int eoffset = NUM_FOR_EDICT(pEdict);
	if (eoffset < 1 || eoffset > svs.maxclients)
	{
		Host_Error("Entity is not a client");
	}
	// Nothing more for this function even on client-side
}

void* GetModelPtr(edict_t *pEdict)
{
	if (!pEdict)
	{
		return NULL;
	}

	return Mod_Extradata(sv.models[pEdict->v.modelindex]);
}
