#pragma once
#include <algorithm>
inline constexpr int bridgePanelWidth=340, bridgeCompactHeight=620, bridgeExpandedHeight=994;
// Coordinates are physical pixels, independent of cursor motion after opening.
struct PanelRect { int left,top,right,bottom; };
struct PanelPosition { int x,y; };
inline PanelPosition panelPosition(PanelRect work, int anchorX, int anchorY, int w, int h, bool below=false) {
    return {std::clamp(anchorX-w/2,work.left,std::max(work.left,work.right-w)),
            std::clamp(below?anchorY:anchorY-h,work.top,std::max(work.top,work.bottom-h))};
}
