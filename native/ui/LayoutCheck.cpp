#include "LayoutGeometry.h"
#include <iostream>
#include <stdexcept>
#include <array>
void require(bool b) { if(!b)throw std::runtime_error("Screen-fit regression"); }
int main() {
    // Logical work areas: ultrawide at 125%, 1080p at 150%/200%, laptop, 4K and small remote desktop.
    const std::array<jedipalm::PixelSize,6> displays{{{2048,824},{1280,680},{960,500},{1366,728},{3840,2112},{800,560}}};
    struct App {jedipalm::PixelSize preferred;double aspect;};
    const std::array<App,3> apps{{{{900,1075},1000./1194.},{{1600,840},1600./840.},{{1040,1050},1040./1050.}}};
    for(auto display:displays)for(auto app:apps) {
        const auto size=jedipalm::fittedSize(app.preferred,{display.x-48,display.y-112},app.aspect);
        require(size.x+48<=display.x && size.y+112<=display.y);
        require(std::abs(size.x-size.y*app.aspect)<=2);
        require(size.x<=app.preferred.x && size.y<=app.preferred.y);
        // A move to a larger display must preserve a user's smaller chosen size.
        auto preserved=jedipalm::fittedSize(size,{3840,2000},app.aspect);
        require(preserved.x<=size.x&&preserved.y<=size.y);
    }
    std::cout<<"PASS: 18 screen/app combinations, DPI work areas, aspect ratio and monitor resize\n";
}
