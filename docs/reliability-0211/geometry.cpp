// Standalone local diagnostic. Not linked into the launcher.
#include "WindowGeometry.h"
#include <cstdio>
int main() {
    using namespace WindowGeometry;
    int failures = 0;
    for (const QRect &a : {QRect(0,0,1920,1080), QRect(0,0,1024,576), QRect(0,0,480,300), QRect(0,0,480,270), QRect(-1024,0,1024,576)}) {
        const QRect r = firstOpenRect(a);
        const QRect saved(a.topLeft(), QSize(1024,576));
        const QRect restored = clampRestored(saved, {a});
        std::printf("area %d,%d %dx%d first %d,%d %dx%d fits=%d restored=%dx%d\n",a.x(),a.y(),a.width(),a.height(),r.x(),r.y(),r.width(),r.height(),int(a.contains(r)),restored.width(),restored.height());
        failures += !a.contains(r);
    }
    return failures != 0;
}
