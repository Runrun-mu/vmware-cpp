#include <iostream>
#include <stdexcept>

#include "hotvm/bytecode.h"
#include "hotvm/exception_bridge.h"
#include "hotvm/runtime.h"

struct DemoEx {
  int code;
};

int main() {
  using namespace hotvm;

  ExceptionBridge::Instance().RegisterThrow(1, &ThrowWrapper<DemoEx>);

  Runtime& rt = Runtime::Instance();
  VmFunction thrower;
  thrower.id = 200;
  thrower.reg_count = 1;
  thrower.param_layout = {ArgKind::kPtr};
  thrower.ret_kind = RetKind::kVoid;
  thrower.code = {
      Instruction{OpCode::kThrow, 0, 0, 0, 0, 1},
  };
  rt.RegisterVmFunction(std::move(thrower));

  DemoEx ex{99};
  try {
    rt.ExecVm(200, {MakePtr(&ex)});
  } catch (const DemoEx& e) {
    std::cout << "caught DemoEx: " << e.code << "\n";
  }

  return 0;
}

