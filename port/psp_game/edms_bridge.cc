#include <stdint.h>
#include "fixpp.h"

extern void null_function(int32_t dummy);
void null_function(int dummy) {
    null_function((int32_t)dummy);
}

extern void dirac_mechanicals(int object, Fixpoint F[3], Fixpoint T[3]);
void dirac_mechanicals(int32_t object, Fixpoint F[3], Fixpoint T[3]) {
    dirac_mechanicals((int)object, F, T);
}

extern void get_boundary_conditions(int object, Fixpoint radius, Fixpoint position[3],
                                    Fixpoint derivatives[3]);
void get_boundary_conditions(int32_t object, Fixpoint radius, Fixpoint position[3],
                             Fixpoint derivatives[3]) {
    get_boundary_conditions((int)object, radius, position, derivatives);
}
