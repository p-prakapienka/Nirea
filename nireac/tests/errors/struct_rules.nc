struct Cat {
    int age;

    Cat(int age) { // error: constructors are not supported yet
        this.age = age;
    }
    purr() { // error: needs a return type
    }
    static int count() { // error: can't be static
        return 1;
    }
    int meow() { return 1; }
    int meow() { return 2; } // error: already has a method 'meow'
#ifdef LOUD // error: can't contain '#ifdef'
    int volume;
#endif // error: can't contain '#endif'
}

typedef struct { // error: needs a name
    int bark() { return 1; }
} Dog;

int main(void) {
    struct Local {
        int f() { return 1; } // error: only a struct outside functions
    };
    return 0;
}
