int main(void) {
    int i = 0;
again:
    i++;
    if (i < 3) goto again; // error: 'goto' is not allowed in Nireac
    char quote = '"'; goto again; // error: 'goto' is not allowed in Nireac
    return quote;
}
