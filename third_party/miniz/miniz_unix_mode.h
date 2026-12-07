#pragma once
#include "miniz.h"
#ifdef __cplusplus
extern "C" {
#endif
int recreate_mz_zip_set_last_entry_unix_mode(mz_zip_archive *pZip, mz_uint32 mode);
#ifdef __cplusplus
}
#endif
