/* Compiles miniz and adds one helper: set the unix mode of the most recently added zip entry.
 * miniz has no public API for the external attributes of an entry. */
#include "miniz.c"
#include "miniz_unix_mode.h"

int recreate_mz_zip_set_last_entry_unix_mode(mz_zip_archive *pZip, mz_uint32 mode)
{
  mz_zip_internal_state *pState;
  mz_uint8 *pHeader;
  mz_uint32 ofs;
  if (!pZip || !pZip->m_pState || pZip->m_total_files == 0)
    return 0;
  pState = pZip->m_pState;
  ofs = MZ_ZIP_ARRAY_ELEMENT(&pState->m_central_dir_offsets, mz_uint32, pZip->m_total_files - 1);
  pHeader = (mz_uint8 *)pState->m_central_dir.m_p + ofs;
  /* version made by: high byte 3 = unix, low byte = spec version 2.0 */
  MZ_WRITE_LE16(pHeader + MZ_ZIP_CDH_VERSION_MADE_BY_OFS, (3 << 8) | 20);
  MZ_WRITE_LE32(pHeader + MZ_ZIP_CDH_EXTERNAL_ATTR_OFS, mode << 16);
  return 1;
}
