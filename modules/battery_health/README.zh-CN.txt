电池健康数据模块
================
数据源：Windows ROOT\WMI（BatteryStaticData、BatteryFullChargedCapacity、BatteryCycleCount）。
容量单位：mWh；健康度 = 当前满充容量 / 设计容量 × 100%。
调用要求：在后台线程调用 MiniDockQueryBatteryHealth，避免 ACPI/WMI 阻塞界面。
固件未公开字段时，对应 has_* 标志为 FALSE，调用方必须显示“暂不可用”。
本模块不伪造数据。某些设备或驱动可能不公开循环次数或容量信息。
