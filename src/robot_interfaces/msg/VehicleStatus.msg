# 整机状态枚举
uint8 INITIALIZING      = 0
uint8 WAITING_FOR_OFF   = 1
uint8 STANDBY_NOT_READY = 2
uint8 STANDBY_READY     = 3
uint8 ARMING            = 4
uint8 RUNNING_READY     = 5
uint8 FAULT             = 6
uint8 FAILSAFE          = 7
uint8 LOCKDOWN          = 8
uint8 CBOARD_LOST       = 9

builtin_interfaces/Time stamp

uint8 state

# 整机就绪状态
bool standby_ready
bool vehicle_ready

# 基础设备状态
bool cboard_connected
bool rc_connected
bool camera_connected
bool thickness_connected

# 控制状态
bool armed
bool arm_valid
bool waiting_for_off
bool lockdown
bool failsafe_active

# 电机状态
bool motor_feedback_fresh
bool motor_config_valid
bool motors_ready

uint8 motor_count
uint8 motor_online_count
uint8 motor_enabled_count

# 各电机异常掩码
uint32 motor_offline_mask
uint32 motor_disabled_mask
uint32 motor_fault_mask

# 整机故障掩码
uint32 fault_flags
# 区分未知锁态与已锁定
bool arm_state_known
bool chassis_healthy
uint32 chassis_fault_flags
uint32 system_fault_flags

# fault_flags 为以下标志的按位或
uint32 BOARD_LOST=1
uint32 RC_LOST=2
uint32 ARM_INVALID=4
uint32 RC_FAILSAFE=8
uint32 OUTPUT_INHIBITED=16
uint32 MOTOR_STREAM_LOST=32
uint32 MOTOR_CONFIG_ERROR=64
uint32 MOTOR_ERROR=128
uint32 MOTOR_NOT_READY=256
uint32 UNEXPECTED_ENABLE=512
uint32 CAMERA_LOST=1024
uint32 THICKNESS_LOST=2048
