# Auto-discovering Android NDK toolchain wrapper for standalone EngineCore builds.
# Resolves the NDK root in priority order:
#   1. ANDROID_NDK_HOME / ANDROID_NDK_ROOT / ANDROID_NDK environment variables
#   2. Latest installed NDK under ANDROID_HOME / ANDROID_SDK_ROOT
#   3. Standard per-OS Android SDK default locations

if(DEFINED ENV{ANDROID_NDK_HOME} AND EXISTS "$ENV{ANDROID_NDK_HOME}/build/cmake/android.toolchain.cmake")
  set(_engine_android_ndk "$ENV{ANDROID_NDK_HOME}")
elseif(DEFINED ENV{ANDROID_NDK_ROOT} AND EXISTS "$ENV{ANDROID_NDK_ROOT}/build/cmake/android.toolchain.cmake")
  set(_engine_android_ndk "$ENV{ANDROID_NDK_ROOT}")
elseif(DEFINED ENV{ANDROID_NDK} AND EXISTS "$ENV{ANDROID_NDK}/build/cmake/android.toolchain.cmake")
  set(_engine_android_ndk "$ENV{ANDROID_NDK}")
else()
  set(_sdk_candidates "")
  if(DEFINED ENV{ANDROID_HOME})
    list(APPEND _sdk_candidates "$ENV{ANDROID_HOME}")
  endif()
  if(DEFINED ENV{ANDROID_SDK_ROOT})
    list(APPEND _sdk_candidates "$ENV{ANDROID_SDK_ROOT}")
  endif()
  if(CMAKE_HOST_WIN32 AND DEFINED ENV{LOCALAPPDATA})
    list(APPEND _sdk_candidates "$ENV{LOCALAPPDATA}/Android/Sdk")
  elseif(CMAKE_HOST_APPLE AND DEFINED ENV{HOME})
    list(APPEND _sdk_candidates "$ENV{HOME}/Library/Android/sdk")
  elseif(DEFINED ENV{HOME})
    list(APPEND _sdk_candidates "$ENV{HOME}/Android/Sdk")
  endif()

  set(_engine_android_ndk "")
  foreach(_sdk IN LISTS _sdk_candidates)
    if(EXISTS "${_sdk}/ndk")
      file(GLOB _ndk_versions LIST_DIRECTORIES true "${_sdk}/ndk/*")
      if(_ndk_versions)
        list(SORT _ndk_versions COMPARE NATURAL ORDER DESCENDING)
        foreach(_candidate IN LISTS _ndk_versions)
          if(EXISTS "${_candidate}/build/cmake/android.toolchain.cmake")
            set(_engine_android_ndk "${_candidate}")
            break()
          endif()
        endforeach()
      endif()
    endif()
    if(_engine_android_ndk)
      break()
    endif()
  endforeach()
endif()

if(NOT _engine_android_ndk OR NOT EXISTS "${_engine_android_ndk}/build/cmake/android.toolchain.cmake")
  message(FATAL_ERROR
    "Could not locate Android NDK. Set ANDROID_NDK_HOME, ANDROID_HOME, or ANDROID_SDK_ROOT."
  )
endif()

include("${_engine_android_ndk}/build/cmake/android.toolchain.cmake")
