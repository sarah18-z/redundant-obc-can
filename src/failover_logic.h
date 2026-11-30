#ifndef FAILOVER_LOGIC_H
#define FAILOVER_LOGIC_H

#include <stdbool.h>

typedef enum {
    OBC_STATE_STARTUP,
    OBC_STATE_STANDBY,
    OBC_STATE_ACTIVE
} obc_state_t;

static inline obc_state_t next_state(obc_state_t state, bool is_a,
                                     bool startup_complete,
                                     bool pair_silent, bool pair_active)
{
    switch (state) {
    case OBC_STATE_STARTUP:
        if (pair_active) {
            return OBC_STATE_STANDBY;
        }
        if (!startup_complete) {
            return OBC_STATE_STARTUP;
        }
        return is_a ? OBC_STATE_ACTIVE : OBC_STATE_STANDBY;

    case OBC_STATE_STANDBY:
        return pair_silent ? OBC_STATE_ACTIVE : OBC_STATE_STANDBY;

    case OBC_STATE_ACTIVE:
        if (pair_active && !is_a) {
            return OBC_STATE_STANDBY;
        }
        return OBC_STATE_ACTIVE;
    }

    return state;
}

#endif
