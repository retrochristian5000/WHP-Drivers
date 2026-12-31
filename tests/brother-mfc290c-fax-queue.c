#include "mfc290c_fax_queue.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    const char *model = "Brother MFC-290C CUPS";
    enum whp_mfc290c_fax_queue_state (*classify)(
        const char *, const char *, const char *, const char *) =
        whp_mfc290c_fax_queue_classify;
    assert(classify(NULL, "262144", "3", "true") == WHP_FAX_QUEUE_NOT_MODEL);
    assert(classify("Brother MFC-290CW", "262144", "3", "true") == WHP_FAX_QUEUE_NOT_MODEL);
    assert(classify(model, NULL, "3", "true") == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    assert(classify(model, "33292", "3", "true") == WHP_FAX_QUEUE_NOT_FAX);
    assert(classify(model, "0", "3", "true") == WHP_FAX_QUEUE_NOT_FAX);
    assert(classify(model, "262144", "3", "true") == WHP_FAX_QUEUE_ACCEPTING_UNVERIFIED);
    assert(classify(model, "262144", "4", "true") == WHP_FAX_QUEUE_ACCEPTING_UNVERIFIED);
    assert(classify(model, "262144", "5", "true") == WHP_FAX_QUEUE_BLOCKED);
    assert(classify(model, "262144", "3", "false") == WHP_FAX_QUEUE_BLOCKED);
    assert(classify(model, "262144", "0", "true") == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    assert(classify(model, "262144", "3", "1") == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    assert(classify(model, "262144", NULL, "true") == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    assert(classify(model, "262144", "3", NULL) == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    assert(classify(model, "262146", "3", "true") == WHP_FAX_QUEUE_REMOTE_OR_CLASS);
    assert(classify(model, "262145", "3", "true") == WHP_FAX_QUEUE_REMOTE_OR_CLASS);
    assert(classify(model, "327680", "3", "true") == WHP_FAX_QUEUE_REMOTE_OR_CLASS);
    assert(classify(model, "17039360", "3", "true") == WHP_FAX_QUEUE_REMOTE_OR_CLASS);
    assert(classify(model, "786432", "3", "true") == WHP_FAX_QUEUE_BLOCKED);
    assert(classify(model, "1310720", "3", "true") == WHP_FAX_QUEUE_BLOCKED);
    assert(classify(model, "-1", "3", "true") == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    assert(classify(model, "4294967296", "3", "true") == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    assert(classify(model, "262144oops", "3", "true") == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    assert(classify(model, "0x40000", "3", "true") == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    assert(classify(model, "", "3", "true") == WHP_FAX_QUEUE_METADATA_UNKNOWN);
    puts("Brother MFC-290C: 24 CUPS fax queue metadata checks passed");
    return 0;
}
