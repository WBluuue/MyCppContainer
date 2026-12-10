# Limitations

- 单机、单线程、单编译器。CPU2 是 P-core 并与 CPU3 共享物理核心。未隔离同核线程、
  固定频率或修改系统设置。用户进程与频率变化无法由本轮完全分离。
- 每个正式 Case 五次运行均值。图中 min–max 描述重复波动，不能作为单操作分位数或
  整体显著性区间。决定性比较使用额外五次更长测量；密度项仍有高 CV。
- 小型 PauseTiming 窗口、极快热路径和读时钟开销会进入读数。单次 tail 未减去
  clock baseline，定向增长样本不能代表总体增长发生率。4000 点的 P99.9 尤其不稳健。
- Fresh 仅指 allocator 对象和逻辑状态。malloc 可能复用热页、同一个数值地址和缓存行。
  mmap 对照使用匿名新映射观测阶段缺页，分开的 backend 结果不用于正式 new_delete 排名。
  系统 THP 状态按实际记录，未控制单次映射是否使用 THP。
- getrusage 的 fault 以阶段边界采样，有进程环境与边界开销。当前 RSS 是进程级采样；
  peak RSS 受进程历史影响。预触碰覆盖页数、写字节数、驻留量和申请量为不同指标。
- PMR upstream 计数不包括 std::allocator 分配的描述符堆。Chunk 元数据申请次数与
  堆容量由实际 capacity 变更和描述符大小推导，不含 malloc 舍入或进程运行库资源。
- perf 统计窗口是整个诊断进程。固定操作数可得到进程摊销指标，仍含初始化、回收和
  运行库成本。不能用于说明某条指定指令导致的 cache 或 branch 行为。
- FixedBlockPool 与 ObjectPool 允许单项归还，Arena 提供批量归还。Benchmark 分类和
  归一化保留这种差异。通用分配器可以满足更广义的请求语义。
- Minimal Bump、全量 memset、线程并发、THP 优化和外部分配库属于本轮未安排的可选
  实验或项目外工作。正式 Build 和测量没有因此缺失 Workload Group。
- 代码验证不等于全面正确性证明。已有测试未注入 SmallVector 元数据 allocator 失败。
  正式核心文件与已验收基线一致，保持用户选择的地址转换和对齐写法。
