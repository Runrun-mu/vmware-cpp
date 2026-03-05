# hotvm_poc

一个按「C++ 热更 VM + 汇编 wrapper/adapter」思路实现的 PoC。

教学型完整说明文档：
- `docs/SYSTEM_GUIDE_ZH.md`

JSON patch 示例：
- `examples/hotpatch_patch.json`
- `examples/hotpatch_rollback.json`

目标：
- 保持调用点地址稳定。
- 热更时只改绑定关系，不改调用点机器码。
- 把 ABI 适配放在 Arm64 汇编层，C++ 只做元数据和执行逻辑。

## 1. 原理概览

### 1.1 为什么用 Wrapper + Adapter

在 C++ 里，函数指针/虚函数槽位最终都是一个「可跳转地址」。

本项目把这个地址指向一个汇编 `wrapper stub`：
- 每个 wrapper 有唯一 `wrapper_id`。
- wrapper 不解析参数，不关心函数签名。
- wrapper 只做：写 `wrapper_id`，跳到统一 `AdapterEntry`。

`AdapterEntry` 再根据 `wrapper_id -> BindInfo`：
- 把 native 调用现场（寄存器/栈）打包成 VM 参数。
- 调 `Runtime::AdapterDispatch -> Runtime::ExecVm`。
- 将 VM 返回值回填到 ABI 返回寄存器。

这样实现了：
- 调用地址稳定（wrapper 地址不变）。
- 热更只需 `Rebind`（wrapper 绑定到新 `func_id`）。
- 不需要为每种函数签名单独写绑定代码。

### 1.2 函数热更与虚表热更

非虚函数：
- 调用经 `FunctionPatchTable` 取当前地址。
- 发布 patch 时切到 wrapper 地址。
- rollback 恢复原 native 地址。

虚函数：
- 运行时 patch vtable 槽位，写入 wrapper/thunk 地址。
- 多继承次级基类场景通过 `this_adjust` 修正 `this`。

### 1.3 异常与 unwind

- VM 抛异常：通过 `ExceptionBridge` 调模板化 `ThrowWrapper<T>`，由 C++ 异常机制抛出。
- Native 抛异常：VM 解释器 `try` 区域捕获后跳 catch 分支。
- unwind：按 `UnwindEntry` 在异常路径执行析构函数回调，清理 VM 临时对象。

## 2. 核心流程

### 2.1 Native 调用进入 VM

1. 调用点拿到的是 wrapper 地址（函数表或虚表槽位）。
2. `wrapper_N`：
   - `mov x12, #N`
   - `br _AdapterEntry`
3. `AdapterEntry`：
   - 保存 `x0-x7` 和 `q0-q7` 到 `AdapterFrame`。
   - 写入 `wrapper_id`。
   - 调 C 接口 `_AdapterDispatch`。
4. `Runtime::AdapterDispatch`：
   - 查 `g_wrapper_meta_table[wrapper_id]`。
   - 读取 `BindInfo`，按布局组装参数。
   - 调 `ExecVm(func_id, args)`。
   - 按 `ret_layout` 回填 `ret_x/ret_v/ret_x8`。
5. `AdapterEntry` 把返回值寄存器恢复并 `ret`。

### 2.2 热更切换

1. 注册 VM 函数和 `BindInfo`。
2. `WrapperTable::Allocate` 获得 `WrapperId`。
3. patch：
   - 非虚函数：`FunctionPatchTable::PatchToWrapper(func, wid)`。
   - 虚函数：`VTablePatcher::Patch(vtable, plan)`。
4. rollback：
   - `FunctionPatchTable::Rollback(func)` 或恢复原 vtable。

### 2.3 VM 执行与异常

解释器支持最小指令集：
- `LDI/MOV/ADD/SUB/JMP/JZ/CALL/RET/THROW/TRY_ENTER/TRY_EXIT`

执行时：
- `CALL`：若目标是 VM 函数则递归执行，否则走 `Runtime::CallNative`。
- 异常发生：
  - 先按 `unwind_entries` 清理对象。
  - 若有 try 栈，跳转 catch 偏移继续执行。
  - 否则继续向 native 栈抛出。

## 3. 代码结构与实现细节

### 3.1 ABI 汇编层

- `src/abi/arm64/wrappers.S`
  - 生成 `wrapper_0...wrapper_1023`。
  - 每个 stub 固定逻辑：`adrp/add + mov wrapper_id + br`。
  - 导出 `_g_wrapper_entry_table` 供 C++ 按 `WrapperId` 取地址。

- `src/abi/arm64/adapter.S`
  - 统一入口 `_AdapterEntry`。
  - 栈上构造 `AdapterFrame`（布局和 `types.h` 静态断言一致）。
  - 调 `_AdapterDispatch` 后回填返回寄存器。

### 3.2 元数据与绑定

- `include/hotvm/types.h`
  - `FuncId`, `WrapperId`, `BindInfo`, `WrapperMeta`, `AdapterFrame`。
  - `BindInfo` 描述调用约定和参数/返回布局。

- `src/runtime/wrapper_table.cpp`
  - 全局 `g_wrapper_meta_table`。
  - 分配/重绑定/释放 wrapper。
  - 通过 `_g_wrapper_entry_table` 获取 wrapper 地址。

### 3.3 Runtime 与解释器

- `src/runtime/runtime.cpp`
  - `Runtime` 单例。
  - VM 函数注册、native callable 注册。
  - `AdapterDispatch` 执行 ABI->VM 参数解包与返回值回填。

- `src/vm/interpreter.cpp`
  - 最小寄存器 VM 执行器。
  - 实现 `CALL`、`TRY/CATCH`、`THROW`、`unwind` 回收。

### 3.4 Patch 层

- `src/patch/function_patch.cpp`
  - 维护 `FuncId -> {original,current}`。
  - 支持 patch 到 wrapper 与 rollback。

- `src/patch/vtable_patch.cpp`
  - 对指定槽位写入目标地址。
  - 可与 `WrapperMeta.this_adjust` 组合支持多继承次级基类。

### 3.5 异常桥接

- `src/eh/exception_bridge.cpp`
  - 异常类型到 throw wrapper 的注册。
  - 析构函数 ID 到 dtor wrapper 的注册。

- `include/hotvm/exception_bridge.h`
  - `ThrowWrapper<T>`, `DtorWrapper<T>` 模板。

## 4. 测试与示例

示例：
- `examples/example_hotpatch.cpp`
  - 演示 `native -> patch to wrapper -> rollback`。
- `examples/example_exception.cpp`
  - 演示 VM 抛异常被 native 捕获。

测试：
- `tests/test_runtime.cpp`
  - wrapper/adapter int 与 double 回路。
- `tests/test_patch_and_vtable.cpp`
  - patch/rollback、vtable patch、多继承 `this_adjust`。
- `tests/test_exception_unwind.cpp`
  - VM throw、native throw + VM catch + unwind dtor。

## 5. 构建与运行

### 5.1 CMake（推荐）

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### 5.2 无 CMake（本地快速编译）

```bash
mkdir -p build_manual
clang++ -std=c++20 -Iinclude -c src/runtime/wrapper_table.cpp -o build_manual/wrapper_table.o
clang++ -std=c++20 -Iinclude -c src/runtime/runtime.cpp -o build_manual/runtime.o
clang++ -std=c++20 -Iinclude -c src/vm/interpreter.cpp -o build_manual/interpreter.o
clang++ -std=c++20 -Iinclude -c src/patch/function_patch.cpp -o build_manual/function_patch.o
clang++ -std=c++20 -Iinclude -c src/patch/vtable_patch.cpp -o build_manual/vtable_patch.o
clang++ -std=c++20 -Iinclude -c src/eh/exception_bridge.cpp -o build_manual/exception_bridge.o
clang++ -c src/abi/arm64/adapter.S -o build_manual/adapter.o
clang++ -c src/abi/arm64/wrappers.S -o build_manual/wrappers.o
clang++ -std=c++20 -Iinclude examples/example_hotpatch.cpp build_manual/*.o -o build_manual/example_hotpatch
clang++ -std=c++20 -Iinclude examples/example_exception.cpp build_manual/*.o -o build_manual/example_exception
./build_manual/example_hotpatch
./build_manual/example_exception
```

## 6. 当前限制（PoC 有意保留）

- 仅 `macOS arm64` 路径验证。
- 已支持基础类型（`i64`/`f64`/`ptr`）超过寄存器上限后的栈参数读取；复杂聚合类型与可变参数未实现。
- `ret_layout` 仅覆盖 PoC 所需基本类型与简化结构体返回。
- 未接编译器自动产物，`BindInfo/Bytecode` 由手工注册。

## 7. 下一步建议

- 补齐复杂聚合类型的 AAPCS64 栈参数/栈返回支持。
- 为 `this-adjust thunk` 加独立汇编实现（当前使用 `WrapperMeta.this_adjust`）。
- 接入元数据生成工具，自动导入 `BindInfo/VTablePatchPlan/Bytecode`。
