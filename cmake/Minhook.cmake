include(FetchContent)
FetchContent_Declare(LIB_MINHOOK
  GIT_REPOSITORY https://github.com/TsudaKageyu/minhook
  GIT_TAG e1a9a8dc1cb777e789fe310bdf11928f86dbc81a)

message("Fetching MinHook from GitHub...")
FetchContent_MakeAvailable(LIB_MINHOOK)
