#include "measurement_manager/StateProtocol.hpp"
#include "robot_common/io/SerialPort.hpp"

#include <rclcpp/rclcpp.hpp>
#include <robot_interfaces/msg/measurement_ready.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <random>
#include <thread>

using namespace std::chrono_literals;

namespace
{
using cboard_link::Frame;
using cboard_link::Kind;
using Ready = robot_interfaces::msg::MeasurementReady;
using Clock = std::chrono::steady_clock;

constexpr auto QUERY_INTERVAL = 100ms;
constexpr auto LINK_TIMEOUT = 300ms;
constexpr auto RETRY_INTERVAL = 100ms;
constexpr int IO_TIMEOUT_MS = 10;

class CBoardLinkNode final : public rclcpp::Node
{
public:
    CBoardLinkNode() : Node("cboard_link_node"),
        _device_path(declare_parameter<std::string>("device_path", "/dev/ttyTHS1"))
    {
        _publisher = create_publisher<Ready>("/cboard/measurement_ready", 1);
        _worker = std::thread([this] { run(); });
    }

    ~CBoardLinkNode() override
    {
        _should_stop.store(true);
        _worker.join();
    }

private:
    void publish(bool is_ready, uint64_t ready_epoch, Clock::time_point expires_at = {})
    {
        Ready message;
        message.ready = is_ready;
        message.epoch = ready_epoch;
        message.expires_at_monotonic_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
            expires_at.time_since_epoch()).count();
        _publisher->publish(message);
    }

    void run()
    {
        try
        {
            robot_common::io::SerialPort port(_device_path, 115200);
            std::random_device next_session;
            publish(false, 0);
            while (!_should_stop.load() && rclcpp::ok())
            {
                if (port.open_port())
                {
                    const auto session = static_cast<uint32_t>(next_session());
                    run_port(port, session == 0 ? 1 : session);
                    port.close_port();
                }
                else
                {
                    RCLCPP_WARN_THROTTLE(get_logger(), *get_clock(), 5000,
                        "Cannot open CBoard UART %s: %s", _device_path.c_str(),
                        port.last_error().c_str());
                }
                if (_should_stop.load() || !rclcpp::ok()) { break; }
                publish(false, 0);
                std::this_thread::sleep_for(RETRY_INTERVAL);
            }
        }
        catch (const std::exception &error)
        {
            // The manager's own expiry still closes the gate if this worker exits.
            RCLCPP_ERROR(get_logger(), "CBoard UART worker stopped: %s", error.what());
        }
    }

    void run_port(robot_common::io::SerialPort &port, uint32_t session)
    {
        cboard_link::Decoder decoder;
        auto next_query = Clock::now();
        auto reply_deadline = next_query + LINK_TIMEOUT;
        uint32_t query = 0;
        uint32_t answered_query = 0;
        uint64_t revision = 0;
        uint64_t ready_epoch = 0;
        bool is_ready = false;
        bool is_online = false;

        while (!_should_stop.load() && rclcpp::ok())
        {
            const auto now = Clock::now();
            if (now >= reply_deadline)
            {
                RCLCPP_WARN_THROTTLE(get_logger(), *get_clock(), 5000,
                    "CBoard UART %s: no matching reply within 300 ms",
                    _device_path.c_str());
                break;
            }
            if (now >= next_query)
            {
                if (++query == 0) { ++query; }
                uint8_t request[cboard_link::FRAME_BYTES];
                cboard_link::encode({Kind::Query, session, query, 0, false}, request);
                if (port.write_bytes(request, sizeof(request), IO_TIMEOUT_MS) !=
                    static_cast<ssize_t>(sizeof(request)))
                {
                    break;
                }
                next_query = now + QUERY_INTERVAL;
            }

            uint8_t bytes[128];
            const auto count = port.read_bytes(bytes, sizeof(bytes), IO_TIMEOUT_MS);
            if (count < 0) { break; }
            for (ssize_t index = 0; index < count; ++index)
            {
                Frame frame{};
                if (!decoder.feed(bytes[index], frame) || frame.session != session ||
                    frame.revision == 0) { continue; }

                const bool is_matched_reply = frame.kind == Kind::Reply &&
                    frame.query == query && frame.query != answered_query;
                const bool is_event = frame.kind == Kind::Event && frame.query == 0 && is_online;
                if (!is_matched_reply && !is_event) { continue; }
                if (Clock::now() >= reply_deadline) { break; }
                if (frame.revision < revision ||
                    (frame.revision == revision && frame.ready != is_ready))
                {
                    if (is_matched_reply) { return; }
                    continue;
                }

                if (is_matched_reply)
                {
                    answered_query = query;
                    reply_deadline = Clock::now() + LINK_TIMEOUT;
                    if (!is_online)
                    {
                        RCLCPP_INFO(get_logger(), "CBoard UART connected: %s", _device_path.c_str());
                        is_online = true;
                    }
                }
                if (is_matched_reply || frame.revision != revision)
                {
                    if (!frame.ready)
                    {
                        ready_epoch = 0;
                    }
                    else if (ready_epoch == 0 || frame.revision != revision)
                    {
                        const auto now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                            Clock::now().time_since_epoch()).count();
                        _last_epoch = std::max(_last_epoch + 1, static_cast<uint64_t>(now_ns));
                        ready_epoch = _last_epoch;
                    }
                    revision = frame.revision;
                    is_ready = frame.ready;
                    publish(is_ready, ready_epoch, reply_deadline);
                }
            }
        }
    }

    const std::string _device_path;
    rclcpp::Publisher<Ready>::SharedPtr _publisher;
    std::atomic<bool> _should_stop{false};
    std::thread _worker;
    uint64_t _last_epoch{0};
};
}

int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    rclcpp::spin(std::make_shared<CBoardLinkNode>());
    rclcpp::shutdown();
    return 0;
}
