# 0008. WSE-Lite 仿真执行边界

- **Status**: accepted
- **Date**: 2026-12-21
- **Design sources**: [WSE 系统架构](../design/wse-system-architecture-whitepaper.md)、[Calendar 方案](../design/wse-calendar-scheme.md)
- **Code**: [WSE-Lite](../../src/pycircuit/wse-lite/)、`Simulation`、`BootImage`、`wse-analyze`

## Context

WSE-Lite 支持独立单核和 40 核 SoC 回放。程序装载、设备推进与参考模型曾共享
同一条执行路径。要验证硬件能够独立运行，需要明确启动后谁能改变下一周期的状态。

## Decision

**所有影响微架构执行的状态和行为都由 pyCircuit 拥有。Driver 仅负责设备生命周期。
正确性验证和性能分析独立于仿真执行。**

- 装载器在启动前解析并检查输入，生成不可变的程序、描述符和维护镜像。
  镜像可以包含显式的 CalReg 配置及其生效轮次。装载器不得根据运行中的状态追加指令。
- Driver 负责复位、一次装载、启动、时钟推进与终止。启动后只能改变时钟。
  取指、发射、存储可见性、同步、调度、路由、反压、完成判定均在设备内实现。
- 可选采集器只能单向保存输出。参考模型、正确性检查、统计和 Trace 生成在独立进程
  中读取已结束的记录。分析结果不能参与任何周期的输入或决定正常完成时刻。
- 设备故障、未知控制状态、非法接口行为或用户给定的周期上限可终止仿真。
  对于当前模型，接口层仍断言同周期两个写端口不能写入同一 Sync SRAM 字。
  它只能报错退出，不能决定写入优先级或向读端口返回数据。

本条规定 WSE-Lite 的运行时职责。纯 Python 语义层和 ACIR 间的一致性仍遵循
[0002](0002-two-layer-model.md)。

## Consequences

默认回放只报告完成周期、初始化周期和运行耗时。需要验证或统计时显式请求离线分析。
仿真程序应当可以在没有分析器源码的情况下构建。对同一合法输入，开启和关闭记录应当
得到相同的完成周期，离线分析可重复运行。回归测试必须显式运行验证路径。

## References

- [构建和运行](../../src/pycircuit/wse-lite/README.md)
- [自主执行测试](../../src/pycircuit/wse-lite/tests/autonomy.py)
- [离线分析测试](../../src/pycircuit/wse-lite/tests/offline.py)
