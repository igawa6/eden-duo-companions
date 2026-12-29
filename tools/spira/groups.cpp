#include "tracker/tracker.h"
#include <cstdio>
#include <initializer_list>

int main() {
    using namespace spira::tracker;
    for (bool x2: {false,true}) {
        for(int g=0;g<groups(x2);g++) std::printf("%d ", group(x2,g).size);
        std::puts("");
    }
}
