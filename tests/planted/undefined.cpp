// Planted bug: signed overflow.
int main(int argc, char **) {
    volatile int x = 2147483647;
    x = x + argc;
    return 0;
}
