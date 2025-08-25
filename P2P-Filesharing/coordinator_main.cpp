#include "coordinator.h"

int main() {
    Coordinator coord(54000);
    if (!coord.init()) return 1;
    coord.run();
    return 0;
}
