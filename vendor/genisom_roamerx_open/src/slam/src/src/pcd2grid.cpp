
#include "pcd2grid.h"

#include <cmath>
#include <filesystem>
#include <limits>

namespace robot::slam
{
    Pcd2Grid::Pcd2Grid(const Pcd2GridOptions &options) : options_(options)
    {
    }

    void Pcd2Grid::run(const CloudPtr &pcd_cloud, const std::string &file_name)
    {
        CloudPtr cloud_after_pass_through = CloudPtr(new PointCloudType());
        CloudPtr cloud_after_radius = CloudPtr(new PointCloudType());
        nav_msgs::msg::OccupancyGrid map_topic_msg;

        PassThroughFilter(pcd_cloud, cloud_after_pass_through);
        RadiusOutlierFilter(cloud_after_pass_through, cloud_after_radius);
        if (cloud_after_radius->empty())
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "Cannot create occupancy map: filtered PCD is empty");
            return;
        }
        SetMapTopicMsg(cloud_after_radius, map_topic_msg);
        if (map_topic_msg.info.width == 0 || map_topic_msg.info.height == 0)
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "Cannot create occupancy map: invalid grid dimensions");
            return;
        }
        SavePGMAndYAML(map_topic_msg, file_name);
    }
    void Pcd2Grid::PassThroughFilter(const CloudPtr &pcd_cloud, CloudPtr &cloud_after_pass_through)
    {
        pcl::PassThrough<PointType> passthrough;
        passthrough.setInputCloud(pcd_cloud);
        passthrough.setFilterFieldName("z");
        passthrough.setFilterLimits(options_.thre_z_min, options_.thre_z_max);
        // passthrough.setFilterLimitsNegative(flag_in);
        passthrough.setNegative(bool(options_.flag_pass_through));
        passthrough.filter(*cloud_after_pass_through);
        // pcl::io::savePCDFile<PointType>(options_.file_name + "_filter.pcd",
        //                                 *cloud_after_pass_through);
        // std::cout << "Point cloud size after passthrough filter: "
        //           << cloud_after_pass_through->points.size() << std::endl;
    }

    void Pcd2Grid::RadiusOutlierFilter(const CloudPtr &pcd_cloud, CloudPtr &cloud_after_radius)
    {
        pcl::RadiusOutlierRemoval<PointType> radiusoutlier;
        radiusoutlier.setInputCloud(pcd_cloud);
        radiusoutlier.setRadiusSearch(options_.thre_radius);
        radiusoutlier.setMinNeighborsInRadius(options_.thres_point_count);
        radiusoutlier.filter(*cloud_after_radius);
        // pcl::io::savePCDFile<PointType>(options_.file_name + "_radius_filter.pcd",
        //                                 *cloud_after_radius);
        // std::cout << "Point cloud size after radius filter: "
        //           << cloud_after_radius->points.size() << std::endl;
    }

    void Pcd2Grid::SetMapTopicMsg(const CloudPtr cloud, nav_msgs::msg::OccupancyGrid &msg)
    {
        msg.header.stamp = rclcpp::Clock().now();
        msg.header.frame_id = "map";
        msg.info.map_load_time = rclcpp::Clock().now();
        msg.info.resolution = options_.map_resolution;

        if (!cloud || cloud->points.empty()
            || !std::isfinite(options_.map_resolution)
            || options_.map_resolution <= 0.0)
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "PCD is empty or map resolution is invalid");
            return;
        }

        double x_min = std::numeric_limits<double>::infinity();
        double x_max = -std::numeric_limits<double>::infinity();
        double y_min = std::numeric_limits<double>::infinity();
        double y_max = -std::numeric_limits<double>::infinity();
        for (const auto &point : cloud->points)
        {
            if (!std::isfinite(point.x) || !std::isfinite(point.y))
                continue;
            x_min = std::min(x_min, static_cast<double>(point.x));
            x_max = std::max(x_max, static_cast<double>(point.x));
            y_min = std::min(y_min, static_cast<double>(point.y));
            y_max = std::max(y_max, static_cast<double>(point.y));
        }
        if (!std::isfinite(x_min) || !std::isfinite(y_min))
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "PCD contains no finite XY points");
            return;
        }

        const double resolution = options_.map_resolution;
        const double origin_x = std::floor(x_min / resolution) * resolution;
        const double origin_y = std::floor(y_min / resolution) * resolution;
        const auto width = static_cast<std::uint64_t>(
            std::ceil((x_max - origin_x) / resolution)) + 1U;
        const auto height = static_cast<std::uint64_t>(
            std::ceil((y_max - origin_y) / resolution)) + 1U;
        constexpr std::uint64_t maximum_grid_cells = 50000000U;
        if (width == 0 || height == 0
            || width > std::numeric_limits<std::uint32_t>::max()
            || height > std::numeric_limits<std::uint32_t>::max()
            || width > maximum_grid_cells / height)
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "Refusing invalid or oversized occupancy grid");
            return;
        }

        msg.info.origin.position.x = origin_x;
        msg.info.origin.position.y = origin_y;
        msg.info.origin.position.z = 0.0;
        msg.info.origin.orientation.w = 1.0;
        msg.info.width = static_cast<std::uint32_t>(width);
        msg.info.height = static_cast<std::uint32_t>(height);
        msg.data.assign(static_cast<std::size_t>(width * height), -1);

        RCLCPP_INFO(rclcpp::get_logger("rclcpp"), "Data size: %ld", msg.data.size());

        cv::Mat occupied_mask(
            static_cast<int>(msg.info.height),
            static_cast<int>(msg.info.width),
            CV_8UC1,
            cv::Scalar(0));
        for (const auto &point : cloud->points)
        {
            if (!std::isfinite(point.x) || !std::isfinite(point.y))
                continue;
            const auto i = static_cast<std::int64_t>(
                std::floor((point.x - origin_x) / resolution));
            const auto j = static_cast<std::int64_t>(
                std::floor((point.y - origin_y) / resolution));
            if (i < 0 || j < 0
                || i >= static_cast<std::int64_t>(msg.info.width)
                || j >= static_cast<std::int64_t>(msg.info.height))
                continue;
            occupied_mask.at<uchar>(
                static_cast<int>(j), static_cast<int>(i)) = 255;
        }

        std::vector<cv::Point> occupied_pixels;
        cv::findNonZero(occupied_mask, occupied_pixels);
        if (occupied_pixels.size() < 3)
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "Cannot infer observed map area from fewer than "
                         "three occupied grid cells");
            msg.info.width = 0;
            msg.info.height = 0;
            msg.data.clear();
            return;
        }

        std::vector<cv::Point> observed_hull;
        cv::convexHull(occupied_pixels, observed_hull);
        if (observed_hull.size() < 3
            || std::abs(cv::contourArea(observed_hull)) < 1.0)
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "Cannot infer a non-degenerate observed map area");
            msg.info.width = 0;
            msg.info.height = 0;
            msg.data.clear();
            return;
        }

        cv::Mat observed_mask(
            occupied_mask.rows,
            occupied_mask.cols,
            CV_8UC1,
            cv::Scalar(0));
        cv::fillConvexPoly(
            observed_mask, observed_hull, cv::Scalar(255), cv::LINE_8);
        for (int row = 0; row < observed_mask.rows; ++row)
        {
            const auto *observed = observed_mask.ptr<uchar>(row);
            for (int column = 0; column < observed_mask.cols; ++column)
            {
                if (observed[column] == 0)
                    continue;
                const auto index = static_cast<std::size_t>(column)
                    + static_cast<std::size_t>(row) * msg.info.width;
                msg.data[index] = 0;
            }
        }
        for (const auto &pixel : occupied_pixels)
        {
            const auto index = static_cast<std::size_t>(pixel.x)
                + static_cast<std::size_t>(pixel.y) * msg.info.width;
            msg.data[index] = 100;
        }
    }

    void Pcd2Grid::SavePGMAndYAML(const nav_msgs::msg::OccupancyGrid &msg, const std::string &name)
    {
        int width = msg.info.width;
        int height = msg.info.height;

        // Save PGM
        cv::Mat image(height, width, CV_8UC1);

        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                int8_t data = msg.data[x + y * width];
                if (data == -1)
                {
                    image.at<uchar>(y, x) = 205; // Unknown
                }
                else
                {
                    image.at<uchar>(y, x) = 255 - data * 255 / 100; // Occupied
                }
            }
        }
        cv::flip(image, image, 0); // resolve image mirroring issues
        std::string pgm_file = name + ".pgm";
        if (!cv::imwrite(pgm_file, image))
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "Failed to save PGM file: %s", pgm_file.c_str());
            return;
        }
        RCLCPP_INFO(rclcpp::get_logger("rclcpp"), "Saved PGM file: %s", pgm_file.c_str());

        // Save YAML
        std::string yaml_file = name + ".yaml";
        std::ofstream yaml_output(yaml_file);
        if (!yaml_output.is_open())
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "Failed to open YAML file: %s", yaml_file.c_str());
            return;
        }
        const auto image_name =
            std::filesystem::path(pgm_file).filename().string();
        yaml_output << "image: " << image_name << std::endl;
        yaml_output << "resolution: " << msg.info.resolution << std::endl;
        yaml_output << "origin: [" << msg.info.origin.position.x << ", "
                    << msg.info.origin.position.y << ", "
                    << msg.info.origin.position.z << "]" << std::endl;
        yaml_output << "negate: 0" << std::endl;
        yaml_output << "occupied_thresh: 0.65" << std::endl;
        yaml_output << "free_thresh: 0.196" << std::endl;
        yaml_output.close();
        if (!yaml_output)
        {
            RCLCPP_ERROR(rclcpp::get_logger("pcd2grid"),
                         "Failed while writing YAML file: %s",
                         yaml_file.c_str());
            return;
        }

        RCLCPP_INFO(rclcpp::get_logger("rclcpp"), "Saved YAML file: %s", yaml_file.c_str());
    }
}
