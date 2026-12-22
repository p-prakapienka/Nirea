int main(void) {
    static int[] cache;
    static int[] values = {1, 2}; // error: make it global
    cache = values;
    return 0;
}
