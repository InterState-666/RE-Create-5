# Golden output from the live 5.0.0 form (2026-12-07)

Inputs for every config:
long_name="Test Device Long Name", manufacturer="Acme Audio", medium_name="Test Device",
short_name="TestDev", product_id="com.acmeaudio.TestDev". Version defaults to 1.0.0d1.

`golden-hashes.json`: per config (`<device_type>_<U>`), each file in the zip mapped to
"<first 16 hex of SHA-256> <bytes> [<png width>x<height>]". Zip root folder is
`<product_id>-plugin/`. PNG hashes depend on the browser's font rendering, so tests should
compare PNG dimensions only; text files should match the hashes exactly.

`elements-hashes.json`: the files of the project made by `elementsInfo()` in `test_generator.cpp` (one element of
each type on a 2U studio effect), in the same format but without the `Panel_*.png` files. There is no web form
output to compare with: these were captured from RE Create and lock the output, so any change to it shows up as a
test failure. To recapture after an intended change, run `RECREATE_DUMP_DIR=<dir> build/test_generator elementsGolden`
and copy `<dir>/elements-hashes.json` here.
