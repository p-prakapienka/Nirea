struct Cat {
    int meow() {
        return 1;
    }
}

struct Dog {
    int age;
}

int main(void) {
    Dog dog = {1};
    dog.meow(); // error: incompatible
    dog.bark(); // error: bark
    return 0;
}
