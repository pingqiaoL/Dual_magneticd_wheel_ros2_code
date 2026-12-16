cmake_minimum_required(VERSION 3.8)
project(robot_interfaces)

find_package(ament_cmake REQUIRED)
find_package(rosidl_default_generators REQUIRED)
find_package(builtin_interfaces REQUIRED)

rosidl_generate_interfaces(${PROJECT_NAME}
  "msg/ThicknessReading.msg"
  "msg/MeasurementReady.msg"
  "msg/ThicknessControlStatus.msg"
  "msg/InputRc.msg"
  "msg/ManualControl.msg"
  "msg/ManualControlSwitches.msg"
  "msg/FailsafeStatus.msg"
  "msg/ThicknessStatus.msg"
  "msg/ActuatorArmed.msg"
  "msg/VehicleStatus.msg"
  "msg/MotorFeedback.msg"
  "msg/XrceStatus.msg"
  DEPENDENCIES builtin_interfaces
)

ament_export_dependencies(rosidl_default_runtime)
ament_package()
