// Interforyta v1.4.0 단위 테스트: WCAG 2.1 명암비 및 접근성 색상 선택 검증
#include <interforyta/core/theme_accessibility.hpp>
#include <interforyta/core/version.hpp>
#include <cmath>
#include <iostream>

int main() {
    if (INTERFORYTA_VERSION_MAJOR != 1 || INTERFORYTA_VERSION_MINOR != 4 || INTERFORYTA_VERSION_PATCH != 0) {
        std::cerr << "Version mismatch\n";
        return 1;
    }

    const interforyta::AccessibleRgb black{0, 0, 0};
    const interforyta::AccessibleRgb white{255, 255, 255};
    const interforyta::AccessibleRgb gray{118, 118, 118};

    const double bw = interforyta::contrastRatio(black, white);
    if (std::abs(bw - 21.0) > 0.01) {
        std::cerr << "Black/white contrast ratio expected 21.0, got " << bw << "\n";
        return 1;
    }
    if (!interforyta::meetsWcagAA(black, white) || !interforyta::meetsWcagAAA(black, white)) {
        std::cerr << "Black/white should pass AA and AAA\n";
        return 1;
    }
    if (interforyta::meetsWcagAA(gray, gray)) {
        std::cerr << "Identical colors must fail AA\n";
        return 1;
    }

    // 어두운 배경에는 밝은 전경색, 밝은 배경에는 어두운 전경색 선택
    if (interforyta::pickAccessibleForeground(black) != interforyta::AccessibleRgb{245, 245, 245}) {
        std::cerr << "Expected light foreground on dark bg\n";
        return 1;
    }
    if (interforyta::pickAccessibleForeground(white) != interforyta::AccessibleRgb{18, 18, 18}) {
        std::cerr << "Expected dark foreground on light bg\n";
        return 1;
    }

    std::cout << "PASS Interforyta v1.4.0 ThemeAccessibility (contrast=" << bw << ")\n";
    return 0;
}
