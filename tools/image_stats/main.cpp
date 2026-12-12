// gv_image_stats FILE [--grid CxR]: prints one line of brightness numbers for a snapshot
// (PNG, BMP or JPEG), and optionally a grid of mean colours. Exit 0 if read, 1 if not.

#include "ImageStats.hpp"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

void PrintGrid(const std::vector<std::uint8_t>& rgb, int width, int height, int columns, int rows)
{
    const auto cells = gv::tools::MeasureGrid(rgb, width, height, columns, rows);
    for (int row = 0; row < rows; ++row)
    {
        for (int column = 0; column < columns; ++column)
        {
            const auto& cell = cells[static_cast<std::size_t>(row * columns + column)];
            std::printf("%3d,%3d,%3d  ", cell.red, cell.green, cell.blue);
        }
        std::printf("\n");
    }
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: gv_image_stats FILE [--grid CxR]\n");
        return 1;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char* pixels = stbi_load(argv[1], &width, &height, &channels, 3);
    if (!pixels)
    {
        std::fprintf(stderr, "gv_image_stats: can't read %s\n", argv[1]);
        return 1;
    }
    const std::vector<std::uint8_t> rgb(pixels, pixels + static_cast<std::size_t>(width) * height * 3);
    stbi_image_free(pixels);

    std::printf("%s\n", gv::tools::DescribeStats(gv::tools::MeasureImage(rgb, width, height)).c_str());

    int columns = 0;
    int rows = 0;
    const bool wantsGrid = argc >= 4 && std::strcmp(argv[2], "--grid") == 0;
    if (wantsGrid && std::sscanf(argv[3], "%dx%d", &columns, &rows) == 2 && columns > 0 && rows > 0)
        PrintGrid(rgb, width, height, columns, rows);

    return 0;
}
