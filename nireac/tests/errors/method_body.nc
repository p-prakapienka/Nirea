// C errors in a method name its own line, and so do errors after the struct.
struct Cat {
    int age;

    int meow() {
        return unknown_name; // error: unknown_name
    }

    int purr() { return 1; }
}

int main(void) {
    return other_name; // error: other_name
}
