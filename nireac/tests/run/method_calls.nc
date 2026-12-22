// Structs can have methods with the same name. The object can be any expression.
#include <stdio.h>

struct Cat {
    int id;

    int getId() { return id; }
    Cat *self() { return this; }
}

struct Dog {
    int id;
    Cat friend;
    Cat *enemy;

    int getId() { return id + 100; }
    Dog *self() { return this; }
    int friends() { return friend.getId() + enemy->getId() + this.getId(); }
    void rename(int id) { this->id = id; }
}

static int calls = 0;

static Dog *find(Dog *dogs, int i) {
    calls++;
    return &dogs[i];
}

int main(void) {
    Cat cat = {1};
    Dog dogs[2] = {{2, {3}, &cat}, {4, {5}, &cat}};
    printf("%d %d\n", cat.getId(), dogs[1].getId()); // expect: 1 104
    printf("%d\n", find(dogs, 1)->getId()); // expect: 104
    printf("%d\n", (*find(dogs, 0)).friend.getId()); // expect: 3
    printf("%d\n", calls); // expect: 2
    printf("%d\n", dogs[0].self()->self()->self()->getId()); // expect: 102
    printf("%d\n", dogs[0].friends()); // expect: 106
    dogs[0].self() // the call goes on
        ->rename(
            dogs[1].getId() + 1);
    printf("%d %d\n", dogs[0].id, __LINE__); // expect: 105 41
    printf("%d\n", (Cat){9}.getId()); // expect: 9
    if (calls) (cat).getId();
    return 0;
}
