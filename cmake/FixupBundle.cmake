# Generate fully self-contained macOS .app bundles.
#
# Included by CMakeLists.txt, which sets EMPTYEPSILON_BUNDLE_APP
# (the bundle to fix) and EMPTYEPSILON_BUNDLE_DIRS
# (extra directories to search for dependencies).

include(BundleUtilities)

function(emptyepsilon_fixup_bundle app initial_dirs)
  get_bundle_and_executable("${app}" bundle executable valid)
  if(NOT valid)
    message(FATAL_ERROR "macOS DMG packaging: '${app}' isn't a valid bundle, can't fixup")
  endif()

  get_filename_component(exepath "${executable}" PATH)

  # Normalize the given search directories without reordering them.
  set(dirs "")
  foreach(dir ${initial_dirs})
    if(NOT dir STREQUAL "")
      get_filename_component(dir "${dir}" ABSOLUTE)
      if(NOT dir IN_LIST dirs)
        list(APPEND dirs "${dir}")
      endif()
    endif()
  endforeach()

  # Dependencies can reference each other through the runtime search path
  # (hi, brew brotli). BundleUtilities searches only the main executable's
  # rpaths and directories passed to fixup_bundle during resoluion and skips
  # LC_RPATH entries of the referencing library, so gather the directories
  # of all prerequisites and pass them too.
  get_item_rpaths("${executable}" exe_rpaths)
  set(converged FALSE)
  foreach(pass RANGE 1 8)
    set(prereqs "")
    get_prerequisites("${executable}" prereqs 1 1 "${exepath}" "${dirs}" "${exe_rpaths}")
    set(new_dirs "${dirs}")
    foreach(prereq ${prereqs})
      # Anything with an unresolved rpath prefix couldn't be found yet.
      # Retry once a newly added directory makes it resolvable.
      if(IS_ABSOLUTE "${prereq}" AND EXISTS "${prereq}")
        get_filename_component(prereq_dir "${prereq}" PATH)
        if(NOT prereq_dir IN_LIST new_dirs)
          list(APPEND new_dirs "${prereq_dir}")
        endif()
      endif()
    endforeach()
    if(new_dirs STREQUAL dirs)
      set(converged TRUE)
      break()
    endif()
    set(dirs "${new_dirs}")
  endforeach()
  if(NOT converged)
	  message(WARNING "macOS DMG packaging: Dependency search did not settle after 8 passes, '${app}' may not be self-contained")
  endif()

  fixup_bundle("${app}" "" "${dirs}")
endfunction()

if(NOT DEFINED EMPTYEPSILON_BUNDLE_APP)
  message(FATAL_ERROR "EMPTYEPSILON_BUNDLE_APP is not set, this script is meant to be run from the install step")
endif()

# $ENV{DESTDIR} is empty unless the install is staged. When set the bundle
# to fix up is in the staging directory.
emptyepsilon_fixup_bundle("$ENV{DESTDIR}${EMPTYEPSILON_BUNDLE_APP}" "${EMPTYEPSILON_BUNDLE_DIRS}")
