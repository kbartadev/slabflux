# Relocatable CMake package configuration for Debian-packaged SlabFlux
# Installed to /usr/share/cmake/slabflux/slabfluxConfig.cmake

get_filename_component(_slabflux_prefix "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

if(NOT TARGET slabflux::slabflux)
    add_library(slabflux::slabflux INTERFACE IMPORTED)
    set_target_properties(slabflux::slabflux PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${_slabflux_prefix}/include"
        INTERFACE_COMPILE_FEATURES "cxx_std_20"
    )
    find_package(Threads QUIET)
    if(TARGET Threads::Threads)
        set_property(TARGET slabflux::slabflux APPEND PROPERTY
            INTERFACE_LINK_LIBRARIES Threads::Threads
        )
    endif()
    find_library(_slabflux_numa_lib NAMES numa)
    if(_slabflux_numa_lib)
        set_property(TARGET slabflux::slabflux APPEND PROPERTY
            INTERFACE_LINK_LIBRARIES "${_slabflux_numa_lib}"
        )
    endif()
    unset(_slabflux_numa_lib CACHE)
endif()

find_program(SLABFLUX_META_EXECUTABLE
    NAMES slabflux_meta
    HINTS "${_slabflux_prefix}/bin" "/usr/bin"
    DOC "Path to the slabflux_meta metadata compiler executable"
)

if(SLABFLUX_META_EXECUTABLE)
    set(slabflux_meta_FOUND TRUE)
    if(NOT TARGET slabflux::meta)
        add_executable(slabflux::meta IMPORTED)
        set_target_properties(slabflux::meta PROPERTIES
            IMPORTED_LOCATION "${SLABFLUX_META_EXECUTABLE}"
        )
    endif()
else()
    set(slabflux_meta_FOUND FALSE)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/slabflux_meta.cmake")

foreach(_sf_comp IN LISTS slabflux_FIND_COMPONENTS)
    if(_sf_comp STREQUAL "meta")
        if(NOT slabflux_meta_FOUND AND slabflux_FIND_REQUIRED_meta)
            set(slabflux_FOUND FALSE)
            set(slabflux_NOT_FOUND_MESSAGE
                "SlabFlux component 'meta' requested, but 'slabflux_meta' was not found. "
                "Install the 'slabflux-meta' package or set SLABFLUX_META_EXECUTABLE.")
        endif()
    else()
        set(slabflux_${_sf_comp}_FOUND FALSE)
        if(slabflux_FIND_REQUIRED_${_sf_comp})
            set(slabflux_FOUND FALSE)
            set(slabflux_NOT_FOUND_MESSAGE "Unknown SlabFlux component: ${_sf_comp}")
        endif()
    endif()
endforeach()

unset(_slabflux_prefix)
unset(_sf_comp)
