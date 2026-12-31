/* Compatibility names for the shared EDID decoder in common/whp_edid.h.
 * EDID is not Radeon-specific; new code should use the whp_edid names.
 */
#ifndef WHP_R6410D_DVI_EDID_H
#define WHP_R6410D_DVI_EDID_H

#include "../../../common/whp_edid.h"

#define whp_r6410d_edid_status whp_edid_status
#define whp_r6410d_edid_base whp_edid_base
#define whp_r6410d_parse_edid_base whp_edid_parse_base

#define WHP_R6410D_EDID_BASE_BYTES WHP_EDID_BASE_BYTES
#define WHP_R6410D_EDID_INVALID_ARGUMENT WHP_EDID_INVALID_ARGUMENT
#define WHP_R6410D_EDID_INVALID_CHECKSUM WHP_EDID_INVALID_CHECKSUM
#define WHP_R6410D_EDID_INVALID_HEADER WHP_EDID_INVALID_HEADER
#define WHP_R6410D_EDID_INVALID_LENGTH WHP_EDID_INVALID_LENGTH
#define WHP_R6410D_EDID_INVALID_TIMING WHP_EDID_INVALID_TIMING
#define WHP_R6410D_EDID_OK WHP_EDID_OK
#define WHP_R6410D_EDID_UNSUPPORTED_VERSION WHP_EDID_UNSUPPORTED_VERSION

#endif
