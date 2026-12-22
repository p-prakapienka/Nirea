#include <stdio.h>
#include "person.nh"

void greet(Person *person) {
    printf("Hello, %s from %s!\n", person->getName().data, person->getCity().data);
}
