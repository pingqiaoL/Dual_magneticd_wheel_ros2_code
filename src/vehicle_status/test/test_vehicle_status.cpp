#include "vehicle_status/VehicleStatusEvaluator.hpp"
#include <stdexcept>
using namespace vehicle_status;
#define CHECK(x)                                                                                   \
    if (!(x))                                                                                      \
    throw std::runtime_error(#x)
struct Rig
{
    VehicleStatusEvaluator v{Settings{}, Time{}};
    msg::XrceStatus link;
    msg::ActuatorArmed arm;
    msg::InputRc rc;
    msg::FailsafeStatus fs;
    msg::MotorFeedback m;
    msg::ThicknessStatus th;
    Camera cam;
    Rig()
    {
        link.connected = true;
        arm.valid = true;
        rc.channel_count = 16;
        m.count = 3;
        for (int i : {0, 2, 3})
        {
            m.configured[i] = true;
            m.protocol[i] = 1;
        }
        th.port_open = th.communication_ready = true;
        th.connection_state = th.ONLINE;
        cam.status.resize(1);
        auto &d = cam.status.front();
        d.name = "camera_capture";
        d.message = "CAPTURING";
        d.values.resize(1);
        d.values.front().key = "captured_frames";
    }
    static uint64_t tick(int ms)
    {
        return 1000000ull + ms * 1000ull;
    }
    Status step(int ms, bool update = true)
    {
        auto t = Time{} + Ms(ms);
        link.timestamp = arm.timestamp = fs.timestamp = rc.timestamp = rc.timestamp_last_signal =
            m.timestamp = tick(ms);
        if (update)
            for (auto &ts : m.timestamp_sample)
                ts = m.timestamp;
        cam.status.front().values.front().value = std::to_string(ms + 1);
        v.accept(link, t);
        v.accept(arm, t);
        v.accept(fs, t);
        v.accept(rc, t);
        v.accept(m, t);
        v.accept(cam, t);
        v.accept(th, t);
        return v.evaluate(t);
    }
    void unlock(int ms)
    {
        arm.armed = true;
        arm.armed_since = tick(ms);
        m.online.fill(true);
        m.enabled.fill(true);
        m.error.fill(1);
    }
};
int main()
{
    Rig r;
    CHECK(r.v.evaluate(Time{}).state == Status::INITIALIZING);
    CHECK(r.v.evaluate(Time{} + Ms(5000)).state == Status::CBOARD_LOST);
    Rig a;
    a.arm.waiting_for_off = true;
    CHECK(a.step(0).state == Status::WAITING_FOR_OFF);
    a.arm.waiting_for_off = false;
    a.step(100);
    CHECK(!a.step(399).standby_ready);
    auto s = a.step(400);
    CHECK(s.standby_ready && !s.motors_ready && s.motor_count == 3 && s.motor_offline_mask == 13);
    a.unlock(500);
    CHECK(a.step(500, false).state == Status::ARMING);
    a.step(600);
    CHECK(a.step(900).vehicle_ready);
    a.m.online[2] = false;
    s = a.step(901);
    CHECK(s.state == Status::FAULT && s.motor_offline_mask == 4);
    a.m.online[2] = true;
    a.step(910);
    CHECK(a.step(1210).vehicle_ready);
    a.th.port_open = false;
    s = a.step(1220);
    CHECK(!s.vehicle_ready && s.chassis_healthy && s.system_fault_flags == Status::THICKNESS_LOST);
    a.arm.valid = false;
    s = a.step(1230);
    CHECK(s.armed && s.state == Status::FAILSAFE);
    a.arm.lockdown = true;
    CHECK(a.step(1240).state == Status::LOCKDOWN);
    s = a.v.evaluate(Time{} + Ms(1740));
    CHECK(!s.arm_state_known && !s.vehicle_ready);
    CHECK(a.v.evaluate(Time{} + Ms(2040)).state == Status::CBOARD_LOST);
    Rig b;
    b.unlock(0);
    b.step(0);
    CHECK(b.step(300).vehicle_ready);
    b.unlock(310);
    CHECK(!b.step(310, false).motors_ready);
    b.m.enabled[3] = false;
    CHECK(b.step(900).state == Status::ARMING);
    CHECK(b.step(1310).state == Status::FAULT);
    b.arm = msg::ActuatorArmed();
    b.arm.valid = true;
    b.step(1320);
    b.step(1900);
    CHECK(b.step(2320).chassis_fault_flags & Status::UNEXPECTED_ENABLE);
    b.m.enabled.fill(false);
    CHECK(!b.step(2330).chassis_fault_flags);
    b.m.error[0] = 8;
    CHECK(b.step(2340).motor_fault_mask == 1);
    b.m.online[0] = false;
    CHECK(b.step(2350).motor_fault_mask == 1);
    b.m.online[0] = true;
    b.m.error[0] = 0;
    CHECK(!b.step(2360).motor_fault_mask);
    b.m.count = 0;
    CHECK(!b.step(2370).motor_config_valid);
    b.m.count = 2;
    CHECK(!b.step(2380).motor_config_valid);
    Rig c;
    c.unlock(0);
    c.step(0);
    CHECK(c.step(300).vehicle_ready);
    ++c.link.session_count;
    c.link.timestamp = Rig::tick(310);
    c.v.accept(c.link, Time{} + Ms(310));
    CHECK(!c.v.evaluate(Time{} + Ms(310)).arm_state_known);
    CHECK(!c.step(320, false).motors_ready);
    c.step(330);
    CHECK(c.step(630).vehicle_ready);
    c.link.connected = false;
    CHECK(c.step(640).state == Status::CBOARD_LOST);
    c.link.connected = true;
    CHECK(!c.step(650).vehicle_ready);
    CHECK(c.step(950).vehicle_ready);
    c.m.motor_id[0] = 7;
    CHECK(!c.step(960, false).motors_ready);
    c.step(970);
    CHECK(c.step(1270).vehicle_ready);
    c.rc.rc_lost = true;
    CHECK(c.step(1280).state == Status::FAILSAFE);
    Rig frozen;
    frozen.step(0);
    frozen.cam.status.front().values.front().value = "1";
    frozen.v.accept(frozen.cam, Time{} + Ms(2999));
    CHECK(!frozen.v.evaluate(Time{} + Ms(3000)).camera_connected);
    Rig expired;
    expired.step(0);
    expired.step(300);
    expired.v.accept(expired.m, Time{} + Ms(799));
    CHECK(!expired.v.evaluate(Time{} + Ms(800)).motor_feedback_fresh);
}
