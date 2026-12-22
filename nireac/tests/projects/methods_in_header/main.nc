#include <stdio.h>
#include "person.nh"

int main(void) {
    Person ann = {"Ann", {"Minsk"}};
    greet(&ann);
    printf("%s\n", ann.address.getCity().data);
    return 0;
}
