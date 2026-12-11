# From re-edit

`re/edit/MediaLibrary.h` and `re/edit/MediaLibrary.cpp` are copied unchanged from re-edit (Apache License 2.0,
`LICENSE.txt`), at commit 7618474 ("Media Library: details pane on the left instead of hover tooltips"), so that
RE Create and RE Edit share the same media library folder and index (`library.json`). `re/edit/fs.h` is re-edit's
two-line `std::filesystem` alias. `tests/re-edit/TestMediaLibrary.cpp` is re-edit's test, run through a small
GoogleTest stand-in (`tests/gtest-shim`).

To update: copy the two files (and the test) again from re-edit.
