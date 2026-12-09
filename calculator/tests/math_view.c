#include <assert.h>
#include "../math_view.h"

static MathBox measure(const char *s) {
    return math_layout((MathSpan){s,strlen(s)},0,0,true,NULL,NULL,0);
}
int main(void) {
    assert(measure("[1]/[2]").width < measure("1 / 2").width);
    assert(measure("[1]/[2]").below > measure("1 / 2").below);
    assert(measure("√[[1]/[2]]").above > measure("[1]/[2]").above);
    assert(measure("x^[n+1]").above > measure("x").above);
    assert(measure("x_[n+1]").below > measure("x").below);
    assert(measure("x^π").width==17);
}
