#include "failover_logic.h"

#include <stdio.h>

typedef struct {
    obc_state_t state;
    bool is_a;
    bool startup_complete;
    bool pair_silent;
    bool pair_active;
    obc_state_t expected;
} transition_case_t;

int main(void)
{
    static const transition_case_t cases[] = {
        {OBC_STATE_STARTUP, true, false, true, false, OBC_STATE_STARTUP},
        {OBC_STATE_STARTUP, true, false, false, true, OBC_STATE_STANDBY},
        {OBC_STATE_STARTUP, true, true, false, false, OBC_STATE_ACTIVE},
        {OBC_STATE_STARTUP, false, true, true, false, OBC_STATE_STANDBY},
        {OBC_STATE_STANDBY, false, false, false, false, OBC_STATE_STANDBY},
        {OBC_STATE_STANDBY, false, false, true, false, OBC_STATE_ACTIVE},
        {OBC_STATE_ACTIVE, true, false, false, false, OBC_STATE_ACTIVE},
        {OBC_STATE_ACTIVE, true, false, false, true, OBC_STATE_ACTIVE},
        {OBC_STATE_ACTIVE, false, false, true, false, OBC_STATE_ACTIVE},
        {OBC_STATE_ACTIVE, false, false, false, true, OBC_STATE_STANDBY}
    };
    size_t index;

    for (index = 0U; index < sizeof(cases) / sizeof(cases[0]); index++) {
        const transition_case_t *test_case = &cases[index];
        obc_state_t actual =
            next_state(test_case->state, test_case->is_a,
                       test_case->startup_complete,
                       test_case->pair_silent, test_case->pair_active);

        if (actual != test_case->expected) {
            fprintf(stderr, "Echec du cas de transition %zu\n", index + 1U);
            if (puts("TEST ECHEC") == EOF) {
                return 1;
            }
            return 1;
        }
    }

    if (puts("TEST OK") == EOF) {
        return 1;
    }
    return 0;
}
