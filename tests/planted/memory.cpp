// Planted bug: reads memory after freeing it.
int main(int argc, char **) {
    int *p = new int(argc);
    delete p;
    return *p == 12345;
}
