int main(void) {
    int data[2] = {1, 2};
    int[] a = data; // error: incompatible
    double[] b = {1.5};
    a = b; // error: incompatible
    a.length = 3; // error
    return a.size; // error
}
