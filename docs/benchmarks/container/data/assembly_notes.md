# 汇编观察

同一 Release 目标内的独立入口。以下摘录保留热路径、跳转及调用位置。

`/usr/bin/c++ -DBENCHMARK_STATIC_DEFINE -DLAB_BENCHMARK_VERSION=\"1.9.4\" -DLAB_LLVM_VERSION=\"23.1.5\" -Iinclude -Ibuild/benchmarks-release/_deps/googlebenchmark-src/include -O3 -DNDEBUG -Wall -Wextra -Wpedantic -o benchmarks/CMakeFiles/container_lab_benchmarks.dir/assembly_probe.cpp.o -c benchmarks/assembly_probe.cpp`

## lab_sum_small_index

```asm
  116800:	48 8b 77 48          	mov    0x48(%rdi),%rsi
  116804:	48 85 f6             	test   %rsi,%rsi
  116807:	74 67                	je     116870 <lab_sum_small_index+0x70>
  116809:	48 8b 57 40          	mov    0x40(%rdi),%rdx
  11680d:	48 39 fa             	cmp    %rdi,%rdx
  116810:	74 66                	je     116878 <lab_sum_small_index+0x78>
  116812:	48 83 fe 01          	cmp    $0x1,%rsi
  116816:	0f 84 7d 00 00 00    	je     116899 <lab_sum_small_index+0x99>
  11681c:	48 89 f7             	mov    %rsi,%rdi
  11681f:	48 89 d0             	mov    %rdx,%rax
  116822:	66 0f ef c0          	pxor   %xmm0,%xmm0
  116826:	48 d1 ef             	shr    $1,%rdi
  116829:	48 89 f9             	mov    %rdi,%rcx
  11682c:	48 c1 e1 04          	shl    $0x4,%rcx
  116830:	48 01 d1             	add    %rdx,%rcx
  116833:	66 90                	xchg   %ax,%ax
  116835:	66 66 2e 0f 1f 84 00 00 00 00 00 	data16 cs nopw 0x0(%rax,%rax,1)
  116840:	f3 0f 6f 10          	movdqu (%rax),%xmm2
  116844:	48 83 c0 10          	add    $0x10,%rax
  116848:	66 0f d4 c2          	paddq  %xmm2,%xmm0
  11684c:	48 39 c1             	cmp    %rax,%rcx
  11684f:	75 ef                	jne    116840 <lab_sum_small_index+0x40>
  116851:	66 0f 6f c8          	movdqa %xmm0,%xmm1
  116855:	48 01 ff             	add    %rdi,%rdi
    …
  11685d:	66 0f d4 c1          	paddq  %xmm1,%xmm0
```

## lab_sum_small_data

```asm
  1168a0:	48 8b 77 48          	mov    0x48(%rdi),%rsi
  1168a4:	48 85 f6             	test   %rsi,%rsi
  1168a7:	74 67                	je     116910 <lab_sum_small_data+0x70>
  1168a9:	48 8b 7f 40          	mov    0x40(%rdi),%rdi
  1168ad:	48 83 fe 01          	cmp    $0x1,%rsi
  1168b1:	74 66                	je     116919 <lab_sum_small_data+0x79>
  1168b3:	48 89 f1             	mov    %rsi,%rcx
  1168b6:	48 89 f8             	mov    %rdi,%rax
  1168b9:	66 0f ef c0          	pxor   %xmm0,%xmm0
  1168bd:	48 d1 e9             	shr    $1,%rcx
  1168c0:	48 89 ca             	mov    %rcx,%rdx
  1168c3:	48 c1 e2 04          	shl    $0x4,%rdx
  1168c7:	48 01 fa             	add    %rdi,%rdx
  1168ca:	66 66 2e 0f 1f 84 00 00 00 00 00 	data16 cs nopw 0x0(%rax,%rax,1)
  1168d5:	66 66 2e 0f 1f 84 00 00 00 00 00 	data16 cs nopw 0x0(%rax,%rax,1)
  1168e0:	f3 0f 6f 10          	movdqu (%rax),%xmm2
  1168e4:	48 83 c0 10          	add    $0x10,%rax
  1168e8:	66 0f d4 c2          	paddq  %xmm2,%xmm0
  1168ec:	48 39 c2             	cmp    %rax,%rdx
  1168ef:	75 ef                	jne    1168e0 <lab_sum_small_data+0x40>
  1168f1:	66 0f 6f c8          	movdqa %xmm0,%xmm1
  1168f5:	48 01 c9             	add    %rcx,%rcx
  1168f8:	66 0f 73 d9 08       	psrldq $0x8,%xmm1
  1168fd:	66 0f d4 c1          	paddq  %xmm1,%xmm0
  116901:	66 48 0f 7e c0       	movq   %xmm0,%rax
  116906:	48 39 ce             	cmp    %rcx,%rsi
  116909:	74 0d                	je     116918 <lab_sum_small_data+0x78>
  11690b:	48 03 04 cf          	add    (%rdi,%rcx,8),%rax
  11690f:	c3                   	ret
  116910:	31 c0                	xor    %eax,%eax
  116912:	c3                   	ret
  116913:	0f 1f 44 00 00       	nopl   0x0(%rax,%rax,1)
  116918:	c3                   	ret
  116919:	31 c9                	xor    %ecx,%ecx
  11691b:	31 c0                	xor    %eax,%eax
  11691d:	eb ec                	jmp    11690b <lab_sum_small_data+0x6b>
```

## lab_sum_vector_index

```asm
  116920:	48 8b 77 08          	mov    0x8(%rdi),%rsi
  116924:	48 85 f6             	test   %rsi,%rsi
  116927:	74 67                	je     116990 <lab_sum_vector_index+0x70>
  116929:	48 8b 3f             	mov    (%rdi),%rdi
  11692c:	48 83 fe 01          	cmp    $0x1,%rsi
  116930:	74 67                	je     116999 <lab_sum_vector_index+0x79>
  116932:	48 89 f1             	mov    %rsi,%rcx
  116935:	48 89 f8             	mov    %rdi,%rax
  116938:	66 0f ef c0          	pxor   %xmm0,%xmm0
  11693c:	48 d1 e9             	shr    $1,%rcx
  11693f:	48 89 ca             	mov    %rcx,%rdx
  116942:	48 c1 e2 04          	shl    $0x4,%rdx
  116946:	48 01 fa             	add    %rdi,%rdx
  116949:	90                   	nop
  11694a:	66 66 2e 0f 1f 84 00 00 00 00 00 	data16 cs nopw 0x0(%rax,%rax,1)
  116955:	66 66 2e 0f 1f 84 00 00 00 00 00 	data16 cs nopw 0x0(%rax,%rax,1)
  116960:	f3 0f 6f 10          	movdqu (%rax),%xmm2
  116964:	48 83 c0 10          	add    $0x10,%rax
  116968:	66 0f d4 c2          	paddq  %xmm2,%xmm0
  11696c:	48 39 c2             	cmp    %rax,%rdx
  11696f:	75 ef                	jne    116960 <lab_sum_vector_index+0x40>
  116971:	66 0f 6f c8          	movdqa %xmm0,%xmm1
  116975:	48 01 c9             	add    %rcx,%rcx
  116978:	66 0f 73 d9 08       	psrldq $0x8,%xmm1
    …
  11697d:	66 0f d4 c1          	paddq  %xmm1,%xmm0
```

## lab_append_small

```asm
  1169a0:	48 8b 57 48          	mov    0x48(%rdi),%rdx
  1169a4:	4c 8b 47 50          	mov    0x50(%rdi),%r8
  1169a8:	4c 39 c2             	cmp    %r8,%rdx
  1169ab:	74 23                	je     1169d0 <lab_append_small+0x30>
  1169ad:	48 8b 47 40          	mov    0x40(%rdi),%rax
  1169b1:	48 c1 e2 03          	shl    $0x3,%rdx
  1169b5:	48 8d 0c 17          	lea    (%rdi,%rdx,1),%rcx
  1169b9:	48 01 c2             	add    %rax,%rdx
  1169bc:	48 39 f8             	cmp    %rdi,%rax
  1169bf:	48 0f 44 d1          	cmove  %rcx,%rdx
  1169c3:	48 89 32             	mov    %rsi,(%rdx)
  1169c6:	48 83 47 48 01       	addq   $0x1,0x48(%rdi)
  1169cb:	c3                   	ret
  1169cc:	0f 1f 40 00          	nopl   0x0(%rax)
  1169d0:	48 b8 fe ff ff ff ff ff ff 1f 	movabs $0x1ffffffffffffffe,%rax
  1169da:	41 56                	push   %r14
  1169dc:	48 89 f9             	mov    %rdi,%rcx
  1169df:	53                   	push   %rbx
  1169e0:	48 83 ec 28          	sub    $0x28,%rsp
  1169e4:	48 39 d0             	cmp    %rdx,%rax
  1169e7:	0f 82 ef c2 f0 ff    	jb     22cdc <lab_append_small.cold>
  1169ed:	48 b8 ff ff ff ff ff ff ff 0f 	movabs $0xfffffffffffffff,%rax
  1169f7:	48 39 d0             	cmp    %rdx,%rax
  1169fa:	0f 82 00 01 00 00    	jb     116b00 <lab_append_small+0x160>
    …
  116a2e:	e8 dd 6a ef ff       	call   d510 <operator new(unsigned long)@plt>
  116aa0:	f3 0f 6f 04 07       	movdqu (%rdi,%rax,1),%xmm0
  116aa5:	41 0f 11 04 01       	movups %xmm0,(%r9,%rax,1)
  116ad9:	e8 d2 65 ef ff       	call   d0b0 <operator delete(void*, unsigned long)@plt>
  116b00:	e8 fb 69 ef ff       	call   d500 <std::__throw_bad_alloc()@plt>
```

## lab_append_vector

```asm
  116bb0:	49 89 f1             	mov    %rsi,%r9
  116bb3:	48 8b 4f 10          	mov    0x10(%rdi),%rcx
  116bb7:	48 8b 77 08          	mov    0x8(%rdi),%rsi
  116bbb:	48 89 fa             	mov    %rdi,%rdx
  116bbe:	48 39 ce             	cmp    %rcx,%rsi
  116bc1:	74 1d                	je     116be0 <lab_append_vector+0x30>
  116bc3:	48 8b 07             	mov    (%rdi),%rax
  116bc6:	4c 89 0c f0          	mov    %r9,(%rax,%rsi,8)
  116bca:	48 8b 47 08          	mov    0x8(%rdi),%rax
  116bce:	48 8d 48 01          	lea    0x1(%rax),%rcx
  116bd2:	48 89 4f 08          	mov    %rcx,0x8(%rdi)
  116bd6:	c3                   	ret
  116bd7:	66 0f 1f 84 00 00 00 00 00 	nopw   0x0(%rax,%rax,1)
  116be0:	48 b8 ff ff ff ff ff ff ff 1f 	movabs $0x1fffffffffffffff,%rax
  116bea:	48 83 ec 38          	sub    $0x38,%rsp
  116bee:	48 39 c6             	cmp    %rax,%rsi
  116bf1:	0f 84 2a c1 f0 ff    	je     22d21 <lab_append_vector.cold>
  116bf7:	48 b8 ff ff ff ff ff ff ff 0f 	movabs $0xfffffffffffffff,%rax
  116c01:	48 89 5c 24 28       	mov    %rbx,0x28(%rsp)
  116c06:	48 39 f0             	cmp    %rsi,%rax
  116c09:	0f 82 39 01 00 00    	jb     116d48 <lab_append_vector+0x198>
  116c0f:	48 85 f6             	test   %rsi,%rsi
  116c12:	0f 84 f0 00 00 00    	je     116d08 <lab_append_vector+0x158>
  116c18:	48 8d 3c 36          	lea    (%rsi,%rsi,1),%rdi
    …
  116c42:	e8 c9 68 ef ff       	call   d510 <operator new(unsigned long)@plt>
  116ca0:	f3 0f 6f 04 07       	movdqu (%rdi,%rax,1),%xmm0
  116ca5:	41 0f 11 04 00       	movups %xmm0,(%r8,%rax,1)
  116cd9:	e8 d2 63 ef ff       	call   d0b0 <operator delete(void*, unsigned long)@plt>
  116d20:	e8 eb 67 ef ff       	call   d510 <operator new(unsigned long)@plt>
  116d4d:	e8 ae 67 ef ff       	call   d500 <std::__throw_bad_alloc()@plt>
```

## lab_append_llvm

```asm
  116d80:	8b 57 08             	mov    0x8(%rdi),%edx
  116d83:	48 89 d0             	mov    %rdx,%rax
  116d86:	39 57 0c             	cmp    %edx,0xc(%rdi)
  116d89:	76 15                	jbe    116da0 <lab_append_llvm+0x20>
  116d8b:	48 8b 0f             	mov    (%rdi),%rcx
  116d8e:	83 c0 01             	add    $0x1,%eax
  116d91:	48 89 34 d1          	mov    %rsi,(%rcx,%rdx,8)
  116d95:	89 47 08             	mov    %eax,0x8(%rdi)
  116d98:	c3                   	ret
  116d99:	0f 1f 80 00 00 00 00 	nopl   0x0(%rax)
  116da0:	e9 3b e3 f7 ff       	jmp    950e0 <llvm::SmallVectorTemplateBase<unsigned long, true>::growAndPushBack(unsigned long)>
```

## 动态符号

```text
                 U llvm::SmallVectorBase<unsigned int>::grow_pod(void*, unsigned long, unsigned long)@LLVM_23.1
                 U memcpy@GLIBC_2.14
                 U memmove@GLIBC_2.2.5
```

## LLVM grow_pod

`/usr/lib/libLLVM.so.23.1` · `_ZN4llvm15SmallVectorBaseIjE8grow_podEPvmm`

```asm
  88cf23:	ff 15 a7 d0 c0 09    	call   *0x9c0d0a7(%rip)        # a499fd0 <realloc@GLIBC_2.2.5>
  88cf5b:	ff 15 27 4c c1 09    	call   *0x9c14c27(%rip)        # a4a1b88 <malloc@GLIBC_2.2.5>
  88cf7f:	ff 15 bb e7 c0 09    	call   *0x9c0e7bb(%rip)        # a49b740 <__memcpy_chk@GLIBC_2.3.4>
  88cf9f:	ff 15 e3 4b c1 09    	call   *0x9c14be3(%rip)        # a4a1b88 <malloc@GLIBC_2.2.5>
  88cfc0:	ff 15 f2 19 c1 09    	call   *0x9c119f2(%rip)        # a49e9b8 <free@GLIBC_2.2.5>
  88cfe4:	ff 15 56 e7 c0 09    	call   *0x9c0e756(%rip)        # a49b740 <__memcpy_chk@GLIBC_2.3.4>
  88cff8:	e8 d3 f8 ff ff       	call   88c8d0 <_ZN4llvm15SmallVectorBaseImE13mallocForGrowEPvmmRm@@LLVM_23.1+0x80>
  88d01d:	ff 15 65 4b c1 09    	call   *0x9c14b65(%rip)        # a4a1b88 <malloc@GLIBC_2.2.5>
  88d03b:	67 e8 bf a0 f8 ff    	addr32 call 817100 <_ZN4llvm22report_bad_alloc_errorEPKcb@@LLVM_23.1>
  88d04b:	ff 15 37 4b c1 09    	call   *0x9c14b37(%rip)        # a4a1b88 <malloc@GLIBC_2.2.5>
```

## 代码生成观察

- 下标和 data 求和的独立入口均出现 SIMD `paddq`，下标入口保留了进入循环前的地址比较。
  热循环没有独立的 `std::launder` 调用。
- `lab_append_small` 的 u64 增长包含内联 SIMD 搬迁循环，且该入口没有调用 `memcpy`/`memmove`。
- `lab_append_vector` 的 u64 增长包含内联 SIMD 搬迁循环，且该入口没有调用 `memcpy`/`memmove`。
- LLVM 的 u64 追加用 32 位 size/capacity 运算并在满容量时进入 `growAndPushBack`。

这些指令在选定入口出现。不同实例、元素类型与编译器可能生成其他路径。
