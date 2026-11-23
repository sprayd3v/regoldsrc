#-----------------------------------------------------------------------------
# PROJECTS.CMAKE
#
# SanyaSho (2025)
#-----------------------------------------------------------------------------

add_subdirectory( "tier0" )
add_subdirectory( "tier1" )
# launcher is a Win32 WinMain executable; Android is started through the JNI bridge.
if( NOT ANDROID )
	add_subdirectory( "launcher" )
endif()
add_subdirectory( "filesystem" )
add_subdirectory( "vgui2/src" )
add_subdirectory( "vgui2/controls" )
add_subdirectory( "vgui2/vgui_surfacelib" )
add_subdirectory( "GameUI" )
add_subdirectory( "engine" )
