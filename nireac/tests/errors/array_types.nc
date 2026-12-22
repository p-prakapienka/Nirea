int main(void) {
    int data[2] = {1, 2};
    int[] a = data, b = data; // error: one variable at a time
    int[] c = {1, 2}; // error: write the C form 'c[] = {...}'
    return 0;
}
