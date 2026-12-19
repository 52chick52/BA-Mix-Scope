#pragma once
#include <array>
namespace balance {
// One vote per qualifying song. Drums, bass, other, vocals in relative
// K-weighted dB. See docs/rock.md for measurements, sources and licences.
inline constexpr std::array<std::array<float, 4>, 9> rockLevels = {{
    {0.78544f, -2.04304f, 2.09847f, -0.84086f}, // Jamendo 759137
    {-1.20733f, -3.92304f, 2.84542f, 2.28496f}, // Jamendo 1032333
    {0.10715f, -3.99779f, 2.49592f, 1.39473f}, // Jamendo 1032340
    {-2.40586f, -0.87702f, 1.50120f, 1.78168f}, // Jamendo 1221533
    {-0.83226f, 0.63171f, 0.88580f, -0.68525f}, // Jamendo 1383727
    {-1.82825f, -6.56422f, 3.66502f, 4.72745f}, // Jamendo 1393516
    {1.46929f, -4.59828f, 1.53928f, 1.58970f}, // Jamendo 1393523
    {-0.46256f, -3.21450f, 2.21148f, 1.46558f}, // Jamendo 1419657
    {-0.71347f, -6.11443f, 3.07362f, 3.75428f}, // Jamendo 1419659
}};
} // namespace balance
