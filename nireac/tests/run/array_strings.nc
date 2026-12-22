// A string can be given to a char[] everywhere its type is known.
#include <stdio.h>
#include <string.h>

struct Person {
    int age;
    char[] name;
    char[][] tags;

    char[] getName() { return name; }
    char getInitial() { return name[0]; }
    void setName(char[] name) { this.name = name; }
    void clear() { name = ""; }
    char[] kind() { return "person"; }
}

static void greet(const char[] greeting, Person *person) {
    printf("%s, %s!\n", greeting.data, person->name.data);
}

int main(void) {
    Person ann = {30, "Ann", {"tall", "kind"}};
    greet("Hello", &ann); // expect: Hello, Ann!
    printf("%c %d %zu\n", ann.getInitial(), ann.getName().length, strlen(ann.getName().data)); // expect: A 3 3
    ann.setName("Bob");
    ann.name[0] = 'R';
    printf("%s %s\n", ann.getName().data, ann.kind().data); // expect: Rob person
    printf("%d %s %c\n", ann.tags.length, ann.tags[1].data, ann.tags[1][0]); // expect: 2 kind k
    ann.name = "Eve" "lyn";
    printf("%s\n", ann.name.data); // expect: Evelyn
    ann.clear();
    printf("%d\n", ann.name.length); // expect: 0

    Person[] people = {{1, "A"}, {.name = "B", .age = 2}, ann};
    printf("%s %d %d\n", people[1].getName().data, people[1].age, people.length); // expect: B 2 3
    printf("%s\n", ((Person){3, "C"}).name.data); // expect: C
    Person nobody = {0};
    printf("[%s] %d\n", nobody.name.data, nobody.name.length); // expect: [] 0
    return 0;
}
