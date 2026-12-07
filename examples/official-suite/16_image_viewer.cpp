// 16. ImageViewer (고정점 줌·팬·90° 회전·픽셀 역변환)
#include <graphics-ui/core/specialized_controls.hpp>
#include <cmath>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    ImageViewerModel viewer;
    if (!viewer.setImageSize(3840, 2160) || !viewer.setViewportSize(960, 540)) return 1;
    viewer.fitToViewport();
    if (!viewer.zoomAt(480.0, 270.0, 4.0)) return 2;
    viewer.rotate90(true);
    if (viewer.rotationDegrees() != 90 || std::abs(viewer.zoom() - 1.0) > 1e-6) return 3;
    std::cout << "EX16_IMAGE_VIEWER_PASS zoom=" << viewer.zoom() << " rot=" << viewer.rotationDegrees() << "\n";
    return 0;
}
