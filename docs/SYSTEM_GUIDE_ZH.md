# hotvm_poc 系统说明文档（面向大三 CS 学生）

> 目标：读完本文后，你应当能独立回答这三个问题：
> 1) 这个系统为什么能做到 C++ 热更？
> 2) 一次调用从 native 进入 VM 到返回，底层到底发生了什么？
> 3) 每个模块在代码里在哪里、怎么配合、有什么边界和限制？

---

## 0. 你先把系统想成什么

把整个系统想成一个“可切换路由器”：
- 调用点原本指向 native 函数。
- 热更后调用点不改签名，只改指针目标到 `wrapper`。
- `wrapper` 把调用转发到 VM。
- VM 执行新逻辑，再按 ABI 返回给 native 调用方。

关键是“地址稳定 + 转发可重绑定”：
- 地址稳定：调用方只认地址，不关心目标是 native 还是 VM。
- 可重绑定：一个 wrapper 地址可以在运行时绑定到不同 `func_id`。

---

## 1. 架构总览

### 1.1 组件分层

1. ABI 汇编层
- `src/abi/arm64/wrappers.S`
- `src/abi/arm64/adapter.S`

2. Runtime 路由层
- `src/runtime/wrapper_table.cpp`
- `src/patch/function_patch.cpp`
- `src/patch/vtable_patch.cpp`
- `src/runtime/runtime.cpp`

3. VM 执行层
- `src/vm/interpreter.cpp`
- `include/hotvm/bytecode.h`

4. 异常与清理层
- `src/eh/exception_bridge.cpp`
- `include/hotvm/exception_bridge.h`

### 1.2 核心数据结构（最重要）

#### `BindInfo`
位置：`include/hotvm/types.h`

作用：描述“这个 wrapper 绑定的函数，参数和返回值怎么解释”。
- `call_conv`: 当前只支持 `kAapcs64`（Arm64 调用约定）
- `func_id`: VM 里要执行的函数 ID
- `arg_count` + `arg_layout`: 参数个数和类型布局（`I64/F64/Ptr`）
- `ret_layout`: 返回值类型布局

#### `WrapperMeta`
位置：`include/hotvm/types.h`

作用：wrapper 运行时绑定元数据。
- `bind_info`: 指向 `BindInfo`
- `func_id`: 当前绑定目标
- `this_adjust`: 多继承场景 this 指针偏移修正

#### `AdapterFrame`
位置：`include/hotvm/types.h`

作用：汇编和 C++ 之间交换调用现场的共享内存布局。

包含：
- 输入：`x[8]`、`v[8]`、`wrapper_id`、`caller_sp`
- 输出：`ret_x[2]`、`ret_v[4]`、`ret_x8`、`ret_kind`

你可以把它理解为“ABI 原始寄存器快照 + 返回寄存器回填缓冲区”。

---

## 2. 调用链条（必须掌握）

### 2.0 对比图：调用 native 原函数 vs 调用 patch 到 VM 的函数

```mermaid
sequenceDiagram
  autonumber
  actor Caller as C++调用点
  participant FTable as FunctionPatchTable
  participant Native as Native函数
  participant Wrapper as wrapper_N(asm)
  participant Adapter as AdapterEntry(asm)
  participant Runtime as Runtime::AdapterDispatch
  participant VM as Interpreter::ExecVm

  Caller->>FTable: GetCurrent(func_id)
  alt 未 patch（走原生）
    FTable-->>Caller: native函数地址
    Caller->>Native: 直接调用(a,b,...)
    Native-->>Caller: 返回结果
  else 已 patch 到 VM
    FTable-->>Caller: wrapper_N地址
    Caller->>Wrapper: 调用(a,b,...)
    Wrapper->>Adapter: mov x12, wrapper_id then br AdapterEntry
    Adapter->>Runtime: 传入AdapterFrame(寄存器快照+wrapper_id)
    Runtime->>VM: ExecVm(func_id, args)
    VM-->>Runtime: VmFrame(ret)
    Runtime-->>Adapter: 回填ret_x/ret_v/ret_x8
    Adapter-->>Caller: ret（按ABI恢复返回寄存器）
  end
```

## 2.1 链条 A：`native -> wrapper -> adapter -> Runtime -> VM -> native`

这是系统最关键链路。

### 步骤 1：调用进入 wrapper

`wrappers.S` 为每个 `wrapper_id` 生成一个小函数：

```asm
_wrapper_N:
  adrp x11, _AdapterEntry@PAGE
  add  x11, x11, _AdapterEntry@PAGEOFF
  mov  x12, #N
  br   x11
```

语义：
- 不破坏参数寄存器（`x0-x7`, `q0-q7`）
- 把自己的编号放到 `x12`
- 直接跳 `AdapterEntry`

### 步骤 2：AdapterEntry 保存现场并上交 C++

`adapter.S` 做了两件事：
1. 保存寄存器现场到 `AdapterFrame`
2. 调 C 接口 `_AdapterDispatch(frame)`

关键点：
- 这是 ABI 边界。
- C++ 不需要碰“真实寄存器读取/写回”细节。

### 步骤 3：C++ Runtime 根据 `wrapper_id` 解码调用

`Runtime::AdapterDispatch`（`src/runtime/runtime.cpp`）：
1. `wrapper_id -> WrapperMeta`
2. `WrapperMeta -> BindInfo`
3. 按 `arg_layout` 从 `frame->x / frame->v` 组装 VM 参数
4. 调 `ExecVm(bind.func_id, args)`
5. 把 VM 返回值按 `ret_layout` 回填到 `frame->ret_*`

### 步骤 4：AdapterEntry 回写返回寄存器并 `ret`

汇编从 `AdapterFrame` 把返回值装回：
- `x0/x1`
- `q0-q3`
- `x8`（大对象返回地址场景）

调用方看起来就像在调用普通 native 函数。

---

## 2.2 链条 B：`VM -> native`（解释器里的 CALL）

`Interpreter::Exec` 处理 `OpCode::kCall`：
- 如果目标 `func_id` 在 VM 函数表中，递归执行 VM。
- 否则走 `Runtime::CallNative`（调用注册的 native callable）。

这意味着：
- VM 内部函数调用和 native 调用在字节码层统一为 `CALL`。
- 路由策略由 Runtime 决定，而不是由字节码硬编码。

---

## 2.3 链条 C：热更 patch 与 rollback

### 非虚函数

`FunctionPatchTable`：
- `RegisterNative(id, fn)` 保存原始地址
- `PatchToWrapper(id, wrapper_id)` 切到 wrapper
- `Rollback(id)` 恢复原地址

本质是替换函数地址表项，而不是改调用机器码。

### 虚函数

`VTablePatcher::Patch(vtable, plan)`：
- 直接替换指定槽位地址
- 槽位可指向 wrapper（或将来可指向独立 thunk）

多继承的 this 修正：
- 通过 `WrapperMeta.this_adjust` 在 `Runtime::AdapterDispatch` 里加到 `x0`。

---

## 3. 解释器执行逻辑

位置：`src/vm/interpreter.cpp`

## 3.1 指令模型

当前 PoC 是最小寄存器 VM：
- 算术：`LDI/MOV/ADD/SUB`
- 控制流：`JMP/JZ`
- 调用：`CALL/RET`
- 异常：`THROW/TRY_ENTER/TRY_EXIT`

状态：
- `pc`：程序计数器
- `regs`：虚拟寄存器数组
- `trys`：try 栈（记录 catch 目标）

## 3.2 执行循环

伪代码：

```text
while pc < code.size:
  inst = code[pc]
  try:
    执行 inst
  catch any:
    按 unwind_entries 清理临时对象
    if try 栈为空: 继续向外抛
    else: 跳转到 catch_pc
```

注意：
- 当前实现里 `TryNode.type_id` 已保存，但匹配逻辑还没做（暂未按类型分派）。
- 所以它是“结构就绪、类型匹配简化”的 PoC 版本。

---

## 4. 异常桥接与 unwind

## 4.1 VM 抛异常到 native

`OpCode::kThrow` -> `ExceptionBridge::Throw(type_id, obj)`

`ExceptionBridge` 内部用注册表：
- `ExceptionTypeId -> ThrowFn`
- `ThrowFn` 通常是模板 `ThrowWrapper<T>`

于是 VM 能触发真实 C++ 异常，被 native `catch(T&)` 捕获。

## 4.2 native 抛异常时 VM 清理

解释器执行 `CALL` 抛出异常时：
1. 遍历 `unwind_entries`
2. 在当前 `pc` 命中范围时，调用 `RunDtor(dtor_id, obj_ptr)`
3. 若有 try 节点，跳到 catch 分支；否则继续外抛

这模拟了“异常路径对象析构”的关键行为。

---

## 5. 模块功能与边界（你写面试题时可直接用）

### `wrappers.S`
功能：提供大量稳定入口地址，携带 `wrapper_id`。
边界：不做业务逻辑，不做参数解析。

### `adapter.S`
功能：ABI 现场采集与返回值回填。
边界：不关心 `func_id` 语义，只传输 `AdapterFrame`。

### `wrapper_table.cpp`
功能：wrapper 生命周期与绑定元数据管理。
边界：只管理“谁绑定谁”，不执行 VM。

### `runtime.cpp`
功能：调用路由中枢（wrapper 元数据解释 + 调 VM + 回写返回值）。
边界：当前只支持 Arm64 AAPCS64 + 寄存器参数主路径。

### `interpreter.cpp`
功能：执行字节码、处理控制流、调用、异常跳转。
边界：目前指令集是教学版最小集合。

### `function_patch.cpp`
功能：非虚函数地址切换与回滚。
边界：只改函数地址表，不改代码段。

### `vtable_patch.cpp`
功能：按槽位替换虚函数入口地址。
边界：不维护类层次语义，只做指针替换。

### `exception_bridge.cpp`
功能：异常类型与析构回调的注册/调用。
边界：不做 try-catch 类型匹配算法。

---

## 6. 一次完整示例（从调用到返回）

场景：`int foo(int a, int b)` 热更后改为 VM 版本。

1. 启动时：
- 注册 VM 字节码函数 `func_id=1000`
- 构造 `BindInfo{arg_layout=[I64,I64], ret=I64}`
- `Allocate` 得到 `wrapper_id=42`
- patch 函数表到 `wrapper_42`

2. 运行时调用：
- 调用 `foo(9,11)` 实际进入 `_wrapper_42`
- `x12=42`，跳 `_AdapterEntry`
- `_AdapterEntry` 保存 `x0=9, x1=11`
- `Runtime::AdapterDispatch` 取 `WrapperMeta[42]`
- 参数解包成 VM `args=[9,11]`
- `ExecVm(1000,args)` 执行字节码 `ADD + RET`
- 回填 `ret_x[0]=20`
- 汇编恢复 `x0=20` 返回
- 调用方收到 `20`

3. 回滚：
- `Rollback(func_id)` 恢复原 native 地址

---

## 7. 底层逻辑：为什么这种方式可行

从系统角度，这套设计利用了三个基本事实：

1. 调用方只关心 ABI，不关心目标代码来源。
- 只要寄存器/栈布局与返回值满足 ABI，目标可以是任何实现。

2. 函数地址是可替换的间接层。
- 非虚函数可通过函数表间接层替换。
- 虚函数本来就通过 vtable 间接层替换。

3. 热更核心不是“修改机器码”，而是“重定向控制流”。
- 重定向成本低，风险也比在线 patch 代码段低。

---

## 8. 你要知道的 PoC 限制（避免误解）

1. 平台
- 当前只验证 `macOS arm64`。

2. ABI 覆盖
- 主要支持寄存器参数路径。
- 已支持基础类型（`i64`/`f64`/`ptr`）的栈参数读取；复杂聚合类型与可变参数暂未实现。

3. 异常匹配
- `TryNode.type_id` 还未用于精确类型匹配。
- 当前是“有 try 就跳 catch”的简化模型。

4. 线程模型
- wrapper/function patch 元数据层有互斥保护。
- 但尚未实现完整并发一致性策略（例如 lock-free patch epoch）。

---

## 9. 学习建议（按这个顺序读代码）

1. `include/hotvm/types.h`
2. `src/abi/arm64/wrappers.S`
3. `src/abi/arm64/adapter.S`
4. `src/runtime/wrapper_table.cpp`
5. `src/runtime/runtime.cpp`
6. `src/vm/interpreter.cpp`
7. `src/patch/*.cpp`
8. `src/eh/exception_bridge.cpp`

然后跑：
- `examples/example_hotpatch.cpp`
- `examples/example_exception.cpp`

你会很快把“概念图”映射成“真实执行路径”。

---

## 10. 后续可做的课程级增强题

1. 为 `TryNode.type_id` 实现真实类型匹配。
2. 完整支持复杂聚合类型的 AAPCS64 栈参数与大结构返回细节。
3. 将 `this_adjust` 独立成汇编 thunk 层。
4. 补一个 IR/元数据导入器，自动生成 `BindInfo`。
5. 增加 patch 版本号和并发安全回滚策略。
