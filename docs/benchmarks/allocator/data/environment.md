# Environment

- Git HEAD: 5f4ddbb07d6c2cb223df1965cec04d8276e38b34
- allocator-baseline: 7e57e86e19e1c033151b78bf51cd926a5f2a9ccf
- CPU2 pinned with taskset. CPU3 shares the physical core. The kernel registers CPU 0–15 as P-core and 16–31 as E-core. No exclusivity or fixed clock is asserted.
- Google Benchmark 1.9.4 local pinned archive. Catch2 3.16.1 for CTest. Matplotlib 3.10.8 in the existing isolated environment.
- Runner command log begins 2026-12-10T15:58:02+00:00 and ends 2026-12-10T16:02:31+00:00.
- Load snapshot at packaging: 1.01 1.07 1.05 4/2989 29.

## Preflight snapshot

```text
$ lscpu
Architecture:                            x86_64
CPU op-mode(s):                          32-bit, 64-bit
Address sizes:                           39 bits physical, 48 bits virtual
Byte Order:                              Little Endian
CPU(s):                                  32
On-line CPU(s) list:                     0-31
Vendor ID:                               GenuineIntel
Model name:                              Intel(R) Core(TM) i9-14900HX
CPU family:                              6
Model:                                   183
Thread(s) per core:                      2
Core(s) per socket:                      24
Socket(s):                               1
Stepping:                                1
Microcode version:                       0x137
CPU(s) scaling MHz:                      61%
CPU max MHz:                             5800.0000
CPU min MHz:                             800.0000
BogoMIPS:                                4840.00
Flags:                                   fpu vme de pse tsc msr pae mce cx8 apic sep mtrr pge mca cmov pat pse36 clflush dts acpi mmx fxsr sse sse2 ss ht tm pbe syscall nx pdpe1gb rdtscp lm constant_tsc art arch_perfmon pebs bts rep_good nopl xtopology nonstop_tsc cpuid aperfmperf tsc_known_freq pni pclmulqdq dtes64 monitor ds_cpl vmx est tm2 ssse3 sdbg fma cx16 xtpr pdcm pcid sse4_1 sse4_2 x2apic movbe popcnt tsc_deadline_timer aes xsave avx f16c rdrand lahf_lm abm 3dnowprefetch cpuid_fault epb ssbd ibrs ibpb stibp ibrs_enhanced tpr_shadow flexpriority ept vpid ept_ad fsgsbase tsc_adjust bmi1 avx2 smep bmi2 erms invpcid rdseed adx smap clflushopt clwb intel_pt sha_ni xsaveopt xsavec xgetbv1 xsaves split_lock_detect user_shstk avx_vnni dtherm ida arat pln pts hwp hwp_notify hwp_act_window hwp_epp hwp_pkg_req hfi vnmi umip pku ospke waitpkg gfni vaes vpclmulqdq rdpid movdiri movdir64b fsrm md_clear serialize arch_lbr ibt flush_l1d arch_capabilities
Virtualization:                          VT-x
L1d cache:                               896 KiB (24 instances)
L1i cache:                               1.3 MiB (24 instances)
L2 cache:                                32 MiB (12 instances)
L3 cache:                                36 MiB (1 instance)
NUMA node(s):                            1
NUMA node0 CPU(s):                       0-31
$ CPU2 and CPU3 topology
/sys/devices/system/cpu/cpu2/topology/core_id 4
/sys/devices/system/cpu/cpu2/topology/thread_siblings_list 2-3
/sys/devices/system/cpu/cpu2/cpufreq/scaling_governor powersave
/sys/devices/system/cpu/cpu2/cpufreq/scaling_cur_freq 1785674
/sys/devices/system/cpu/cpu2/cpufreq/scaling_min_freq 800000
/sys/devices/system/cpu/cpu2/cpufreq/scaling_max_freq 5600000
/sys/devices/system/cpu/cpu2/cache/index0/size 48K
/sys/devices/system/cpu/cpu2/cache/index0/shared_cpu_list 2-3
/sys/devices/system/cpu/cpu2/cache/index2/size 2048K
/sys/devices/system/cpu/cpu2/cache/index2/shared_cpu_list 2-3
/sys/devices/system/cpu/cpu2/cache/index3/size 36864K
/sys/devices/system/cpu/cpu2/cache/index3/shared_cpu_list 0-31
/sys/bus/event_source/devices/cpu_core/cpus 0-15
/sys/bus/event_source/devices/cpu_atom/cpus 16-31
/sys/kernel/mm/transparent_hugepage/enabled [always] madvise never
/proc/sys/kernel/perf_event_paranoid 2
pid 2's current affinity list: 0-31
4096
               total        used        free      shared  buff/cache   available
Mem:            15Gi       8.9Gi       1.4Gi       1.8Gi       6.6Gi       6.3Gi
Swap:           15Gi       5.7Gi        10Gi
6.18.64-1-lts
NAME="Arch Linux"
PRETTY_NAME="Arch Linux"
ID=arch
BUILD_ID=rolling
ANSI_COLOR="38;2;23;147;209"
HOME_URL="https://archlinux.org/"
DOCUMENTATION_URL="https://wiki.archlinux.org/"
SUPPORT_URL="https://bbs.archlinux.org/"
BUG_REPORT_URL="https://gitlab.archlinux.org/groups/archlinux/-/issues"
PRIVACY_POLICY_URL="https://terms.archlinux.org/docs/privacy-policy/"
LOGO=archlinux-logo
c++ (GCC) 16.2.1 20260810
Copyright (C) 2026 Free Software Foundation, Inc.
This is free software; see the source for copying conditions.  There is NO
warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

glibc 2.44
cmake version 4.5.1

CMake suite maintained and supported by Kitware (kitware.com/cmake).
1.13.2
perf version 7.3.4-1
GNU objdump (GNU Binutils) 2.47
Python 3.14.10
0.59 0.83 0.85 4/2987 33
2026-12-10T15:40:12Z
```

## Compiler commands

```text
/usr/bin/c++ -DBENCHMARK_STATIC_DEFINE -DLAB_BENCHMARK_VERSION=\"1.9.4\" -Iinclude -Ibuild/allocator-study/release/_deps/googlebenchmark-src/include -O3 -DNDEBUG -Wall -Wextra -Wpedantic -o benchmarks/allocator/CMakeFiles/allocator_benchmarks.dir/fixed_object.cpp.o -c benchmarks/allocator/fixed_object.cpp
/usr/bin/c++ -DBENCHMARK_STATIC_DEFINE -DLAB_BENCHMARK_VERSION=\"1.9.4\" -Iinclude -Ibuild/allocator-study/release/_deps/googlebenchmark-src/include -O3 -DNDEBUG -Wall -Wextra -Wpedantic -o benchmarks/allocator/CMakeFiles/allocator_benchmarks.dir/chunks.cpp.o -c benchmarks/allocator/chunks.cpp
/usr/bin/c++ -DBENCHMARK_STATIC_DEFINE -DLAB_BENCHMARK_VERSION=\"1.9.4\" -Iinclude -Ibuild/allocator-study/release/_deps/googlebenchmark-src/include -O3 -DNDEBUG -Wall -Wextra -Wpedantic -o benchmarks/allocator/CMakeFiles/allocator_benchmarks.dir/arena.cpp.o -c benchmarks/allocator/arena.cpp
/usr/bin/c++ -DBENCHMARK_STATIC_DEFINE -DLAB_BENCHMARK_VERSION=\"1.9.4\" -Iinclude -Ibuild/allocator-study/release/_deps/googlebenchmark-src/include -O3 -DNDEBUG -Wall -Wextra -Wpedantic -o benchmarks/allocator/CMakeFiles/allocator_benchmarks.dir/pretouch.cpp.o -c benchmarks/allocator/pretouch.cpp
/usr/bin/c++ -DBENCHMARK_STATIC_DEFINE -DLAB_BENCHMARK_VERSION=\"1.9.4\" -Iinclude -Ibuild/allocator-study/release/_deps/googlebenchmark-src/include -O3 -DNDEBUG -Wall -Wextra -Wpedantic -o benchmarks/allocator/CMakeFiles/allocator_diagnostics.dir/diagnostics.cpp.o -c benchmarks/allocator/diagnostics.cpp
```
