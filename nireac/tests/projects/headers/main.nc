#include <stdio.h>

#include "shapes/point.nh"
#include "shapes/util.nh"
#include "text/util.nh"
#include "limits_local.h"

int main(void) {
    Point p = {3, 4};
    printf("%d\n", point_length_squared(p));
    printf("%s\n", shapes_name());
    printf("%s\n", text_name());
    printf("%d\n", LOCAL_LIMIT);
    return 0;
}
