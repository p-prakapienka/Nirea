#include <stdio.h>

struct Person {
    char[] name;
    int age;

    char[] getName() {
        return name;
    }

    void setName(char[] name) {
        this.name = name;
    }

    void birthday() {
        age++;
    }
}

int main(void) {
    Person person = {"Ann", 30};
    printf("%s\n", person.getName().data); // expect: Ann
    person.setName("Bob");
    person.birthday();
    printf("%s %d\n", person.name.data, person.age); // expect: Bob 31

    Person *p = &person;
    p->birthday();
    printf("%d\n", p->age); // expect: 32
    return 0;
}
