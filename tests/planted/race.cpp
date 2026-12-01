// Planted bug: two threads write one variable without synchronization.
#include <thread>
namespace {
int shared = 0;
void work() {
    for (int i = 0; i < 100000; i++)
        shared++;
}
} // namespace
int main() {
    std::thread a(work), b(work);
    a.join();
    b.join();
    return shared == 1;
}
