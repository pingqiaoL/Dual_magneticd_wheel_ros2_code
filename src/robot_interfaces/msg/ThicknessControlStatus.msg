# 测厚机构控制状态，供下位机模块和 Orin 订阅。
uint8 WAITING_FOR_ARM = 0
uint8 HOMING = 1
uint8 WAITING_FOR_FIRST_WORK = 2
uint8 MANUAL_CONTROL = 3
uint8 FAULT = 4

uint64 timestamp          # C 板单调时钟，单位微秒
uint8 phase               # 控制阶段
uint8 sf_position         # ManualControlSwitches::POSITION_*，ON=上，OFF=下
uint8 lift_status         # ProbeLift::Status
uint8 lift_error          # ProbeLift::Error
uint64 ready_since        # 当前就绪周期起点，未就绪时为 0
bool measurement_ready    # 有效控制期间下压到位且工作开关稳定
