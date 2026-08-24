#include "pcd2grid.h"

#include <gtest/gtest.h>

#include <opencv2/imgcodecs.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace
{

class TemporaryDirectory
{
public:
    TemporaryDirectory()
    {
        path = std::filesystem::temp_directory_path()
            / ("pcd2grid_test_"
               + std::to_string(
                   std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(path);
    }

    ~TemporaryDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }

    std::filesystem::path path;
};

robot::slam::CloudPtr cloudFrom(
    std::initializer_list<std::array<float, 3>> coordinates)
{
    auto cloud = robot::slam::CloudPtr(new robot::slam::PointCloudType());
    cloud->reserve(coordinates.size());
    for (const auto &coordinate : coordinates)
    {
        robot::slam::PointType point;
        point.x = coordinate[0];
        point.y = coordinate[1];
        point.z = coordinate[2];
        cloud->push_back(point);
    }
    cloud->width = static_cast<std::uint32_t>(cloud->size());
    cloud->height = 1;
    cloud->is_dense = true;
    return cloud;
}

robot::slam::Pcd2GridOptions testOptions()
{
    robot::slam::Pcd2GridOptions options;
    options.thre_z_min = 0.1;
    options.thre_z_max = 2.0;
    options.map_resolution = 0.25;
    options.thre_radius = 2.0;
    options.thres_point_count = 1;
    return options;
}

TEST(Pcd2Grid, SavesBoundedUnknownFreeAndOccupiedMap)
{
    TemporaryDirectory directory;
    const auto prefix = directory.path / "custom_name";
    const auto cloud = cloudFrom({
        {0.0F, 0.0F, 1.0F},
        {1.0F, 0.0F, 1.0F},
        {0.0F, 1.0F, 1.0F},
        {0.5F, 0.5F, 1.0F},
    });

    Pcd2Grid(testOptions()).run(cloud, prefix.string());

    const auto image = cv::imread(
        (prefix.string() + ".pgm"), cv::IMREAD_GRAYSCALE);
    ASSERT_FALSE(image.empty());
    EXPECT_EQ(image.cols, 5);
    EXPECT_EQ(image.rows, 5);

    // Grid y=0 is flipped to the final image's bottom row.
    EXPECT_EQ(image.at<uchar>(4, 0), 0);
    EXPECT_EQ(image.at<uchar>(3, 1), 255);
    EXPECT_EQ(image.at<uchar>(0, 4), 205);

    std::ifstream yaml(prefix.string() + ".yaml");
    ASSERT_TRUE(yaml.is_open());
    const std::string content{
        std::istreambuf_iterator<char>(yaml),
        std::istreambuf_iterator<char>()};
    EXPECT_NE(content.find("image: custom_name.pgm"), std::string::npos);
}

TEST(Pcd2Grid, RejectsDegenerateObservedArea)
{
    TemporaryDirectory directory;
    const auto prefix = directory.path / "degenerate";
    const auto cloud = cloudFrom({
        {0.0F, 0.0F, 1.0F},
        {0.5F, 0.0F, 1.0F},
        {1.0F, 0.0F, 1.0F},
    });

    Pcd2Grid(testOptions()).run(cloud, prefix.string());

    EXPECT_FALSE(std::filesystem::exists(prefix.string() + ".pgm"));
    EXPECT_FALSE(std::filesystem::exists(prefix.string() + ".yaml"));
}

}  // namespace
