# Warning settings for third-party and engine targets

# Third-party targets: no warnings, no unity build, and their headers count as system headers
function(attercop_third_party_target target)
	get_target_property(type ${target} TYPE)
	if (NOT type STREQUAL "INTERFACE_LIBRARY")
		# Drop the project's own warning level so it doesn't clash with ours
		get_target_property(options ${target} COMPILE_OPTIONS)
		if (options)
			list(FILTER options EXCLUDE REGEX "^(/W[0-4]|-Wall|-Wextra)$")
			set_target_properties(${target} PROPERTIES COMPILE_OPTIONS "${options}")
		endif()
		target_compile_options(${target} PRIVATE $<IF:$<BOOL:${MSVC}>,/W0,-w>)
		set_target_properties(${target} PROPERTIES UNITY_BUILD OFF)
	endif()
	set_property(TARGET ${target} APPEND PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES
		$<TARGET_PROPERTY:${target},INTERFACE_INCLUDE_DIRECTORIES>)
endfunction()

# The engine's own targets: warning level, shared definitions and the unity build
function(attercop_target_warnings target)
	if (MSVC)
		# Off: C4324, padding from alignas is intended; C4702, which the optimiser reports inside sol's templates
		target_compile_options(${target} PRIVATE /W4 /wd4100 /wd4324 /wd4702)
		target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
	else()
		# Off: -Wmissing-field-initializers, since aggregates often leave their trailing fields to the defaults
		target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
		# Off with ASan on GCC: its instrumentation gives false -Wmaybe-uninitialized reports in libstdc++
		if (ATTERCOP_ENABLE_ASAN AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
			target_compile_options(${target} PRIVATE -Wno-maybe-uninitialized)
		endif()
	endif()
	if (ATTERCOP_WARNINGS_AS_ERRORS)
		target_compile_options(${target} PRIVATE $<IF:$<BOOL:${MSVC}>,/WX,-Werror>)
	endif()
	if (ATTERCOP_ENABLE_UNITY_BUILD)
		set_target_properties(${target} PROPERTIES UNITY_BUILD ON)
	endif()
endfunction()
