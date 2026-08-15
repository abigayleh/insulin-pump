#include "core/delivery/basal_scheduler.h"

namespace pump {

Units BasalScheduler::insulinBetween(SimTime from, SimTime to) const {
    if (to <= from) {
        return Units::zero();
    }

    Units total = Units::zero();
    SimTime cursor = from;
    while (cursor < to) {
        const TimeOfDay tod = TimeOfDay::from(cursor);
        const Minutes untilBoundary = profile_.untilNextBoundary(tod);
        const SimTime boundary = cursor + untilBoundary;
        const SimTime stop = boundary < to ? boundary : to;
        total += profile_.rateAt(tod) * (stop - cursor);
        cursor = stop;
    }
    return total;
}

} // namespace pump
