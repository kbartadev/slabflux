# ============================================================================
# SlabFlux Meta-Compiler CMake Integration
# ============================================================================
# Provides:
#   slabflux_generate_meta(<TARGET> <OUTPUT_HEADER> <INPUT_FILES...>)
#
# Runs `slabflux_meta` to scan C++ sources/headers for inheritance hierarchies
# and REGISTER_CONTEXT annotations, generates <OUTPUT_HEADER> under
# ${CMAKE_CURRENT_BINARY_DIR}/slabflux_generated/, and force-includes it when
# compiling <TARGET>.
# ============================================================================

include_guard(GLOBAL)

function(slabflux_generate_meta TARGET_NAME OUTPUT_HEADER)
    set(_sf_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/slabflux_generated")
    set(_sf_gen_file "${_sf_gen_dir}/${OUTPUT_HEADER}")

    if(DEFINED SLABFLUX_ENABLE_META_COMPILER AND NOT SLABFLUX_ENABLE_META_COMPILER)
        file(MAKE_DIRECTORY "${_sf_gen_dir}")
        file(WRITE "${_sf_gen_file}" "/* SLABFLUX FALLBACK META DUMMY */\n#pragma once\n")
        target_include_directories(${TARGET_NAME} PRIVATE "${_sf_gen_dir}")
        return()
    endif()

    set(_sf_raw_inputs ${ARGN})
    if(NOT _sf_raw_inputs)
        message(FATAL_ERROR
            "slabflux_generate_meta(${TARGET_NAME} ${OUTPUT_HEADER} ...): "
            "at least one input source or header file is required.")
    endif()

    set(_sf_inputs "")
    foreach(_sf_in IN LISTS _sf_raw_inputs)
        if(IS_ABSOLUTE "${_sf_in}")
            list(APPEND _sf_inputs "${_sf_in}")
        else()
            list(APPEND _sf_inputs "${CMAKE_CURRENT_SOURCE_DIR}/${_sf_in}")
        endif()
    endforeach()

    set(_sf_meta_depends ${_sf_inputs})
    if(TARGET slabflux::meta)
        set(_sf_meta_cmd "$<TARGET_FILE:slabflux::meta>")
        list(APPEND _sf_meta_depends slabflux::meta)
    elseif(TARGET slabflux_meta)
        set(_sf_meta_cmd "$<TARGET_FILE:slabflux_meta>")
        list(APPEND _sf_meta_depends slabflux_meta)
    else()
        find_program(SLABFLUX_META_EXECUTABLE
            NAMES slabflux_meta
            DOC "Path to the slabflux_meta metadata compiler executable"
        )
        if(NOT SLABFLUX_META_EXECUTABLE)
            message(FATAL_ERROR
                "slabflux_generate_meta(${TARGET_NAME}): slabflux_meta executable not found. "
                "Install the 'slabflux-meta' package or pass -DSLABFLUX_META_EXECUTABLE=/path/to/slabflux_meta.")
        endif()
        set(_sf_meta_cmd "${SLABFLUX_META_EXECUTABLE}")
        list(APPEND _sf_meta_depends "${SLABFLUX_META_EXECUTABLE}")
    endif()

    add_custom_command(
        OUTPUT "${_sf_gen_file}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_sf_gen_dir}"
        COMMAND "${_sf_meta_cmd}" "${_sf_gen_file}" ${_sf_inputs}
        DEPENDS ${_sf_meta_depends}
        COMMENT "Generating SlabFlux metadata: ${OUTPUT_HEADER}"
        VERBATIM
    )

    string(MAKE_C_IDENTIFIER "${TARGET_NAME}_${OUTPUT_HEADER}_slabflux_meta" _sf_meta_target)
    add_custom_target("${_sf_meta_target}" DEPENDS "${_sf_gen_file}")
    add_dependencies(${TARGET_NAME} "${_sf_meta_target}")

    target_include_directories(${TARGET_NAME} PRIVATE "${_sf_gen_dir}")

    if(MSVC)
        target_compile_options(${TARGET_NAME} PRIVATE "/FI${_sf_gen_file}")
    else()
        target_compile_options(${TARGET_NAME} PRIVATE "SHELL:-include \"${_sf_gen_file}\"")
    endif()
endfunction()
