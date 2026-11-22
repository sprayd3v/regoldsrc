#-----------------------------------------------------------------------------
# ENGINE.CMAKE
#
# SanyaSho (2025)
#-----------------------------------------------------------------------------

include( "engine.cmake" )

# The hardware (OpenGL) engine is built everywhere.
add_engine( TARGET hw HW )

# The software renderer is Win32/GDI-bound and has no place on Android.
if( NOT ANDROID )
	add_engine( TARGET sw SW )
endif()