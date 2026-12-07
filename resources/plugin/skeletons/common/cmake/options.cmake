cmake_minimum_required(VERSION 3.24)

#################
# re-cmake
#################
set(re-cmake_GIT_TAG "v5.0.0.20260817" CACHE STRING "re-cmake git tag")
set(re-cmake_GIT_REPO "https://codeberg.org/pongasoft/re-cmake" CACHE STRING "re-cmake git repository url")
set(re-cmake_DOWNLOAD_URL "${re-cmake_GIT_REPO}/releases/download/${re-cmake_GIT_TAG}/re-cmake-${re-cmake_GIT_TAG}.zip" CACHE STRING "re-cmake download url")
set(re-cmake_DOWNLOAD_URL_HASH "SHA512=19e9d006a5d89dbd51b7866b2659a6af9b9b195e2666e4017de99c61917da5c1267a7d4906baefe154080f55849c468480c5110e19c2a1479fd19ef24697ac6d" CACHE STRING "re-cmake download url hash")

# Uncomment/set to proper value if local instead of remote
set(re-cmake_ROOT_DIR "") # use remote re-cmake
#set(re-cmake_ROOT_DIR "${RE_PROJECT_ROOT_DIR}/../../pongasoft/re-cmake")

#################
# re-logging
#################
set(re-logging_GIT_REPO "https://codeberg.org/pongasoft/re-logging" CACHE STRING "re-logging git repository url")
set(re-logging_GIT_TAG "v5.0.0.20260708" CACHE STRING "re-logging git tag")
set(re-logging_DOWNLOAD_URL "${re-logging_GIT_REPO}/releases/download/${re-logging_GIT_TAG}/re-logging-${re-logging_GIT_TAG}.zip" CACHE STRING "re-logging download url")
set(re-logging_DOWNLOAD_URL_HASH "SHA512=fe5a2c4c9b6c9593ac39fa6c65d807aa2bd907c27c1db3b18df544fe5353f2e37b18b1790bba8f1fed9b2b4fc27e5daf29b539325f1fc0ce065e0325743656bc" CACHE STRING "re-logging download url hash")

# Uncomment/set to proper value if local instead of remote
set(re-logging_ROOT_DIR "") # use remote re-logging
#set(re-logging_ROOT_DIR "${RE_PROJECT_ROOT_DIR}/../../pongasoft/re-logging")

#################
# re-mock
#################
set(re-mock_GIT_REPO "https://codeberg.org/pongasoft/re-mock" CACHE STRING "re-mock git repository url")
set(re-mock_GIT_TAG "v5.0.0.20260812" CACHE STRING "re-mock git tag")
set(re-mock_DOWNLOAD_URL "${re-mock_GIT_REPO}/releases/download/${re-mock_GIT_TAG}/re-mock-${re-mock_GIT_TAG}.zip" CACHE STRING "re-mock download url")
set(re-mock_DOWNLOAD_URL_HASH "SHA512=ea67abf43159c02368a11a272420db184d60ae43dd8525a292e1d3d4289521101fc721551c7772a8c6c6f352c1a664033ce9ce604628c34d691c2bdfaffbe1d7" CACHE STRING "re-mock download url hash")

# Uncomment/set to proper value if local instead of remote
set(re-mock_ROOT_DIR "") # use remote re-mock
#set(re-mock_ROOT_DIR "${RE_PROJECT_ROOT_DIR}/../../pongasoft/re-mock")

#################
# googletest
#################
set(googletest_GIT_REPO "https://github.com/google/googletest" CACHE STRING "googletest git repository URL")
set(googletest_GIT_TAG "v1.17.0" CACHE STRING "googletest git tag")
set(googletest_DOWNLOAD_URL "${googletest_GIT_REPO}/archive/refs/tags/${googletest_GIT_TAG}.zip" CACHE STRING "googletest download url" FORCE)

# Uncomment/set to proper value if local instead of remote
set(googletest_ROOT_DIR "") # use remote googletest
#set(re-googletest_ROOT_DIR "${RE_PROJECT_ROOT_DIR}/../../google/googletest")

[-options_extras-]