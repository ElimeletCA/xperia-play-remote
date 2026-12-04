#ifndef XPERIA_CREDIT_RECOVERY_H
#define XPERIA_CREDIT_RECOVERY_H

#include <stdint.h>

namespace xperia {
struct PipelineProgress {
    int64_t ebd, fbd, read, rendered, released, refill;
    unsigned ready;
};

class CreditRecovery {
public:
    enum Decision { Wait, Congested, GrantOne, Exhausted };
    CreditRecovery() : grants(0), lastGrant(0) {}

    Decision poll(int64_t now, int64_t deferredSince, const PipelineProgress& progress,
                  unsigned inFlight, bool inputDeferred = true) {
        const int64_t timeout = 450000;
        const int64_t deadline = 2000000;
        if (!deferredSince || now - deferredSince <= timeout ||
                now - progress.released <= timeout) return Wait;
        if (now - deferredSince >= deadline) return Exhausted;
        if (progress.ready || progress.read > progress.released || now - progress.fbd <= timeout) {
            return Congested;
        }
        if (!inputDeferred || inFlight >= 6 || grants >= 2 || (lastGrant && now - lastGrant <= timeout)) return Wait;
        ++grants;
        lastGrant = now;
        return GrantOne;
    }

private:
    unsigned grants;
    int64_t lastGrant;
};
}
#endif
